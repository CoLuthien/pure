// Wayland: xdg-shell toplevels rendered by Vulkan (the WSI attaches and
// commits the buffers; this file only sets up the surface and its roles).
//
// Units
//  - surface units: Wayland's logical pixels (configure sizes, pointer events).
//  - physical pixels: surface units * the surface's scale (fractional-scale-v1
//    with a viewport, or the integer wl_surface buffer scale).
//  - logical units (pure): surface units / PURE_SCALE_FACTOR.
//
// The event loop polls the display fd next to an eventfd that post() writes.
// Windows are painted from the loop when they were asked to redraw.

#include <pure/host/native_window.hpp>

#include "../post_queue.hpp"
#include "../unix/common.hpp"
#include "../unix/modal.hpp"

#include <wayland-client.h>
#include <wayland-cursor.h>
#include <xkbcommon/xkbcommon.h>
#include <xkbcommon/xkbcommon-compose.h>

#include "cursor-shape-v1.h"
#include "fractional-scale-v1.h"
#include "text-input-unstable-v3.h"
#include "viewporter.h"
#include "xdg-decoration-unstable-v1.h"
#include "xdg-foreign-unstable-v2.h"
#include "xdg-shell.h"

#include <fcntl.h>
#include <linux/input-event-codes.h>
#include <poll.h>
#include <signal.h>
#include <sys/eventfd.h>
#include <sys/mman.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

// Listeners leave out the events of protocol versions newer than the ones
// bound: those are never sent.
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"

namespace pure::host
{
namespace
{
using clock = std::chrono::steady_clock;

// Writes all of data to fd. SIGPIPE (the reader went away) is held back
// for this thread and discarded, so it cannot kill the process.
void
write_all(int fd, std::string_view data)
{
    sigset_t pipe_set, old_set;
    sigemptyset(&pipe_set);
    sigaddset(&pipe_set, SIGPIPE);
    pthread_sigmask(SIG_BLOCK, &pipe_set, &old_set);

    bool broken = false;
    while (!data.empty())
    {
        ssize_t const n = ::write(fd, data.data(), data.size());
        if (n < 0)
        {
            if (errno == EINTR) continue;
            broken = errno == EPIPE;
            break;
        }
        data.remove_prefix(std::size_t(n));
    }

    if (broken)
    {
        timespec const zero{};
        sigtimedwait(&pipe_set, nullptr, &zero);
    }
    pthread_sigmask(SIG_SETMASK, &old_set, nullptr);
}

bool running = false;
} // namespace

struct native_window::impl
{
    explicit impl(window_listener& l) : listener{l} {}
    ~impl();

    impl(impl const&)            = delete;
    impl& operator=(impl const&) = delete;

    // physical pixels for the current surface size and scale
    extent physical() const
    {
        return {std::round(float(width) * surface_scale), std::round(float(height) * surface_scale)};
    }
    float scale() const { return surface_scale * user_scale_factor(); }
    point to_logical(wl_fixed_t x, wl_fixed_t y) const
    {
        float const f = user_scale_factor();
        return {float(wl_fixed_to_double(x)) / f, float(wl_fixed_to_double(y)) / f};
    }

    void set_size(int w, int h);
    void set_scale(float s);
    void update_text_input();

    window_listener& listener;

    wl_surface*                  surface    = nullptr;
    xdg_surface*                 xdg        = nullptr;
    xdg_toplevel*                toplevel   = nullptr;
    zxdg_toplevel_decoration_v1* decoration = nullptr;
    wp_viewport*                 viewport   = nullptr;
    wp_fractional_scale_v1*      fractional = nullptr;

    // The window's name for other clients, while one of their dialogs
    // (the desktop portal's) has it as its parent.
    zxdg_exported_v2* exported = nullptr;
    std::string       exported_handle;
    int               export_refs = 0;

    int   width = 0, height = 0;                 // surface units
    int   pending_width = 0, pending_height = 0; // from xdg_toplevel.configure
    float surface_scale = 1.0f;                  // surface units -> physical pixels
    bool  configured    = false;
    bool  active        = false; // events reach the listener only after show()
    bool  dirty         = false; // paint at the next loop iteration
    std::optional<clock::time_point> redraw_at;

    bool        text_input_wanted = false;
    rect        ime_area;      // caret, logical units
    cursor_type cursor_shape = cursor_type::arrow;
};

namespace
{
using window_impl = native_window::impl;

// ---------------------------------------------------------------------------- connection

// One connection per process, shared by all windows.
struct connection
{
    wl_display*  display  = nullptr;
    wl_registry* registry = nullptr;

    wl_compositor*                   compositor = nullptr;
    std::uint32_t                    compositor_version = 0;
    wl_shm*                          shm         = nullptr;
    xdg_wm_base*                     wm_base     = nullptr;
    wp_viewporter*                   viewporter  = nullptr;
    wp_fractional_scale_manager_v1*  fractional  = nullptr;
    zxdg_decoration_manager_v1*      decorations = nullptr;
    wp_cursor_shape_manager_v1*      cursor_shapes = nullptr;
    zwp_text_input_manager_v3*       text_inputs   = nullptr;
    wl_data_device_manager*          data_devices  = nullptr;
    wl_seat*                         seat          = nullptr;
    zxdg_exporter_v2*                exporter      = nullptr;

    std::vector<window_impl*> windows;
    int                       modal = 0; // system dialogs open: input is held back

    // ---- pointer
    wl_pointer*                pointer       = nullptr;
    wp_cursor_shape_device_v1* cursor_device = nullptr;
    wl_cursor_theme*           cursor_theme  = nullptr;
    wl_surface*                cursor_surface = nullptr;
    window_impl*               pointer_focus = nullptr;
    std::uint32_t              pointer_serial = 0; // of the last enter
    point                      pointer_pos;        // logical units

    struct
    {
        double value[2]     = {};
        int    value120[2]  = {};
        int    discrete[2]  = {};
        bool   has120[2]    = {};
        bool   has_disc[2]  = {};
        bool   any          = false;
    } axis;

