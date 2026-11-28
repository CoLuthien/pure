#pragma once

#include <pure/ui/color.hpp>
#include <pure/ui/export.hpp>
#include <pure/ui/font.hpp>
#include <pure/ui/rect.hpp>
#include <pure/ui/text_layout.hpp>

#include <string_view>

namespace pure
{
namespace gfx
{
class draw_list;
}

// 2D drawing for elements (element::draw gets one in its context). Calls are
// recorded and later rendered on the GPU in batches, so they are cheap; call
// them every frame. All coordinates are logical units (1 = 1/96 inch).
//
// State (colors, line width, font, alignment, translation, clip) is kept on a
// stack: save() pushes a copy, restore() pops it.
class PURE_API canvas
{
public:
    explicit canvas(gfx::draw_list& list); // internal
    canvas(canvas const&)            = delete;
    canvas& operator=(canvas const&) = delete;

    // State

    void save();
    void restore();
    void translate(point offset);
    void clip(rect const& r); // intersected with the current clip

    void fill_color(color c);
    void stroke_color(color c);
    void line_width(float width);

    // Shapes. fill_* use the fill color; stroke_* and line use the stroke
    // color and line width (the stroke is centered on the outline).

    void fill_rect(rect const& r);
    void fill_round_rect(rect const& r, float radius);
    void fill_ellipse(rect const& bounds);
    void fill_circle(point center, float radius);

    void stroke_rect(rect const& r);
    void stroke_round_rect(rect const& r, float radius);
    void stroke_ellipse(rect const& bounds);
    void stroke_circle(point center, float radius);

    void line(point from, point to); // round caps

    // Text, drawn with the fill color at p, placed by text_align.

    enum text_alignment : int
    {
        left     = 0,
        right    = 1,
        center   = 2,
        baseline = 0,
        top      = 4,
        middle   = 8,
        bottom   = 12,
    };

    void font(font_descr const& f);
    void text_align(int align); // e.g. center | middle

    void         fill_text(std::string_view utf8, point p);   // with the current font
    void         fill_text(text_layout const& text, point p); // with the layout's font
    text_metrics measure_text(std::string_view utf8) const;   // with the current font

private:
    gfx::draw_list& _list;
};
} // namespace pure
