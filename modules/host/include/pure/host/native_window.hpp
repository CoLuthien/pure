#pragma once

#include <pure/ui/export.hpp>
#include <pure/ui/input.hpp>
#include <pure/core/native_handle.hpp>
#include <pure/ui/point.hpp>
#include <pure/ui/rect.hpp>

#include <functional>
#include <memory>
#include <string>
#include <string_view>

namespace pure::host
{
// Units
//  - logical units: 1 = 1/96 inch. All event positions and window_options::size.
//  - physical pixels: native_window::size() and on_resize(), for the swapchain.
//  - scale(): logical -> physical. Includes the PURE_SCALE_FACTOR environment
//    variable (a debugging aid, like GDK_SCALE / QT_SCALE_FACTOR).

// Receives OS events. Implemented by the ui layer (pure::window).
class window_listener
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
    virtual void on_composition(composition_info const& /*info*/) {} // IME preedit; empty = ended
};

struct window_options
{
    std::string_view title     = "pure";
    extent           size      = {800, 600}; // logical units
    bool             resizable = true;
};

// Thin OS window. No rendering here: gfx renders into handle().
class native_window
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
    void                 request_redraw_after(int milliseconds); // e.g. retry while minimized

    // Text input: the input method (IME) is on only while text is edited, so
    // it does not swallow keys meant as shortcuts. rea is the caret (or the
    // text being composed), logical units: the IME places its windows there.
    void enable_text_input(bool enable);
    void text_input_area(rect const& area);
    void cursor(cursor_type type);

    struct impl;

private:
    std::unique_ptr<impl> _impl;
};

// The event loop runs on the UI thread: the thread that called
// init_event_loop() and owns the windows. All UI work happens there.
void init_event_loop();     // UI thread, before post() is used
void shutdown_event_loop(); // UI thread; later posts are dropped
int  run_event_loop();
void stop_event_loop();

// Any thread. Queues fn to run on the UI thread, in posting order, inside
// run_event_loop(). The only thread-safe entry point into the UI.
void post(std::function<void()> fn);

// Modifier keys held right now (mod_* flags).
int keyboard_modifiers();

// System clipboard, UTF-8 text (UI thread).
std::string clipboard_text();
void        set_clipboard_text(std::string_view utf8);
} // namespace pure::host