    struct
    {
        std::uint32_t button = 0;
        std::uint32_t time   = 0;
        point         pos;
        int           count = 0;
    } clicks;

    // ---- keyboard
    wl_keyboard*        keyboard       = nullptr;
    window_impl*        keyboard_focus = nullptr;
    xkb_context*        xkb            = nullptr;
    xkb_keymap*         keymap         = nullptr;
    xkb_state*          key_state      = nullptr;
    xkb_compose_table*  compose_table  = nullptr;
    xkb_compose_state*  compose        = nullptr;
    int                 repeat_rate    = 25; // per second; 0 = off
    int                 repeat_delay   = 600; // ms
    xkb_keycode_t       repeat_key     = 0;
    clock::time_point   repeat_at;

    std::uint32_t input_serial = 0; // of the last key / button (for the clipboard)

    // ---- text input (IME)
    zwp_text_input_v3* text_input       = nullptr;
    window_impl*       text_input_focus = nullptr;
    bool               text_input_on    = false;
    bool               preedit_shown    = false;
    std::string        pending_preedit;
    int                pending_preedit_cursor = 0;
    std::string        pending_commit;

    // ---- clipboard
    wl_data_device*                                          data_device = nullptr;
    std::unordered_map<wl_data_offer*, std::vector<std::string>> offers;
    wl_data_offer*                                           selection = nullptr;
    wl_data_offer*                                           dnd_offer = nullptr;
    wl_data_source*                                          own_source = nullptr;
    std::string                                              own_text;

    // ---- post()
    std::mutex wake_mutex;
    int        wake_fd = -1; // eventfd, guarded by wake_mutex
    post_queue posted;

    window_impl* find(wl_surface* s) const
    {
        for (auto* w : windows)
            if (w->surface == s) return w;
        return nullptr;
    }

    bool alive(window_impl* w) const
    {
        return std::find(windows.begin(), windows.end(), w) != windows.end();
    }

    int modifiers() const
    {
        if (!key_state) return 0;
        auto const on = [&](char const* name) {
            return xkb_state_mod_name_is_active(key_state, name, XKB_STATE_MODS_EFFECTIVE) > 0;
        };
        int mods = 0;
        if (on(XKB_MOD_NAME_SHIFT)) mods |= mod_shift;
        if (on(XKB_MOD_NAME_CTRL)) mods |= mod_control;
        if (on(XKB_MOD_NAME_ALT)) mods |= mod_alt;
        if (on(XKB_MOD_NAME_LOGO)) mods |= mod_super;
        return mods;
    }

