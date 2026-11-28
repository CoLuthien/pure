#pragma once

#include <pure/core/native_handle.hpp>

#include "vk.hpp"

namespace pure::gfx::vulkan
{
// Instance extension name required for the current window system.
char const* platform_surface_extension();

VkSurfaceKHR create_surface(VkInstance instance, native_window_handle const& window);
} // namespace pure::gfx::vulkan
