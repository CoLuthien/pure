#include <pure/ui/canvas.hpp>
#include <pure/gfx/render_surface.hpp>

#include "device_impl.hpp"
#include "draw_list.hpp"
#include "frame_profile.hpp"
#include "glyph_atlas.hpp"
#include "image_cache.hpp"
#include "vulkan/buffer.hpp"
#include "vulkan/pipeline.hpp"
#include "vulkan/surface.hpp"
#include "vulkan/swapchain.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <vector>

namespace pure::gfx
{
namespace
{
constexpr std::uint32_t frames_in_flight = 2;

struct frame_data
{
    VkCommandBuffer     cmd             = VK_NULL_HANDLE;
    VkSemaphore         image_available = VK_NULL_HANDLE;
    VkFence             in_flight       = VK_NULL_HANDLE;
    vulkan::host_buffer instances;     // vertex buffer of solid_instance
    vulkan::host_buffer staging;       // glyph atlas uploads
    vulkan::host_buffer image_staging; // image uploads
};

struct batch
{
    VkRect2D        scissor;
    std::uint32_t   first = 0;
    std::uint32_t   count = 0;
    VkDescriptorSet image = VK_NULL_HANDLE; // set 1; null: none drawn in this batch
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

std::array<float, 4>
premultiplied(color c)
{
    return {c.red * c.alpha, c.green * c.alpha, c.blue * c.alpha, c.alpha};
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
            atlas.create(device.device, device.allocator);
            images.create(device.device, device.allocator);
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
            pipeline.create(device.device, swapchain.format(), atlas.set_layout, images.set_layout);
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
            f.staging.destroy(device.allocator);
            f.image_staging.destroy(device.allocator);
            if (f.image_available) vkDestroySemaphore(device.device, f.image_available, nullptr);
            if (f.in_flight) vkDestroyFence(device.device, f.in_flight, nullptr);
            f = {};
        }
        destroy_render_finished();
        if (pool) vkDestroyCommandPool(device.device, pool, nullptr);
        pool = VK_NULL_HANDLE;

        pipeline.destroy(device.device);
        atlas.destroy(device.device, device.allocator);
        images.destroy(device.device, device.allocator);
        swapchain.destroy(device.device);
        if (surface) vkDestroySurfaceKHR(device.instance, surface, nullptr);
        surface = VK_NULL_HANDLE;
    }

    // ------------------------------------------------------------------ frame

    // A batch breaks on a new scissor or a different image; instances that
    // sample no image (shapes, text) join any batch.
    void add_instance(vulkan::solid_instance const& inst,
                      VkRect2D const&               scissor,
                      VkDescriptorSet               image = VK_NULL_HANDLE)
    {
        auto const index = static_cast<std::uint32_t>(instances.size());
        instances.push_back(inst);
        bool const fits = !batches.empty() && batches.back().scissor == scissor &&
                          (!image || !batches.back().image || batches.back().image == image);
        if (!fits) batches.push_back({scissor, index, 0, VK_NULL_HANDLE});
        if (image) batches.back().image = image;
        ++batches.back().count;
    }

    void add_image(draw_cmd const& cmd, image_draw const& d, VkRect2D const& scissor)
    {
        auto const&     img = *d.img;
        VkDescriptorSet set = images.get(d.img, d.filter);
        float const     iw = 1.0f / float(img.width), ih = 1.0f / float(img.height);
        auto const      c = premultiplied(cmd.paint);
        add_instance({{cmd.bounds.left, cmd.bounds.top, cmd.bounds.right, cmd.bounds.bottom},
                      {c[0], c[1], c[2], c[3]},
                      {cmd.radius, 0.0f, vulkan::solid_instance::image, 0.0f},
                      {d.src.left * iw, d.src.top * ih, d.src.right * iw, d.src.bottom * ih}},
                     scissor,
                     set);
    }

    void add_shape(draw_cmd const& cmd, VkRect2D const& scissor)
    {
        using vulkan::solid_instance;
        float kind = solid_instance::shape;
        rect  ends = cmd.ends;
        switch (cmd.op)
        {
        case draw_op::line:
            kind = solid_instance::line;
            break;
        case draw_op::ellipse:
            kind = solid_instance::ellipse;
            break;
        case draw_op::arc: {
            // ends = {cx, cy, start, end} -> {cx, cy, middle angle, half sweep}
            constexpr float two_pi = 6.28318530718f;
            float const     start  = ends.right;
            float           sweep  = ends.bottom - start;
            while (sweep < 0)
                sweep += two_pi;
            sweep = std::min(sweep, two_pi);
            kind  = solid_instance::arc;
            ends  = {ends.left, ends.top, start + sweep / 2, sweep / 2};
            break;
        }
        default:
            break;
        }
        auto const c = premultiplied(cmd.paint);
        add_instance({{cmd.bounds.left, cmd.bounds.top, cmd.bounds.right, cmd.bounds.bottom},
                      {c[0], c[1], c[2], c[3]},
                      {cmd.radius, cmd.line_width, kind, float(cmd.cap)},
                      {ends.left, ends.top, ends.right, ends.bottom}},
                     scissor);
    }