    void apply_cursor();
    void set_seat_capabilities(std::uint32_t caps);
};

connection& conn();

// ---------------------------------------------------------------------------- xdg-shell

xdg_wm_base_listener const wm_base_listener{
    .ping = [](void*, xdg_wm_base* base, std::uint32_t serial) { xdg_wm_base_pong(base, serial); },
};

xdg_surface_listener const xdg_surface_listener{
    .configure =
        [](void* data, xdg_surface* xdg, std::uint32_t serial) {
            auto* w = static_cast<window_impl*>(data);
            xdg_surface_ack_configure(xdg, serial);
            // 0 = the client decides: keep the current (or initial) size
            w->set_size(w->pending_width > 0 ? w->pending_width : w->width,
                        w->pending_height > 0 ? w->pending_height : w->height);
            w->configured = true;
            w->dirty      = true; // the configure is acknowledged by the next buffer
        },
};

xdg_toplevel_listener const toplevel_listener{
    .configure =
        [](void* data, xdg_toplevel*, std::int32_t width, std::int32_t height, wl_array*) {
            auto* w           = static_cast<window_impl*>(data);
            w->pending_width  = width;
            w->pending_height = height;
        },
    .close =
        [](void* data, xdg_toplevel*) {
            auto* w = static_cast<window_impl*>(data);
            if (w->active && !conn().modal) w->listener.on_close(); // the owner decides
        },
    .configure_bounds = [](void*, xdg_toplevel*, std::int32_t, std::int32_t) {},
    .wm_capabilities  = [](void*, xdg_toplevel*, wl_array*) {},
};

zxdg_toplevel_decoration_v1_listener const decoration_listener{
    .configure = [](void*, zxdg_toplevel_decoration_v1*, std::uint32_t) {},
};

// ---------------------------------------------------------------------------- scale

wp_fractional_scale_v1_listener const fractional_listener{
    .preferred_scale =
        [](void* data, wp_fractional_scale_v1*, std::uint32_t scale_120) {
            static_cast<window_impl*>(data)->set_scale(float(scale_120) / 120.0f);
        },
};

// Integer scale, when there is no fractional-scale-v1 (wl_surface v6).
wl_surface_listener const surface_listener{
    .enter = [](void*, wl_surface*, wl_output*) {},
    .leave = [](void*, wl_surface*, wl_output*) {},
    .preferred_buffer_scale =
        [](void* data, wl_surface*, std::int32_t factor) {
            auto* w = static_cast<window_impl*>(data);
            if (!w->viewport && factor > 0) w->set_scale(float(factor));
        },
    .preferred_buffer_transform = [](void*, wl_surface*, std::uint32_t) {},
};

// ---------------------------------------------------------------------------- pointer

void
connection::apply_cursor()
{
    if (!pointer || !pointer_focus) return;
    cursor_type const type = pointer_focus->cursor_shape;

    if (cursor_device)
    {
        std::uint32_t shape = WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_DEFAULT;
        switch (type)
        {
        case cursor_type::arrow:
            shape = WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_DEFAULT;
            break;
        case cursor_type::ibeam:
            shape = WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_TEXT;
            break;
        case cursor_type::hand:
            shape = WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_POINTER;
            break;
        case cursor_type::h_resize:
            shape = WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_EW_RESIZE;
            break;
        case cursor_type::v_resize:
            shape = WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_NS_RESIZE;
            break;
        }
        wp_cursor_shape_device_v1_set_shape(cursor_device, pointer_serial, shape);
        return;
    }

    // Fallback: the XCursor theme, at the window's integer scale.
    int const buffer_scale = std::max(1, int(std::ceil(pointer_focus->surface_scale)));
    if (!cursor_theme && shm)
    {
        char const* theme = std::getenv("XCURSOR_THEME");
        char const* size  = std::getenv("XCURSOR_SIZE");
        int const   px    = size ? std::max(1, std::atoi(size)) : 24;
        cursor_theme      = wl_cursor_theme_load(theme, px * buffer_scale, shm);
    }
    if (!cursor_theme) return;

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
    wl_cursor* c = wl_cursor_theme_get_cursor(cursor_theme, names[0]);
    if (!c) c = wl_cursor_theme_get_cursor(cursor_theme, names[1]);
    if (!c || c->image_count == 0) return;

    wl_cursor_image* image  = c->images[0];
    wl_buffer*       buffer = wl_cursor_image_get_buffer(image);
    if (!buffer) return;
    if (!cursor_surface) cursor_surface = wl_compositor_create_surface(compositor);
    wl_surface_attach(cursor_surface, buffer, 0, 0);
    wl_surface_set_buffer_scale(cursor_surface, buffer_scale);
    wl_surface_damage(cursor_surface, 0, 0, INT32_MAX, INT32_MAX);
    wl_surface_commit(cursor_surface);
    wl_pointer_set_cursor(pointer,
                          pointer_serial,
                          cursor_surface,
                          std::int32_t(image->hotspot_x) / buffer_scale,
                          std::int32_t(image->hotspot_y) / buffer_scale);
}

wl_pointer_listener const pointer_listener{
    .enter =
        [](void*, wl_pointer*, std::uint32_t serial, wl_surface* s, wl_fixed_t x, wl_fixed_t y) {
            auto& c          = conn();
            c.pointer_serial = serial;
            c.pointer_focus  = c.find(s);
            if (!c.pointer_focus) return;
            c.apply_cursor();
            c.pointer_pos = c.pointer_focus->to_logical(x, y);
            if (c.pointer_focus->active && !c.modal)
                c.pointer_focus->listener.on_cursor(c.pointer_pos);
        },
    .leave =
        [](void*, wl_pointer*, std::uint32_t, wl_surface*) {
            auto&      c = conn();
            auto* const w = c.pointer_focus;
            c.pointer_focus = nullptr;
            if (w && w->active) w->listener.on_mouse_leave();
        },
    .motion =
        [](void*, wl_pointer*, std::uint32_t, wl_fixed_t x, wl_fixed_t y) {
            auto& c = conn();
            if (!c.pointer_focus) return;
            c.pointer_pos = c.pointer_focus->to_logical(x, y);
            if (c.pointer_focus->active && !c.modal)
                c.pointer_focus->listener.on_cursor(c.pointer_pos);
        },
    .button =
        [](void*,
           wl_pointer*,
           std::uint32_t serial,
           std::uint32_t time,
           std::uint32_t button,
           std::uint32_t state) {
            auto& c        = conn();
            c.input_serial = serial;
            auto* const w  = c.pointer_focus;
            if (!w || !w->active) return;
            // Behind a system dialog: only releases get through.
            if (c.modal && state == WL_POINTER_BUTTON_STATE_PRESSED) return;

            mouse_button btn;
            switch (button)
            {
            case BTN_LEFT:
                btn.kind = mouse_button_kind::left;
                break;
            case BTN_MIDDLE:
                btn.kind = mouse_button_kind::middle;
                break;
            case BTN_RIGHT:
                btn.kind = mouse_button_kind::right;
                break;
            default:
                return;
            }
            btn.down      = state == WL_POINTER_BUTTON_STATE_PRESSED;
            btn.modifiers = c.modifiers();
            btn.pos       = c.pointer_pos;

            // Multi-clicks: the same button, soon, at about the same place.
            if (btn.down)
            {
                auto& k          = c.clicks;
                bool const again = k.count > 0 && k.button == button && time - k.time <= 400 &&
                                   std::abs(btn.pos.x - k.pos.x) <= 4 &&
                                   std::abs(btn.pos.y - k.pos.y) <= 4;
                k.count  = again ? k.count + 1 : 1;
                k.button = button;
                k.time   = time;
                k.pos    = btn.pos;
            }
            btn.num_clicks = c.clicks.count;
            w->listener.on_mouse_button(btn);
        },
    .axis =
        [](void*, wl_pointer*, std::uint32_t, std::uint32_t axis, wl_fixed_t value) {
            auto& c = conn();
            if (axis > 1) return;
            c.axis.value[axis] += wl_fixed_to_double(value);
            c.axis.any = true;
        },
    .frame =
        [](void*, wl_pointer*) {
            auto& c = conn();
            if (!c.axis.any) return;
            auto const a = c.axis;
            c.axis       = {};
            auto* const w = c.pointer_focus;
            if (!w || !w->active || c.modal) return;

            // In wheel notches, like Win32: discrete steps when the device
            // has them; continuous (touchpad) scrolling in steps of 15 units.
            float steps[2];
            for (int i = 0; i < 2; ++i)
                steps[i] = a.has120[i]     ? float(a.value120[i]) / 120.0f
                           : a.has_disc[i] ? float(a.discrete[i])
                                           : float(a.value[i] / 15.0);
            // Wayland: positive = down / right; pure (as Win32): positive y = up.
            point const delta{steps[WL_POINTER_AXIS_HORIZONTAL_SCROLL],
                              -steps[WL_POINTER_AXIS_VERTICAL_SCROLL]};
            if (delta.x != 0 || delta.y != 0) w->listener.on_scroll(delta, c.pointer_pos);
        },
    .axis_source = [](void*, wl_pointer*, std::uint32_t) {},
    .axis_stop   = [](void*, wl_pointer*, std::uint32_t, std::uint32_t) {},
    .axis_discrete =
        [](void*, wl_pointer*, std::uint32_t axis, std::int32_t discrete) {
            auto& c = conn();
            if (axis > 1) return;
            c.axis.discrete[axis] += discrete;
            c.axis.has_disc[axis] = true;
            c.axis.any            = true;
        },
    .axis_value120 =
        [](void*, wl_pointer*, std::uint32_t axis, std::int32_t value120) {
            auto& c = conn();
            if (axis > 1) return;
            c.axis.value120[axis] += value120;
            c.axis.has120[axis] = true;
            c.axis.any          = true;
        },
    .axis_relative_direction = [](void*, wl_pointer*, std::uint32_t, std::uint32_t) {},
};

// ---------------------------------------------------------------------------- keyboard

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

// Delivers a key press / repeat / release to the focused window, and the
// text it types (if any, and not taken by a dead-key sequence).
void
key_event(connection& c, xkb_keycode_t code, key_action action)
{
    auto* const w = c.keyboard_focus;
    if (!w || !w->active || !c.key_state) return;
    if (c.modal && action != key_action::release) return; // behind a system dialog

    key_info k;
    k.key       = translate_key(c, code);
    k.action    = action;
    k.modifiers = c.modifiers();
    w->listener.on_key(k);
    if (action == key_action::release || c.keyboard_focus != w) return;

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
        if (c.keyboard_focus != w) return;
        if (cp >= 32 && cp != 127) w->listener.on_text(cp);
    }
}

void
load_compose_table(connection& c)
{
    c.compose_table =
        xkb_compose_table_new_from_locale(c.xkb, compose_locale(), XKB_COMPOSE_COMPILE_NO_FLAGS);
    if (c.compose_table)
        c.compose = xkb_compose_state_new(c.compose_table, XKB_COMPOSE_STATE_NO_FLAGS);
}

wl_keyboard_listener const keyboard_listener{
    .keymap =
        [](void*, wl_keyboard*, std::uint32_t format, std::int32_t fd, std::uint32_t size) {
            auto& c = conn();
            if (format != WL_KEYBOARD_KEYMAP_FORMAT_XKB_V1)
            {
                close(fd);
                return;
            }
            void* map = mmap(nullptr, size, PROT_READ, MAP_PRIVATE, fd, 0);
            close(fd);
            if (map == MAP_FAILED) return;
            xkb_keymap* keymap = xkb_keymap_new_from_string(c.xkb,
                                                            static_cast<char const*>(map),
                                                            XKB_KEYMAP_FORMAT_TEXT_V1,
                                                            XKB_KEYMAP_COMPILE_NO_FLAGS);
            munmap(map, size);
            if (!keymap) return;
            if (c.key_state) xkb_state_unref(c.key_state);
            if (c.keymap) xkb_keymap_unref(c.keymap);
            c.keymap    = keymap;
            c.key_state = xkb_state_new(keymap);
        },
    .enter =
        [](void*, wl_keyboard*, std::uint32_t serial, wl_surface* s, wl_array*) {
            auto& c          = conn();
            c.input_serial   = serial;
            c.keyboard_focus = c.find(s);
        },
    .leave =
        [](void*, wl_keyboard*, std::uint32_t serial, wl_surface*) {
            auto& c          = conn();
            c.keyboard_focus = nullptr;
            c.repeat_key     = 0;
            if (c.compose) xkb_compose_state_reset(c.compose);
        },
    .key =
        [](void*,
           wl_keyboard*,
           std::uint32_t serial,
           std::uint32_t,
           std::uint32_t key,
           std::uint32_t state) {
            auto& c               = conn();
            c.input_serial        = serial;
            xkb_keycode_t const k = key + 8; // evdev -> xkb
            if (state == WL_KEYBOARD_KEY_STATE_PRESSED)
            {
                if (c.keymap && c.repeat_rate > 0 && xkb_keymap_key_repeats(c.keymap, k))
                {
                    c.repeat_key = k;
                    c.repeat_at  = clock::now() + std::chrono::milliseconds(c.repeat_delay);
                }
                key_event(c, k, key_action::press);
            }
            else
            {
                if (c.repeat_key == k) c.repeat_key = 0;
                key_event(c, k, key_action::release);
            }
        },
    .modifiers =
        [](void*,
           wl_keyboard*,
           std::uint32_t,
           std::uint32_t depressed,
           std::uint32_t latched,
           std::uint32_t locked,
           std::uint32_t group) {
            auto& c = conn();
            if (c.key_state) xkb_state_update_mask(c.key_state, depressed, latched, locked, 0, 0, group);
        },
    .repeat_info =
        [](void*, wl_keyboard*, std::int32_t rate, std::int32_t delay) {
            auto& c        = conn();
            c.repeat_rate  = std::max(0, rate);
            c.repeat_delay = std::max(0, delay);
        },
};

// ---------------------------------------------------------------------------- text input (IME)

// Enables / disables the input method for the window that has text-input
// focus, following its text_input_wanted and caret.
void
sync_text_input(connection& c)
{
    if (!c.text_input) return;
    auto* const w    = c.text_input_focus;
    bool const  want = w && w->text_input_wanted;
    if (want)
    {
        float const f = user_scale_factor();
        zwp_text_input_v3_enable(c.text_input); // also resets the state below
        zwp_text_input_v3_set_content_type(c.text_input,
                                           ZWP_TEXT_INPUT_V3_CONTENT_HINT_NONE,
                                           ZWP_TEXT_INPUT_V3_CONTENT_PURPOSE_NORMAL);
        zwp_text_input_v3_set_cursor_rectangle(c.text_input,
                                               int(w->ime_area.left * f),
                                               int(w->ime_area.top * f),
                                               std::max(1, int(w->ime_area.width() * f)),
                                               std::max(1, int(w->ime_area.height() * f)));
        zwp_text_input_v3_commit(c.text_input);
    }
    else if (c.text_input_on)
    {
        zwp_text_input_v3_disable(c.text_input);
        zwp_text_input_v3_commit(c.text_input);
    }
    c.text_input_on = want;
}

void
end_preedit(connection& c, window_impl* w)
{
    if (!c.preedit_shown) return;
    c.preedit_shown = false;
    if (w && w->active) w->listener.on_composition({});
}

zwp_text_input_v3_listener const text_input_listener{
    .enter =
        [](void*, zwp_text_input_v3*, wl_surface* s) {
            auto& c            = conn();
            c.text_input_focus = c.find(s);
            sync_text_input(c);
        },
    .leave =
        [](void*, zwp_text_input_v3*, wl_surface*) {
            auto& c = conn();
            end_preedit(c, c.text_input_focus);
            c.text_input_focus = nullptr;
            sync_text_input(c);
        },
    .preedit_string =
        [](void*, zwp_text_input_v3*, char const* text, std::int32_t cursor_begin, std::int32_t) {
            auto& c                  = conn();
            c.pending_preedit        = text ? text : "";
            c.pending_preedit_cursor = cursor_begin;
        },
    .commit_string =
        [](void*, zwp_text_input_v3*, char const* text) {
            conn().pending_commit = text ? text : "";
        },
    .delete_surrounding_text = [](void*, zwp_text_input_v3*, std::uint32_t, std::uint32_t) {},
    .done =
        [](void*, zwp_text_input_v3*, std::uint32_t) {
            auto&      c       = conn();
            auto const commit  = std::exchange(c.pending_commit, {});
            auto const preedit = std::exchange(c.pending_preedit, {});
            int const  cursor  = std::exchange(c.pending_preedit_cursor, 0);
            auto* const w      = c.text_input_focus;
            if (!w || !w->active || c.modal) return;

            if (!commit.empty())
            {
                end_preedit(c, w); // the preedit is replaced by the text
                for (char32_t cp : decode_utf8(commit))
                {
                    if (c.text_input_focus != w) return;
                    if (cp >= 32) w->listener.on_text(cp);
                }
            }
            if (!preedit.empty())
            {
                composition_info info;
                info.text = preedit;
                info.cursor =
                    cursor < 0 ? preedit.size() : std::min(std::size_t(cursor), preedit.size());
                c.preedit_shown = true;
                w->listener.on_composition(info);
            }
            else
                end_preedit(c, w);
        },
};

// ---------------------------------------------------------------------------- clipboard

wl_data_offer_listener const offer_listener{
    .offer =
        [](void*, wl_data_offer* offer, char const* mime) {
            auto& c = conn();
            if (auto it = c.offers.find(offer); it != c.offers.end()) it->second.emplace_back(mime);
        },
    .source_actions = [](void*, wl_data_offer*, std::uint32_t) {},
    .action         = [](void*, wl_data_offer*, std::uint32_t) {},
};

void
destroy_offer(connection& c, wl_data_offer* offer)
{
    if (!offer) return;
    c.offers.erase(offer);
    wl_data_offer_destroy(offer);
}

wl_data_device_listener const data_device_listener{
    .data_offer =
        [](void*, wl_data_device*, wl_data_offer* offer) {
            conn().offers[offer]; // its mime types follow
            wl_data_offer_add_listener(offer, &offer_listener, nullptr);
        },
    .enter =
        [](void*, wl_data_device*, std::uint32_t, wl_surface*, wl_fixed_t, wl_fixed_t, wl_data_offer* o) {
            auto& c = conn(); // drag and drop: not supported, the offer is only released
            if (c.dnd_offer != o) destroy_offer(c, c.dnd_offer);
            c.dnd_offer = o;
        },
    .leave =
        [](void*, wl_data_device*) {
            auto& c = conn();
            destroy_offer(c, std::exchange(c.dnd_offer, nullptr));
        },
    .motion = [](void*, wl_data_device*, std::uint32_t, wl_fixed_t, wl_fixed_t) {},
    .drop =
        [](void*, wl_data_device*) {
            auto& c = conn();
            destroy_offer(c, std::exchange(c.dnd_offer, nullptr));
        },
    .selection =
        [](void*, wl_data_device*, wl_data_offer* offer) {
            auto& c = conn();
            if (c.selection != offer) destroy_offer(c, c.selection);
            c.selection = offer;
        },
};

constexpr char const* text_mimes[] = {"text/plain;charset=utf-8", "UTF8_STRING", "text/plain"};

wl_data_source_listener const source_listener{
    .target = [](void*, wl_data_source*, char const*) {},
    .send =
        [](void*, wl_data_source* source, char const*, std::int32_t fd) {
            auto& c = conn();
            if (source == c.own_source) write_all(fd, c.own_text);
            close(fd);
        },
    .cancelled =
        [](void*, wl_data_source* source) {
            auto& c = conn();
            if (source == c.own_source)
            {
                c.own_source = nullptr;
                c.own_text.clear();
            }
            wl_data_source_destroy(source);
        },
    .dnd_drop_performed = [](void*, wl_data_source*) {},
    .dnd_finished       = [](void*, wl_data_source*) {},
    .action             = [](void*, wl_data_source*, std::uint32_t) {},
};

// ---------------------------------------------------------------------------- seat

void
connection::set_seat_capabilities(std::uint32_t caps)
{
    bool const has_pointer = caps & WL_SEAT_CAPABILITY_POINTER;
    if (has_pointer && !pointer)
    {
        pointer = wl_seat_get_pointer(seat);
        wl_pointer_add_listener(pointer, &pointer_listener, nullptr);
        if (cursor_shapes)
            cursor_device = wp_cursor_shape_manager_v1_get_pointer(cursor_shapes, pointer);
    }
    else if (!has_pointer && pointer)
    {
        if (cursor_device) wp_cursor_shape_device_v1_destroy(cursor_device);
        cursor_device = nullptr;
        wl_pointer_release(pointer);
        pointer       = nullptr;
        pointer_focus = nullptr;
    }

    bool const has_keyboard = caps & WL_SEAT_CAPABILITY_KEYBOARD;
    if (has_keyboard && !keyboard)
    {
        keyboard = wl_seat_get_keyboard(seat);
        wl_keyboard_add_listener(keyboard, &keyboard_listener, nullptr);
    }
    else if (!has_keyboard && keyboard)
    {
        wl_keyboard_release(keyboard);
        keyboard       = nullptr;
        keyboard_focus = nullptr;
        repeat_key     = 0;
    }
}

wl_seat_listener const seat_listener{
    .capabilities =
        [](void*, wl_seat*, std::uint32_t caps) { conn().set_seat_capabilities(caps); },
    .name = [](void*, wl_seat*, char const*) {},
};

// ---------------------------------------------------------------------------- registry

wl_registry_listener const registry_listener{
    .global =
        [](void*, wl_registry* r, std::uint32_t name, char const* iface, std::uint32_t version) {
            auto&      c    = conn();
            auto const is   = [&](wl_interface const& i) { return std::strcmp(iface, i.name) == 0; };
            auto const bind = [&](wl_interface const& i, std::uint32_t max) {
                return wl_registry_bind(r, name, &i, std::min(version, max));
            };

            if (is(wl_compositor_interface))
            {
                c.compositor_version = std::min(version, 6u);
                c.compositor = static_cast<wl_compositor*>(bind(wl_compositor_interface, 6));
            }
            else if (is(wl_shm_interface))
                c.shm = static_cast<wl_shm*>(bind(wl_shm_interface, 1));
            else if (is(xdg_wm_base_interface))
            {
                c.wm_base = static_cast<xdg_wm_base*>(bind(xdg_wm_base_interface, 5));
                xdg_wm_base_add_listener(c.wm_base, &wm_base_listener, nullptr);
            }
            else if (is(wp_viewporter_interface))
                c.viewporter = static_cast<wp_viewporter*>(bind(wp_viewporter_interface, 1));
            else if (is(wp_fractional_scale_manager_v1_interface))
                c.fractional = static_cast<wp_fractional_scale_manager_v1*>(
                    bind(wp_fractional_scale_manager_v1_interface, 1));
            else if (is(zxdg_decoration_manager_v1_interface))
                c.decorations = static_cast<zxdg_decoration_manager_v1*>(
                    bind(zxdg_decoration_manager_v1_interface, 1));
            else if (is(wp_cursor_shape_manager_v1_interface))
                c.cursor_shapes = static_cast<wp_cursor_shape_manager_v1*>(
                    bind(wp_cursor_shape_manager_v1_interface, 1));
            else if (is(zwp_text_input_manager_v3_interface))
                c.text_inputs = static_cast<zwp_text_input_manager_v3*>(
                    bind(zwp_text_input_manager_v3_interface, 1));
            else if (is(wl_data_device_manager_interface))
                c.data_devices =
                    static_cast<wl_data_device_manager*>(bind(wl_data_device_manager_interface, 3));
            else if (is(zxdg_exporter_v2_interface))
                c.exporter =
                    static_cast<zxdg_exporter_v2*>(bind(zxdg_exporter_v2_interface, 1));
            else if (is(wl_seat_interface) && !c.seat) // the first seat only
            {
                c.seat = static_cast<wl_seat*>(bind(wl_seat_interface, 8));
                wl_seat_add_listener(c.seat, &seat_listener, nullptr);
            }
        },
    .global_remove = [](void*, wl_registry*, std::uint32_t) {},
};

connection* the_connection = nullptr;

// First use (UI thread, from init_event_loop or the first window): connects,
// then gets the globals (1st roundtrip) and the seat's capabilities (2nd).
// Listeners run during the roundtrips and use conn(), so it is set first.
void
connect()
{
    auto* c    = new connection; // lives until exit: windows may outlive any owner
    c->display = wl_display_connect(nullptr);
    if (!c->display)
    {
        delete c;
        throw std::runtime_error("pure: cannot connect to the Wayland display "
                                 "(is WAYLAND_DISPLAY set?)");
    }
    the_connection = c;
    c->xkb         = xkb_context_new(XKB_CONTEXT_NO_FLAGS);
    c->registry    = wl_display_get_registry(c->display);
    wl_registry_add_listener(c->registry, &registry_listener, nullptr);

    wl_display_roundtrip(c->display);
    if (!c->compositor || !c->wm_base)
        throw std::runtime_error("pure: the Wayland compositor lacks wl_compositor or "
                                 "xdg_wm_base");
    if (c->xkb) load_compose_table(*c);
    if (c->seat && c->text_inputs)
    {
        c->text_input = zwp_text_input_manager_v3_get_text_input(c->text_inputs, c->seat);
        zwp_text_input_v3_add_listener(c->text_input, &text_input_listener, nullptr);
    }
    if (c->seat && c->data_devices)
    {
        c->data_device = wl_data_device_manager_get_data_device(c->data_devices, c->seat);
        wl_data_device_add_listener(c->data_device, &data_device_listener, nullptr);
    }
    wl_display_roundtrip(c->display);
}

connection&
conn()
{
    if (!the_connection) connect();
    return *the_connection;
}

// Paints the windows that asked for it (UI thread, from the loop).
void
paint_dirty_windows(connection& c)
{
    auto const snapshot = c.windows; // painting may create or destroy windows
    for (auto* w : snapshot)
    {
        if (!c.alive(w) || !w->active || !w->configured || !w->dirty) continue;
        w->dirty = false;
        w->listener.on_paint();
    }
}

bool
any_dirty(connection const& c)
{
    return std::any_of(c.windows.begin(), c.windows.end(), [](window_impl const* w) {
        return w->active && w->configured && w->dirty;
    });
}

// Redraw timers and key repeat.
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

