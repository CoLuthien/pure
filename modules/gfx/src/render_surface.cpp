#include <pure/gfx/canvas.hpp>
#include <pure/gfx/render_surface.hpp>

#include "device_impl.hpp"
#include "draw_list.hpp"
#include "vulkan/pipeline.hpp"
#include "vulkan/surface.hpp"
#include "vulkan/swapchain.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace pure::gfx
{
namespace
{
constexpr std::uint32_t frames_in_flight = 2;

// Host-visible, persistently mapped vertex buffer of solid_instance; grows.
struct instance_buffer
{
    VkBuffer      buffer     = VK_NULL_HANDLE;
    VmaAllocation allocation = nullptr;
    void*         mapped     = nullptr;
    std::size_t   capacity   = 0; // in instances

    void reserve(VmaAllocator allocator, std::size_t count)
    {
        if (count <= capacity) return;
        destroy(allocator);

        std::size_t const new_capacity = std::max<std::size_t>(count, 256);

        VkBufferCreateInfo buffer_info{};
        buffer_info.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
        buffer_info.size  = new_capacity * sizeof(vulkan::solid_instance);
        buffer_info.usage = VK_BUFFER_USAGE_VERTEX_BUFFER_BIT;

        VmaAllocationCreateInfo alloc_info{};
        alloc_info.usage = VMA_MEMORY_USAGE_AUTO;
        alloc_info.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT |
                           VMA_ALLOCATION_CREATE_MAPPED_BIT;

        VmaAllocationInfo info{};
        vulkan::check(
            vmaCreateBuffer(allocator, &buffer_info, &alloc_info, &buffer, &allocation, &info),
            "vmaCreateBuffer");
        mapped   = info.pMappedData;
        capacity = new_capacity;
    }

    void destroy(VmaAllocator allocator)
    {
        if (buffer) vmaDestroyBuffer(allocator, buffer, allocation);
        buffer     = VK_NULL_HANDLE;
        allocation = nullptr;
        mapped     = nullptr;
        capacity   = 0;
    }
};

struct frame_data
{
    VkCommandBuffer cmd             = VK_NULL_HANDLE;
    VkSemaphore     image_available = VK_NULL_HANDLE;
    VkFence         in_flight       = VK_NULL_HANDLE;
    instance_buffer instances;
};

struct batch
{
    VkRect2D      scissor;
    std::uint32_t first = 0;
    std::uint32_t count = 0;
};

// `clip` is in logical units; the scissor is in physical pixels.
VkRect2D
to_scissor(rect const& clip, float scale, VkExtent2D ext)
{
    float const w  = static_cast<float>(ext.width);
    float const h  = static_cast<float>(ext.height);
    float const x0 = std::clamp(std::floor(clip.left * scale), 0.0f, w);
    float const y0 = std::clamp(std::floor(clip.top * scale), 0.0f, h);
    float const x1 = std::clamp(std::ceil(clip.right * scale), x0, w);
    float const y1 = std::clamp(std::ceil(clip.bottom * scale), y0, h);
    return {{static_cast<std::int32_t>(x0), static_cast<std::int32_t>(y0)},
            {static_cast<std::uint32_t>(x1 - x0), static_cast<std::uint32_t>(y1 - y0)}};
}

bool
operator==(VkRect2D const& a, VkRect2D const& b)
{
    return a.offset.x == b.offset.x && a.offset.y == b.offset.y &&
           a.extent.width == b.extent.width && a.extent.height == b.extent.height;
}

vulkan::solid_instance
to_instance(draw_cmd const& cmd)
{
    float const a = cmd.paint.alpha;
    return {{cmd.bounds.left, cmd.bounds.top, cmd.bounds.right, cmd.bounds.bottom},
            {cmd.paint.red * a, cmd.paint.green * a, cmd.paint.blue * a, a},
            {cmd.radius, cmd.line_width}};
}

void
transition(VkCommandBuffer       cmd,
           VkImage               image,
           VkImageLayout         from,
           VkImageLayout         to,
           VkPipelineStageFlags2 src_stage,
           VkAccessFlags2        src_access,
           VkPipelineStageFlags2 dst_stage,
           VkAccessFlags2        dst_access)
{
    VkImageMemoryBarrier2 barrier{};
    barrier.sType            = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2;
    barrier.srcStageMask     = src_stage;
    barrier.srcAccessMask    = src_access;
    barrier.dstStageMask     = dst_stage;
    barrier.dstAccessMask    = dst_access;
    barrier.oldLayout        = from;
    barrier.newLayout        = to;
    barrier.image            = image;
    barrier.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};

    VkDependencyInfo dep{};
    dep.sType                   = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
    dep.imageMemoryBarrierCount = 1;
    dep.pImageMemoryBarriers    = &barrier;
    vkCmdPipelineBarrier2(cmd, &dep);
}
} // namespace

