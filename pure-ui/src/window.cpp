#include <pure/ui/window.hpp>

#include "app_impl.hpp"

#include <pure/ui/canvas.hpp>
#include <pure/gfx/render_surface.hpp>
#include <pure/host/native_window.hpp>

#include <algorithm>
#include <chrono>
#include <optional>
#include <vector>
#include <utility>

namespace pure
{
namespace
{
frame_info current; // the frame being drawn (UI thread)

double
seconds_now()
{
    using clock             = std::chrono::steady_clock;
    static auto const start = clock::now();
    return std::chrono::duration<double>(clock::now() - start).count();
}
} // namespace

frame_info const&
current_frame()
{
    return current;
}

// The window is the elements' view: it owns the root context, keeps the
// layout up to date and routes OS input into the element tree.
struct window::impl : host::window_listener, view
{
    impl(app& a, std::string_view title, extent size)
        : owner{a}, native{{title, size}, *this},
          surface{app_access::get(a).device(), native.handle(), native.size(), native.scale()}
    {
        native.show();
    }

    // ------------------------------------------------------------------ helpers

    rect logical_bounds() const
    {
        auto const  px = native.size();
        float const s  = native.scale();
        return {0.0f, 0.0f, px.width / s, px.height / s};
    }

    context root_context(canvas& cnv) { return {*this, cnv, content.get(), logical_bounds()}; }

    void ensure_layout(context const& ctx)
    {
        if (!layout_dirty) return;
        content->layout(ctx);
        layout_dirty = false;
    }

    // Runs f(ctx) on the root element with an up-to-date layout.
    // The root stays alive for the whole event, even if a handler replaces it.
    template <typename F>
    void dispatch(F&& f)
    {
        if (!content) return;
        element_ptr const root = content;
        auto              ctx  = root_context(surface.get_canvas());
        ensure_layout(ctx);
        f(ctx, *root);
    }

    // ------------------------------------------------------------------ view

    using view::refresh;
    void refresh() override { redraw(); }
    void relayout() override
    {
        layout_dirty = true;
        redraw();
    }
    void request_frame() override
    {
        frame_requested = true;
        redraw();
    }
    void refresh_after(double seconds) override
    {
        native.request_redraw_after(std::max(1, int(seconds * 1000.0 + 0.5)));
    }
    void           text_input(bool enable) override { native.enable_text_input(enable); }
    void           text_input_area(rect const& caret) override { native.text_input_area(caret); }
    void           cursor(cursor_type type) override { native.cursor(type); }
    rect           bounds() const override { return logical_bounds(); }
    std::uintptr_t native_handle() const override { return native.handle().window; }

    bool focus(element const& e) override
    {
        bool found  = false;
        auto try_in = [&](context const& ctx, element& root) { found = root.focus_to(ctx, e); };
        if (auto p = top_interactive(); p && p->kind == popup_kind::modal)
            dispatch_popup(*p, try_in); // a dialog: only inside it
        else
            dispatch(try_in);
        if (found) redraw();
        return found;
    }

    void clear_focus() override
    {
        dispatch([&](context const& ctx, element& root) { root.end_focus(ctx); });
    }
    // ------------------------------------------------------------------ popups

    struct popup
    {
        element_ptr e;
        rect        bounds;
        popup_kind  kind;
        bool        interactive() const { return kind != popup_kind::passive; }
    };