    if (c.repeat_key && c.repeat_rate > 0 && c.repeat_at <= now)
    {
        c.repeat_at = now + std::chrono::milliseconds(std::max(1, 1000 / c.repeat_rate));
        key_event(c, c.repeat_key, key_action::repeat);
    }
}

// Milliseconds until the next timer (-1 = none).
int
next_timeout(connection const& c)
{
    std::optional<clock::time_point> next;
    auto const take = [&](clock::time_point t) {
        if (!next || t < *next) next = t;
    };
    for (auto const* w : c.windows)
        if (w->redraw_at) take(*w->redraw_at);
    if (c.repeat_key && c.repeat_rate > 0) take(c.repeat_at);
    if (!next) return -1;

    auto const ms = std::chrono::ceil<std::chrono::milliseconds>(*next - clock::now()).count();
    return int(std::clamp<long long>(ms, 0, 60'000));
}
} // namespace

// ---------------------------------------------------------------------------- window

native_window::impl::~impl()
{
    if (!surface) return; // the connection failed
    auto& c = conn();
    std::erase(c.windows, this);
    if (c.pointer_focus == this) c.pointer_focus = nullptr;
    if (c.keyboard_focus == this)
    {
        c.keyboard_focus = nullptr;
        c.repeat_key     = 0;
    }
    if (c.text_input_focus == this)
    {
        c.text_input_focus = nullptr;
        c.preedit_shown    = false;
        sync_text_input(c);
    }

    if (exported) zxdg_exported_v2_destroy(exported);
    if (decoration) zxdg_toplevel_decoration_v1_destroy(decoration);
    if (toplevel) xdg_toplevel_destroy(toplevel);
    if (xdg) xdg_surface_destroy(xdg);
    if (fractional) wp_fractional_scale_v1_destroy(fractional);
    if (viewport) wp_viewport_destroy(viewport);
    if (surface) wl_surface_destroy(surface);
    wl_display_flush(c.display);
}

void
native_window::impl::set_size(int w, int h)
{
    w = std::max(1, w);
    h = std::max(1, h);
    if (w == width && h == height) return;
    width  = w;
    height = h;
    if (viewport) wp_viewport_set_destination(viewport, width, height);
    if (active) listener.on_resize(physical());
}

void
native_window::impl::set_scale(float s)
{
    if (s <= 0.0f || s == surface_scale) return;
    surface_scale = s;
    if (!viewport) wl_surface_set_buffer_scale(surface, int(s)); // integer scales only
    if (active)
    {
        listener.on_scale(scale());
        listener.on_resize(physical());
    }
    dirty = true;
    if (conn().pointer_focus == this) conn().apply_cursor(); // the XCursor size follows
}

void
native_window::impl::update_text_input()
{
    auto& c = conn();
    if (c.text_input_focus == this) sync_text_input(c);
}

native_window::native_window(window_options const& options, window_listener& listener)
    : _impl{std::make_unique<impl>(listener)}
{
    auto& c  = conn();
    auto& w  = *_impl;
    float const f = user_scale_factor();
    w.width  = std::max(1, int(std::lround(options.size.width * f)));
    w.height = std::max(1, int(std::lround(options.size.height * f)));

    w.surface = wl_compositor_create_surface(c.compositor);
    wl_surface_add_listener(w.surface, &surface_listener, &w);
    if (c.fractional && c.viewporter)
    {
        w.viewport   = wp_viewporter_get_viewport(c.viewporter, w.surface);
        w.fractional = wp_fractional_scale_manager_v1_get_fractional_scale(c.fractional, w.surface);
        wp_fractional_scale_v1_add_listener(w.fractional, &fractional_listener, &w);
        wp_viewport_set_destination(w.viewport, w.width, w.height);
    }

    w.xdg = xdg_wm_base_get_xdg_surface(c.wm_base, w.surface);
    xdg_surface_add_listener(w.xdg, &xdg_surface_listener, &w);
    w.toplevel = xdg_surface_get_toplevel(w.xdg);
    xdg_toplevel_add_listener(w.toplevel, &toplevel_listener, &w);
    xdg_toplevel_set_title(w.toplevel, std::string{options.title}.c_str());
    xdg_toplevel_set_app_id(w.toplevel, program_invocation_short_name);
    if (!options.resizable)
    {
        xdg_toplevel_set_min_size(w.toplevel, w.width, w.height);
        xdg_toplevel_set_max_size(w.toplevel, w.width, w.height);
    }
    // Title bar and borders by the compositor. Without xdg-decoration (e.g.
    // GNOME) the window has none.
    if (c.decorations)
    {
        w.decoration = zxdg_decoration_manager_v1_get_toplevel_decoration(c.decorations, w.toplevel);
        zxdg_toplevel_decoration_v1_add_listener(w.decoration, &decoration_listener, &w);
        zxdg_toplevel_decoration_v1_set_mode(w.decoration,
                                             ZXDG_TOPLEVEL_DECORATION_V1_MODE_SERVER_SIDE);
    }
    c.windows.push_back(&w);

    // The first configure gives the size; nothing may be drawn before it.
    wl_surface_commit(w.surface);
    while (!w.configured)
        if (wl_display_dispatch(c.display) < 0)
            throw std::runtime_error("pure: lost the Wayland connection");
}

native_window::~native_window() = default;

native_window_handle
native_window::handle() const
{
    return {native_platform::wayland, conn().display, reinterpret_cast<std::uintptr_t>(_impl->surface)};
}

extent
native_window::size() const
{
    return _impl->physical();
}

float
native_window::scale() const
{
    return _impl->scale();
}

void
native_window::show()
{
    // Mapped by the first buffer (the first paint).
    _impl->active = true;
    _impl->dirty  = true;
}

void
native_window::title(std::string_view title)
{
    xdg_toplevel_set_title(_impl->toplevel, std::string{title}.c_str());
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
    _impl->update_text_input();
}

void
native_window::text_input_area(rect const& area)
{
    if (area == _impl->ime_area) return;
    _impl->ime_area = area;
    if (_impl->text_input_wanted) _impl->update_text_input();
}

void
native_window::cursor(cursor_type type)
{
    if (type == _impl->cursor_shape) return;
    _impl->cursor_shape = type;
    auto& c = conn();
    if (c.pointer_focus == _impl.get()) c.apply_cursor(); // now, not at the next motion
}

int
keyboard_modifiers()
{
    return conn().modifiers();
}

std::string
clipboard_text()
{
    auto& c = conn();
    if (c.own_source) return c.own_text; // reading our own offer would wait on ourselves
    if (!c.selection) return {};

    auto const it = c.offers.find(c.selection);
    if (it == c.offers.end()) return {};
    char const* mime = nullptr;
    for (char const* m : text_mimes)
        if (std::find(it->second.begin(), it->second.end(), m) != it->second.end())
        {
            mime = m;
            break;
        }
    if (!mime) return {};

    int fds[2];
    if (pipe2(fds, O_CLOEXEC) != 0) return {};
    wl_data_offer_receive(c.selection, mime, fds[1]);
    close(fds[1]);
    wl_display_flush(c.display);

    // The source client writes, then closes its end. Give up if it stalls.
    std::string text;
    char        buf[4096];
    for (;;)
    {
        pollfd p{fds[0], POLLIN, 0};
        if (poll(&p, 1, 1000) <= 0) break;
        ssize_t const n = read(fds[0], buf, sizeof(buf));
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) break;
        text.append(buf, std::size_t(n));
    }
    close(fds[0]);

    // Windows line endings from some sources.
    std::erase(text, '\r');
    return text;
}

