#include "test.hpp"

#include <pure/gfx/canvas_recorder.hpp>
#include <pure/ui.hpp>

#include <cmath>

namespace
{
struct test_view : pure::view
{
    using pure::view::refresh;
    void refresh() override { ++refreshes; }
    int  refreshes = 0;
};

// Lays out and draws `e` in `bounds`; returns what was drawn.
struct harness
{
    test_view                  view;
    pure::gfx::canvas_recorder recorder;

    pure::context context(pure::element& e, pure::rect bounds)
    {
        return {view, recorder.get_canvas(), &e, bounds};
    }

    void run(pure::element& e, pure::rect bounds)
    {
        recorder.clear();
        auto ctx = context(e, bounds);
        e.layout(ctx);
        e.draw(ctx);
    }

    pure::rect drawn(std::size_t i) const { return recorder.at(i).bounds; }
};

bool
near(pure::rect const& a, pure::rect const& b)
{
    auto eq = [](float x, float y) { return std::fabs(x - y) < 0.01f; };
    return eq(a.left, b.left) && eq(a.top, b.top) && eq(a.right, b.right) && eq(a.bottom, b.bottom);
}

pure::mouse_button
mouse(bool down, float x, float y)
{
    pure::mouse_button b;
    b.down = down;
    b.pos  = {x, y};
    return b;
}
} // namespace

void
layout_tests()
{
    using namespace pure;
    auto const c = colors::black;

    // vtile: fixed heights + one stretchy child taking the rest
    {
        harness h;
        auto    e = vtile(vsize(50, box(c)), box(c), vsize(30, box(c)));
        h.run(e, {0, 0, 100, 200});
        PURE_CHECK(h.recorder.size() == 3);
        PURE_CHECK(near(h.drawn(0), {0, 0, 100, 50}));
        PURE_CHECK(near(h.drawn(1), {0, 50, 100, 170}));
        PURE_CHECK(near(h.drawn(2), {0, 170, 100, 200}));

        auto l = e.limits({h.view, h.recorder.get_canvas()});
        PURE_CHECK(l.min.y == 80);
    }

    // htile: extra space shared 1:3 by stretch factors
    {
        harness h;
        auto    e = htile(hstretch(1, box(c)), hstretch(3, box(c)));
        h.run(e, {0, 0, 400, 10});
        PURE_CHECK(near(h.drawn(0), {0, 0, 100, 10}));
        PURE_CHECK(near(h.drawn(1), {100, 0, 400, 10}));
    }

    // htile: a capped child gives its share to the others
    {
        harness h;
        auto    e = htile(hsize(50, box(c)), box(c), box(c));
        h.run(e, {0, 0, 250, 10});
        PURE_CHECK(near(h.drawn(0), {0, 0, 50, 10}));
        PURE_CHECK(near(h.drawn(1), {50, 0, 150, 10}));
        PURE_CHECK(near(h.drawn(2), {150, 0, 250, 10}));
    }

    // margin + align
    {
        harness h;
        auto    e = margin({10, 20, 30, 40}, align_center_middle(fixed_size({20, 10}, box(c))));
        h.run(e, {0, 0, 100, 100});
        // inner area: 10..70 x 20..60 -> centered 20x10
        PURE_CHECK(near(h.drawn(0), {30, 35, 50, 45}));
    }

    // layer: same bounds, last child is on top for hit testing
    {
        harness h;
        auto    bottom = share(box(c));
        auto    top    = share(box(c));
        auto    e      = layer(hold(bottom), hold(top));
        h.run(e, {0, 0, 10, 10});
        PURE_CHECK(near(h.drawn(0), {0, 0, 10, 10}) && near(h.drawn(1), {0, 0, 10, 10}));
        auto ctx = h.context(e, {0, 0, 10, 10});
        PURE_CHECK(e.hit_test(ctx, {5, 5}, true, false) == top.get());
    }
}

void
button_tests()
{
    using namespace pure;

    harness h;
    int     clicks = 0;
    auto    btn    = share(button(box(colors::black)));
    btn->on_click  = [&](bool) { ++clicks; };

    // the button sits in the right half; the left half is a passive box
    auto e   = htile(box(colors::white), hold(btn));
    auto ctx = h.context(e, {0, 0, 200, 50});
    e.layout(ctx);

    // press + release inside -> click
    e.click(ctx, mouse(true, 150, 25));
    PURE_CHECK(btn->is_pressed());
    e.click(ctx, mouse(false, 150, 25));
    PURE_CHECK(clicks == 1 && !btn->is_pressed());

    // press inside, drag out, release outside -> no click
    e.click(ctx, mouse(true, 150, 25));
    e.drag(ctx, mouse(true, 50, 25));
    PURE_CHECK(!btn->is_pressed());
    e.click(ctx, mouse(false, 50, 25));
    PURE_CHECK(clicks == 1);

    // press on the passive box -> nothing
    e.click(ctx, mouse(true, 50, 25));
    e.click(ctx, mouse(false, 50, 25));
    PURE_CHECK(clicks == 1);

    // hover in / out
    e.cursor(ctx, {150, 25}, cursor_tracking::hovering);
    PURE_CHECK(btn->is_hovering());
    e.cursor(ctx, {50, 25}, cursor_tracking::hovering);
    PURE_CHECK(!btn->is_hovering());

    PURE_CHECK(h.view.refreshes > 0);
}
