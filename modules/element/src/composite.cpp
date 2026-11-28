#include <pure/element/composite.hpp>

namespace pure
{
composite_base::hit_info
composite_base::hit_element(context const& ctx, point p, bool control) const
{
    auto const n = size();
    for (std::size_t k = 0; k < n; ++k)
    {
        std::size_t const ix = reverse_index() ? n - 1 - k : k;
        rect const        b  = bounds_of(ctx, ix);
        if (!b.includes(p)) continue;

        element& e = at(ix);
        if (control && !e.wants_control()) continue;

        context ectx{ctx, &e, b};
        if (e.hit_test(ectx, p, false, control)) return {&e, b, static_cast<int>(ix)};
    }
    return {};
}

element*
composite_base::hit_test(context const& ctx, point p, bool leaf, bool control)
{
    auto const hit = hit_element(ctx, p, control);
    if (!hit.element_ptr) return nullptr;
    if (!leaf) return this;
    context ectx{ctx, hit.element_ptr, hit.bounds};
    return hit.element_ptr->hit_test(ectx, p, true, control);
}

void
composite_base::draw(context const& ctx)
{
    for (std::size_t ix = 0; ix < size(); ++ix)
    {
        element& e = at(ix);
        context  ectx{ctx, &e, bounds_of(ctx, ix)};
        e.draw(ectx);
    }
}

void
composite_base::layout(context const& ctx)
{
    for (std::size_t ix = 0; ix < size(); ++ix)
    {
        element& e = at(ix);
        context  ectx{ctx, &e, bounds_of(ctx, ix)};
        e.layout(ectx);
    }
}

bool
composite_base::wants_control() const
{
    for (std::size_t ix = 0; ix < size(); ++ix)
        if (at(ix).wants_control()) return true;
    return false;
}

bool
composite_base::wants_focus() const
{
    for (std::size_t ix = 0; ix < size(); ++ix)
        if (at(ix).wants_focus()) return true;
    return false;
}

bool
composite_base::click(context const& ctx, mouse_button btn)
{
    if (btn.down)
    {
        auto const hit = hit_element(ctx, btn.pos, true);
        if (!hit.element_ptr) return false;

        if (hit.element_ptr->wants_focus()) _focus = hit.index;

        context ectx{ctx, hit.element_ptr, hit.bounds};
        if (hit.element_ptr->click(ectx, btn))
        {
            _click_tracking = hit.index;
            return true;
        }
        return false;
    }

    // button up goes to whoever took the button down, wherever the mouse is now
    if (!valid(_click_tracking)) return false;
    auto const ix   = static_cast<std::size_t>(_click_tracking);
    _click_tracking = -1;
    element& e      = at(ix);
    context  ectx{ctx, &e, bounds_of(ctx, ix)};
    e.click(ectx, btn);
    return true;
}

void
composite_base::drag(context const& ctx, mouse_button btn)
{
    if (!valid(_click_tracking)) return;
    auto const ix = static_cast<std::size_t>(_click_tracking);
    element&   e  = at(ix);
    context    ectx{ctx, &e, bounds_of(ctx, ix)};
    e.drag(ectx, btn);
}

bool
composite_base::key(context const& ctx, key_info k)
{
    if (!valid(_focus)) return false;
    auto const ix = static_cast<std::size_t>(_focus);
    element&   e  = at(ix);
    context    ectx{ctx, &e, bounds_of(ctx, ix)};
    return e.key(ectx, k);
}

bool
composite_base::text(context const& ctx, text_info info)
{
    if (!valid(_focus)) return false;
    auto const ix = static_cast<std::size_t>(_focus);
    element&   e  = at(ix);
    context    ectx{ctx, &e, bounds_of(ctx, ix)};
    return e.text(ectx, info);
}

bool
composite_base::cursor(context const& ctx, point p, cursor_tracking status)
{
    auto leave_tracked = [&] {
        if (!valid(_cursor_tracking)) return;
        auto const ix = static_cast<std::size_t>(_cursor_tracking);
        element&   e  = at(ix);
        context    ectx{ctx, &e, bounds_of(ctx, ix)};
        e.cursor(ectx, p, cursor_tracking::leaving);
    };

    if (status == cursor_tracking::leaving)
    {
        leave_tracked();
        _cursor_tracking = -1;
        return false;
    }

    auto const hit = hit_element(ctx, p, false);
    if (hit.index != _cursor_tracking) leave_tracked();
    if (!hit.element_ptr)
    {
        _cursor_tracking = -1;
        return false;
    }

    auto const child_status =
        hit.index == _cursor_tracking ? cursor_tracking::hovering : cursor_tracking::entering;
    _cursor_tracking = hit.index;
    context ectx{ctx, hit.element_ptr, hit.bounds};
    return hit.element_ptr->cursor(ectx, p, child_status);
}

bool
composite_base::scroll(context const& ctx, point dir, point p)
{
    auto const hit = hit_element(ctx, p, false);
    if (!hit.element_ptr) return false;
    context ectx{ctx, hit.element_ptr, hit.bounds};
    return hit.element_ptr->scroll(ectx, dir, p);
}
} // namespace pure
