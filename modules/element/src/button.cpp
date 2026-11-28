#include <pure/element/button.hpp>
#include <pure/gfx/canvas.hpp>

namespace pure
{
element*
basic_button::hit_test(context const& ctx, point p, bool /*leaf*/, bool /*control*/)
{
    return ctx.bounds.includes(p) ? this : nullptr; // the button is the leaf
}

void
basic_button::draw(context const& ctx)
{
    proxy_base::draw(ctx);

    color overlay;
    if (_pressed)
        overlay = {0.0f, 0.0f, 0.0f, 0.25f};
    else if (_hovering)
        overlay = {1.0f, 1.0f, 1.0f, 0.15f};
    else
        return;

    ctx.canvas.fill_color(overlay);
    if (_radius > 0.0f)
        ctx.canvas.fill_round_rect(ctx.bounds, _radius);
    else
        ctx.canvas.fill_rect(ctx.bounds);
}

bool
basic_button::click(context const& ctx, mouse_button btn)
{
    if (btn.down)
    {
        _tracking = true;
        _pressed  = true;
        refresh(ctx);
        return true;
    }

    if (!_tracking) return false;
    bool const fire = _pressed && ctx.bounds.includes(btn.pos);
    _tracking       = false;
    _pressed        = false;
    refresh(ctx);
    if (fire && on_click) on_click(true);
    return true;
}

void
basic_button::drag(context const& ctx, mouse_button btn)
{
    if (!_tracking) return;
    bool const inside = ctx.bounds.includes(btn.pos);
    if (inside != _pressed)
    {
        _pressed = inside;
        refresh(ctx);
    }
}

bool
basic_button::cursor(context const& ctx, point /*p*/, cursor_tracking status)
{
    bool const hovering = status != cursor_tracking::leaving;
    if (hovering != _hovering)
    {
        _hovering = hovering;
        refresh(ctx);
    }
    return true;
}
} // namespace pure
