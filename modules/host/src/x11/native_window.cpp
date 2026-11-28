#include <pure/host/native_window.hpp>

#include "../post_queue.hpp"

#include <xcb/xcb.h>

namespace pure::host
{
namespace
{
// One connection per process, shared by all windows.
struct connection_deleter
{
    void operator()(xcb_connection_t* c) const { xcb_disconnect(c); }
};

xcb_connection_t*
connection()
{
    static std::unique_ptr<xcb_connection_t, connection_deleter> conn{
        xcb_connect(nullptr, nullptr)};
    return conn.get();
}

bool running = false;
} // namespace

struct native_window::impl
{
    impl(window_listener& l, extent s) : listener{l}, size{s} {}

    ~impl()
    {
        if (window) xcb_destroy_window(connection(), window);
    }

    impl(impl const&)            = delete;
    impl& operator=(impl const&) = delete;

    window_listener& listener;
    extent           size;
    xcb_window_t     window = 0;
};

native_window::native_window(window_options const& options, window_listener& listener)
    : _impl{std::make_unique<impl>(listener, options.size)}
{
    // TODO: xcb_create_window, WM_PROTOCOLS / WM_DELETE_WINDOW, _NET_WM_NAME,
    //       register in a window-id -> impl map for event dispatch
}

native_window::~native_window() = default;

native_window_handle
native_window::handle() const
{
    return {native_platform::xcb, connection(), _impl->window};
}

extent
native_window::size() const
{
    return _impl->size;
}

float
native_window::scale() const
{
    return 1.0f; // TODO: Xft.dpi
}

void
native_window::show()
{
    // TODO: xcb_map_window
}

void
native_window::title(std::string_view)
{
    // TODO
}

void
native_window::request_redraw()
{
    // TODO: send Expose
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
    running = true;
    // TODO: xcb_wait_for_event loop -> dispatch to listeners
    return 0;
}

void
stop_event_loop()
{
    running = false;
}

// TODO: wake the loop with an eventfd polled next to the xcb connection fd,
//       and run post_queue there (see win32/dispatcher.cpp).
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