    void open_popup(element_ptr e, rect const& b, popup_kind kind) override
    {
        if (!e) return;
        close_popup(*e);
        rect const w = logical_bounds();
        rect       r = b;
        if (kind == popup_kind::modal) // centered; height 0: as tall as it needs
        {
            float       h  = b.height();
            float const wd = std::min(b.width(), w.width());
            if (h <= 0) h = e->limits(basic_context{*this, surface.get_canvas()}).min.y;
            h = std::min(h, w.height());
            r = {(w.width() - wd) / 2,
                 (w.height() - h) / 2,
                 (w.width() + wd) / 2,
                 (w.height() + h) / 2};
        }
        // keep it inside the window
        if (r.right > w.right) r = r.move({w.right - r.right, 0});
        if (r.bottom > w.bottom) r = r.move({0, w.bottom - r.bottom});
        if (r.left < w.left) r = r.move({w.left - r.left, 0});
        if (r.top < w.top) r = r.move({0, w.top - r.top});
        if (kind != popup_kind::passive) close_popups(popup_kind::passive);
        popups.push_back({e, r, kind});
        context ctx{*this, surface.get_canvas(), e.get(), r};
        e->layout(ctx);
        if (kind == popup_kind::modal) // the content loses the mouse; focus starts inside
        {
            dispatch([&](context const& cctx, element& root) {
                root.cursor(cctx, cursor_pos, cursor_tracking::leaving);
            });
            e->focus_step(ctx, false);
        }
        redraw();
    }

    void close_popup(element const& e) override
    {
        auto const n = popups.size();
        std::erase_if(popups, [&](popup const& p) { return p.e.get() == &e; });
        if (popups.size() != n) redraw();
    }

    void close_popups(popup_kind kind)
    {
        auto const n = popups.size();
        std::erase_if(popups, [&](popup const& p) { return p.kind == kind; });
        if (popups.size() != n) redraw();
    }

    bool any_of_kind(popup_kind kind) const
    {
        return std::any_of(
            popups.begin(), popups.end(), [&](popup const& p) { return p.kind == kind; });
    }

    // the topmost interactive popup under p (a copy: handlers may close it)
    std::optional<popup> popup_at(point p) const
    {
        for (auto it = popups.rbegin(); it != popups.rend(); ++it)
            if (it->interactive() && it->bounds.includes(p)) return *it;
        return std::nullopt;
    }

    std::optional<popup> find_popup(element_ptr const& e) const
    {
        for (auto const& p : popups)
            if (p.e == e) return p;
        return std::nullopt;
    }

    std::optional<popup> top_interactive() const
    {
        for (auto it = popups.rbegin(); it != popups.rend(); ++it)
            if (it->interactive()) return *it;
        return std::nullopt;
    }

    template <typename F>
    void dispatch_popup(popup const& p, F&& f)
    {
        element_ptr const keep = p.e;
        context           ctx{*this, surface.get_canvas(), keep.get(), p.bounds};
        f(ctx, *keep);
    }
    // While painting, requests are only noted: on_paint decides how to
    // schedule the next frame (it must not spin while nothing can be shown).
    void redraw()
    {
        if (painting)
            redraw_requested = true;
        else
            native.request_redraw();
    }

    // ------------------------------------------------------------------ window_listener

    void on_resize(extent size_px) override
    {
        popups.clear(); // their places no longer fit
        surface.resize(size_px);
        layout_dirty = true;
        native.request_redraw();
    }

    void on_scale(float scale) override
    {
        surface.scale(scale);
        layout_dirty = true;
        native.request_redraw();
    }

    void on_paint() override
    {
        painting         = true;
        frame_requested  = false;
        redraw_requested = false;

        double const now = seconds_now();
        frame.delta      = frame.index == 0 ? 0.0 : std::min(now - last_frame_time, 0.25);
        frame.time       = now;
        last_frame_time  = now;
        current          = frame;

        if (frame_handler && frame_handler(frame)) frame_requested = true;
        redraw_requested = false; // what the handler changed is drawn now

        bool const presented = surface.draw_frame(colors::white, [this](canvas& cnv) {
            if (!content) return;
            auto ctx = root_context(cnv);
            ensure_layout(ctx);
            content->draw(ctx);
            auto const shown = popups; // drawing may open or close some
            for (auto const& p : shown)
            {
                if (p.kind == popup_kind::modal) // dim what it blocks
                {
                    cnv.fill_color(rgba(0, 0, 0, 110));
                    cnv.fill_rect(logical_bounds());
                }
                context pctx{*this, cnv, p.e.get(), p.bounds};
                p.e->draw(pctx);
            }
        });
        ++frame.index;
        painting = false;

        // Next frame: right away (vsync paces it: presenting blocks while the
        // display is behind), or, when nothing could be shown (minimized),
        // retry later instead of spinning.
        if (frame_requested || redraw_requested)
        {
            if (presented)
                native.request_redraw();
            else
                native.request_redraw_after(100);
        }
    }

