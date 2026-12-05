// X11 through xcb: plain top-level windows rendered by Vulkan.
//
// Units
//  - physical pixels: everything X11 reports (window sizes, pointer events).
//  - logical units (pure): physical pixels / scale, where scale is
//    Xft.dpi / 96 (the desktop's setting) * PURE_SCALE_FACTOR.
//
// Events are read by a dedicated thread and handed to the UI thread through
// a queue and an eventfd. Polling the connection's fd from the UI thread is
// not enough: another thread using the connection (the Vulkan WSI does) may
// read our events off the socket, and they would then sit in xcb's queue
// with nothing left to wake the poll. post() wakes the loop with the same
// eventfd. Windows are painted from the loop when they were asked to redraw.
//
// Not done: smooth (touchpad) scrolling, which needs XInput2; drag and drop;
// handing the clipboard to a clipboard manager at exit.

#include <pure/host/native_window.hpp>

#include "../post_queue.hpp"
#include "../unix/common.hpp"
#include "../unix/modal.hpp"

#include <xcb/xcb.h>
// xkb.h has a struct member named "explicit".
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wkeyword-macro"
#define explicit explicit_
#include <xcb/xkb.h>
#undef explicit
#pragma GCC diagnostic pop
#include <xcb/xcb_cursor.h>
#include <xkbcommon/xkbcommon-compose.h>
#include <xkbcommon/xkbcommon-x11.h>
#include <xkbcommon/xkbcommon.h>

#if defined(PURE_X11_XIM)
#include <xcb-imdkit/encoding.h>
#include <xcb-imdkit/imclient.h>
#endif

#include <poll.h>
#include <sys/eventfd.h>
#include <unistd.h>

