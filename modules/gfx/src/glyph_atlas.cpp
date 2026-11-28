#include "glyph_atlas.hpp"

#include <cmath>
#include <cstring>

namespace pure::gfx
{
void
glyph_atlas::create(VkDevice device, VmaAllocator allocator)
{
    VkImageCreateInfo image_info{};
    image_info.sType         = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    image_info.imageType     = VK_IMAGE_TYPE_2D;
    image_info.format        = VK_FORMAT_R8_UNORM;
    image_info.extent        = {size, size, 1};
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
        vmaCreateImage(allocator, &image_info, &alloc_info, &_image, &_allocation, nullptr),
        "vmaCreateImage (glyph atlas)");

    VkImageViewCreateInfo view_info{};
    view_info.sType            = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    view_info.image            = _image;
    view_info.viewType         = VK_IMAGE_VIEW_TYPE_2D;
    view_info.format           = VK_FORMAT_R8_UNORM;
    view_info.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    vulkan::check(vkCreateImageView(device, &view_info, nullptr, &_view),
                  "vkCreateImageView (glyph atlas)");

    // Glyph quads are pixel-aligned, so linear sampling hits texel centers.
    VkSamplerCreateInfo sampler_info{};
    sampler_info.sType        = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    sampler_info.magFilter    = VK_FILTER_LINEAR;
    sampler_info.minFilter    = VK_FILTER_LINEAR;
    sampler_info.mipmapMode   = VK_SAMPLER_MIPMAP_MODE_NEAREST;
    sampler_info.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    sampler_info.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    sampler_info.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    vulkan::check(vkCreateSampler(device, &sampler_info, nullptr, &_sampler), "vkCreateSampler");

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
                  "vkCreateDescriptorSetLayout");

    VkDescriptorPoolSize       pool_size{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1};
    VkDescriptorPoolCreateInfo pool_info{};
    pool_info.sType         = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    pool_info.maxSets       = 1;
    pool_info.poolSizeCount = 1;
    pool_info.pPoolSizes    = &pool_size;
    vulkan::check(vkCreateDescriptorPool(device, &pool_info, nullptr, &_pool),
                  "vkCreateDescriptorPool");

    VkDescriptorSetAllocateInfo set_info{};
    set_info.sType              = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    set_info.descriptorPool     = _pool;
    set_info.descriptorSetCount = 1;
    set_info.pSetLayouts        = &set_layout;
    vulkan::check(vkAllocateDescriptorSets(device, &set_info, &descriptor_set),
                  "vkAllocateDescriptorSets");

    VkDescriptorImageInfo image_desc{_sampler, _view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    VkWriteDescriptorSet  write{};
    write.sType           = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    write.dstSet          = descriptor_set;
    write.dstBinding      = 0;
    write.descriptorCount = 1;
    write.descriptorType  = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    write.pImageInfo      = &image_desc;
    vkUpdateDescriptorSets(device, 1, &write, 0, nullptr);
}

void
glyph_atlas::destroy(VkDevice device, VmaAllocator allocator)
{
    if (_pool) vkDestroyDescriptorPool(device, _pool, nullptr); // frees descriptor_set
    if (set_layout) vkDestroyDescriptorSetLayout(device, set_layout, nullptr);
    if (_sampler) vkDestroySampler(device, _sampler, nullptr);
    if (_view) vkDestroyImageView(device, _view, nullptr);
    if (_image) vmaDestroyImage(allocator, _image, _allocation);
    *this = glyph_atlas{};
}

bool
glyph_atlas::allocate(std::uint32_t w, std::uint32_t h, std::uint16_t& x, std::uint16_t& y)
{
    if (_shelf_x + w > size) // next shelf
    {
        _shelf_y += _shelf_h;
        _shelf_x = 0;
        _shelf_h = 0;
    }
    if (_shelf_y + h > size) return false;

    x = static_cast<std::uint16_t>(_shelf_x);
    y = static_cast<std::uint16_t>(_shelf_y);
    _shelf_x += w;
    _shelf_h = std::max(_shelf_h, h);
    return true;
}

