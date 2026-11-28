#pragma once

#include "vk.hpp"

#include <cstddef>
#include <cstdint>

namespace pure::gfx::vulkan
{
VkShaderModule create_shader_module(VkDevice             device,
                                    std::uint32_t const* code,
                                    std::size_t          size_bytes);

// Per-instance vertex data of solid.vert (one quad per draw_cmd).
struct solid_instance
{
    float rect[4];   // left, top, right, bottom (logical units)
    float color[4];  // premultiplied rgba
    float params[2]; // corner radius, line width (logical; 0 = fill)
};

// Push constant block of solid.vert.
struct solid_push_constants
{
    float viewport[2]; // framebuffer size, physical pixels
    float scale;       // logical -> physical
};

// Instanced SDF quads: filled / rounded / stroked rects in one pipeline.
struct solid_pipeline
{
    void create(VkDevice device, VkFormat color_format);
    void destroy(VkDevice device);

    VkFormat         format   = VK_FORMAT_UNDEFINED;
    VkPipelineLayout layout   = VK_NULL_HANDLE;
    VkPipeline       pipeline = VK_NULL_HANDLE;
};
} // namespace pure::gfx::vulkan
