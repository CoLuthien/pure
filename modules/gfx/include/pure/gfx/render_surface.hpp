#pragma once

#include <pure/ui/color.hpp>
#include <pure/ui/export.hpp>
#include <pure/core/native_handle.hpp>
#include <pure/ui/point.hpp>

#include <functional>
#include <memory>

namespace pure
{
class canvas;
}

namespace pure::gfx
{
class render_device;

// One per window: VkSurfaceKHR + swapchain + per-frame resources.
//
// Units: `size` is the framebuffer size in physical pixels. The canvas works
// in logical units (1 = 1/96 inch); `scale` maps logical -> physical and is
// applied on the GPU.
class render_surface
{
public:
    render_surface(render_device&              device,
                   native_window_handle const& window,
                   extent                      size,
                   float                       scale = 1.0f);
    ~render_surface();
    render_surface(render_surface const&)            = delete;
    render_surface& operator=(render_surface const&) = delete;

    void  resize(extent size); // physical pixels
    void  scale(float s);      // DPI change
    float scale() const;

    // Records one frame through `draw`, then submits and presents it.
    // Returns false without calling `draw` when the frame is skipped
    // (minimized window, out-of-date swapchain).
    bool draw_frame(color clear, std::function<void(canvas&)> const& draw);

    // The surface's canvas, for contexts outside draw_frame (e.g. input
    // dispatch). Anything drawn there is discarded at the next frame.
    pure::canvas& get_canvas();

    struct impl;

private:
    std::unique_ptr<impl> _impl;
};
} // namespace pure::gfx
