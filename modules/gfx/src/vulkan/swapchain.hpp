#pragma once

#include <pure/core/point.hpp>

#include "vk.hpp"

#include <cstdint>
#include <vector>

namespace pure::gfx::vulkan
{
class swapchain
{
public:
    // Creates, or recreates (retiring the previous swapchain), at `size`
    // physical pixels. Leaves the swapchain invalid for a zero-sized surface.
    void create(VkPhysicalDevice physical, VkDevice device, VkSurfaceKHR surface, extent size);
    void destroy(VkDevice device);

    bool           valid() const { return _handle != VK_NULL_HANDLE; }
    VkSwapchainKHR handle() const { return _handle; }
    VkFormat       format() const { return _format; }
    VkExtent2D     image_extent() const { return _extent; }
    std::uint32_t  image_count() const { return static_cast<std::uint32_t>(_images.size()); }
    VkImage        image(std::uint32_t i) const { return _images[i]; }
    VkImageView    view(std::uint32_t i) const { return _views[i]; }

private:
    void destroy_views(VkDevice device);

    VkSwapchainKHR           _handle = VK_NULL_HANDLE;
    VkFormat                 _format = VK_FORMAT_UNDEFINED;
    VkExtent2D               _extent = {};
    std::vector<VkImage>     _images;
    std::vector<VkImageView> _views;
};
} // namespace pure::gfx::vulkan
