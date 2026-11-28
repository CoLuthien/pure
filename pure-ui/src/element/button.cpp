#include <pure/ui/button.hpp>
#include <pure/ui/canvas.hpp>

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
    if (is_pressed())
        overlay = {0.0f, 0.0f, 0.0f, 0.25f};
    else if (is_hovering())
        overlay = {1.0f, 1.0f, 1.0f, 0.15f};
    else
        return;

    ctx.canvas.fill_color(overlay);
    if (_radius > 0.0f)
        ctx.canvas.fill_round_rect(ctx.bounds, _radius);
    else
        ctx.canvas.fill_rect(ctx.bounds);
}
} // namespace pure