struct render_surface::impl
{
    impl(render_device& dev, native_window_handle const& window, extent size_, float scale_)
        : device{dev.get_impl()}, size{size_}, scale{scale_}, cnv{list}
    {
        try
        {
            surface = vulkan::create_surface(device.instance, window);
            if (!surface) throw std::runtime_error("pure: failed to create Vulkan surface");

            VkBool32 present = VK_FALSE;
            vkGetPhysicalDeviceSurfaceSupportKHR(
                device.physical, device.queue_family, surface, &present);
            if (!present) throw std::runtime_error("pure: GPU queue cannot present to this window");

            create_frames();
            rebuild();
        }
        catch (...)
        {
            destroy();
            throw;
        }
    }

    ~impl() { destroy(); }

    impl(impl const&)            = delete;
    impl& operator=(impl const&) = delete;

    void create_frames()
    {
        VkCommandPoolCreateInfo pool_info{};
        pool_info.sType            = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
        pool_info.flags            = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
        pool_info.queueFamilyIndex = device.queue_family;
        vulkan::check(vkCreateCommandPool(device.device, &pool_info, nullptr, &pool),
                      "vkCreateCommandPool");

        std::array<VkCommandBuffer, frames_in_flight> cmds{};
        VkCommandBufferAllocateInfo                   alloc_info{};
        alloc_info.sType              = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
        alloc_info.commandPool        = pool;
        alloc_info.level              = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        alloc_info.commandBufferCount = frames_in_flight;
        vulkan::check(vkAllocateCommandBuffers(device.device, &alloc_info, cmds.data()),
                      "vkAllocateCommandBuffers");

        VkSemaphoreCreateInfo semaphore_info{};
        semaphore_info.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
        VkFenceCreateInfo fence_info{};
        fence_info.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
        fence_info.flags = VK_FENCE_CREATE_SIGNALED_BIT;

        for (std::uint32_t i = 0; i < frames_in_flight; ++i)
        {
            frames[i].cmd = cmds[i];
            vulkan::check(vkCreateSemaphore(
                              device.device, &semaphore_info, nullptr, &frames[i].image_available),
                          "vkCreateSemaphore");
            vulkan::check(vkCreateFence(device.device, &fence_info, nullptr, &frames[i].in_flight),
                          "vkCreateFence");
        }
    }

    // (Re)creates the swapchain, its per-image semaphores and, if the format
    // changed, the pipeline.
    void rebuild()
    {
        needs_rebuild = false;
        swapchain.create(device.physical, device.device, surface, size); // waits idle

        destroy_render_finished();
        if (!swapchain.valid()) return;

        VkSemaphoreCreateInfo semaphore_info{};
        semaphore_info.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
        render_finished.resize(swapchain.image_count());
        for (auto& semaphore : render_finished)
            vulkan::check(vkCreateSemaphore(device.device, &semaphore_info, nullptr, &semaphore),
                          "vkCreateSemaphore");

        if (pipeline.format != swapchain.format())
        {
            pipeline.destroy(device.device);
            pipeline.create(device.device, swapchain.format());
        }
    }

    void destroy_render_finished()
    {
        for (auto semaphore : render_finished)
            vkDestroySemaphore(device.device, semaphore, nullptr);
        render_finished.clear();
    }