    void on_close() override
    {
        if (close_handler)
            close_handler();
        else
            owner.stop();
    }

    void on_mouse_button(mouse_button const& btn) override
    {
        dragging    = btn.down;
        drag_button = btn;
        if (btn.down)
        {
            close_popups(popup_kind::passive);
            press_popup.reset();
            if (auto p = popup_at(btn.pos))
            {
                press_popup = p->e;
                dispatch_popup(*p, [&](context const& ctx, element& e) { e.click(ctx, btn); });
                return;
            }
            if (any_of_kind(popup_kind::menu)) // a click outside closes menus and does nothing else
            {
                close_popups(popup_kind::menu);
                swallow_release = true;
                return;
            }
            if (any_of_kind(popup_kind::modal)) // blocked
            {
                swallow_release = true;
                return;
            }
        }
        else
        {
            if (swallow_release)
            {
                swallow_release = false;
                return;
            }
            if (auto target = press_popup.lock())
            {
                press_popup.reset();
                if (auto p = find_popup(target))
                    dispatch_popup(*p, [&](context const& ctx, element& e) { e.click(ctx, btn); });
                return;
            }
        }
        dispatch([&](context const& ctx, element& root) { root.click(ctx, btn); });
    }

    void on_cursor(point p) override
    {
        cursor_pos = p;
        if (dragging)
        {
            if (swallow_release) return;
            if (auto target = press_popup.lock())
            {
                if (auto pp = find_popup(target))
                {
                    auto btn = drag_button;
                    btn.pos  = p;
                    dispatch_popup(*pp, [&](context const& ctx, element& e) { e.drag(ctx, btn); });
                }
                return;
            }
        }
        else
        {
            // hover goes to the popup under the mouse, or to the content
            auto const over = popup_at(p);
            auto const prev = hover_popup.lock();
            if (prev && (!over || over->e != prev))
                if (auto pp = find_popup(prev))
                    dispatch_popup(*pp, [&](context const& ctx, element& e) {
                        e.cursor(ctx, p, cursor_tracking::leaving);
                    });
            hover_popup.reset();
            if (over)
            {
                if (!prev) // leaving the content
                    dispatch([&](context const& ctx, element& root) {
                        root.cursor(ctx, p, cursor_tracking::leaving);
                    });
                hover_popup = over->e;
                dispatch_popup(*over, [&](context const& ctx, element& e) {
                    e.cursor(ctx,
                             p,
                             prev == over->e ? cursor_tracking::hovering
                                             : cursor_tracking::entering);
                });
                return;
            }
        }
        if (any_of_kind(popup_kind::modal)) return; // the content is blocked
        dispatch([&](context const& ctx, element& root) {
            if (dragging)
            {
                auto btn = drag_button;
                btn.pos  = p;
                root.drag(ctx, btn);
            }
            else
            {
                root.cursor(ctx, p, cursor_tracking::hovering);
            }
        });
    }

    void on_mouse_leave() override
    {
        close_popups(popup_kind::passive);
        dispatch([&](context const& ctx, element& root) {
            root.cursor(ctx, cursor_pos, cursor_tracking::leaving);
        });
    }

    void on_scroll(point delta, point p) override
    {
        close_popups(popup_kind::passive);
        if (auto pp = popup_at(p))
        {
            dispatch_popup(*pp, [&](context const& ctx, element& e) { e.scroll(ctx, delta, p); });
            return;
        }
        close_popups(popup_kind::menu);
        if (any_of_kind(popup_kind::modal)) return;
        dispatch([&](context const& ctx, element& root) { root.scroll(ctx, delta, p); });
    }

