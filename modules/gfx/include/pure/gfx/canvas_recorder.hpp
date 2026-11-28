#pragma once

#include <pure/ui/canvas.hpp>
#include <pure/ui/color.hpp>
#include <pure/ui/export.hpp>
#include <pure/ui/rect.hpp>

#include <cstddef>
#include <memory>

namespace pure::gfx
{
class draw_list;

// A canvas that only records: no GPU, no window. For headless tests and for
// contexts that need a canvas outside a frame.
class PURE_API canvas_recorder
{
public:
    enum class shape
    {
        rect, // incl. round rects (radius) and strokes (line_width)
        ellipse,
        line,
        arc, // ends = {center.x, center.y, start, end}, radius
        text,
        path,
        image
    };

    struct command
    {
        shape       kind;
        rect        bounds; // logical units, translation applied (text: its ink box)
        color       paint;
        float       radius;
        float       line_width; // 0 = fill
        rect        ends;       // line: {from.x, from.y, to.x, to.y}; arc: see shape
        int         cap;        // line_cap (line, arc)
        rect        clip;
        std::size_t glyphs; // text: number of glyphs
        bool        is_text;
        rect        src; // image: source rect, pixels
    };

    canvas_recorder();
    ~canvas_recorder();
    canvas_recorder(canvas_recorder const&)            = delete;
    canvas_recorder& operator=(canvas_recorder const&) = delete;

    pure::canvas& get_canvas();
    void          clear();
    std::size_t   size() const;
    command       at(std::size_t i) const;

private:
    std::unique_ptr<draw_list>    _list;
    std::unique_ptr<pure::canvas> _canvas;
};
} // namespace pure::gfx
