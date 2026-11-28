#include "test.hpp"

#include <pure/gfx/canvas_recorder.hpp>
#include <pure/text/raster.hpp>
#include <pure/ui.hpp>

#include <cmath>
#include <cstdio>
#include <numbers>

namespace
{
constexpr float pi = std::numbers::pi_v<float>;

bool
eq(float a, float b, float tol = 0.01f)
{
    return std::fabs(a - b) < tol;
}

int
at(pure::text::coverage_mask const& m, int x, int y) // absolute pixel coordinates
{
    x -= m.left;
    y -= m.top;
    if (x < 0 || y < 0 || x >= m.width || y >= m.height) return 0;
    return m.pixels[std::size_t(y) * std::size_t(m.width) + std::size_t(x)];
}

// A control with a round hit area, to test basic_control.
struct round_control : pure::control
{
    bool contains(pure::context const& ctx, pure::point p) const override
    {
        float const cx = (ctx.bounds.left + ctx.bounds.right) / 2;
        float const cy = (ctx.bounds.top + ctx.bounds.bottom) / 2;
        float const r  = ctx.bounds.width() / 2;
        return (p.x - cx) * (p.x - cx) + (p.y - cy) * (p.y - cy) <= r * r;
    }
    int  changes = 0;
    void state_changed(pure::context const&) override { ++changes; }
};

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
path_tests()
{
    using namespace pure;
    using text::rasterize_fill;
    using text::rasterize_stroke;

    // building
    {
        path p;
        p.arc({0, 0}, 10, 0, pi);          // half circle, clockwise: through (0, 10)
        PURE_CHECK(p.verbs().size() == 3); // move + 2 cubics (<= 90 degrees each)
        PURE_CHECK(eq(p.points().back().x, -10) && eq(p.points().back().y, 0, 0.001f));
        auto const b = p.bounds();
        PURE_CHECK(eq(b.bottom, 10) && b.top > -0.01f); // bulges down (y down), not up

        path q;
        q.arc({0, 0}, 10, 0, pi, true); // counter-clockwise: through (0, -10)
        PURE_CHECK(eq(q.bounds().top, -10) && q.bounds().bottom < 0.01f);

        path r;
        r.add_rect({0, 0, 10, 5}).add_circle({20, 20}, 5);
        PURE_CHECK(r.verbs().size() == 5 + 6); // move 3xline close, move 4xcubic close
        PURE_CHECK(eq(r.bounds().right, 25) && eq(r.bounds().bottom, 25));

        path l;
        l.line_to({1, 1}); // no current point: becomes a move
        PURE_CHECK(l.verbs().size() == 1 && l.verbs()[0] == path::verb::move);
    }

    // fill: pixel exact for aligned rects, scaled to physical pixels
    {
        path p;
        p.add_rect({2, 3, 12, 8});
        auto const m = rasterize_fill(p, 1.0f, 0, 0, text::fill_rule_t::nonzero);
        PURE_CHECK(m.left == 2 && m.top == 3 && m.width == 10 && m.height == 5);
        PURE_CHECK(at(m, 2, 3) == 255 && at(m, 11, 7) == 255);

        auto const m2 = rasterize_fill(p, 2.0f, 0, 0, text::fill_rule_t::nonzero);
        PURE_CHECK(m2.left == 4 && m2.top == 6 && m2.width == 20 && m2.height == 10);

        // half-pixel shift: edge pixels half covered
        auto const mh = rasterize_fill(p, 1.0f, 0.5f, 0, text::fill_rule_t::nonzero);
        PURE_CHECK(mh.width == 11);
        PURE_CHECK(std::abs(at(mh, 2, 5) - 128) < 4 && at(mh, 5, 5) == 255);
    }

    // fill rules: two nested squares in the same direction
    {
        path p;
        p.add_rect({0, 0, 30, 30}).add_rect({10, 10, 20, 20});
        auto const nz = rasterize_fill(p, 1.0f, 0, 0, text::fill_rule_t::nonzero);
        auto const eo = rasterize_fill(p, 1.0f, 0, 0, text::fill_rule_t::even_odd);
        PURE_CHECK(at(nz, 15, 15) == 255 && at(eo, 15, 15) == 0);
        PURE_CHECK(at(nz, 5, 5) == 255 && at(eo, 5, 5) == 255);
    }

    // curves: a circle
    {
        path p;
        p.add_circle({50, 50}, 20);
        auto const m = rasterize_fill(p, 1.0f, 0, 0, text::fill_rule_t::nonzero);
        PURE_CHECK(m.width == 40 && m.height == 40);
        PURE_CHECK(at(m, 50, 50) == 255 && at(m, 31, 31) == 0); // center in, corner out
        int edge = at(m, 69, 50);                               // right edge pixel
        PURE_CHECK(edge > 100 && edge < 255);
    }

    // strokes: width, caps
    {
        path p;
        p.move_to({10, 10}).line_to({30, 10}); // open, 20 long
        text::stroke_style s{4.0f, 0, 0, 10.0f};
        auto const         butt = rasterize_stroke(p, 1.0f, 0, 0, s);
        PURE_CHECK(butt.width == 20 && butt.height == 4 && butt.top == 8);
        s.cap             = 2; // square: half the width beyond each end
        auto const square = rasterize_stroke(p, 1.0f, 0, 0, s);
        PURE_CHECK(square.width == 24 && square.left == 8);
        s.cap            = 1; // round
        auto const round = rasterize_stroke(p, 1.0f, 0, 0, s);
        PURE_CHECK(round.width == 24 && at(round, 8, 10) > 128 && at(round, 8, 8) < 128);

        // closed square outline: hollow
        path box;
        box.add_rect({0, 0, 20, 20});
        auto const outline = rasterize_stroke(box, 1.0f, 0, 0, {2.0f, 0, 0, 10.0f});
        PURE_CHECK(outline.width == 22 && at(outline, 10, 10) == 0 && at(outline, 0, 10) == 255);
    }

    // tiles: exactly the whole mask's pixels, interiors as solid runs
    {
        constexpr int T       = text::tiled_mask::tile;
        auto          same_as = [](text::tiled_mask const& t, text::coverage_mask const& m) {
            // every pixel of the mask (plus a border) must match the tiles
            auto tiled_at = [&](int x, int y) -> int {
                for (auto const& s : t.solids)
                    if (y >= s.ty * T && y < s.ty * T + T && x >= s.tx0 * T && x < s.tx1 * T)
                        return 255;
                for (auto const& e : t.edges)
                    if (x >= e.x && x < e.x + e.w && y >= e.y && y < e.y + e.h)
                        return e
                            .pixels[std::size_t(y - e.y) * std::size_t(e.w) + std::size_t(x - e.x)];
                return 0;
            };
            int bad = 0;
            for (int y = m.top - 2; y < m.top + m.height + 2; ++y)
                for (int x = m.left - 2; x < m.left + m.width + 2; ++x)
                {
                    int const a = tiled_at(x, y), b = at(m, x, y);
                    if (a != b && bad++ < 5)
                        std::fprintf(
                            stderr, "  mismatch at %d,%d: tiled %d, mask %d\n", x, y, a, b);
                }
            if (bad)
                std::fprintf(stderr,
                             "  %d mismatches; mask %d,%d %dx%d\n",
                             bad,
                             m.left,
                             m.top,
                             m.width,
                             m.height);
            return bad == 0;
        };

        path box;
        box.add_rect({0, 0, 200, 100});
        auto const tb = text::rasterize_fill_tiled(box, 1.0f, 0, 0, text::fill_rule_t::nonzero, 0);
        PURE_CHECK(tb.solids.size() == 3); // tile rows 0..2: columns 0..5 full
        PURE_CHECK(tb.edges.size() == 10); // column 6 (x 192..200) and row 3 (y 96..100)
        PURE_CHECK(same_as(tb, rasterize_fill(box, 1.0f, 0, 0, text::fill_rule_t::nonzero)));

        path ring; // even-odd ring at a fractional offset and scale
        ring.add_circle({70, 60}, 55).add_circle({70, 60}, 30);
        auto const tr =
            text::rasterize_fill_tiled(ring, 1.5f, 0.25f, 0.75f, text::fill_rule_t::even_odd, 0);
        PURE_CHECK(
            same_as(tr, rasterize_fill(ring, 1.5f, 0.25f, 0.75f, text::fill_rule_t::even_odd)));

        path wave;
        wave.move_to({-40, 10}).cubic_to({0, -60}, {40, 80}, {120, 0});
        text::stroke_style const st{6.0f, 1, 1, 10.0f};
        auto const               ts = text::rasterize_stroke_tiled(wave, 2.0f, 0.5f, 0, st, 0);
        PURE_CHECK(ts.solids.empty() || !ts.edges.empty());
        PURE_CHECK(same_as(ts, rasterize_stroke(wave, 2.0f, 0.5f, 0, st)));

        // small paths: one whole mask, same pixels
        auto const whole =
            text::rasterize_fill_tiled(ring, 1.0f, 0, 0, text::fill_rule_t::even_odd);
        PURE_CHECK(whole.edges.size() == 1 && whole.solids.empty());
        PURE_CHECK(same_as(whole, rasterize_fill(ring, 1.0f, 0, 0, text::fill_rule_t::even_odd)));

        // far larger than the atlas (and than a whole-mask buffer would like):
        // only the outline is stored
        path huge;
        huge.add_circle({0, 0}, 4000);
        auto const  th = text::rasterize_fill_tiled(huge, 1.0f, 0, 0, text::fill_rule_t::nonzero);
        std::size_t solid_px = 0;
        for (auto const& s : th.solids)
            solid_px += std::size_t(s.tx1 - s.tx0) * T * T;
        double const area = 3.14159265 * 4000.0 * 4000.0;
        PURE_CHECK(th.edges.size() < 2000);         // ~ perimeter / tile * 1.3
        PURE_CHECK(double(solid_px) > area * 0.97); // interior: no pixels stored
    }

    // canvas: arcs and paths are recorded with their style
    {
        gfx::canvas_recorder rec;
        auto&                c = rec.get_canvas();
        c.translate({5, 5});
        c.line_width(4);
        c.line_cap(line_cap::round);
        c.stroke_arc({50, 50}, 20, 0, pi);
        path p;
        p.add_rect({0, 0, 10, 10});
        c.fill(p);
        c.stroke(p);
        PURE_CHECK(rec.size() == 3);
        if (rec.size() == 3)
        {
            auto const a = rec.at(0);
            PURE_CHECK(a.kind == gfx::canvas_recorder::shape::arc && a.cap == 1);
            PURE_CHECK(eq(a.ends.left, 55) && eq(a.ends.top, 55) && eq(a.radius, 20));
            PURE_CHECK(eq(a.bounds.left, 33) && eq(a.bounds.right, 77));
            PURE_CHECK(rec.at(1).kind == gfx::canvas_recorder::shape::path);
            PURE_CHECK(eq(rec.at(1).bounds.left, 5) && eq(rec.at(1).bounds.right, 15));
            PURE_CHECK(eq(rec.at(2).bounds.left, 3) && eq(rec.at(2).bounds.right, 17));
        }
    }

    // control: press/release/hover with a custom (round) hit area
    {
        struct : view
        {
            using view::refresh;
            void refresh() override {}
        } v;
        gfx::canvas_recorder rec;
        round_control        ctl;
        int                  clicks = 0;
        ctl.on_click                = [&] { ++clicks; };
        context const ctx{v, rec.get_canvas(), &ctl, {0, 0, 100, 100}};

        PURE_CHECK(!ctl.click(ctx, mouse(true, 2, 2))); // corner: outside the circle
        PURE_CHECK(ctl.click(ctx, mouse(true, 50, 50)) && ctl.is_pressed());
        ctl.click(ctx, mouse(false, 50, 50));
        PURE_CHECK(clicks == 1 && !ctl.is_pressed());

        ctl.click(ctx, mouse(true, 50, 50)); // press, drag out, release outside: cancelled
        ctl.drag(ctx, mouse(true, 2, 2));
        PURE_CHECK(!ctl.is_pressed());
        ctl.click(ctx, mouse(false, 2, 2));
        PURE_CHECK(clicks == 1);

        ctl.cursor(ctx, {50, 50}, cursor_tracking::entering);
        PURE_CHECK(ctl.is_hovering());
        ctl.cursor(ctx, {2, 2}, cursor_tracking::hovering); // in bounds, not in the circle
        PURE_CHECK(!ctl.is_hovering());
        PURE_CHECK(ctl.changes == 6); // press/release x2 (one via drag), hover in/out
    }
}
