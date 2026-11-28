#pragma once

#include <pure/ui/color.hpp>
#include <pure/ui/export.hpp>
#include <pure/ui/font.hpp>
#include <pure/ui/image.hpp>
#include <pure/ui/path.hpp>
#include <pure/ui/rect.hpp>
#include <pure/ui/text_layout.hpp>

#include <string_view>

namespace pure
{
namespace gfx
{
class draw_list;
}

enum class line_cap
{
    butt,  // ends at the end point
    round, // half circle beyond it
    square // half the width beyond it
};

enum class line_join
{
    miter,
    round,
    bevel
};

enum class fill_rule
{
    nonzero,
    even_odd
};

enum class image_filter
{
    linear, // smooth when scaled
    nearest // hard texel edges (e.g. a zoomed-in spectrogram showing its bins)
};

struct image_paint
{
    float        opacity       = 1.0f;
    float        corner_radius = 0.0f; // rounded corners, anti-aliased
    image_filter filter        = image_filter::linear;
};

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

    // The visible area in current (translated) coordinates: what lies outside
    // is clipped away, so large content can skip drawing it.
    rect clip_bounds() const;

    void fill_color(color c);
    void stroke_color(color c);
    void line_width(float width);
    void line_cap(pure::line_cap cap);    // line, stroke_arc, stroke(path); default butt
    void line_join(pure::line_join join); // stroke(path); default miter
    void miter_limit(float limit);        // stroke(path); default 10
    void fill_rule(pure::fill_rule rule); // fill(path); default nonzero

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

    void line(point from, point to);

    // Circular arc from `start` to `end` angle, clockwise (radians; 0 points
    // right, positive is clockwise on screen). A full turn draws a ring.
    void stroke_arc(point center, float radius, float start, float end);

    // Arbitrary shapes. Anti-aliased, with exact fill rules, joins and caps.
    // Rasterized on the CPU and cached, so a path that stays the same from
    // frame to frame is cheap; for plain rects, circles and lines prefer the
    // functions above (drawn by the GPU directly).
    void fill(path const& p);
    void stroke(path const& p);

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

    // Images, scaled to dst. src selects a part of the image, in pixels (e.g.
    // the two halves of a ring buffer). Tinted (alpha8) images take the fill color.
    // TODO: mipmaps (strong downscaling aliases)
    void draw_image(image const& img, rect const& dst, image_paint const& paint = {});
    void draw_image(image const&       img,
                    rect const&        src,
                    rect const&        dst,
                    image_paint const& paint = {});

private:
    gfx::draw_list& _list;
};
} // namespace pure
