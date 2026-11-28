#pragma once

#include <pure/text/face.hpp>
#include <pure/text/raster.hpp>

#include "vulkan/buffer.hpp"
#include "vulkan/vk.hpp"

#include <cstdint>
#include <functional>
#include <unordered_map>
#include <vector>

namespace pure::gfx
{
// Single-channel (R8) texture caching rasterized glyphs and path masks,
// shelf-packed.
// Glyphs are rasterized at their physical pixel size, so text stays crisp at
// any DPI scale. When full, the owner resets it and re-resolves the frame.
class glyph_atlas
{
public:
    static constexpr std::uint32_t size = 2048;

    struct entry
    {
        std::uint16_t x = 0, y = 0, w = 0, h = 0; // w == 0: nothing to draw
        std::int32_t  left = 0, top = 0; // bitmap offset from pen / baseline (mask: origin)
    };

    void create(VkDevice device, VmaAllocator allocator);
    void destroy(VkDevice device, VmaAllocator allocator);

    // The cached glyph; rasterized and queued for upload on first use.
    // nullptr when the atlas is full.
    entry const* find(text::face const& face, std::uint32_t glyph, float pixel_size);

    // A cached coverage mask by key; make rasterizes it on first use.
    // nullptr when the atlas is full.
    entry const* find_mask(std::uint64_t key, std::function<text::coverage_mask()> const& make);
    void         reset();

    // Clears the image on first use and uploads queued glyphs. Must be
    // recorded outside of rendering, before the draws that sample the atlas.
    void record_uploads(VkCommandBuffer cmd, vulkan::host_buffer& staging, VmaAllocator allocator);

    VkDescriptorSetLayout set_layout     = VK_NULL_HANDLE;
    VkDescriptorSet       descriptor_set = VK_NULL_HANDLE;

private:
    struct key
    {
        void const*   face;
        std::uint32_t glyph;
        std::int32_t  size_q; // pixel size in 1/4 px

        bool operator==(key const&) const = default;
    };

    struct key_hash
    {
        std::size_t operator()(key const& k) const noexcept
        {
            auto h = std::hash<void const*>{}(k.face);
            h ^= std::hash<std::uint64_t>{}((std::uint64_t(k.glyph) << 32) |
                                            std::uint32_t(k.size_q)) +
                 0x9e3779b97f4a7c15ull + (h << 6) + (h >> 2);
            return h;
        }
    };

    struct pending
    {
        entry                     where;
        std::vector<std::uint8_t> pixels;
    };

    bool allocate(std::uint32_t w, std::uint32_t h, std::uint16_t& x, std::uint16_t& y);

    VkImage          _image       = VK_NULL_HANDLE;
    VmaAllocation    _allocation  = nullptr;
    VkImageView      _view        = VK_NULL_HANDLE;
    VkSampler        _sampler     = VK_NULL_HANDLE;
    VkDescriptorPool _pool        = VK_NULL_HANDLE;
    bool             _initialized = false; // image cleared and in SHADER_READ_ONLY layout

    std::unordered_map<key, entry, key_hash> _cache;
    std::unordered_map<std::uint64_t, entry> _masks;
    std::vector<pending>                     _pending;
    std::uint32_t                            _shelf_x = 0, _shelf_y = 0, _shelf_h = 0;
};
} // namespace pure::gfx