void
set_clipboard_text(std::string_view utf8)
{
    auto& c = conn();
    if (!c.data_devices || !c.data_device) return;

    wl_data_source* source = wl_data_device_manager_create_data_source(c.data_devices);
    wl_data_source_add_listener(source, &source_listener, nullptr);
    for (char const* m : text_mimes) wl_data_source_offer(source, m);

    if (c.own_source) wl_data_source_destroy(c.own_source); // replaced: no cancel will come
    c.own_source = source;
    c.own_text   = utf8;
    wl_data_device_set_selection(c.data_device, source, c.input_serial);
    wl_display_flush(c.display);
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

        while (wl_display_prepare_read(c.display) != 0) wl_display_dispatch_pending(c.display);
        int timeout = any_dirty(c) ? 0 : next_timeout(c);
        // A dialog's end comes with a wake-up; this is in case it cannot.
        if (done && (timeout < 0 || timeout > 100)) timeout = 100;

        short const out = wl_display_flush(c.display) < 0 && errno == EAGAIN ? POLLOUT : 0;
        int         wake_fd;
        {
            std::lock_guard lock{c.wake_mutex};
            wake_fd = c.wake_fd;
        }
        pollfd fds[2] = {{wl_display_get_fd(c.display), short(POLLIN | out), 0},
                         {wake_fd, POLLIN, 0}};
        int const ready = poll(fds, wake_fd >= 0 ? 2 : 1, timeout);

        if (ready > 0 && (fds[0].revents & POLLIN))
        {
            if (wl_display_read_events(c.display) < 0)
            {
                std::fprintf(stderr, "pure: lost the Wayland connection\n");
                return 1;
            }
        }
        else
            wl_display_cancel_read(c.display);

        if (wl_display_dispatch_pending(c.display) < 0 || (fds[0].revents & (POLLERR | POLLHUP)))
        {
            std::fprintf(stderr, "pure: lost the Wayland connection\n");
            return 1;
        }

        if (ready > 0 && wake_fd >= 0 && (fds[1].revents & POLLIN))
        {
            std::uint64_t n;
            (void)read(wake_fd, &n, sizeof(n));
            c.posted.run();
        }

        fire_timers(c);
    }
    return 0;
}

