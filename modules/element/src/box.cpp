#include <pure/element/box.hpp>
#include <pure/gfx/canvas.hpp>

namespace pure
{
box_element::box_element(color c, float radius) : _color{c}, _radius{radius}
{
}

void
box_element::draw(context const& ctx)
{
    ctx.canvas.fill_color(_color);
    if (_radius > 0.0f)
        ctx.canvas.fill_round_rect(ctx.bounds, _radius);
    else
        ctx.canvas.fill_rect(ctx.bounds);
}
} // namespace pure
