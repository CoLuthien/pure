#pragma once

#include <cstdint>

namespace pure
{
// Opaque OS window handle passed from `host` to `gfx`.
// This keeps host Vulkan-free and gfx free of windowing code: host fills
// it in, gfx turns it into a VkSurfaceKHR.
enum class native_platform
{
    win32,
    xcb,
    wayland
};

struct native_window_handle
{
    native_platform platform;
    void*           display = nullptr; // HINSTANCE | xcb_connection_t* | wl_display*
    std::uintptr_t  window  = 0;       // HWND      | xcb_window_t      | wl_surface*
};
} // namespace pure
