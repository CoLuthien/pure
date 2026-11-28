#include <pure/gfx/canvas.hpp>

#include "draw_list.hpp"

namespace pure::gfx
{
canvas::canvas(draw_list& list) : _list{list}
{
}

void
canvas::save()
{
    _list.push();
}

void
canvas::restore()
{
    _list.pop();
}

void
canvas::translate(point offset)
{
    auto& s  = _list.state();
    s.offset = s.offset + offset;
}

void
canvas::clip(rect const& r)
{
    // TODO: intersect with the current clip
    _list.state().clip = r.move(_list.state().offset);
}

void
canvas::fill_color(color c)
{
    _list.state().fill = c;
}

void
canvas::stroke_color(color c)
{
    _list.state().stroke = c;
}

void
canvas::line_width(float w)
{
    _list.state().line_width = w;
}

void
canvas::fill_rect(rect const& r)
{
    auto const& s = _list.state();
    _list.add({draw_op::fill_rect, r.move(s.offset), s.clip, s.fill});
}

void
canvas::fill_round_rect(rect const& r, float radius)
{
    auto const& s = _list.state();
    _list.add({draw_op::fill_round_rect, r.move(s.offset), s.clip, s.fill, radius});
}

void
canvas::stroke_rect(rect const& r)
{
    auto const& s = _list.state();
    _list.add({draw_op::stroke_rect, r.move(s.offset), s.clip, s.stroke, 0.0f, s.line_width});
}
} // namespace pure::gfx