zxdg_exported_v2_listener const exported_listener{
    .handle =
        [](void* data, zxdg_exported_v2*, char const* handle) {
            static_cast<window_impl*>(data)->exported_handle = handle;
        },
};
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
    auto&           c = conn();
    std::lock_guard lock{c.wake_mutex};
    if (c.wake_fd >= 0)
    {
        std::uint64_t const one = 1;
        (void)write(c.wake_fd, &one, sizeof(one));
    }
}

// xdg-foreign: the compositor gives the window a name that another client
// (the portal) can use to put its dialog on top of it.
std::string
acquire_parent_handle(std::uintptr_t owner)
{
    auto&       c = conn();
    auto* const w = c.find(reinterpret_cast<wl_surface*>(owner));
    if (!w || !c.exporter) return {};
    if (!w->exported)
    {
        w->exported = zxdg_exporter_v2_export_toplevel(c.exporter, w->surface);
        zxdg_exported_v2_add_listener(w->exported, &exported_listener, w);
        wl_display_roundtrip(c.display); // the name comes as an event
    }
    ++w->export_refs;
    return w->exported_handle.empty() ? std::string{} : "wayland:" + w->exported_handle;
}

void
release_parent_handle(std::uintptr_t owner)
{
    auto&       c = conn();
    auto* const w = c.find(reinterpret_cast<wl_surface*>(owner));
    if (!w || !w->exported || --w->export_refs > 0) return;
    zxdg_exported_v2_destroy(w->exported);
    w->exported = nullptr;
    w->exported_handle.clear();
}

