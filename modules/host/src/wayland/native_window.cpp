#include <pure/host/native_window.hpp>

#include "../post_queue.hpp"

#include <wayland-client.h>

#include <stdexcept>

namespace pure::host
{
// TODO: wl_display/registry, wl_compositor, xdg_wm_base (xdg-shell),
//       wl_seat + xkbcommon, fractional scale, libdecor or own decorations

struct native_window::impl
{
    impl(window_listener& l, extent s) : listener{l}, size{s} {}

    window_listener& listener;
    extent           size;
    wl_surface*      surface = nullptr; // C API handle, owned via wl_surface_destroy
};

native_window::native_window(window_options const& options, window_listener& listener)
    : _impl{std::make_unique<impl>(listener, options.size)}
{
    throw std::runtime_error("pure: Wayland backend is not implemented yet");
}

native_window::~native_window() = default;

native_window_handle
native_window::handle() const
{
    return {native_platform::wayland, nullptr, reinterpret_cast<std::uintptr_t>(_impl->surface)};
}

extent
native_window::size() const
{
    return _impl->size;
}

float
native_window::scale() const
{
    return 1.0f;
}

void
native_window::show()
{
}

void
native_window::title(std::string_view)
{
}

void
native_window::request_redraw()
{
}

void
native_window::request_redraw_after(int /*milliseconds*/)
{
    request_redraw(); // TODO: a timer
}

// TODO: IME (XIM / text-input-v3), cursors, clipboard
void
native_window::enable_text_input(bool)
{
}

void
native_window::text_input_area(rect const&)
{
}

void
native_window::cursor(cursor_type)
{
}

int
keyboard_modifiers()
{
    return 0; // TODO
}

std::string
clipboard_text()
{
    return {};
}

void
set_clipboard_text(std::string_view)
{
}

int
run_event_loop()
{
    return 0;
}

void
stop_event_loop()
{
}

// TODO: wake the loop with an eventfd polled next to the wl_display fd.
namespace
{
post_queue posted;
}

void
init_event_loop()
{
}

void
shutdown_event_loop()
{
    posted.clear();
}

void
post(std::function<void()> fn)
{
    posted.push(std::move(fn));
}
} // namespace pure::host