    void destroy()
    {
        if (!device.device) return;
        vkDeviceWaitIdle(device.device);

        for (auto& f : frames)
        {
            f.instances.destroy(device.allocator);
            if (f.image_available) vkDestroySemaphore(device.device, f.image_available, nullptr);
            if (f.in_flight) vkDestroyFence(device.device, f.in_flight, nullptr);
            f = {};
        }
        destroy_render_finished();
        if (pool) vkDestroyCommandPool(device.device, pool, nullptr);
        pool = VK_NULL_HANDLE;

        pipeline.destroy(device.device);
        swapchain.destroy(device.device);
        if (surface) vkDestroySurfaceKHR(device.instance, surface, nullptr);
        surface = VK_NULL_HANDLE;
    }

    // draw_list -> instance buffer + scissor batches
    void upload(frame_data& f)
    {
        auto const& cmds = list.commands();
        auto const  ext  = swapchain.image_extent();

        batches.clear();
        if (cmds.empty()) return;

        f.instances.reserve(device.allocator, cmds.size());
        auto* out = static_cast<vulkan::solid_instance*>(f.instances.mapped);

        for (std::uint32_t i = 0; i < cmds.size(); ++i)
        {
            out[i]                 = to_instance(cmds[i]);
            VkRect2D const scissor = to_scissor(cmds[i].clip, scale, ext);
            if (batches.empty() || !(batches.back().scissor == scissor))
                batches.push_back({scissor, i, 0});
            ++batches.back().count;
        }
        vmaFlushAllocation(device.allocator, f.instances.allocation, 0, VK_WHOLE_SIZE);
    }

    void record(frame_data& f, std::uint32_t image_index, color clear)
    {
        VkCommandBuffer cmd   = f.cmd;
        VkImage         image = swapchain.image(image_index);
        VkExtent2D      ext   = swapchain.image_extent();

        vkResetCommandBuffer(cmd, 0);
        VkCommandBufferBeginInfo begin{};
        begin.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
        begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        vulkan::check(vkBeginCommandBuffer(cmd, &begin), "vkBeginCommandBuffer");

        transition(cmd,
                   image,
                   VK_IMAGE_LAYOUT_UNDEFINED,
                   VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                   VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                   0,
                   VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                   VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);

        VkRenderingAttachmentInfo attachment{};
        attachment.sType            = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
        attachment.imageView        = swapchain.view(image_index);
        attachment.imageLayout      = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        attachment.loadOp           = VK_ATTACHMENT_LOAD_OP_CLEAR;
        attachment.storeOp          = VK_ATTACHMENT_STORE_OP_STORE;
        attachment.clearValue.color = {{clear.red * clear.alpha,
                                        clear.green * clear.alpha,
                                        clear.blue * clear.alpha,
                                        clear.alpha}};

        VkRenderingInfo rendering{};
        rendering.sType                = VK_STRUCTURE_TYPE_RENDERING_INFO;
        rendering.renderArea           = {{0, 0}, ext};
        rendering.layerCount           = 1;
        rendering.colorAttachmentCount = 1;
        rendering.pColorAttachments    = &attachment;
        vkCmdBeginRendering(cmd, &rendering);

        if (!batches.empty())
        {
            VkViewport viewport{0.0f, 0.0f, float(ext.width), float(ext.height), 0.0f, 1.0f};
            vkCmdSetViewport(cmd, 0, 1, &viewport);
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline.pipeline);

            vulkan::solid_push_constants const push{{float(ext.width), float(ext.height)}, scale};
            vkCmdPushConstants(
                cmd, pipeline.layout, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(push), &push);

            VkDeviceSize offset = 0;
            vkCmdBindVertexBuffers(cmd, 0, 1, &f.instances.buffer, &offset);

            for (auto const& b : batches)
            {
                if (b.scissor.extent.width == 0 || b.scissor.extent.height == 0) continue;
                vkCmdSetScissor(cmd, 0, 1, &b.scissor);
                vkCmdDraw(cmd, 4, b.count, 0, b.first);
            }
        }

        vkCmdEndRendering(cmd);

        transition(cmd,
                   image,
                   VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                   VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
                   VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                   VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                   VK_PIPELINE_STAGE_2_NONE,
                   0);

