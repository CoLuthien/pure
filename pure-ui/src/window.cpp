#include <pure/ui/window.hpp>

#include "app_impl.hpp"

#include <pure/ui/canvas.hpp>
#include <pure/gfx/render_surface.hpp>
#include <pure/host/native_window.hpp>

#include <algorithm>
#include <chrono>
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
    void text_input(bool enable) override { native.enable_text_input(enable); }
    void text_input_area(rect const& caret) override { native.text_input_area(caret); }
    void cursor(cursor_type type) override { native.cursor(type); }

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
        dispatch([&](context const& ctx, element& root) { root.click(ctx, btn); });
    }

    void on_cursor(point p) override
    {
        cursor_pos = p;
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
        dispatch([&](context const& ctx, element& root) {
            root.cursor(ctx, cursor_pos, cursor_tracking::leaving);
        });
    }

    void on_scroll(point delta, point p) override
    {
        dispatch([&](context const& ctx, element& root) { root.scroll(ctx, delta, p); });
    }

    void on_key(key_info const& k) override
    {
        dispatch([&](context const& ctx, element& root) { root.key(ctx, k); });
    }

    void on_text(char32_t codepoint) override
    {
        dispatch([&](context const& ctx, element& root) { root.text(ctx, {codepoint, 0}); });
    }

    void on_composition(composition_info const& info) override
    {
        dispatch([&](context const& ctx, element& root) { root.composition(ctx, info); });
    }

    // ------------------------------------------------------------------ state

    app&                  owner;
    host::native_window   native;
    gfx::render_surface   surface;
    element_ptr           content;
    std::function<void()> close_handler;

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
} // namespace pure
