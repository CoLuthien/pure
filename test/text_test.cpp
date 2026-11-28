#include "test.hpp"

#include <pure/gfx/canvas.hpp>
#include <pure/gfx/canvas_recorder.hpp>
#include <pure/text/font.hpp>
#include <pure/text/shaped_text.hpp>
#include <pure/text/face.hpp>
#include <pure/ui.hpp>

#include <algorithm>
#include <cmath>

void
text_tests()
{
    using namespace pure;

    // default UI font resolves, with sane metrics
    font f;
    PURE_CHECK(!f.faces().empty());
    if (f.faces().empty()) return;
    auto const m = f.metrics();
    PURE_CHECK(m.ascent > 0 && m.descent > 0 && f.line_height() >= m.ascent + m.descent);

    // shaping: one run, one glyph per letter, advancing left to right
    shaped_text hello{f, "Hello"};
    PURE_CHECK(hello.runs().size() == 1);
    PURE_CHECK(hello.runs()[0].glyphs.size() == 5);
    PURE_CHECK(hello.width() > 0);
    auto const& g = hello.runs()[0].glyphs;
    PURE_CHECK(std::is_sorted(g.begin(), g.end(), [](auto& a, auto& b) { return a.x < b.x; }));

    // advances scale linearly with the font size
    shaped_text hello2{font{font_descr{}.sized(28)}, "Hello"};
    PURE_CHECK(std::fabs(hello2.width() - 2 * hello.width()) < 0.01f);

    // a glyph rasterizes to non-empty coverage
    auto const bm = f.faces()[0]->rasterize(g[0].index, 28.0f);
    PURE_CHECK(bm.width > 0 && bm.height > 0);
    PURE_CHECK(std::any_of(bm.pixels.begin(), bm.pixels.end(), [](auto p) { return p > 128; }));

#if defined(_WIN32)
    // fallback: Segoe UI has no Hangul -> a second run in a fallback face
    shaped_text mixed{f, "Hi 안녕"};
    PURE_CHECK(mixed.runs().size() == 2);
    if (mixed.runs().size() == 2)
    {
        auto const& hangul = mixed.runs()[1];
        PURE_CHECK(hangul.face != f.faces()[0]);
        PURE_CHECK(hangul.glyphs.size() == 2);
        PURE_CHECK(std::all_of(
            hangul.glyphs.begin(), hangul.glyphs.end(), [](auto& x) { return x.index != 0; }));
    }

    // bold resolves to a different face than regular
    font bold{font_descr{}.bold()};
    PURE_CHECK(!bold.faces().empty() && bold.faces()[0] != f.faces()[0]);
#endif

    // canvas: text is recorded with its alignment applied
    gfx::canvas_recorder rec;
    auto&                cnv = rec.get_canvas();
    cnv.text_align(gfx::canvas::center | gfx::canvas::middle);
    cnv.fill_text("Hello", {100, 50});
    PURE_CHECK(rec.size() == 1);
    if (rec.size() == 1)
    {
        auto const cmd = rec.at(0);
        PURE_CHECK(cmd.is_text && cmd.glyphs == 5);
        PURE_CHECK(std::fabs((cmd.bounds.left + cmd.bounds.right) / 2 - 100) < 0.01f);
        PURE_CHECK(std::fabs((cmd.bounds.top + cmd.bounds.bottom) / 2 - 50) < 0.01f);
    }

    // label: its limits are the text's size
    auto lbl = label("Hello");
    struct : view
    {
        using view::refresh;
        void refresh() override {}
    } v;
    auto const l = lbl.limits({v, cnv});
    PURE_CHECK(std::fabs(l.min.x - hello.width()) < 0.01f && l.min.x == l.max.x);
    PURE_CHECK(std::fabs(l.min.y - f.line_height()) < 0.01f);
}
