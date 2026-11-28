#include "test.hpp"

#include <pure/gfx/canvas_recorder.hpp>
#include <pure/ui.hpp>

#include <cmath>

namespace
{
struct quiet_view : pure::view
{
    using pure::view::refresh;
    void refresh() override {}
};

bool
eq(float a, float b)
{
    return std::fabs(a - b) < 0.01f;
}

pure::mouse_button
mouse(bool down, float x, float y, pure::mouse_button_kind kind = pure::mouse_button_kind::left)
{
    pure::mouse_button b;
    b.down = down;
    b.kind = kind;
    b.pos  = {x, y};
    return b;
}

// Content 1000 x 800 that records where it was drawn and clicked.
struct big_content : pure::element
{
    pure::view_limits limits(pure::basic_context const&) const override
    {
        return {{1000, 800}, {1000, 800}};
    }
    void draw(pure::context const& ctx) override
    {
        drawn = ctx.bounds;
        clip  = ctx.canvas.clip_bounds();
    }
    bool wants_control() const override { return true; }
    bool click(pure::context const& ctx, pure::mouse_button btn) override
    {
        if (btn.down) clicked_at = {btn.pos.x - ctx.bounds.left, btn.pos.y - ctx.bounds.top};
        return true;
    }
    pure::rect  drawn, clip;
    pure::point clicked_at{-1, -1};
};
} // namespace

void
scroller_tests()
{
    using namespace pure;

    quiet_view           v;
    gfx::canvas_recorder rec;
    auto                 content = share(big_content{});
    scroller_options     opts;
    opts.zoom_x   = true;
    auto       sc = share(scroller(hold(content), opts));
    rect const vp = {10, 20, 410, 320}; // 400 x 300 viewport
    context    ctx{v, rec.get_canvas(), sc.get(), vp};
    sc->layout(ctx);

    PURE_CHECK(eq(sc->content_size().width, 1000) && eq(sc->content_size().height, 800));

    // offset shifts the content, clamped to [0, content - viewport]
    sc->scroll_to({250, 100});
    sc->draw(ctx);
    PURE_CHECK(eq(content->drawn.left, 10 - 250) && eq(content->drawn.top, 20 - 100));
    PURE_CHECK(eq(content->clip.left, 10) &&
               eq(content->clip.right, 410)); // only the viewport is visible
    sc->scroll_to({5000, -50});
    sc->layout(ctx);
    PURE_CHECK(eq(sc->offset().x, 600) && eq(sc->offset().y, 0));

    // wheel: one notch down scrolls by wheel_step
    sc->scroll_to({0, 0});
    sc->layout(ctx);
    PURE_CHECK(sc->scroll(ctx, {0, -1}, {100, 100}));
    PURE_CHECK(eq(sc->offset().y, opts.wheel_step));
    PURE_CHECK(!sc->scroll(ctx, {0, -1}, {500, 100})); // outside the viewport: not ours
    sc->scroll(ctx, {1, 0}, {100, 100});               // horizontal wheel
    PURE_CHECK(eq(sc->offset().x, opts.wheel_step));

    // clicks reach the content at content coordinates; outside the viewport they don't
    sc->scroll_to({100, 50});
    sc->layout(ctx);
    sc->click(ctx, mouse(true, 60, 70));
    sc->click(ctx, mouse(false, 60, 70));
    PURE_CHECK(eq(content->clicked_at.x, 150) && eq(content->clicked_at.y, 100));
    PURE_CHECK(sc->hit_test(ctx, {500, 100}, false, true) == nullptr);

    // zoom keeps the point under the mouse in place
    point const mouse_at{210, 170};
    float const before_x = sc->offset().x + (mouse_at.x - vp.left); // content x under the mouse
    sc->zoom_at(mouse_at, 2.0f, 1.0f);
    sc->layout(ctx);
    PURE_CHECK(eq(sc->zoom().x, 2) && eq(sc->zoom().y, 1));
    PURE_CHECK(eq(sc->content_size().width, 2000));
    PURE_CHECK(eq(sc->offset().x + (mouse_at.x - vp.left), before_x * 2));
    sc->draw(ctx);
    PURE_CHECK(eq(content->drawn.width(), 2000)); // laid out bigger, not stretched

    // scrollbar: dragging the vertical thumb to the bottom scrolls to the end
    sc->scroll_to({0, 0});
    sc->layout(ctx);
    float const bar_x = vp.right - 6;
    sc->click(ctx, mouse(true, bar_x, vp.top + 10)); // on the thumb (at the top)
    sc->drag(ctx, mouse(true, bar_x, vp.bottom + 100));
    sc->click(ctx, mouse(false, bar_x, vp.bottom + 100));
    PURE_CHECK(eq(sc->offset().y, 500)); // 800 - 300

    // middle-button pan
    sc->scroll_to({300, 300});
    sc->layout(ctx);
    sc->click(ctx, mouse(true, 200, 200, mouse_button_kind::middle));
    sc->drag(ctx, mouse(true, 150, 180, mouse_button_kind::middle));
    sc->click(ctx, mouse(false, 150, 180, mouse_button_kind::middle));
    PURE_CHECK(eq(sc->offset().x, 350) && eq(sc->offset().y, 320));

    // view changes are reported
    int reports        = 0;
    sc->on_view_change = [&](basic_scroller const&) { ++reports; };
    sc->scroll(ctx, {0, 1}, {100, 100});
    sc->zoom_at({100, 100}, 0.5f, 1.0f);
    PURE_CHECK(reports == 2);
}
