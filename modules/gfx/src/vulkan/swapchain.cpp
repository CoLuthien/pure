#include "swapchain.hpp"

#include <algorithm>

namespace pure::gfx::vulkan
{
namespace
{
VkSurfaceFormatKHR
choose_format(VkPhysicalDevice physical, VkSurfaceKHR surface)
{
    std::uint32_t count = 0;
    vkGetPhysicalDeviceSurfaceFormatsKHR(physical, surface, &count, nullptr);
    std::vector<VkSurfaceFormatKHR> formats(count);
    vkGetPhysicalDeviceSurfaceFormatsKHR(physical, surface, &count, formats.data());

    // UNORM: colors are given and blended in sRGB space, like other UI toolkits.
    for (auto preferred : {VK_FORMAT_B8G8R8A8_UNORM, VK_FORMAT_R8G8B8A8_UNORM})
        for (auto const& f : formats)
            if (f.format == preferred && f.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR)
                return f;
    return formats.at(0);
}

VkCompositeAlphaFlagBitsKHR
choose_composite_alpha(VkSurfaceCapabilitiesKHR const& caps)
{
    for (auto mode : {VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR,
                      VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR,
                      VK_COMPOSITE_ALPHA_PRE_MULTIPLIED_BIT_KHR,
                      VK_COMPOSITE_ALPHA_POST_MULTIPLIED_BIT_KHR})
        if (caps.supportedCompositeAlpha & mode) return mode;
    return VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
}
} // namespace

void
swapchain::create(VkPhysicalDevice physical, VkDevice device, VkSurfaceKHR surface, extent size)
{
    vkDeviceWaitIdle(device);
    destroy_views(device);

    VkSwapchainKHR old = _handle;
    _handle            = VK_NULL_HANDLE;

    VkSurfaceCapabilitiesKHR caps;
    check(vkGetPhysicalDeviceSurfaceCapabilitiesKHR(physical, surface, &caps),
          "vkGetPhysicalDeviceSurfaceCapabilitiesKHR");

    VkExtent2D ext = caps.currentExtent;
    if (ext.width == UINT32_MAX) // surface size is defined by the swapchain
    {
        ext.width  = std::clamp(static_cast<std::uint32_t>(size.width),
                                caps.minImageExtent.width,
                                caps.maxImageExtent.width);
        ext.height = std::clamp(static_cast<std::uint32_t>(size.height),
                                caps.minImageExtent.height,
                                caps.maxImageExtent.height);
    }

    if (ext.width == 0 || ext.height == 0) // minimized
    {
        if (old) vkDestroySwapchainKHR(device, old, nullptr);
        return;
    }

    auto const    format      = choose_format(physical, surface);
    std::uint32_t image_count = caps.minImageCount + 1;
    if (caps.maxImageCount > 0) image_count = std::min(image_count, caps.maxImageCount);

    VkSwapchainCreateInfoKHR info{};
    info.sType            = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR;
    info.surface          = surface;
    info.minImageCount    = image_count;
    info.imageFormat      = format.format;
    info.imageColorSpace  = format.colorSpace;
    info.imageExtent      = ext;
    info.imageArrayLayers = 1;
    info.imageUsage       = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    info.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
    info.preTransform     = caps.currentTransform;
    info.compositeAlpha   = choose_composite_alpha(caps);
    info.presentMode      = VK_PRESENT_MODE_FIFO_KHR; // vsync, always supported
    info.clipped          = VK_TRUE;
    info.oldSwapchain     = old;

    VkResult result = vkCreateSwapchainKHR(device, &info, nullptr, &_handle);
    if (old) vkDestroySwapchainKHR(device, old, nullptr);
    check(result, "vkCreateSwapchainKHR");

    _format = format.format;
    _extent = ext;

    std::uint32_t count = 0;
    vkGetSwapchainImagesKHR(device, _handle, &count, nullptr);
    _images.resize(count);
    vkGetSwapchainImagesKHR(device, _handle, &count, _images.data());

    _views.reserve(count);
    for (auto image : _images)
    {
        VkImageViewCreateInfo view_info{};
        view_info.sType            = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        view_info.image            = image;
        view_info.viewType         = VK_IMAGE_VIEW_TYPE_2D;
        view_info.format           = _format;
        view_info.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};

        VkImageView view = VK_NULL_HANDLE;
        check(vkCreateImageView(device, &view_info, nullptr, &view), "vkCreateImageView");
        _views.push_back(view);
    }
}

void
swapchain::destroy_views(VkDevice device)
{
    for (auto view : _views)
        vkDestroyImageView(device, view, nullptr);
    _views.clear();
    _images.clear();
}

void
swapchain::destroy(VkDevice device)
{
    if (!device) return;
    vkDeviceWaitIdle(device);
    destroy_views(device);
    if (_handle) vkDestroySwapchainKHR(device, _handle, nullptr);
    _handle = VK_NULL_HANDLE;
}
} // namespace pure::gfx::vulkan
