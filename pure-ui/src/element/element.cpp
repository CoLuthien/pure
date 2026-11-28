#include <pure/ui/element.hpp>

namespace pure
{
view_limits
element::limits(basic_context const&) const
{
    return {{0.0f, 0.0f}, {full_extent, full_extent}};
}

view_stretch
element::stretch() const
{
    return {1.0f, 1.0f};
}

element*
element::hit_test(context const& ctx, point p, bool /*leaf*/, bool control)
{
    if (control && !wants_control()) return nullptr;
    return ctx.bounds.includes(p) ? this : nullptr;
}

void
element::draw(context const&)
{
}

void
element::layout(context const&)
{
}

void
element::refresh(context const& ctx)
{
    ctx.view.refresh(ctx.bounds);
}

void
element::invalidate() const
{
    view::refresh_all();
}

void
element::relayout() const
{
    view::relayout_all();
}

void
element::request_frame() const
{
    view::request_frame_all();
}

bool
element::wants_control() const
{
    return false;
}

bool
element::click(context const&, mouse_button)
{
    return false;
}

void
element::drag(context const&, mouse_button)
{
}

bool
element::key(context const&, key_info)
{
    return false;
}

bool
element::text(context const&, text_info)
{
    return false;
}

bool
element::cursor(context const&, point, cursor_tracking)
{
    return false;
}

bool
element::scroll(context const&, point, point)
{
    return false;
}

bool
element::wants_focus() const
{
    return false;
}

void
element::begin_focus(context const&)
{
}

void
element::end_focus(context const&)
{
}

bool
element::composition(context const&, composition_info const&)
{
    return false;
}

bool
element::focus_step(context const&, bool)
{
    return false;
}

bool
element::focus_to(context const&, element const&)
{
    return false; // a leaf: its parent compares it with the target
}
} // namespace pure
