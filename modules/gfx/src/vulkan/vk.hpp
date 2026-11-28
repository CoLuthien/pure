#pragma once

// Single include for Vulkan inside gfx.
//
// vulkan.h first (with VK_USE_PLATFORM_*_KHR from pure_platform and
// VK_NO_PROTOTYPES) so platform extension types are declared, then volk for
// the function pointers, then VMA.

#include <vulkan/vulkan.h>

#include <volk.h>

#include <vk_mem_alloc.h>

#include <stdexcept>
#include <string>

namespace pure::gfx::vulkan
{
inline void
check(VkResult result, char const* what)
{
    if (result != VK_SUCCESS)
        throw std::runtime_error(std::string("pure: ") + what + " failed (VkResult " +
                                 std::to_string(static_cast<int>(result)) + ")");
}
} // namespace pure::gfx::vulkan
