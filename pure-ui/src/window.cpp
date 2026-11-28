#include <pure/ui/window.hpp>

#include "app_impl.hpp"

#include <pure/gfx/canvas.hpp>
#include <pure/gfx/render_surface.hpp>
#include <pure/host/native_window.hpp>

#include <utility>

namespace pure
{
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

    context root_context(gfx::canvas& cnv) { return {*this, cnv, content.get(), logical_bounds()}; }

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
    void refresh() override { native.request_redraw(); }
    void relayout() override
    {
        layout_dirty = true;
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
        surface.draw_frame(colors::white, [this](gfx::canvas& cnv) {
            if (!content) return;
            auto ctx = root_context(cnv);
            ensure_layout(ctx);
            content->draw(ctx);
        });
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

    // ------------------------------------------------------------------ state

    app&                  owner;
    host::native_window   native;
    gfx::render_surface   surface;
    element_ptr           content;
    std::function<void()> close_handler;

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
} // namespace pure