#include <algorithm>
#include <bitset>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace pure::host
{
namespace
{
using clock = std::chrono::steady_clock;

struct free_deleter
{
    void operator()(void* p) const { std::free(p); }
};
using event_ptr = std::unique_ptr<xcb_generic_event_t, free_deleter>;

bool running = false;

// post(): usable from any thread, between init_ and shutdown_event_loop.
std::mutex post_mutex;
int        post_fd = -1; // the connection's eventfd while posts are accepted
post_queue posted;

void
wake(int fd)
{
    std::uint64_t const one = 1;
    (void)write(fd, &one, sizeof(one));
}
} // namespace

struct native_window::impl
{
    explicit impl(window_listener& l) : listener{l} {}
    ~impl();

    impl(impl const&)            = delete;
    impl& operator=(impl const&) = delete;

    void set_size(int w, int h);

    window_listener& listener;

    xcb_window_t window = 0;
    int          width = 0, height = 0; // physical pixels
    bool         active  = false;       // events reach the listener only after show()
    bool         dirty   = false;       // paint at the next loop iteration
    bool         focused = false;       // has the keyboard focus
    std::optional<clock::time_point> redraw_at;

    bool        text_input_wanted = false;
    rect        ime_area; // caret, logical units
    cursor_type cursor_shape = cursor_type::arrow;

    // Input method (XIM): one input context per window.
    std::uint16_t  ic            = 0;     // 0 = none (yet)
    bool           ic_on_the_spot = true; // the preedit is drawn by us
    bool           ic_focused    = false; // the input method gets this window's keys
    bool           caret_queued  = false; // a caret update waits in the request queue
    std::u32string preedit;
    bool           preedit_shown = false;
};

namespace
{
using window_impl = native_window::impl;

// ---------------------------------------------------------------------------- connection

struct atoms
{
    xcb_atom_t wm_protocols, wm_delete_window, net_wm_ping, net_wm_name, net_wm_pid;
    xcb_atom_t utf8_string, clipboard, targets, incr, text_utf8;
    xcb_atom_t selection_prop; // where converted selections are delivered
};

constexpr int num_cursors = 5; // cursor_type values

// One connection per process, shared by all windows.
struct connection
{
    xcb_connection_t* xcb    = nullptr;
    xcb_screen_t*     screen = nullptr;
    int               screen_number = 0;
    atoms             atom{};
    xcb_window_t      helper    = 0;    // never mapped: owns the clipboard
    float             dpi_scale = 1.0f; // Xft.dpi / 96

    std::vector<window_impl*> windows;
    int                       modal = 0; // system dialogs open: input is held back

    // ---- events (filled by the reader thread)
    std::mutex              queue_mutex;
    std::condition_variable queue_cv;
    std::deque<event_ptr>   queue;
    bool                    lost    = false; // the connection broke
    int                     wake_fd = -1;    // eventfd: events or posts are waiting

    // ---- pointer
    xcb_cursor_context_t* cursor_context = nullptr;
    xcb_cursor_t          cursors[num_cursors] = {};
    bool                  cursor_loaded[num_cursors] = {};

    struct
    {
        xcb_button_t    button = 0;
        xcb_timestamp_t time   = 0;
        point           pos;
        int             count = 0;
    } clicks;

    // ---- keyboard
    std::uint8_t       xkb_event = 0; // first event code of the XKB extension; 0 = no XKB
    std::int32_t       device    = -1;
    xkb_context*       xkb       = nullptr;
    xkb_keymap*        keymap    = nullptr;
    xkb_state*         key_state = nullptr;
    xkb_compose_table* compose_table = nullptr;
    xkb_compose_state* compose       = nullptr;
    std::bitset<256>   keys_down; // to tell repeats from presses

    // ---- input method
#if defined(PURE_X11_XIM)
    xcb_xim_t* im      = nullptr;
    bool       im_open = false;
    bool       im_busy = false;                  // a request awaits its reply
    std::deque<std::function<void()>> im_pending; // what follows it, in order
#endif

    // ---- clipboard
    bool        own_selection = false;
    std::string own_text;

    window_impl* find(xcb_window_t id) const
    {
        for (auto* w : windows)
            if (w->window == id) return w;
        return nullptr;
    }

    bool alive(window_impl* w) const
    {
        return std::find(windows.begin(), windows.end(), w) != windows.end();
    }

    float scale() const { return dpi_scale * user_scale_factor(); }

    point to_logical(int x, int y) const
    {
        float const s = scale();
        return {float(x) / s, float(y) / s};
    }
};

connection& conn();

// Modifiers from the state field of an input event (the core protocol's
// modifier bits; Alt is Mod1 and Super is Mod4, as xkbcommon also assumes).
int
modifiers_of(std::uint16_t state)
{
    int mods = 0;
    if (state & XCB_MOD_MASK_SHIFT) mods |= mod_shift;
    if (state & XCB_MOD_MASK_CONTROL) mods |= mod_control;
    if (state & XCB_MOD_MASK_1) mods |= mod_alt;
    if (state & XCB_MOD_MASK_4) mods |= mod_super;
    return mods;
}

// ---------------------------------------------------------------------------- properties

// The whole value of a property (empty if there is none).
std::string
read_property(connection const& c,
              xcb_window_t      window,
              xcb_atom_t        property,
              bool              remove,
              xcb_atom_t*       type = nullptr)
{
    std::string value;
    auto const  cookie = xcb_get_property(
        c.xcb, remove, window, property, XCB_GET_PROPERTY_TYPE_ANY, 0, UINT32_MAX / 4);
    if (auto* reply = xcb_get_property_reply(c.xcb, cookie, nullptr))
    {
        if (type) *type = reply->type;
        value.assign(static_cast<char const*>(xcb_get_property_value(reply)),
                     std::size_t(xcb_get_property_value_length(reply)));
        std::free(reply);
    }
    else if (type)
        *type = XCB_ATOM_NONE;
    return value;
}

void
set_string_property(connection const& c,
                    xcb_window_t      window,
                    xcb_atom_t        property,
                    xcb_atom_t        type,
                    std::string_view  value)
{
    xcb_change_property(c.xcb,
                        XCB_PROP_MODE_REPLACE,
                        window,
                        property,
                        type,
                        8,
                        std::uint32_t(value.size()),
                        value.data());
}

// Xft.dpi from the resource database on the root window: the desktop's
// scale setting, as GTK and Qt read it. 96 when it is not set.
float
read_dpi_scale(connection const& c)
{
    std::string const db = read_property(c, c.screen->root, XCB_ATOM_RESOURCE_MANAGER, false);
    constexpr std::string_view key = "Xft.dpi:";
    for (std::size_t pos = 0; pos < db.size();)
    {
        std::size_t const end = std::min(db.find('\n', pos), db.size());
        std::string_view const line{db.data() + pos, end - pos};
        if (line.starts_with(key))
        {
            float const dpi = std::strtof(std::string{line.substr(key.size())}.c_str(), nullptr);
            if (dpi > 0.0f) return dpi / 96.0f;
        }
        pos = end + 1;
    }
    return 1.0f;
}

// ---------------------------------------------------------------------------- event queue

// The reader thread: blocks in xcb, so that no event stays unseen.
void
read_events(connection* c)
{
    for (;;)
    {
        xcb_generic_event_t* const event = xcb_wait_for_event(c->xcb);
        {
            std::lock_guard lock{c->queue_mutex};
            if (event)
                c->queue.emplace_back(event);
            else
                c->lost = true;
        }
        c->queue_cv.notify_all();
        wake(c->wake_fd);
        if (!event) return;
    }
}

event_ptr
next_event(connection& c)
{
    std::lock_guard lock{c.queue_mutex};
    if (c.queue.empty()) return nullptr;
    event_ptr event = std::move(c.queue.front());
    c.queue.pop_front();
    return event;
}

// Waits for the event that `match` accepts and takes it out of the queue;
// the others stay, in order, for the loop (dispatching them here would
// re-enter the caller's window). Null when it does not come in time.
template <typename Match>
event_ptr
take_event(connection& c, Match const& match, clock::time_point deadline)
{
    std::unique_lock lock{c.queue_mutex};
    std::size_t      seen = 0;
    for (;;)
    {
        for (; seen < c.queue.size(); ++seen)
        {
            if (!match(*c.queue[seen])) continue;
            event_ptr event = std::move(c.queue[seen]);
            c.queue.erase(c.queue.begin() + std::ptrdiff_t(seen));
            return event;
        }
        if (c.lost) return nullptr;
        if (!c.queue_cv.wait_until(
                lock, deadline, [&] { return c.queue.size() > seen || c.lost; }))
            return nullptr;
    }
}

// ---------------------------------------------------------------------------- pointer

xcb_cursor_t
cursor_for(connection& c, cursor_type type)
{
    int const i = int(type);
    if (i < 0 || i >= num_cursors || !c.cursor_context) return XCB_CURSOR_NONE;
    if (c.cursor_loaded[i]) return c.cursors[i];

    char const* names[2] = {"default", "left_ptr"};
    switch (type)
    {
    case cursor_type::arrow:
        break;
    case cursor_type::ibeam:
        names[0] = "text", names[1] = "xterm";
        break;
    case cursor_type::hand:
        names[0] = "pointer", names[1] = "hand2";
        break;
    case cursor_type::h_resize:
        names[0] = "ew-resize", names[1] = "sb_h_double_arrow";
        break;
    case cursor_type::v_resize:
        names[0] = "ns-resize", names[1] = "sb_v_double_arrow";
        break;
    }
    xcb_cursor_t cursor = xcb_cursor_load_cursor(c.cursor_context, names[0]);
    if (cursor == XCB_CURSOR_NONE) cursor = xcb_cursor_load_cursor(c.cursor_context, names[1]);
    c.cursors[i]       = cursor;
    c.cursor_loaded[i] = true;
    return cursor;
}

void
apply_cursor(connection& c, window_impl const& w)
{
    // XCB_CURSOR_NONE = the parent's cursor: the default arrow.
    std::uint32_t const cursor = cursor_for(c, w.cursor_shape);
    xcb_change_window_attributes(c.xcb, w.window, XCB_CW_CURSOR, &cursor);
}

void
button_event(connection& c, window_impl& w, xcb_button_press_event_t const& ev, bool down)
{
    point const pos = c.to_logical(ev.event_x, ev.event_y);

    // The wheel: buttons 4 / 5 (up / down) and 6 / 7 (left / right), one
    // press per notch. pure (as Win32): positive y = up, positive x = right.
    if (ev.detail >= 4 && ev.detail <= 7)
    {
        if (!down) return;
        point const delta{ev.detail == 7 ? 1.0f : ev.detail == 6 ? -1.0f : 0.0f,
                          ev.detail == 4 ? 1.0f : ev.detail == 5 ? -1.0f : 0.0f};
        w.listener.on_scroll(delta, pos);
        return;
    }

    mouse_button btn;
    switch (ev.detail)
    {
    case 1:
        btn.kind = mouse_button_kind::left;
        break;
    case 2:
        btn.kind = mouse_button_kind::middle;
        break;
    case 3:
        btn.kind = mouse_button_kind::right;
        break;
    default:
        return;
    }
    btn.down      = down;
    btn.modifiers = modifiers_of(ev.state);
    btn.pos       = pos;

    // Multi-clicks: the same button, soon, at about the same place.
    if (down)
    {
        auto&      k     = c.clicks;
        bool const again = k.count > 0 && k.button == ev.detail && ev.time - k.time <= 400 &&
                           std::abs(pos.x - k.pos.x) <= 4 && std::abs(pos.y - k.pos.y) <= 4;
        k.count  = again ? k.count + 1 : 1;
        k.button = ev.detail;
        k.time   = ev.time;
        k.pos    = pos;
    }
    btn.num_clicks = c.clicks.count;
    w.listener.on_mouse_button(btn);
}

// ---------------------------------------------------------------------------- keyboard

void
load_keymap(connection& c)
{
    xkb_keymap* const keymap =
        xkb_x11_keymap_new_from_device(c.xkb, c.xcb, c.device, XKB_KEYMAP_COMPILE_NO_FLAGS);
    if (!keymap) return;
    xkb_state* const state = xkb_x11_state_new_from_device(keymap, c.xcb, c.device);
    if (!state)
    {
        xkb_keymap_unref(keymap);
        return;
    }
    if (c.key_state) xkb_state_unref(c.key_state);
    if (c.keymap) xkb_keymap_unref(c.keymap);
    c.keymap    = keymap;
    c.key_state = state;
}

// XKB: the keymap and its state for xkbcommon, kept current by XKB events.
void
setup_keyboard(connection& c)
{
    if (!xkb_x11_setup_xkb_extension(c.xcb,
                                     XKB_X11_MIN_MAJOR_XKB_VERSION,
                                     XKB_X11_MIN_MINOR_XKB_VERSION,
                                     XKB_X11_SETUP_XKB_EXTENSION_NO_FLAGS,
                                     nullptr,
                                     nullptr,
                                     &c.xkb_event,
                                     nullptr))
    {
        c.xkb_event = 0;
        std::fprintf(stderr, "pure: the X server lacks the XKB extension: no keyboard input\n");
        return;
    }
    c.xkb    = xkb_context_new(XKB_CONTEXT_NO_FLAGS);
    c.device = xkb_x11_get_core_keyboard_device_id(c.xcb);
    if (!c.xkb || c.device < 0) return;

    constexpr std::uint16_t events = XCB_XKB_EVENT_TYPE_NEW_KEYBOARD_NOTIFY |
                                     XCB_XKB_EVENT_TYPE_MAP_NOTIFY |
                                     XCB_XKB_EVENT_TYPE_STATE_NOTIFY;
    constexpr std::uint16_t map_parts =
        XCB_XKB_MAP_PART_KEY_TYPES | XCB_XKB_MAP_PART_KEY_SYMS | XCB_XKB_MAP_PART_MODIFIER_MAP |
        XCB_XKB_MAP_PART_EXPLICIT_COMPONENTS | XCB_XKB_MAP_PART_KEY_ACTIONS |
        XCB_XKB_MAP_PART_VIRTUAL_MODS | XCB_XKB_MAP_PART_VIRTUAL_MOD_MAP;
    xcb_xkb_select_events(c.xcb,
                          xcb_xkb_device_spec_t(c.device),
                          events,
                          0,
                          events,
                          map_parts,
                          map_parts,
                          nullptr);

    // A held key repeats as press, press, ... release (not release / press
    // pairs), so repeats can be told apart.
    xcb_xkb_per_client_flags(c.xcb,
                             XCB_XKB_ID_USE_CORE_KBD,
                             XCB_XKB_PER_CLIENT_FLAG_DETECTABLE_AUTO_REPEAT,
                             XCB_XKB_PER_CLIENT_FLAG_DETECTABLE_AUTO_REPEAT,
                             0,
                             0,
                             0);

    load_keymap(c);
    c.compose_table =
        xkb_compose_table_new_from_locale(c.xkb, compose_locale(), XKB_COMPOSE_COMPILE_NO_FLAGS);
    if (c.compose_table)
        c.compose = xkb_compose_state_new(c.compose_table, XKB_COMPOSE_STATE_NO_FLAGS);
}

void
xkb_event(connection& c, xcb_generic_event_t const& event)
{
    // All XKB events start alike: the kind and the device follow the header.
    auto const& ev = reinterpret_cast<xcb_xkb_state_notify_event_t const&>(event);
    if (ev.deviceID != c.device) return;
    switch (ev.xkbType)
    {
    case XCB_XKB_NEW_KEYBOARD_NOTIFY:
    case XCB_XKB_MAP_NOTIFY:
        load_keymap(c);
        break;
    case XCB_XKB_STATE_NOTIFY:
        if (c.key_state)
            xkb_state_update_mask(c.key_state,
                                  ev.baseMods,
                                  ev.latchedMods,
                                  ev.lockedMods,
                                  xkb_layout_index_t(ev.baseGroup),
                                  xkb_layout_index_t(ev.latchedGroup),
                                  ev.lockedGroup);
        break;
    }
}

// The key, independent of Shift (like a Win32 virtual key): the unshifted
// symbol of the active layout, or of the first layout for non-Latin ones,
// so that Ctrl+C works whatever the layout.
key_code
translate_key(connection const& c, xkb_keycode_t code)
{
    auto const level0 = [&](xkb_layout_index_t layout) {
        xkb_keysym_t const* syms = nullptr;
        int const n = xkb_keymap_key_get_syms_by_level(c.keymap, code, layout, 0, &syms);
        return n > 0 ? keysym_to_key(syms[0]) : key_code::unknown;
    };
    key_code const k = level0(xkb_state_key_get_layout(c.key_state, code));
    return k != key_code::unknown ? k : level0(0);
}

// Delivers a key press / repeat / release to its window, and the text it
// types (if any, and not taken by a dead-key sequence).
void
key_event(connection& c, window_impl& win, xcb_key_press_event_t const& ev)
{
    auto* const w = &win;
    if (!w->active || !c.key_state) return;
    xkb_keycode_t const code = ev.detail;

    key_info k;
    if ((ev.response_type & 0x7f) == XCB_KEY_PRESS)
    {
        k.action = c.keys_down[code] ? key_action::repeat : key_action::press;
        c.keys_down[code] = true;
    }
    else
    {
        k.action = key_action::release;
        c.keys_down[code] = false;
    }
    k.key       = translate_key(c, code);
    k.modifiers = modifiers_of(ev.state);
    w->listener.on_key(k);
    if (k.action == key_action::release || !c.alive(w) || !w->focused) return;

    // Shortcuts type nothing (as on Win32: Ctrl gives control codes, Alt none).
    if (k.modifiers & (mod_control | mod_alt | mod_super)) return;

    xkb_keysym_t const sym = xkb_state_key_get_one_sym(c.key_state, code);
    std::u32string     text;
    if (c.compose && xkb_compose_state_feed(c.compose, sym) == XKB_COMPOSE_FEED_ACCEPTED)
    {
        switch (xkb_compose_state_get_status(c.compose))
        {
        case XKB_COMPOSE_COMPOSING:
            return;
        case XKB_COMPOSE_CANCELLED:
            xkb_compose_state_reset(c.compose);
            return;
        case XKB_COMPOSE_COMPOSED: {
            char buf[64]{};
            xkb_compose_state_get_utf8(c.compose, buf, sizeof(buf));
            xkb_compose_state_reset(c.compose);
            text = decode_utf8(buf);
            break;
        }
        case XKB_COMPOSE_NOTHING:
            text = {char32_t(xkb_state_key_get_utf32(c.key_state, code))};
            break;
        }
    }
    else
        text = {char32_t(xkb_state_key_get_utf32(c.key_state, code))};

    for (char32_t cp : text)
    {
        if (!c.alive(w) || !w->focused) return;
        if (cp >= 32 && cp != 127) w->listener.on_text(cp);
    }
}

// ---------------------------------------------------------------------------- input method (XIM)

#if defined(PURE_X11_XIM)

// Ends the composition shown by the window, if any.
void
end_preedit(window_impl& w)
{
    w.preedit.clear();
    if (!std::exchange(w.preedit_shown, false)) return;
    if (w.active) w.listener.on_composition({});
}

window_impl*
find_ic(connection const& c, xcb_xic_t ic)
{
    for (auto* w : c.windows)
        if (ic && w->ic == ic) return w;
    return nullptr;
}

// Requests to the input method go out one at a time, and what comes after
// one (the next request, the keys typed meanwhile) waits here for its
// reply. The library has a queue of its own, but (as of xcb-imdkit 1.0.9)
// a reply does not make it send what it holds back: that would stay until
// the next call into the library, so the queue is never left to fill.
void
im_drain(connection& c)
{
    while (!c.im_busy && !c.im_pending.empty())
    {
        auto const step = std::move(c.im_pending.front());
        c.im_pending.pop_front();
        step(); // a request sets im_busy
    }
}

void
im_submit(connection& c, std::function<void()> step)
{
    c.im_pending.push_back(std::move(step));
    im_drain(c);
}

// The reply of the request in flight came.
void
im_done(connection& c)
{
    c.im_busy = false;
    im_drain(c);
}

void
destroy_ic(connection& c, xcb_xic_t ic)
{
    im_submit(c, [&c, ic] {
        if (!c.im_open) return;
        c.im_busy = xcb_xim_destroy_ic(
            c.im, ic, [](xcb_xim_t*, xcb_xic_t, void*) { im_done(conn()); }, nullptr);
    });
}

// Where the input method puts its windows: below the caret.
void
send_caret(connection& c, window_impl& w)
{
    if (!w.ic_focused || w.caret_queued) return;
    w.caret_queued = true; // the latest caret is read when its turn comes
    im_submit(c, [&c, id = w.window] {
        auto* const w = c.find(id);
        if (!w) return;
        w->caret_queued = false;
        if (!w->ic_focused) return;

        float const s = c.scale();
        xcb_point_t spot{std::int16_t(std::clamp(w->ime_area.left * s, 0.0f, 32767.0f)),
                         std::int16_t(std::clamp(w->ime_area.bottom * s, 0.0f, 32767.0f))};
        xcb_xim_nested_list nested =
            xcb_xim_create_nested_list(c.im, XCB_XIM_XNSpotLocation, &spot, nullptr);
        c.im_busy = xcb_xim_set_ic_values(
            c.im,
            w->ic,
            [](xcb_xim_t*, xcb_xic_t, void*) { im_done(conn()); },
            nullptr,
            XCB_XIM_XNPreeditAttributes,
            &nested,
            nullptr);
        std::free(nested.data);
    });
}

// A key for the input method, which sends back the ones it does not take.
// Behind the request in flight, if any, so that the order is kept.
void
forward_key(connection& c, window_impl& w, xcb_key_press_event_t const& event)
{
    im_submit(c, [&c, id = w.window, event = xcb_key_press_event_t{event}]() mutable {
        auto* const w = c.find(id);
        if (!w) return;
        if (!w->ic_focused || !xcb_xim_forward_event(c.im, w->ic, &event))
            key_event(c, *w, event);
    });
}

// The input method gets a window's keys only while the window has the
// keyboard focus and text is being edited there.
void
sync_ic(connection& c, window_impl& w)
{
    bool const want = c.im_open && w.ic && w.focused && w.text_input_wanted;
    if (want == w.ic_focused) return;
    w.ic_focused = want;
    if (want)
    {
        xcb_xim_set_ic_focus(c.im, w.ic);
        send_caret(c, w);
        return;
    }
    if (c.im_open && w.ic) xcb_xim_unset_ic_focus(c.im, w.ic);
    if (w.focused)
    {
        // Text input was turned off by the window itself: nothing to tell it.
        w.preedit.clear();
        w.preedit_shown = false;
    }
    else
        end_preedit(w);
}

void create_ic(connection& c, window_impl& w, bool on_the_spot);

void
ic_created(xcb_xim_t*, xcb_xic_t ic, void* user_data)
{
    auto&       c = conn();
    auto* const w = c.find(xcb_window_t(reinterpret_cast<std::uintptr_t>(user_data)));
    if (!w)
    {
        if (ic) destroy_ic(c, ic); // the window went away meanwhile
    }
    else if (!ic)
    {
        // No preedit callbacks: let the input method show the preedit itself.
        if (w->ic_on_the_spot) create_ic(c, *w, false);
    }
    else
    {
        w->ic = ic;
        sync_ic(c, *w);
    }
    im_done(c);
}

void
create_ic(connection& c, window_impl& w, bool on_the_spot)
{
    im_submit(c, [&c, id = w.window, on_the_spot] {
        auto* const w = c.find(id);
        if (!w || !c.im_open) return;
        std::uint32_t style = on_the_spot ? XCB_IM_PreeditCallbacks | XCB_IM_StatusNothing
                                          : XCB_IM_PreeditNothing | XCB_IM_StatusNothing;
        xcb_window_t  window = id;
        w->ic_on_the_spot    = on_the_spot;
        c.im_busy            = xcb_xim_create_ic(c.im,
                                      ic_created,
                                      reinterpret_cast<void*>(std::uintptr_t(id)),
                                      XCB_XIM_XNInputStyle,
                                      &style,
                                      XCB_XIM_XNClientWindow,
                                      &window,
                                      XCB_XIM_XNFocusWindow,
                                      &window,
                                      nullptr);
    });
}

// Text from the input method: UTF-8, or compound text from older ones.
std::string
im_text(xcb_xim_t* im, char const* text, std::size_t length)
{
    if (!text || length == 0) return {};
    if (xcb_xim_get_encoding(im) == XCB_XIM_UTF8_STRING) return {text, length};
    std::size_t n    = 0;
    char* const utf8 = xcb_compound_text_to_utf8(text, length, &n);
    if (!utf8) return {};
    std::string out{utf8, n};
    std::free(utf8);
    return out;
}

xcb_xim_im_callback const im_callbacks{
    .set_event_mask = nullptr,
    // A key the input method did not take: handled as usual.
    .forward_event =
        [](xcb_xim_t*, xcb_xic_t ic, xcb_key_press_event_t* event, void*) {
            auto& c = conn();
            if (auto* w = find_ic(c, ic)) key_event(c, *w, *event);
        },
    .commit_string =
        [](xcb_xim_t*  im,
           xcb_xic_t   ic,
           std::uint32_t,
           char*       str,
           std::uint32_t length,
           std::uint32_t*,
           std::size_t,
           void*) {
            auto&       c = conn();
            auto* const w = find_ic(c, ic);
            if (!w || !w->active || !w->ic_focused) return;
            std::u32string const text = decode_utf8(im_text(im, str, length));
            end_preedit(*w); // the preedit is replaced by the text
            for (char32_t cp : text)
            {
                if (!c.alive(w) || !w->ic_focused) return;
                if (cp >= 32 && cp != 127) w->listener.on_text(cp);
            }
        },
    .geometry      = nullptr,
    .preedit_start = nullptr,
    // Replaces a range of the preedit (in characters) and moves its caret.
    .preedit_draw =
        [](xcb_xim_t* im, xcb_xic_t ic, xcb_im_preedit_draw_fr_t* frame, void*) {
            auto&       c = conn();
            auto* const w = find_ic(c, ic);
            if (!w || !w->active || !w->ic_focused) return;

            std::u32string text;
            if (!(frame->status & 1)) // 1 = no string
                text = decode_utf8(im_text(im,
                                           reinterpret_cast<char const*>(frame->preedit_string),
                                           frame->length_of_preedit_string));
            auto&             p     = w->preedit;
            std::size_t const first = std::min<std::size_t>(frame->chg_first, p.size());
            std::size_t const count = std::min<std::size_t>(frame->chg_length, p.size() - first);
            p.replace(first, count, text);
            if (p.empty())
            {
                end_preedit(*w);
                return;
            }

            composition_info  info;
            std::size_t const caret = std::min<std::size_t>(frame->caret, p.size());
            for (std::size_t i = 0; i < p.size(); ++i)
            {
                if (i == caret) info.cursor = info.text.size();
                append_utf8(info.text, p[i]);
            }
            if (caret == p.size()) info.cursor = info.text.size();
            w->preedit_shown = true;
            w->listener.on_composition(info);
        },
    .preedit_caret = nullptr,
    .preedit_done =
        [](xcb_xim_t*, xcb_xic_t ic, void*) {
            if (auto* w = find_ic(conn(), ic)) end_preedit(*w);
        },
    .status_start       = nullptr,
    .status_draw_text   = nullptr,
    .status_draw_bitmap = nullptr,
    .status_done        = nullptr,
    .sync               = nullptr,
    // The input method went away (it reconnects by itself when it is back).
    .disconnected =
        [](xcb_xim_t*, void*) {
            auto& c   = conn();
            c.im_open = false;
            c.im_busy = false;
            c.im_pending.clear();
            for (auto* w : std::vector{c.windows})
            {
                if (!c.alive(w)) continue;
                w->ic           = 0;
                w->ic_focused   = false;
                w->caret_queued = false;
                end_preedit(*w);
            }
        },
};

// The input method named by XMODIFIERS (@im=...), once it is running.
void
setup_input_method(connection& c)
{
    xcb_compound_text_init();
    c.im = xcb_xim_create(c.xcb, c.screen_number, nullptr);
    if (!c.im) return;
    xcb_xim_set_im_callback(c.im, &im_callbacks, nullptr);
    xcb_xim_set_use_compound_text(c.im, true);
    xcb_xim_set_use_utf8_string(c.im, true);
    xcb_xim_open(
        c.im,
        [](xcb_xim_t*, void*) {
            auto& c   = conn();
            c.im_open = true;
            for (auto* w : c.windows) create_ic(c, *w, true);
        },
        true,
        nullptr);
}

#endif // PURE_X11_XIM

void
update_text_input(connection& c, window_impl& w)
{
#if defined(PURE_X11_XIM)
    sync_ic(c, w);
#else
    (void)c, (void)w;
#endif
}

void
set_focus(connection& c, window_impl& w, bool focused)
{
    if (w.focused == focused) return;
    w.focused = focused;
    if (!focused)
    {
        c.keys_down.reset();
        if (c.compose) xkb_compose_state_reset(c.compose);
    }
    update_text_input(c, w);
}

// ---------------------------------------------------------------------------- clipboard

// Another client asks for the clipboard we own.
void
selection_request(connection& c, xcb_selection_request_event_t const& ev)
{
    // Obsolete clients give no property: the target names it.
    xcb_atom_t const property = ev.property != XCB_ATOM_NONE ? ev.property : ev.target;
    xcb_atom_t       stored   = XCB_ATOM_NONE; // none = refused

    if (c.own_selection && ev.selection == c.atom.clipboard)
    {
        // Sent in one piece (no INCR): up to the server's request size,
        // which is megabytes.
        std::uint64_t const limit = std::uint64_t(xcb_get_maximum_request_length(c.xcb)) * 4;
        if (ev.target == c.atom.targets)
        {
            xcb_atom_t const targets[] = {c.atom.targets, c.atom.utf8_string, c.atom.text_utf8};
            xcb_change_property(c.xcb,
                                XCB_PROP_MODE_REPLACE,
                                ev.requestor,
                                property,
                                XCB_ATOM_ATOM,
                                32,
                                std::uint32_t(std::size(targets)),
                                targets);
            stored = property;
        }
        else if ((ev.target == c.atom.utf8_string || ev.target == c.atom.text_utf8) &&
                 c.own_text.size() + 64 <= limit)
        {
            set_string_property(c, ev.requestor, property, ev.target, c.own_text);
            stored = property;
        }
    }

    // Events are sent as 32 bytes, whatever their own size.
    union
    {
        xcb_selection_notify_event_t notify;
        char                         bytes[32];
    } reply{};
    reply.notify.response_type = XCB_SELECTION_NOTIFY;
    reply.notify.time          = ev.time;
    reply.notify.requestor     = ev.requestor;
    reply.notify.selection     = ev.selection;
    reply.notify.target        = ev.target;
    reply.notify.property      = stored;
    xcb_send_event(c.xcb, false, ev.requestor, 0, reply.bytes);
}

// ---------------------------------------------------------------------------- dispatch

void
client_message(connection& c, xcb_client_message_event_t const& ev)
{
    if (ev.type != c.atom.wm_protocols || ev.format != 32) return;
    xcb_atom_t const protocol = ev.data.data32[0];
    if (protocol == c.atom.wm_delete_window)
    {
        auto* const w = c.find(ev.window);
        if (w && w->active && !c.modal) w->listener.on_close(); // the owner decides
    }
    else if (protocol == c.atom.net_wm_ping)
    {
        // "Still alive": the same message, back to the root window.
        union
        {
            xcb_client_message_event_t message;
            char                       bytes[32];
        } reply{};
        reply.message        = ev;
        reply.message.window = c.screen->root;
        xcb_send_event(c.xcb,
                       false,
                       c.screen->root,
                       XCB_EVENT_MASK_SUBSTRUCTURE_NOTIFY | XCB_EVENT_MASK_SUBSTRUCTURE_REDIRECT,
                       reply.bytes);
    }
}

void
handle_event(connection& c, xcb_generic_event_t* event)
{
#if defined(PURE_X11_XIM)
    if (c.im && xcb_xim_filter_event(c.im, event)) return; // the input method's own traffic
#endif

    std::uint8_t const type = event->response_type & 0x7f;
    if (c.xkb_event && type == c.xkb_event)
    {
        xkb_event(c, *event);
        return;
    }

    switch (type)
    {
    case XCB_EXPOSE: {
        auto const& ev = *reinterpret_cast<xcb_expose_event_t*>(event);
        if (auto* w = c.find(ev.window)) w->dirty = true;
        break;
    }
    case XCB_CONFIGURE_NOTIFY: {
        auto const& ev = *reinterpret_cast<xcb_configure_notify_event_t*>(event);
        if (auto* w = c.find(ev.window)) w->set_size(ev.width, ev.height);
        break;
    }
    case XCB_CLIENT_MESSAGE:
        client_message(c, *reinterpret_cast<xcb_client_message_event_t*>(event));
        break;

    case XCB_KEY_PRESS:
    case XCB_KEY_RELEASE: {
        auto* const ev = reinterpret_cast<xcb_key_press_event_t*>(event);
        auto* const w  = c.find(ev->event);
        if (!w) break;
        if (c.modal && type == XCB_KEY_PRESS) break; // behind a system dialog
#if defined(PURE_X11_XIM)
        // The input method first; it sends back the keys it does not take.
        if (w->ic_focused)
        {
            forward_key(c, *w, *ev);
            break;
        }
#endif
        key_event(c, *w, *ev);
        break;
    }

    case XCB_BUTTON_PRESS:
    case XCB_BUTTON_RELEASE: {
        auto const& ev = *reinterpret_cast<xcb_button_press_event_t*>(event);
        auto* const w  = c.find(ev.event);
        // Behind a system dialog only releases get through.
        if (w && w->active && !(c.modal && type == XCB_BUTTON_PRESS))
            button_event(c, *w, ev, type == XCB_BUTTON_PRESS);
        break;
    }
    case XCB_MOTION_NOTIFY: {
        auto const& ev = *reinterpret_cast<xcb_motion_notify_event_t*>(event);
        auto* const w  = c.find(ev.event);
        if (w && w->active && !c.modal) w->listener.on_cursor(c.to_logical(ev.event_x, ev.event_y));
        break;
    }
    case XCB_ENTER_NOTIFY: {
        auto const& ev = *reinterpret_cast<xcb_enter_notify_event_t*>(event);
        auto* const w  = c.find(ev.event);
        if (w && w->active && !c.modal) w->listener.on_cursor(c.to_logical(ev.event_x, ev.event_y));
        break;
    }
    case XCB_LEAVE_NOTIFY: {
        auto const& ev = *reinterpret_cast<xcb_leave_notify_event_t*>(event);
        auto* const w  = c.find(ev.event);
        if (!w || !w->active) break;
        // While a button is held the window keeps getting the pointer (a
        // drag may go outside); it has left once the button is released,
        // which is reported by another leave (mode: ungrab).
        constexpr std::uint16_t buttons = XCB_BUTTON_MASK_1 | XCB_BUTTON_MASK_2 |
                                          XCB_BUTTON_MASK_3;
        if (ev.mode == XCB_NOTIFY_MODE_GRAB) break;
        if (ev.mode == XCB_NOTIFY_MODE_NORMAL && (ev.state & buttons)) break;
        w->listener.on_mouse_leave();
        break;
    }

    case XCB_FOCUS_IN:
    case XCB_FOCUS_OUT: {
        auto const& ev = *reinterpret_cast<xcb_focus_in_event_t*>(event);
        // Not the passing changes of a keyboard grab (e.g. the window
        // manager's shortcuts), nor the focus following the pointer.
        if (ev.mode == XCB_NOTIFY_MODE_GRAB || ev.mode == XCB_NOTIFY_MODE_UNGRAB ||
            ev.detail == XCB_NOTIFY_DETAIL_POINTER)
            break;
        if (auto* w = c.find(ev.event)) set_focus(c, *w, type == XCB_FOCUS_IN);
        break;
    }

    case XCB_PROPERTY_NOTIFY: {
        auto const& ev = *reinterpret_cast<xcb_property_notify_event_t*>(event);
        if (ev.window != c.screen->root || ev.atom != XCB_ATOM_RESOURCE_MANAGER) break;
        // The desktop's settings changed: maybe the scale.
        float const before = std::exchange(c.dpi_scale, read_dpi_scale(c));
        if (c.dpi_scale == before) break;
        for (auto* w : std::vector{c.windows})
        {
            if (!c.alive(w)) continue;
            w->dirty = true;
            if (w->active) w->listener.on_scale(c.scale());
        }
        break;
    }

    case XCB_SELECTION_CLEAR: {
        auto const& ev = *reinterpret_cast<xcb_selection_clear_event_t*>(event);
        if (ev.selection != c.atom.clipboard) break;
        c.own_selection = false; // another client copied something
        c.own_text.clear();
        break;
    }
    case XCB_SELECTION_REQUEST:
        selection_request(c, *reinterpret_cast<xcb_selection_request_event_t*>(event));
        break;

    default: // errors of unchecked requests (type 0) included: nothing to do
        break;
    }
}

// ---------------------------------------------------------------------------- setup

connection* the_connection = nullptr;

// First use (UI thread, from init_event_loop or the first window).
void
connect()
{
    auto* c = new connection; // lives until exit: windows may outlive any owner
    c->xcb  = xcb_connect(nullptr, &c->screen_number);
    if (xcb_connection_has_error(c->xcb))
    {
        xcb_disconnect(c->xcb);
        delete c;
        throw std::runtime_error("pure: cannot connect to the X display (is DISPLAY set?)");
    }

    auto screens = xcb_setup_roots_iterator(xcb_get_setup(c->xcb));
    for (int i = 0; i < c->screen_number && screens.rem > 1; ++i) xcb_screen_next(&screens);
    c->screen = screens.data;

    c->wake_fd = eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK);
    if (!c->screen || c->wake_fd < 0)
    {
        xcb_disconnect(c->xcb);
        delete c;
        throw std::runtime_error("pure: cannot set up the X connection");
    }
    the_connection = c;

    // Atoms: all asked for at once, then collected.
    struct
    {
        xcb_atom_t* atom;
        char const* name;
    } const names[] = {
        {&c->atom.wm_protocols, "WM_PROTOCOLS"},
        {&c->atom.wm_delete_window, "WM_DELETE_WINDOW"},
        {&c->atom.net_wm_ping, "_NET_WM_PING"},
        {&c->atom.net_wm_name, "_NET_WM_NAME"},
        {&c->atom.net_wm_pid, "_NET_WM_PID"},
        {&c->atom.utf8_string, "UTF8_STRING"},
        {&c->atom.clipboard, "CLIPBOARD"},
        {&c->atom.targets, "TARGETS"},
        {&c->atom.incr, "INCR"},
        {&c->atom.text_utf8, "text/plain;charset=utf-8"},
        {&c->atom.selection_prop, "PURE_SELECTION"},
    };
    xcb_intern_atom_cookie_t cookies[std::size(names)];
    for (std::size_t i = 0; i < std::size(names); ++i)
        cookies[i] = xcb_intern_atom(
            c->xcb, false, std::uint16_t(std::strlen(names[i].name)), names[i].name);
    for (std::size_t i = 0; i < std::size(names); ++i)
        if (auto* reply = xcb_intern_atom_reply(c->xcb, cookies[i], nullptr))
        {
            *names[i].atom = reply->atom;
            std::free(reply);
        }

    // The helper window: owns the clipboard and receives what is pasted.
    c->helper = xcb_generate_id(c->xcb);
    std::uint32_t const helper_events = XCB_EVENT_MASK_PROPERTY_CHANGE;
    xcb_create_window(c->xcb,
                      XCB_COPY_FROM_PARENT,
                      c->helper,
                      c->screen->root,
                      -1,
                      -1,
                      1,
                      1,
                      0,
                      XCB_WINDOW_CLASS_INPUT_ONLY,
                      XCB_COPY_FROM_PARENT,
                      XCB_CW_EVENT_MASK,
                      &helper_events);

    // Changes of the resource database (Xft.dpi) are seen on the root window.
    std::uint32_t const root_events = XCB_EVENT_MASK_PROPERTY_CHANGE;
    xcb_change_window_attributes(c->xcb, c->screen->root, XCB_CW_EVENT_MASK, &root_events);
    c->dpi_scale = read_dpi_scale(*c);

    setup_keyboard(*c);
    if (xcb_cursor_context_new(c->xcb, c->screen, &c->cursor_context) < 0)
        c->cursor_context = nullptr;
#if defined(PURE_X11_XIM)
    setup_input_method(*c);
#endif
    xcb_flush(c->xcb);

    std::thread{read_events, c}.detach();
}

connection&
conn()
{
    if (!the_connection) connect();
    return *the_connection;
}

// ---------------------------------------------------------------------------- loop helpers

// Paints the windows that asked for it (UI thread, from the loop).
void
paint_dirty_windows(connection& c)
{
    auto const snapshot = c.windows; // painting may create or destroy windows
    for (auto* w : snapshot)
    {
        if (!c.alive(w) || !w->active || !w->dirty) continue;
        w->dirty = false;
        w->listener.on_paint();
    }
}

bool
any_dirty(connection const& c)
{
    return std::any_of(c.windows.begin(), c.windows.end(), [](window_impl const* w) {
        return w->active && w->dirty;
    });
}

// Redraw timers. (Keys are repeated by the X server.)
void
fire_timers(connection& c)
{
    auto const now = clock::now();
    for (auto* w : c.windows)
    {
        if (w->redraw_at && *w->redraw_at <= now)
        {
            w->redraw_at.reset();
            w->dirty = true;
        }
    }
}

// Milliseconds until the next timer (-1 = none).
int
next_timeout(connection const& c)
{
    std::optional<clock::time_point> next;
    for (auto const* w : c.windows)
        if (w->redraw_at && (!next || *w->redraw_at < *next)) next = *w->redraw_at;
    if (!next) return -1;

    auto const ms = std::chrono::ceil<std::chrono::milliseconds>(*next - clock::now()).count();
    return int(std::clamp<long long>(ms, 0, 60'000));
}
} // namespace

// ---------------------------------------------------------------------------- window

native_window::impl::~impl()
{
    if (!window) return; // the connection failed
    auto& c = conn();
    std::erase(c.windows, this);
#if defined(PURE_X11_XIM)
    if (c.im_open && ic) destroy_ic(c, ic);
#endif
    xcb_destroy_window(c.xcb, window);
    xcb_flush(c.xcb);
}

void
native_window::impl::set_size(int w, int h)
{
    w = std::max(1, w);
    h = std::max(1, h);
    if (w == width && h == height) return;
    width  = w;
    height = h;
    dirty  = true;
    if (active) listener.on_resize({float(width), float(height)});
}

native_window::native_window(window_options const& options, window_listener& listener)
    : _impl{std::make_unique<impl>(listener)}
{
    auto&       c = conn();
    auto&       w = *_impl;
    float const s = c.scale();
    w.width       = std::max(1, int(std::lround(options.size.width * s)));
    w.height      = std::max(1, int(std::lround(options.size.height * s)));

    // No background: the server would paint it before each of our frames
    // while the window is resized (flicker).
    xcb_window_t const  id       = xcb_generate_id(c.xcb);
    std::uint32_t const values[] = {
        XCB_GRAVITY_NORTH_WEST,
        XCB_EVENT_MASK_EXPOSURE | XCB_EVENT_MASK_STRUCTURE_NOTIFY | XCB_EVENT_MASK_KEY_PRESS |
            XCB_EVENT_MASK_KEY_RELEASE | XCB_EVENT_MASK_BUTTON_PRESS |
            XCB_EVENT_MASK_BUTTON_RELEASE | XCB_EVENT_MASK_POINTER_MOTION |
            XCB_EVENT_MASK_ENTER_WINDOW | XCB_EVENT_MASK_LEAVE_WINDOW |
            XCB_EVENT_MASK_FOCUS_CHANGE,
    };
    xcb_create_window(c.xcb,
                      XCB_COPY_FROM_PARENT,
                      id,
                      c.screen->root,
                      0,
                      0,
                      std::uint16_t(w.width),
                      std::uint16_t(w.height),
                      0,
                      XCB_WINDOW_CLASS_INPUT_OUTPUT,
                      c.screen->root_visual,
                      XCB_CW_BIT_GRAVITY | XCB_CW_EVENT_MASK,
                      values);
    w.window = id;

    title(options.title);

    // WM_CLASS: instance and class, for the window manager's rules.
    std::string const name = program_invocation_short_name;
    set_string_property(c, id, XCB_ATOM_WM_CLASS, XCB_ATOM_STRING, name + '\0' + name + '\0');

    // Closing asks us (WM_DELETE_WINDOW) instead of killing the connection;
    // _NET_WM_PING lets the window manager notice a hung application, which
    // takes the process id and its host.
    xcb_atom_t const protocols[] = {c.atom.wm_delete_window, c.atom.net_wm_ping};
    xcb_change_property(c.xcb,
                        XCB_PROP_MODE_REPLACE,
                        id,
                        c.atom.wm_protocols,
                        XCB_ATOM_ATOM,
                        32,
                        std::uint32_t(std::size(protocols)),
                        protocols);
    std::uint32_t const pid = std::uint32_t(getpid());
    xcb_change_property(
        c.xcb, XCB_PROP_MODE_REPLACE, id, c.atom.net_wm_pid, XCB_ATOM_CARDINAL, 32, 1, &pid);
    char host[256]{};
    if (gethostname(host, sizeof(host) - 1) == 0)
        set_string_property(c, id, XCB_ATOM_WM_CLIENT_MACHINE, XCB_ATOM_STRING, host);

    if (!options.resizable)
    {
        // WM_NORMAL_HINTS (WM_SIZE_HINTS): the minimum and the maximum size.
        std::uint32_t hints[18]{};
        hints[0] = (1 << 4) | (1 << 5); // PMinSize | PMaxSize
        hints[5] = hints[7] = std::uint32_t(w.width);
        hints[6] = hints[8] = std::uint32_t(w.height);
        xcb_change_property(c.xcb,
                            XCB_PROP_MODE_REPLACE,
                            id,
                            XCB_ATOM_WM_NORMAL_HINTS,
                            XCB_ATOM_WM_SIZE_HINTS,
                            32,
                            std::uint32_t(std::size(hints)),
                            hints);
    }

    c.windows.push_back(&w);
#if defined(PURE_X11_XIM)
    if (c.im_open) create_ic(c, w, true);
#endif
    xcb_flush(c.xcb);
}

native_window::~native_window() = default;

native_window_handle
native_window::handle() const
{
    return {native_platform::xcb, conn().xcb, _impl->window};
}

extent
native_window::size() const
{
    return {float(_impl->width), float(_impl->height)};
}

float
native_window::scale() const
{
    return conn().scale();
}

void
native_window::show()
{
    auto& c = conn();
    xcb_map_window(c.xcb, _impl->window);
    xcb_flush(c.xcb);
    _impl->active = true;
    _impl->dirty  = true;
}

void
native_window::title(std::string_view title)
{
    auto& c = conn();
    // WM_NAME is for old window managers (Latin-1 by the letter of the
    // rules, but they take UTF-8 too); _NET_WM_NAME is the one in use.
    set_string_property(c, _impl->window, XCB_ATOM_WM_NAME, c.atom.utf8_string, title);
    set_string_property(c, _impl->window, c.atom.net_wm_name, c.atom.utf8_string, title);
    xcb_flush(c.xcb);
}

void
native_window::request_redraw()
{
    _impl->dirty = true;
}

void
native_window::request_redraw_after(int milliseconds)
{
    _impl->redraw_at = clock::now() + std::chrono::milliseconds(std::max(milliseconds, 1));
}

void
native_window::enable_text_input(bool enable)
{
    if (enable == _impl->text_input_wanted) return;
    _impl->text_input_wanted = enable;
    update_text_input(conn(), *_impl);
}

void
native_window::text_input_area(rect const& area)
{
    if (area == _impl->ime_area) return;
    _impl->ime_area = area;
#if defined(PURE_X11_XIM)
    send_caret(conn(), *_impl);
#endif
}

void
native_window::cursor(cursor_type type)
{
    if (type == _impl->cursor_shape) return;
    _impl->cursor_shape = type;
    auto& c = conn();
    apply_cursor(c, *_impl);
    xcb_flush(c.xcb); // now, not at the next event
}

int
keyboard_modifiers()
{
    auto& c = conn();
    if (!c.key_state) return 0;
    auto const on = [&](char const* name) {
        return xkb_state_mod_name_is_active(c.key_state, name, XKB_STATE_MODS_EFFECTIVE) > 0;
    };
    int mods = 0;
    if (on(XKB_MOD_NAME_SHIFT)) mods |= mod_shift;
    if (on(XKB_MOD_NAME_CTRL)) mods |= mod_control;
    if (on(XKB_MOD_NAME_ALT)) mods |= mod_alt;
    if (on(XKB_MOD_NAME_LOGO)) mods |= mod_super;
    return mods;
}

// ---------------------------------------------------------------------------- clipboard

std::string
clipboard_text()
{
    auto& c = conn();
    if (c.own_selection) return c.own_text; // asking ourselves would wait on this thread

    // The owner converts the clipboard to UTF-8 into a property of the
    // helper window, then tells us (SelectionNotify). Give up if it stalls.
    auto const timeout  = std::chrono::seconds(1);
    auto const property = c.atom.selection_prop;
    xcb_delete_property(c.xcb, c.helper, property);
    xcb_convert_selection(
        c.xcb, c.helper, c.atom.clipboard, c.atom.utf8_string, property, XCB_CURRENT_TIME);
    xcb_flush(c.xcb);

    event_ptr const notify = take_event(
        c,
        [&](xcb_generic_event_t const& event) {
            if ((event.response_type & 0x7f) != XCB_SELECTION_NOTIFY) return false;
            auto const& ev = reinterpret_cast<xcb_selection_notify_event_t const&>(event);
            return ev.requestor == c.helper && ev.selection == c.atom.clipboard;
        },
        clock::now() + timeout);
    if (!notify) return {};
    if (reinterpret_cast<xcb_selection_notify_event_t const*>(notify.get())->property ==
        XCB_ATOM_NONE)
        return {}; // no owner, or no text

    xcb_atom_t  type = XCB_ATOM_NONE;
    std::string text = read_property(c, c.helper, property, true, &type);
    if (type == c.atom.incr)
    {
        // Large data comes in pieces: each time the property is deleted the
        // owner stores the next one; an empty piece ends the transfer.
        text.clear();
        for (;;)
        {
            xcb_flush(c.xcb);
            event_ptr const stored = take_event(
                c,
                [&](xcb_generic_event_t const& event) {
                    if ((event.response_type & 0x7f) != XCB_PROPERTY_NOTIFY) return false;
                    auto const& ev = reinterpret_cast<xcb_property_notify_event_t const&>(event);
                    return ev.window == c.helper && ev.atom == property &&
                           ev.state == XCB_PROPERTY_NEW_VALUE;
                },
                clock::now() + timeout);
            if (!stored) return {};
            std::string const piece = read_property(c, c.helper, property, true);
            if (piece.empty()) break;
            text += piece;
        }
    }

    // Windows line endings from some sources.
    std::erase(text, '\r');
    return text;
}

void
set_clipboard_text(std::string_view utf8)
{
    auto& c = conn();
    xcb_set_selection_owner(c.xcb, c.helper, c.atom.clipboard, XCB_CURRENT_TIME);
    auto* const owner = xcb_get_selection_owner_reply(
        c.xcb, xcb_get_selection_owner(c.xcb, c.atom.clipboard), nullptr);
    c.own_selection = owner && owner->owner == c.helper;
    std::free(owner);
    c.own_text = c.own_selection ? std::string{utf8} : std::string{};
}

// ---------------------------------------------------------------------------- event loop

namespace
{
// The loop, until it is stopped or (for a system dialog) `done` says so.
int
event_loop(connection& c, std::function<bool()> const* done)
{
    while (running && !(done && (*done)()))
    {
        paint_dirty_windows(c); // presenting blocks while the display is behind (vsync)
        if (!running) break;
        xcb_flush(c.xcb);

        int timeout = any_dirty(c) ? 0 : next_timeout(c);
        // A dialog's end comes with a wake-up; this is in case it cannot.
        if (done && (timeout < 0 || timeout > 100)) timeout = 100;

        pollfd fd{c.wake_fd, POLLIN, 0};
        if (poll(&fd, 1, timeout) > 0)
        {
            std::uint64_t n;
            (void)read(c.wake_fd, &n, sizeof(n));
        }

        while (event_ptr event = next_event(c)) handle_event(c, event.get());
        {
            std::lock_guard lock{c.queue_mutex};
            if (c.lost)
            {
                std::fprintf(stderr, "pure: lost the X connection\n");
                return 1;
            }
        }
        posted.run();
        fire_timers(c);
    }
    return 0;
}
} // namespace

int
run_event_loop()
{
    auto& c = conn();
    running = true;
    return event_loop(c, nullptr);
}

void
run_modal_loop(std::function<bool()> const& done)
{
    auto& c = conn();
    ++c.modal;
    event_loop(c, &done);
    --c.modal;
}

void
wake_event_loop()
{
    wake(conn().wake_fd);
}

std::string
acquire_parent_handle(std::uintptr_t owner)
{
    if (!conn().find(xcb_window_t(owner))) return {};
    char handle[32];
    std::snprintf(handle, sizeof(handle), "x11:%lx", static_cast<unsigned long>(owner));
    return handle;
}

void
release_parent_handle(std::uintptr_t)
{
}

void
stop_event_loop()
{
    running = false;
    wake(conn().wake_fd); // in case the loop is waiting
}

void
init_event_loop()
{
    auto&           c = conn(); // fails here, early, without an X display
    std::lock_guard lock{post_mutex};
    post_fd = c.wake_fd;
}

void
shutdown_event_loop()
{
    std::lock_guard lock{post_mutex};
    post_fd = -1;
    posted.clear();
}

void
post(std::function<void()> fn)
{
    std::lock_guard lock{post_mutex};
    if (post_fd < 0) return; // no event loop (yet / anymore): dropped
    if (posted.push(std::move(fn))) wake(post_fd);
}
} // namespace pure::host
