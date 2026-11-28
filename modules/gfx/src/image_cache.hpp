#pragma once

#include <pure/ui/canvas.hpp>

#include "image_impl.hpp"
#include "vulkan/buffer.hpp"
#include "vulkan/vk.hpp"

#include <cstdint>
#include <memory>
#include <unordered_map>
#include <vector>

namespace pure::gfx
{
// GPU copies of pure::image for one render surface: an RGBA8 texture per
// image with a descriptor set per filter (set 1 of the pipeline). Kept up to
// date with the image's change log (only changed regions are uploaded), and
// destroyed once the image is gone and no frame in flight still uses it.
class image_cache
{
public:
    void create(VkDevice device, VmaAllocator allocator);
    void destroy(VkDevice device, VmaAllocator allocator);

    // The descriptor set to draw `img` with; queues an upload if the texture
    // is missing or out of date.
    VkDescriptorSet get(std::shared_ptr<image::impl const> const& img, image_filter filter);

    // Records the queued uploads (outside rendering, before the draws).
    void record_uploads(VkCommandBuffer cmd, vulkan::host_buffer& staging, VmaAllocator allocator);

    // Once per frame, after the frame's fence was waited on: releases the
    // textures of images that no longer exist, when no frame can use them.
    void collect(std::uint64_t frame, std::uint32_t frames_in_flight);

    VkDescriptorSetLayout set_layout = VK_NULL_HANDLE;
    VkDescriptorSet       empty_set  = VK_NULL_HANDLE; // a 1x1 texture, for draws without an image

    struct counters
    {
        unsigned textures = 0, bytes = 0;
    } stats;

private:
    struct texture
    {
        VkImage          image       = VK_NULL_HANDLE;
        VmaAllocation    allocation  = nullptr;
        VkImageView      view        = VK_NULL_HANDLE;
        VkDescriptorSet  sets[2]     = {}; // per image_filter
        VkDescriptorPool pool        = VK_NULL_HANDLE;
        bool             initialized = false; // in SHADER_READ_ONLY layout
    };
    struct entry
    {
        std::weak_ptr<image::impl const> img;
        texture                          tex;
        std::uint64_t                    uploaded = 0; // image version on the GPU
    };
    struct upload
    {
        std::shared_ptr<image::impl const> img; // alive until recorded
        texture*                           tex;
        int                                x, y, w, h;
    };
    struct retired
    {
        texture       tex;
        std::uint64_t frame;
    };

    texture make_texture(int width, int height);
    void    free_texture(texture& t);
    void    allocate_sets(texture& t);

    VkDevice     _device      = VK_NULL_HANDLE;
    VmaAllocator _allocator   = nullptr;
    VkSampler    _samplers[2] = {};

    std::vector<VkDescriptorPool> _pools; // grows when one is full
    texture                       _empty;

    std::unordered_map<std::uint64_t, entry> _entries; // by image id
    std::vector<upload>                      _uploads;
    std::vector<retired>                     _retired;
    std::uint64_t                            _frame = 0;
};
} // namespace pure::gfx
