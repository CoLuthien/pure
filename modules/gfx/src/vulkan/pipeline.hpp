#pragma once

#include "vk.hpp"

#include <cstddef>
#include <cstdint>

namespace pure::gfx::vulkan
{
VkShaderModule create_shader_module(VkDevice             device,
                                    std::uint32_t const* code,
                                    std::size_t          size_bytes);

// Per-instance vertex data of solid.vert: one quad per shape or glyph.
struct solid_instance
{
    float rect[4];   // left, top, right, bottom (logical units)
    float color[4];  // premultiplied rgba
    float params[4]; // corner radius (arc: radius), line width (logical; 0 = fill), kind, cap
    float uv[4];     // glyph: atlas rect, normalized; line: from.xy, to.xy (logical)

    static constexpr float shape   = 0.0f; // (round) rect, fill or stroke
    static constexpr float glyph   = 1.0f;
    static constexpr float line    = 2.0f; // capsule from uv.xy to uv.zw
    static constexpr float ellipse = 3.0f; // fill or stroke
    static constexpr float arc     = 4.0f; // uv = center.xy, middle angle, half sweep
    static constexpr float image   = 5.0f; // set 1 texture, uv = source rect; radius = corners
};

// Push constant block of solid.vert.
struct solid_push_constants
{
    float viewport[2]; // framebuffer size, physical pixels
    float scale;       // logical -> physical
};

// One pipeline for everything: SDF rects (filled / rounded / stroked) and
// glyphs sampled from the atlas (set 0, binding 0), so text never breaks a batch.
struct solid_pipeline
{
    void create(VkDevice              device,
                VkFormat              color_format,
                VkDescriptorSetLayout atlas_layout,
                VkDescriptorSetLayout image_layout);
    void destroy(VkDevice device);

    VkFormat         format   = VK_FORMAT_UNDEFINED;
    VkPipelineLayout layout   = VK_NULL_HANDLE;
    VkPipeline       pipeline = VK_NULL_HANDLE;
};
} // namespace pure::gfx::vulkan