        vulkan::check(vkEndCommandBuffer(cmd), "vkEndCommandBuffer");
    }

    void submit_and_present(frame_data& f, std::uint32_t image_index)
    {
        VkSemaphoreSubmitInfo wait{};
        wait.sType     = VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO;
        wait.semaphore = f.image_available;
        wait.stageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;

        VkSemaphoreSubmitInfo signal{};
        signal.sType     = VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO;
        signal.semaphore = render_finished[image_index];
        signal.stageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;

        VkCommandBufferSubmitInfo cmd_info{};
        cmd_info.sType         = VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO;
        cmd_info.commandBuffer = f.cmd;

        VkSubmitInfo2 submit{};
        submit.sType                    = VK_STRUCTURE_TYPE_SUBMIT_INFO_2;
        submit.waitSemaphoreInfoCount   = 1;
        submit.pWaitSemaphoreInfos      = &wait;
        submit.commandBufferInfoCount   = 1;
        submit.pCommandBufferInfos      = &cmd_info;
        submit.signalSemaphoreInfoCount = 1;
        submit.pSignalSemaphoreInfos    = &signal;
        vulkan::check(vkQueueSubmit2(device.queue, 1, &submit, f.in_flight), "vkQueueSubmit2");

        VkSwapchainKHR   handle = swapchain.handle();
        VkPresentInfoKHR present{};
        present.sType              = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
        present.waitSemaphoreCount = 1;
        present.pWaitSemaphores    = &render_finished[image_index];
        present.swapchainCount     = 1;
        present.pSwapchains        = &handle;
        present.pImageIndices      = &image_index;

        VkResult result = vkQueuePresentKHR(device.queue, &present);
        if (result == VK_ERROR_OUT_OF_DATE_KHR || result == VK_SUBOPTIMAL_KHR)
            needs_rebuild = true;
        else
            vulkan::check(result, "vkQueuePresentKHR");
    }

    render_device::impl& device;
    extent               size;  // physical pixels
    float                scale; // logical -> physical

    VkSurfaceKHR                             surface = VK_NULL_HANDLE;
    vulkan::swapchain                        swapchain;
    vulkan::solid_pipeline                   pipeline;
    std::vector<VkSemaphore>                 render_finished; // one per swapchain image
    VkCommandPool                            pool = VK_NULL_HANDLE;
    std::array<frame_data, frames_in_flight> frames{};
    std::uint32_t                            frame_index   = 0;
    bool                                     needs_rebuild = false;

    draw_list          list;
    canvas             cnv;
    std::vector<batch> batches;
};

render_surface::render_surface(render_device&              device,
                               native_window_handle const& window,
                               extent                      size,
                               float                       scale)
    : _impl{std::make_unique<impl>(device, window, size, scale)}
{
}

render_surface::~render_surface() = default;

void
render_surface::resize(extent size)
{
    _impl->size          = size;
    _impl->needs_rebuild = true; // applied lazily by the next draw_frame
}

void
render_surface::scale(float s)
{
    _impl->scale = s;
}

float
render_surface::scale() const
{
    return _impl->scale;
}

gfx::canvas&
render_surface::get_canvas()
{
    return _impl->cnv;
}

bool
render_surface::draw_frame(color clear, std::function<void(canvas&)> const& draw)
{
    auto&    s   = *_impl;
    VkDevice dev = s.device.device;

    if (s.needs_rebuild) s.rebuild();
    if (!s.swapchain.valid()) return false;

    auto& f = s.frames[s.frame_index];
    vkWaitForFences(dev, 1, &f.in_flight, VK_TRUE, UINT64_MAX);

    std::uint32_t image_index = 0;
    VkResult      result      = VK_SUCCESS;
    for (int attempt = 0; attempt < 2; ++attempt)
    {
        result = vkAcquireNextImageKHR(
            dev, s.swapchain.handle(), UINT64_MAX, f.image_available, VK_NULL_HANDLE, &image_index);
        if (result != VK_ERROR_OUT_OF_DATE_KHR) break;
        s.rebuild();
        if (!s.swapchain.valid()) return false;
    }
    if (result == VK_ERROR_OUT_OF_DATE_KHR) return false;
    if (result != VK_SUBOPTIMAL_KHR) vulkan::check(result, "vkAcquireNextImageKHR");

    vkResetFences(dev, 1, &f.in_flight);

    s.list.clear();
    draw(s.cnv);
    s.upload(f);
    s.record(f, image_index, clear);
    s.submit_and_present(f, image_index);

    s.frame_index = (s.frame_index + 1) % frames_in_flight;
    return true;
}
} // namespace pure::gfx
