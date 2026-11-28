#include "test.hpp"

#include <pure/gfx/canvas_recorder.hpp>
#include <pure/ui.hpp>

#include <cmath>
#include <memory>

namespace
{
struct counting_view : pure::view
{
    using pure::view::refresh;
    void refresh() override {}
    void relayout() override { ++relayouts; }
    int  relayouts = 0;
};

pure::mouse_button
press(bool down, float x)
{
    pure::mouse_button b;
    b.down = down;
    b.pos  = {x, 25};
    return b;
}

bool
eq(float a, float b)
{
    return std::fabs(a - b) < 0.01f;
}
} // namespace

// Adding and removing children at run time.
void
composite_tests()
{
    using namespace pure;

    counting_view            view;
    gfx::canvas_recorder     rec;
    auto const               bounds = rect{0, 0, 300, 50};
    auto                     list   = share(htile());
    auto                     ctx    = context{view, rec.get_canvas(), list.get(), bounds};
    auto                     relaid = [&] { list->layout(ctx); };
    std::shared_ptr<element> cell   = share(hsize(100, box(colors::black)));

    // an empty tile takes no space on either axis (it must not swallow extra space)
    {
        basic_context const bctx{view, rec.get_canvas()};
        auto const          h = htile().limits(bctx);
        auto const          v = vtile().limits(bctx);
        PURE_CHECK(h.max.x == 0 && h.max.y == 0 && v.max.x == 0 && v.max.y == 0);
    }

    // add / insert / remove / clear, each asking for a new layout
    {
        list->add(hsize(100, box(colors::white)));
        list->add(cell);
        list->insert(0, hsize(100, box(colors::white)));
        PURE_CHECK(list->size() == 3);
        PURE_CHECK(list->index_of(*cell) == 2);
        PURE_CHECK(view.relayouts == 3);

        relaid();
        PURE_CHECK(eq(list->bounds_of(ctx, 2).left, 200));

        PURE_CHECK(list->remove(*cell));
        PURE_CHECK(!list->remove(*cell)); // not a child anymore
        PURE_CHECK(list->size() == 2 && view.relayouts == 4);

        list->clear();
        PURE_CHECK(list->empty() && view.relayouts == 5);
    }

    // a pressed button keeps its press when a sibling is inserted before it
    {
        int  clicks   = 0;
        auto btn      = share(button(box(colors::black)));
        btn->on_click = [&](bool) { ++clicks; };
        auto filler   = share(hsize(100, box(colors::white)));

        list->add(hsize(100, hold(btn)));
        relaid();
        list->click(ctx, press(true, 50)); // press the button at 0..100
        PURE_CHECK(btn->is_pressed());

        list->insert(0, hold(filler)); // the button moves to 100..200
        relaid();
        list->click(ctx, press(false, 150)); // release over its new place
        PURE_CHECK(clicks == 1);
        PURE_CHECK(!btn->is_pressed());

        // removed while pressed: the release goes nowhere
        list->click(ctx, press(true, 150));
        PURE_CHECK(btn->is_pressed());
        list->remove_at(1);
        relaid();
        PURE_CHECK(!list->click(ctx, press(false, 150)));
        PURE_CHECK(clicks == 1);

        list->clear();
    }

    // a button removing itself from its own click handler
    {
        std::weak_ptr<element> weak;
        bool                   alive_in_handler = false;
        {
            auto btn      = share(button(box(colors::black)));
            weak          = btn;
            btn->on_click = [&, l = list.get(), self = btn.get()](bool) {
                l->remove(*self);
                alive_in_handler = !weak.expired(); // still running: must be alive
            };
            list->add(btn);
        }
        relaid();
        list->click(ctx, press(true, 150));
        list->click(ctx, press(false, 150));
        PURE_CHECK(alive_in_handler);
        PURE_CHECK(weak.expired()); // gone once the event returned
        PURE_CHECK(list->empty());
    }

    // the hovered child removed: no stale tracking afterwards
    {
        auto btn = share(button(box(colors::black)));
        list->add(btn);
        relaid();
        list->cursor(ctx, {150, 25}, cursor_tracking::hovering);
        PURE_CHECK(btn->is_hovering());
        list->clear();
        relaid();
        list->cursor(ctx, {150, 25}, cursor_tracking::hovering); // nothing to hit
        list->cursor(ctx, {150, 25}, cursor_tracking::leaving);
        PURE_CHECK(list->empty());
    }
}
