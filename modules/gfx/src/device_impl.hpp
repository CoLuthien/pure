#pragma once

#include <pure/gfx/render_device.hpp>

#include "vulkan/vk.hpp"

#include <cstdint>

namespace pure::gfx
{
struct render_device::impl
{
    impl()                       = default;
    impl(impl const&)            = delete;
    impl& operator=(impl const&) = delete;

    ~impl()
    {
        if (device) vkDeviceWaitIdle(device);
        if (allocator) vmaDestroyAllocator(allocator);
        if (device) vkDestroyDevice(device, nullptr);
        if (messenger) vkDestroyDebugUtilsMessengerEXT(instance, messenger, nullptr);
        if (instance) vkDestroyInstance(instance, nullptr);
    }

    VkInstance               instance     = VK_NULL_HANDLE;
    VkDebugUtilsMessengerEXT messenger    = VK_NULL_HANDLE;
    VkPhysicalDevice         physical     = VK_NULL_HANDLE;
    VkDevice                 device       = VK_NULL_HANDLE;
    std::uint32_t            queue_family = 0; // graphics + present
    VkQueue                  queue        = VK_NULL_HANDLE;
    VmaAllocator             allocator    = VK_NULL_HANDLE;
};
} // namespace pure::gfx