    // A path is rasterized into a coverage mask (cached in the atlas) and
    // drawn like a glyph. Returns false if the atlas is full.
    bool add_path(draw_cmd const& cmd, path_draw const& d, VkRect2D const& scissor)
    {
        // integer pixel position + sub-pixel part in 1/4 px (part of the key)
        float const px = d.offset.x * scale, py = d.offset.y * scale;
        float       ix = std::floor(px), iy = std::floor(py);
        float const fx = std::round((px - ix) * 4.0f) / 4.0f;
        float const fy = std::round((py - iy) * 4.0f) / 4.0f;

        std::uint64_t h   = 1469598103934665603ull; // FNV-1a
        auto          mix = [&h](void const* data, std::size_t n) {
            auto const* b = static_cast<unsigned char const*>(data);
            for (std::size_t i = 0; i < n; ++i)
                h = (h ^ b[i]) * 1099511628211ull;
        };
        mix(d.shape.verbs().data(), d.shape.verbs().size() * sizeof(path::verb));
        mix(d.shape.points().data(), d.shape.points().size() * sizeof(point));
        float const params[] = {scale,
                                fx,
                                fy,
                                d.stroke ? 1.0f : 0.0f,
                                float(d.rule),
                                d.style.width,
                                float(d.style.cap),
                                float(d.style.join),
                                d.style.miter_limit};
        mix(params, sizeof(params));

        auto const* tiles = atlas.find_tiles(h, [&] {
            frame_profile::scope timer{prof, prof.raster_us};
            return d.stroke ? text::rasterize_stroke_tiled(d.shape, scale, fx, fy, d.style)
                            : text::rasterize_fill_tiled(d.shape, scale, fx, fy, d.rule);
        });
        if (!tiles) return false;

        // Edge tiles sample the atlas like glyphs; solid runs are plain
        // pixel-aligned rects (the SDF gives exactly full coverage inside).
        float const inv = 1.0f / float(glyph_atlas::size);
        auto const  c   = premultiplied(cmd.paint);
        for (auto const& t : *tiles)
        {
            float const x = ix + float(t.x), y = iy + float(t.y);
            rect const  r{x / scale, y / scale, (x + t.w) / scale, (y + t.h) / scale};
            if (t.solid)
                add_instance({{r.left, r.top, r.right, r.bottom},
                              {c[0], c[1], c[2], c[3]},
                              {0.0f, 0.0f, vulkan::solid_instance::shape, 0.0f},
                              {}},
                             scissor);
            else
                add_instance({{r.left, r.top, r.right, r.bottom},
                              {c[0], c[1], c[2], c[3]},
                              {0.0f, 0.0f, vulkan::solid_instance::glyph, 0.0f},
                              {t.ax * inv, t.ay * inv, (t.ax + t.w) * inv, (t.ay + t.h) * inv}},
                             scissor);
        }
        return true;
    }

    // Returns false if a glyph didn't fit in the atlas (it is skipped).
    bool add_text(draw_cmd const& cmd, text_draw const& t, VkRect2D const& scissor)
    {
        bool        complete   = true;
        auto const  c          = premultiplied(cmd.paint);
        float const pixel_size = t.text.get_font().size() * scale;
        float const inv_size   = 1.0f / float(glyph_atlas::size);

        for (auto const& run : t.text.runs())
        {
            for (auto const& g : run.glyphs)
            {
                auto const* e = atlas.find(*run.face, g.index, pixel_size);
                if (!e)
                {
                    complete = false;
                    continue;
                }
                if (e->w == 0) continue;

                // Snap the pen to the physical pixel grid, then place the bitmap.
                float const x = std::round((t.origin.x + g.x) * scale) + float(e->left);
                float const y = std::round((t.origin.y + g.y) * scale) - float(e->top);
                add_instance({{x / scale, y / scale, (x + e->w) / scale, (y + e->h) / scale},
                              {c[0], c[1], c[2], c[3]},
                              {0.0f, 0.0f, vulkan::solid_instance::glyph, 0.0f},
                              {e->x * inv_size,
                               e->y * inv_size,
                               (e->x + e->w) * inv_size,
                               (e->y + e->h) * inv_size}},
                             scissor);
            }
        }
        return complete;
    }

    // draw_list -> instances + scissor batches. Returns false if the glyph
    // atlas overflowed.
    bool build_instances()
    {
        instances.clear();
        batches.clear();

        auto const ext      = swapchain.image_extent();
        bool       complete = true;
        for (auto const& cmd : list.commands())
        {
            VkRect2D const scissor = to_scissor(cmd.clip, scale, ext);
            if (cmd.op == draw_op::text)
                complete &= add_text(cmd, list.texts()[cmd.index], scissor);
            else if (cmd.op == draw_op::path)
                complete &= add_path(cmd, list.paths()[cmd.index], scissor);
            else if (cmd.op == draw_op::image)
                add_image(cmd, list.images()[cmd.index], scissor);
            else
                add_shape(cmd, scissor);
        }
        return complete;
    }