glyph_atlas::entry const*
glyph_atlas::find(text::face const& face, std::uint32_t glyph, float pixel_size)
{
    key const k{&face, glyph, static_cast<std::int32_t>(std::lround(pixel_size * 4.0f))};
    if (auto it = _cache.find(k); it != _cache.end()) return &it->second;

    auto  bitmap = face.rasterize(glyph, pixel_size);
    entry e;
    e.left = bitmap.left;
    e.top  = bitmap.top;

    // Blank (e.g. space) or larger than the atlas: cache as "nothing to draw".
    bool const blank = bitmap.width == 0 || bitmap.height == 0;
    bool const huge =
        std::uint32_t(bitmap.width) + 1 > size || std::uint32_t(bitmap.height) + 1 > size;
    if (blank || huge) return &(_cache[k] = e);

    // +1: a texel of padding against linear-filter bleeding
    if (!allocate(std::uint32_t(bitmap.width) + 1, std::uint32_t(bitmap.height) + 1, e.x, e.y))
        return nullptr;
    e.w = static_cast<std::uint16_t>(bitmap.width);
    e.h = static_cast<std::uint16_t>(bitmap.height);

    _pending.push_back({e, std::move(bitmap.pixels)});
    return &(_cache[k] = e);
}

glyph_atlas::entry const*
glyph_atlas::find_mask(std::uint64_t key, std::function<text::coverage_mask()> const& make)
{
    if (auto it = _masks.find(key); it != _masks.end()) return &it->second;

    auto  mask = make();
    entry e;
    e.left = mask.left;
    e.top  = mask.top;

    bool const blank = mask.width <= 0 || mask.height <= 0;
    bool const huge = std::uint32_t(mask.width) + 1 > size || std::uint32_t(mask.height) + 1 > size;
    if (blank || huge) return &(_masks[key] = e); // TODO: tile masks larger than the atlas

    if (!allocate(std::uint32_t(mask.width) + 1, std::uint32_t(mask.height) + 1, e.x, e.y))
        return nullptr;
    e.w = static_cast<std::uint16_t>(mask.width);
    e.h = static_cast<std::uint16_t>(mask.height);

    _pending.push_back({e, std::move(mask.pixels)});
    return &(_masks[key] = e);
}

void
glyph_atlas::reset()
{
    _cache.clear();
    _masks.clear();
    _pending.clear();
    _shelf_x = _shelf_y = _shelf_h = 0;
}

void
glyph_atlas::record_uploads(VkCommandBuffer      cmd,
                            vulkan::host_buffer& staging,
                            VmaAllocator         allocator)
{
    if (_initialized && _pending.empty()) return;

    // pack pending bitmaps into the staging buffer
    std::vector<VkBufferImageCopy> regions;
    regions.reserve(_pending.size());
    VkDeviceSize total = 0;
    for (auto const& p : _pending)
        total += (p.pixels.size() + 3) & ~VkDeviceSize(3);
    if (total)
    {
        staging.reserve(allocator, total, VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
        auto*        dst    = static_cast<std::uint8_t*>(staging.mapped);
        VkDeviceSize offset = 0;
        for (auto const& p : _pending)
        {
            std::memcpy(dst + offset, p.pixels.data(), p.pixels.size());
            VkBufferImageCopy region{};
            region.bufferOffset     = offset;
            region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
            region.imageOffset      = {p.where.x, p.where.y, 0};
            region.imageExtent      = {p.where.w, p.where.h, 1};
            regions.push_back(region);
            offset += (p.pixels.size() + 3) & ~VkDeviceSize(3);
        }
        staging.flush(allocator);
    }

    // The previous frame may still sample the atlas: the barrier waits for its
    // fragment shaders (submission order) before the copies overwrite texels.
    vulkan::image_barrier(
        cmd,
        _image,
        _initialized ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL : VK_IMAGE_LAYOUT_UNDEFINED,
        VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
        _initialized ? VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT : VK_PIPELINE_STAGE_2_NONE,
        0,
        VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT,
        VK_ACCESS_2_TRANSFER_WRITE_BIT);

    if (!_initialized)
    {
        VkClearColorValue const       zero{};
        VkImageSubresourceRange const range{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        vkCmdClearColorImage(cmd, _image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &zero, 1, &range);
        if (!regions.empty()) // clear, then copy: order the two writes
            vulkan::image_barrier(cmd,
                                  _image,
                                  VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                                  VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                                  VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT,
                                  VK_ACCESS_2_TRANSFER_WRITE_BIT,
                                  VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT,
                                  VK_ACCESS_2_TRANSFER_WRITE_BIT);
    }

    if (!regions.empty())
        vkCmdCopyBufferToImage(cmd,
                               staging.buffer,
                               _image,
                               VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                               static_cast<std::uint32_t>(regions.size()),
                               regions.data());

    vulkan::image_barrier(cmd,
                          _image,
                          VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                          VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                          VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT,
                          VK_ACCESS_2_TRANSFER_WRITE_BIT,
                          VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
                          VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);

    _initialized = true;
    _pending.clear();
}
} // namespace pure::gfx