void
stop_event_loop()
{
    running = false;
    auto&           c = conn();
    std::lock_guard lock{c.wake_mutex};
    if (c.wake_fd >= 0)
    {
        std::uint64_t const one = 1;
        (void)write(c.wake_fd, &one, sizeof(one)); // in case the loop is waiting
    }
}

void
init_event_loop()
{
    auto&           c = conn(); // fails here, early, without a Wayland session
    std::lock_guard lock{c.wake_mutex};
    if (c.wake_fd >= 0) return;
    c.wake_fd = eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK);
    if (c.wake_fd < 0) throw std::runtime_error("pure: eventfd failed");
}

void
shutdown_event_loop()
{
    auto&           c = conn();
    std::lock_guard lock{c.wake_mutex};
    if (c.wake_fd >= 0) close(c.wake_fd);
    c.wake_fd = -1;
    c.posted.clear();
}

void
post(std::function<void()> fn)
{
    auto&           c = conn();
    std::lock_guard lock{c.wake_mutex}; // keeps the eventfd open while posting
    if (c.wake_fd < 0) return;          // no event loop (yet / anymore): dropped
    if (c.posted.push(std::move(fn)))
    {
        std::uint64_t const one = 1;
        (void)write(c.wake_fd, &one, sizeof(one));
    }
}
} // namespace pure::host
