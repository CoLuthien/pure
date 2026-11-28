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

void
canvas::font(pure::font const& f)
{
    _list.state().font = f;
}

void
canvas::text_align(int align)
{
    _list.state().text_align = align;
}

void
canvas::fill_text(std::string_view utf8, point p)
{
    fill_text(shaped_text(_list.state().font, utf8), p);
}

void
canvas::fill_text(shaped_text const& text, point p)
{
    auto const& s = _list.state();
    auto const  m = text.metrics();

    switch (s.text_align & 3)
    {
    case right:
        p.x -= m.width;
        break;
    case center:
        p.x -= m.width / 2;
        break;
    default:
        break;
    }
    switch (s.text_align & 12)
    {
    case top:
        p.y += m.ascent;
        break;
    case middle:
        p.y += (m.ascent - m.descent) / 2;
        break;
    case bottom:
        p.y -= m.descent;
        break;
    default:
        break;
    }

    point const origin = p + s.offset;
    rect const  bounds{origin.x, origin.y - m.ascent, origin.x + m.width, origin.y + m.descent};
    _list.add_text({text, origin}, {draw_op::text, bounds, s.clip, s.fill});
}

text_metrics
canvas::measure_text(std::string_view utf8) const
{
    return shaped_text(_list.state().font, utf8).metrics();
}
} // namespace pure::gfx
