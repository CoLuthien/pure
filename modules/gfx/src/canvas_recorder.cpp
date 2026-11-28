#include <pure/gfx/canvas_recorder.hpp>

#include "draw_list.hpp"

namespace pure::gfx
{
canvas_recorder::canvas_recorder()
    : _list{std::make_unique<draw_list>()}, _canvas{std::make_unique<pure::canvas>(*_list)}
{
}

canvas_recorder::~canvas_recorder() = default;

pure::canvas&
canvas_recorder::get_canvas()
{
    return *_canvas;
}

void
canvas_recorder::clear()
{
    _list->clear();
}

std::size_t
canvas_recorder::size() const
{
    return _list->commands().size();
}

canvas_recorder::command
canvas_recorder::at(std::size_t i) const
{
    auto const& c = _list->commands().at(i);
    command     r{shape::rect,
                  c.bounds,
                  c.paint,
                  c.radius,
                  c.line_width,
                  c.ends,
                  c.cap,
                  c.clip,
                  0,
                  false,
                  {}};
    switch (c.op)
    {
    case draw_op::fill_rect:
        break;
    case draw_op::ellipse:
        r.kind = shape::ellipse;
        break;
    case draw_op::line:
        r.kind = shape::line;
        break;
    case draw_op::arc:
        r.kind = shape::arc;
        break;
    case draw_op::path:
        r.kind = shape::path;
        break;
    case draw_op::image:
        r.kind = shape::image;
        r.src  = _list->images().at(c.index).src;
        break;
    case draw_op::text:
        r.kind    = shape::text;
        r.is_text = true;
        for (auto const& run : _list->texts().at(c.index).text.runs())
            r.glyphs += run.glyphs.size();
        break;
    }
    return r;
}
} // namespace pure::gfx
