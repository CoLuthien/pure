#pragma once

#include <pure/core/export.hpp>
#include <pure/core/input.hpp>
#include <pure/core/native_handle.hpp>
#include <pure/core/point.hpp>

#include <memory>
#include <string_view>

namespace pure::host
{
// Units
//  - logical units: 1 = 1/96 inch. All event positions and window_options::size.
//  - physical pixels: native_window::size() and on_resize(), for the swapchain.
//  - scale(): logical -> physical. Includes the PURE_SCALE_FACTOR environment
//    variable (a debugging aid, like GDK_SCALE / QT_SCALE_FACTOR).

// Receives OS events. Implemented by the ui layer (pure::window).
class PURE_API window_listener
{
public:
    virtual ~window_listener() = default;

    virtual void on_resize(extent /*size_px*/) {}
    virtual void on_scale(float /*scale*/) {}
    virtual void on_close() {}
    virtual void on_paint() {}
    virtual void on_mouse_button(mouse_button const& /*btn*/) {}
    virtual void on_cursor(point /*pos*/) {}
    virtual void on_mouse_leave() {}
    virtual void on_scroll(point /*delta*/, point /*pos*/) {}
    virtual void on_key(key_info const& /*k*/) {}
    virtual void on_text(char32_t /*codepoint*/) {}
};

struct window_options
{
    std::string_view title     = "pure";
    extent           size      = {800, 600}; // logical units
    bool             resizable = true;
};

// Thin OS window. No rendering here: gfx renders into handle().
class PURE_API native_window
{
public:
    native_window(window_options const& options, window_listener& listener);
    ~native_window();
    native_window(native_window const&)            = delete;
    native_window& operator=(native_window const&) = delete;

    native_window_handle handle() const;
    extent               size() const;  // client area, physical pixels
    float                scale() const; // logical -> physical
    void                 show();
    void                 title(std::string_view title);
    void                 request_redraw();

    struct impl;

private:
    std::unique_ptr<impl> _impl;
};

PURE_API int  run_event_loop();
PURE_API void stop_event_loop();
} // namespace pure::host
