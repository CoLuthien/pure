// pure_platform defines VK_USE_PLATFORM_*_KHR, which makes vulkan.h pull in
// the matching OS header. This is the only gfx file with platform #ifs.
#include "surface.hpp"

namespace pure::gfx::vulkan
{
char const*
platform_surface_extension()
{
#if defined(PURE_PLATFORM_WIN32)
    return VK_KHR_WIN32_SURFACE_EXTENSION_NAME;
#elif defined(PURE_PLATFORM_X11)
    return VK_KHR_XCB_SURFACE_EXTENSION_NAME;
#elif defined(PURE_PLATFORM_WAYLAND)
    return VK_KHR_WAYLAND_SURFACE_EXTENSION_NAME;
#endif
}

VkSurfaceKHR
create_surface(VkInstance instance, native_window_handle const& window)
{
    VkSurfaceKHR surface = VK_NULL_HANDLE;
    if (!instance) return surface;

#if defined(PURE_PLATFORM_WIN32)
    VkWin32SurfaceCreateInfoKHR info{};
    info.sType     = VK_STRUCTURE_TYPE_WIN32_SURFACE_CREATE_INFO_KHR;
    info.hinstance = static_cast<HINSTANCE>(window.display);
    info.hwnd      = reinterpret_cast<HWND>(window.window);
    vkCreateWin32SurfaceKHR(instance, &info, nullptr, &surface);

#elif defined(PURE_PLATFORM_X11)
    VkXcbSurfaceCreateInfoKHR info{};
    info.sType      = VK_STRUCTURE_TYPE_XCB_SURFACE_CREATE_INFO_KHR;
    info.connection = static_cast<xcb_connection_t*>(window.display);
    info.window     = static_cast<xcb_window_t>(window.window);
    vkCreateXcbSurfaceKHR(instance, &info, nullptr, &surface);

#elif defined(PURE_PLATFORM_WAYLAND)
    VkWaylandSurfaceCreateInfoKHR info{};
    info.sType   = VK_STRUCTURE_TYPE_WAYLAND_SURFACE_CREATE_INFO_KHR;
    info.display = static_cast<wl_display*>(window.display);
    info.surface = reinterpret_cast<wl_surface*>(window.window);
    vkCreateWaylandSurfaceKHR(instance, &info, nullptr, &surface);
#endif

    return surface;
}
} // namespace pure::gfx::vulkan
