#include "test.hpp"

#include <pure/gfx/canvas_recorder.hpp>
#include <pure/ui.hpp>

#include <cmath>

namespace
{
bool
near(pure::rect const& a, pure::rect const& b)
{
    auto eq = [](float x, float y) { return std::fabs(x - y) < 0.01f; };
    return eq(a.left, b.left) && eq(a.top, b.top) && eq(a.right, b.right) && eq(a.bottom, b.bottom);
}
} // namespace

// The public canvas (what user elements draw with), recorded headlessly.
void
canvas_tests()
{
    using namespace pure;
    using shape = gfx::canvas_recorder::shape;

    gfx::canvas_recorder rec;
    auto&                c = rec.get_canvas();

    // shapes, with translation
    c.translate({10, 20});
    c.fill_circle({5, 5}, 5);
    c.fill_ellipse({0, 0, 40, 10});
    c.line_width(2);
    c.stroke_rect({0, 0, 10, 10});
    c.stroke_round_rect({0, 0, 10, 10}, 3);
    c.stroke_circle({0, 0}, 4);
    c.line({0, 0}, {30, 40});
    PURE_CHECK(rec.size() == 6);
    if (rec.size() == 6)
    {
        PURE_CHECK(rec.at(0).kind == shape::ellipse && near(rec.at(0).bounds, {10, 20, 20, 30}));
        PURE_CHECK(rec.at(1).kind == shape::ellipse && near(rec.at(1).bounds, {10, 20, 50, 30}));
        // strokes are centered on the outline: the drawn box grows by half the width
        PURE_CHECK(rec.at(2).kind == shape::rect && near(rec.at(2).bounds, {9, 19, 21, 31}));
        PURE_CHECK(rec.at(2).line_width == 2 && rec.at(2).radius == 0);
        PURE_CHECK(std::fabs(rec.at(3).radius - 4) < 0.01f); // outer radius = 3 + 1
        PURE_CHECK(near(rec.at(4).bounds, {5, 15, 15, 25}));
        auto const ln = rec.at(5);
        PURE_CHECK(ln.kind == shape::line && near(ln.ends, {10, 20, 40, 60}));
        PURE_CHECK(near(ln.bounds, {9, 19, 41, 61}));
    }

    // a zero line width draws no strokes or lines
    rec.clear();
    c.line_width(0);
    c.stroke_rect({0, 0, 10, 10});
    c.line({0, 0}, {10, 10});
    PURE_CHECK(rec.size() == 0);

    // clips nest (intersect) and restore with the state
    rec.clear();
    c.save();
    c.clip({0, 0, 100, 100});
    c.save();
    c.clip({50, 50, 200, 200});
    c.fill_rect({0, 0, 1, 1});
    c.restore();
    c.fill_rect({0, 0, 1, 1});
    c.restore();
    c.fill_rect({0, 0, 1, 1});
    PURE_CHECK(rec.size() == 3);
    if (rec.size() == 3)
    {
        PURE_CHECK(near(rec.at(0).clip, {50, 50, 100, 100}));
        PURE_CHECK(near(rec.at(1).clip, {0, 0, 100, 100}));
        PURE_CHECK(rec.at(2).clip.right > 1e29f); // unclipped
    }

    // text: layout, measure_text and canvas agree
    rec.clear();
    auto const        descr = font_descr{}.sized(20);
    text_layout const layout{"Hello", descr};
    auto const        m = measure_text("Hello", descr);
    PURE_CHECK(layout.text() == "Hello" && layout.font() == descr);
    PURE_CHECK(layout.width() > 0 && std::fabs(layout.width() - m.width) < 0.01f);
    PURE_CHECK(std::fabs(m.line_height() - measure_font(descr).line_height()) < 0.01f);
    PURE_CHECK(text_layout{}.empty() && text_layout{}.width() == 0);

    c.font(descr);
    PURE_CHECK(std::fabs(c.measure_text("Hello").width - m.width) < 0.01f);
    c.text_align(canvas::left | canvas::baseline);
    c.fill_text(layout, {0, 0});
    c.fill_text("Hello", {0, 0}); // shaped once, then from the cache
    c.fill_text("Hello", {0, 0});
    PURE_CHECK(rec.size() == 3);
    if (rec.size() == 3)
    {
        for (std::size_t i = 0; i < 3; ++i)
        {
            PURE_CHECK(rec.at(i).is_text && rec.at(i).glyphs == 5);
            PURE_CHECK(std::fabs(rec.at(i).bounds.width() - m.width) < 0.01f);
        }
    }
}
