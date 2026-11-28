#pragma once

#include <pure/core/color.hpp>
#include <pure/core/export.hpp>
#include <pure/core/rect.hpp>
#include <pure/text/font.hpp>
#include <pure/text/shaped_text.hpp>

#include <string_view>

namespace pure::gfx
{
class draw_list;

// Immediate-mode 2D drawing API (the counterpart of elements' artist canvas).
// Calls only record commands into a draw_list. render_surface later batches
// them into Vulkan draw calls. This header deliberately avoids Vulkan.
// All coordinates are logical units.
class PURE_API canvas
{
public:
    explicit canvas(draw_list& list);
    canvas(canvas const&)            = delete;
    canvas& operator=(canvas const&) = delete;

    // state
    void save();
    void restore();
    void translate(point offset);
    void clip(rect const& r);

    // fill
    void fill_color(color c);
    void fill_rect(rect const& r);
    void fill_round_rect(rect const& r, float radius);

    // stroke
    void stroke_color(color c);
    void line_width(float width);
    void stroke_rect(rect const& r);

    // text (drawn with the fill color)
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

    void         font(pure::font const& f);
    void         text_align(int align); // e.g. center | middle
    void         fill_text(std::string_view utf8, point p);
    void         fill_text(shaped_text const& text, point p); // uses the text's own font
    text_metrics measure_text(std::string_view utf8) const;

    // TODO: paths, images

private:
    draw_list& _list;
};
} // namespace pure::gfx