    void upload(frame_data& f)
    {
        if (!build_instances())
        {
            // Atlas full: start over with only this frame's glyphs. If even
            // that doesn't fit, the overflowing glyphs are skipped.
            // Atlas full. Paths that change every frame are the usual cause:
            // start their region over first, glyphs stay. Then everything.
            atlas.reset_paths();
            ++prof.atlas_resets;
            if (!build_instances())
            {
                atlas.reset();
                build_instances();
            }
        }
        if (instances.empty()) return;

        auto const bytes = instances.size() * sizeof(vulkan::solid_instance);
        f.instances.reserve(device.allocator, bytes, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
        std::memcpy(f.instances.mapped, instances.data(), bytes);
        f.instances.flush(device.allocator);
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

        atlas.record_uploads(cmd, f.staging, device.allocator); // outside rendering
        images.record_uploads(cmd, f.image_staging, device.allocator);

        vulkan::image_barrier(cmd,
                              image,
                              VK_IMAGE_LAYOUT_UNDEFINED,
                              VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                              VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                              0,
                              VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                              VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);

        auto const                clear_color = premultiplied(clear);
        VkRenderingAttachmentInfo attachment{};
        attachment.sType            = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
        attachment.imageView        = swapchain.view(image_index);
        attachment.imageLayout      = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        attachment.loadOp           = VK_ATTACHMENT_LOAD_OP_CLEAR;
        attachment.storeOp          = VK_ATTACHMENT_STORE_OP_STORE;
        attachment.clearValue.color = {
            {clear_color[0], clear_color[1], clear_color[2], clear_color[3]}};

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
            vkCmdBindDescriptorSets(cmd,
                                    VK_PIPELINE_BIND_POINT_GRAPHICS,
                                    pipeline.layout,
                                    0,
                                    1,
                                    &atlas.descriptor_set,
                                    0,
                                    nullptr);

            vulkan::solid_push_constants const push{{float(ext.width), float(ext.height)}, scale};
            vkCmdPushConstants(
                cmd, pipeline.layout, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(push), &push);

            VkDeviceSize offset = 0;
            vkCmdBindVertexBuffers(cmd, 0, 1, &f.instances.buffer, &offset);

            VkDescriptorSet bound = VK_NULL_HANDLE;
            for (auto const& b : batches)
            {
                if (b.scissor.extent.width == 0 || b.scissor.extent.height == 0) continue;
                VkDescriptorSet const set = b.image ? b.image : (bound ? bound : images.empty_set);
                if (set != bound)
                {
                    vkCmdBindDescriptorSets(cmd,
                                            VK_PIPELINE_BIND_POINT_GRAPHICS,
                                            pipeline.layout,
                                            1,
                                            1,
                                            &set,
                                            0,
                                            nullptr);
                    bound = set;
                }
                vkCmdSetScissor(cmd, 0, 1, &b.scissor);
                vkCmdDraw(cmd, 4, b.count, 0, b.first);
            }
        }

        vkCmdEndRendering(cmd);

        vulkan::image_barrier(cmd,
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
    glyph_atlas                              atlas;
    image_cache                              images;
    std::uint64_t                            frame_number = 0;
    std::vector<VkSemaphore>                 render_finished; // one per swapchain image
    VkCommandPool                            pool = VK_NULL_HANDLE;
    std::array<frame_data, frames_in_flight> frames{};
    std::uint32_t                            frame_index   = 0;
    bool                                     needs_rebuild = false;

    draw_list                           list;
    canvas                              cnv;
    std::vector<vulkan::solid_instance> instances; // CPU staging of this frame's instances
    std::vector<batch>                  batches;
    frame_profile                       prof;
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

pure::canvas&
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
    s.prof.begin_frame();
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
    s.images.collect(++s.frame_number, frames_in_flight);
    s.prof.mark(frame_profile::wait);

    s.list.clear();
    draw(s.cnv);
    s.prof.mark(frame_profile::draw);
    s.upload(f);
    s.prof.mark(frame_profile::build);
    s.record(f, image_index, clear);
    s.prof.mark(frame_profile::record);
    s.submit_and_present(f, image_index);
    s.prof.mark(frame_profile::submit);
    s.prof.rasterized_glyphs += s.atlas.stats.glyphs;
    s.prof.rasterized_paths += s.atlas.stats.masks;
    s.prof.uploaded_bytes += s.atlas.stats.bytes + s.images.stats.bytes;
    s.atlas.stats  = {};
    s.images.stats = {};
    s.prof.end_frame(s.instances.size(), s.list.commands().size());

    s.frame_index = (s.frame_index + 1) % frames_in_flight;
    return true;
}
} // namespace pure::gfx
