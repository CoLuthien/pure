#include "image_cache.hpp"

#include <cstring>

namespace pure::gfx
{
namespace
{
constexpr std::uint32_t sets_per_pool = 256;
}

void
image_cache::create(VkDevice device, VmaAllocator allocator)
{
    _device    = device;
    _allocator = allocator;

    for (int i = 0; i < 2; ++i)
    {
        VkFilter const f = i == int(image_filter::nearest) ? VK_FILTER_NEAREST : VK_FILTER_LINEAR;
        VkSamplerCreateInfo info{};
        info.sType        = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
        info.magFilter    = f;
        info.minFilter    = f;
        info.mipmapMode   = VK_SAMPLER_MIPMAP_MODE_NEAREST;
        info.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        info.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        info.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        vulkan::check(vkCreateSampler(device, &info, nullptr, &_samplers[i]),
                      "vkCreateSampler (image)");
    }

    VkDescriptorSetLayoutBinding binding{};
    binding.binding         = 0;
    binding.descriptorType  = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    binding.descriptorCount = 1;
    binding.stageFlags      = VK_SHADER_STAGE_FRAGMENT_BIT;
    VkDescriptorSetLayoutCreateInfo layout_info{};
    layout_info.sType        = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    layout_info.bindingCount = 1;
    layout_info.pBindings    = &binding;
    vulkan::check(vkCreateDescriptorSetLayout(device, &layout_info, nullptr, &set_layout),
                  "vkCreateDescriptorSetLayout (image)");

    // 1x1 placeholder, cleared to transparent at the first upload
    _empty = make_texture(1, 1);
    allocate_sets(_empty);
    empty_set = _empty.sets[0];
}

void
image_cache::destroy(VkDevice device, VmaAllocator)
{
    if (!_device) return;
    for (auto& [id, e] : _entries)
        free_texture(e.tex);
    for (auto& r : _retired)
        free_texture(r.tex);
    free_texture(_empty);
    for (auto pool : _pools)
        vkDestroyDescriptorPool(device, pool, nullptr);
    for (auto s : _samplers)
        if (s) vkDestroySampler(device, s, nullptr);
    if (set_layout) vkDestroyDescriptorSetLayout(device, set_layout, nullptr);
    *this = image_cache{};
}

image_cache::texture
image_cache::make_texture(int width, int height)
{
    texture           t;
    VkImageCreateInfo image_info{};
    image_info.sType         = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    image_info.imageType     = VK_IMAGE_TYPE_2D;
    image_info.format        = VK_FORMAT_R8G8B8A8_UNORM;
    image_info.extent        = {std::uint32_t(width), std::uint32_t(height), 1};
    image_info.mipLevels     = 1;
    image_info.arrayLayers   = 1;
    image_info.samples       = VK_SAMPLE_COUNT_1_BIT;
    image_info.tiling        = VK_IMAGE_TILING_OPTIMAL;
    image_info.usage         = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    image_info.sharingMode   = VK_SHARING_MODE_EXCLUSIVE;
    image_info.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;

    VmaAllocationCreateInfo alloc_info{};
    alloc_info.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
    vulkan::check(
        vmaCreateImage(_allocator, &image_info, &alloc_info, &t.image, &t.allocation, nullptr),
        "vmaCreateImage (image)");

    VkImageViewCreateInfo view_info{};
    view_info.sType            = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    view_info.image            = t.image;
    view_info.viewType         = VK_IMAGE_VIEW_TYPE_2D;
    view_info.format           = VK_FORMAT_R8G8B8A8_UNORM;
    view_info.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    vulkan::check(vkCreateImageView(_device, &view_info, nullptr, &t.view),
                  "vkCreateImageView (image)");
    return t;
}

void
image_cache::allocate_sets(texture& t)
{
    VkDescriptorSetLayout const layouts[2]   = {set_layout, set_layout};
    auto                        try_allocate = [&](VkDescriptorPool pool) {
        VkDescriptorSetAllocateInfo info{};
        info.sType              = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
        info.descriptorPool     = pool;
        info.descriptorSetCount = 2;
        info.pSetLayouts        = layouts;
        return vkAllocateDescriptorSets(_device, &info, t.sets) == VK_SUCCESS;
    };

    bool done = false;
    for (auto pool : _pools)
        if (try_allocate(pool))
        {
            t.pool = pool;
            done   = true;
            break;
        }
    if (!done)
    {
        VkDescriptorPoolSize       size{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, sets_per_pool};
        VkDescriptorPoolCreateInfo info{};
        info.sType            = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
        info.flags            = VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT;
        info.maxSets          = sets_per_pool;
        info.poolSizeCount    = 1;
        info.pPoolSizes       = &size;
        VkDescriptorPool pool = VK_NULL_HANDLE;
        vulkan::check(vkCreateDescriptorPool(_device, &info, nullptr, &pool),
                      "vkCreateDescriptorPool (image)");
        _pools.push_back(pool);
        if (!try_allocate(pool))
            throw std::runtime_error("pure: vkAllocateDescriptorSets (image) failed");
        t.pool = pool;
    }

    VkDescriptorImageInfo infos[2];
    VkWriteDescriptorSet  writes[2]{};
    for (int i = 0; i < 2; ++i)
    {
        infos[i]             = {_samplers[i], t.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        writes[i].sType      = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        writes[i].dstSet     = t.sets[i];
        writes[i].dstBinding = 0;
        writes[i].descriptorCount = 1;
        writes[i].descriptorType  = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        writes[i].pImageInfo      = &infos[i];
    }
    vkUpdateDescriptorSets(_device, 2, writes, 0, nullptr);
}

void
image_cache::free_texture(texture& t)
{
    if (t.pool && t.sets[0]) vkFreeDescriptorSets(_device, t.pool, 2, t.sets);
    if (t.view) vkDestroyImageView(_device, t.view, nullptr);
    if (t.image) vmaDestroyImage(_allocator, t.image, t.allocation);
    t = {};
}

VkDescriptorSet
image_cache::get(std::shared_ptr<image::impl const> const& img, image_filter filter)
{
    auto& e = _entries[img->id];
    if (!e.tex.image)
    {
        e.img = img;
        e.tex = make_texture(img->width, img->height);
        allocate_sets(e.tex);
        ++stats.textures;
    }
    int x, y, w, h;
    if (img->changed_since(e.uploaded, x, y, w, h))
    {
        // merge with an upload already queued this frame (same image drawn twice)
        bool merged = false;
        for (auto& u : _uploads)
            if (u.tex == &e.tex)
            {
                int const x1 = std::max(u.x + u.w, x + w), y1 = std::max(u.y + u.h, y + h);
                u.x = std::min(u.x, x), u.y = std::min(u.y, y);
                u.w = x1 - u.x, u.h = y1 - u.y;
                merged = true;
            }
        if (!merged) _uploads.push_back({img, &e.tex, x, y, w, h});
        e.uploaded = img->version;
    }
    return e.tex.sets[int(filter)];
}

void
image_cache::record_uploads(VkCommandBuffer      cmd,
                            vulkan::host_buffer& staging,
                            VmaAllocator         allocator)
{
    if (!_empty.initialized) // transparent placeholder
    {
        vulkan::image_barrier(cmd,
                              _empty.image,
                              VK_IMAGE_LAYOUT_UNDEFINED,
                              VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                              VK_PIPELINE_STAGE_2_NONE,
                              0,
                              VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT,
                              VK_ACCESS_2_TRANSFER_WRITE_BIT);
        VkClearColorValue const       zero{};
        VkImageSubresourceRange const range{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        vkCmdClearColorImage(
            cmd, _empty.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &zero, 1, &range);
        vulkan::image_barrier(cmd,
                              _empty.image,
                              VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                              VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                              VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT,
                              VK_ACCESS_2_TRANSFER_WRITE_BIT,
                              VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
                              VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
        _empty.initialized = true;
    }
    if (_uploads.empty()) return;

    VkDeviceSize total = 0;
    for (auto const& u : _uploads)
        total += (VkDeviceSize(u.w) * VkDeviceSize(u.h) * 4 + 15) & ~VkDeviceSize(15);
    staging.reserve(allocator, total, VK_BUFFER_USAGE_TRANSFER_SRC_BIT);

    auto*        dst    = static_cast<std::uint8_t*>(staging.mapped);
    VkDeviceSize offset = 0;
    for (auto const& u : _uploads)
    {
        // the changed rows of the region, tightly packed
        std::size_t const row_bytes = std::size_t(u.w) * 4;
        for (int row = 0; row < u.h; ++row)
            std::memcpy(
                dst + offset + std::size_t(row) * row_bytes,
                u.img->pixels.data() +
                    (std::size_t(u.y + row) * std::size_t(u.img->width) + std::size_t(u.x)) * 4,
                row_bytes);

        // a previous frame may still sample the texture: wait for its fragment shaders
        vulkan::image_barrier(cmd,
                              u.tex->image,
                              u.tex->initialized ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL
                                                 : VK_IMAGE_LAYOUT_UNDEFINED,
                              VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                              u.tex->initialized ? VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT
                                                 : VK_PIPELINE_STAGE_2_NONE,
                              0,
                              VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT,
                              VK_ACCESS_2_TRANSFER_WRITE_BIT);

        VkBufferImageCopy region{};
        region.bufferOffset     = offset;
        region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        region.imageOffset      = {u.x, u.y, 0};
        region.imageExtent      = {std::uint32_t(u.w), std::uint32_t(u.h), 1};
        vkCmdCopyBufferToImage(
            cmd, staging.buffer, u.tex->image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);

        vulkan::image_barrier(cmd,
                              u.tex->image,
                              VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                              VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                              VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT,
                              VK_ACCESS_2_TRANSFER_WRITE_BIT,
                              VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
                              VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
        u.tex->initialized = true;
        offset += (VkDeviceSize(row_bytes) * VkDeviceSize(u.h) + 15) & ~VkDeviceSize(15);
    }
    staging.flush(allocator);
    stats.bytes += unsigned(total);
    _uploads.clear();
}

void
image_cache::collect(std::uint64_t frame, std::uint32_t frames_in_flight)
{
    _frame = frame;
    // textures used by earlier frames: free once those frames are surely done
    std::erase_if(_retired, [&](retired& r) {
        if (frame < r.frame + frames_in_flight) return false;
        free_texture(r.tex);
        return true;
    });
    for (auto it = _entries.begin(); it != _entries.end();)
    {
        if (it->second.img.expired())
        {
            _retired.push_back({it->second.tex, frame});
            it = _entries.erase(it);
        }
        else
            ++it;
    }
}
} // namespace pure::gfx