    void on_key(key_info const& k) override
    {
        close_popups(popup_kind::passive);
        if (auto p = top_interactive()) // menus and dialogs own the keyboard while open
        {
            bool handled = false;
            dispatch_popup(*p, [&](context const& ctx, element& e) { handled = e.key(ctx, k); });
            if (handled || k.action == key_action::release) return;
            if (p->kind == popup_kind::menu && k.key == key_code::escape)
                close_popup(*p->e);
            else if (p->kind == popup_kind::modal &&
                     k.key == key_code::tab) // Tab within the dialog
            {
                bool const back = (k.modifiers & mod_shift) != 0;
                dispatch_popup(*p, [&](context const& ctx, element& e) {
                    if (!e.focus_step(ctx, back)) e.focus_step(ctx, back);
                });
            }
            return;
        }
        close_popups(popup_kind::passive);
        bool handled = false;
        dispatch([&](context const& ctx, element& root) { handled = root.key(ctx, k); });
        if (!handled && key_handler) handled = key_handler(k);

        // Tab / Shift+Tab: next / previous focusable element (wrapping around)
        if (!handled && k.key == key_code::tab && k.action != key_action::release)
        {
            bool const back = (k.modifiers & mod_shift) != 0;
            dispatch([&](context const& ctx, element& root) {
                if (!root.focus_step(ctx, back)) root.focus_step(ctx, back);
            });
        }
    }

    // Text goes where the keys go: a dialog's text box, not a menu, else the content.
    template <typename F>
    void dispatch_text(F&& f)
    {
        if (auto p = top_interactive())
        {
            if (p->kind == popup_kind::modal) dispatch_popup(*p, f);
            return;
        }
        dispatch(f);
    }

    void on_text(char32_t codepoint) override
    {
        dispatch_text([&](context const& ctx, element& e) { e.text(ctx, {codepoint, 0}); });
    }

    void on_composition(composition_info const& info) override
    {
        dispatch_text([&](context const& ctx, element& e) { e.composition(ctx, info); });
    }

    // ------------------------------------------------------------------ state

    app&                                 owner;
    host::native_window                  native;
    gfx::render_surface                  surface;
    element_ptr                          content;
    std::function<void()>                close_handler;
    std::function<bool(key_info const&)> key_handler;

    std::function<bool(frame_info const&)> frame_handler;
    frame_info                             frame;
    double                                 last_frame_time  = 0.0;
    bool                                   painting         = false;
    bool                                   frame_requested  = false;
    bool                                   redraw_requested = false;

    bool         layout_dirty = true;
    bool         dragging     = false;
    mouse_button drag_button;
    point        cursor_pos;

    std::vector<popup>     popups; // bottom to top
    std::weak_ptr<element> press_popup, hover_popup;
    bool                   swallow_release = false;
};

window::window(app& a, std::string_view title, extent size)
    : _impl{std::make_unique<impl>(a, title, size)}
{
}

window::~window() = default;

void
window::content(element_ptr e)
{
    _impl->content      = std::move(e);
    _impl->layout_dirty = true;
    _impl->native.request_redraw();
}

void
window::on_close(std::function<void()> f)
{
    _impl->close_handler = std::move(f);
}

void
window::on_key(std::function<bool(key_info const&)> f)
{
    _impl->key_handler = std::move(f);
}

void
window::on_frame(std::function<bool(frame_info const&)> f)
{
    _impl->frame_handler = std::move(f);
    animate();
}

void
window::animate()
{
    _impl->request_frame();
}

bool
window::focus(element const& e)
{
    return _impl->focus(e);
}

void
window::clear_focus()
{
    _impl->clear_focus();
}

view&
window::get_view()
{
    return *_impl;
}

std::uintptr_t
window::native_handle() const
{
    return _impl->native_handle();
}
} // namespace pure
