#include <pure/ui/composite.hpp>

#include <algorithm>

namespace pure
{
composite_base::composite_base(std::vector<element_ptr> children) : _children{std::move(children)}
{
}

// ---------------------------------------------------------------------------- children

int
composite_base::index_of(element const& e) const
{
    for (std::size_t ix = 0; ix < _children.size(); ++ix)
        if (_children[ix].get() == &e) return static_cast<int>(ix);
    return -1;
}

void
composite_base::add(element_ptr e)
{
    insert(_children.size(), std::move(e));
}

void
composite_base::insert(std::size_t ix, element_ptr e)
{
    if (!e) return;
    ix = std::min(ix, _children.size());
    _children.insert(_children.begin() + static_cast<std::ptrdiff_t>(ix), std::move(e));
    relayout();
}

bool
composite_base::remove(element const& e)
{
    int const ix = index_of(e);
    if (ix < 0) return false;
    remove_at(static_cast<std::size_t>(ix));
    return true;
}

void
composite_base::remove_at(std::size_t ix)
{
    if (ix >= _children.size()) return;
    // If the child is in the middle of its own event, the dispatcher holds
    // another reference, so it is destroyed only when that event returns.
    _children.erase(_children.begin() + static_cast<std::ptrdiff_t>(ix));
    relayout();
}

void
composite_base::clear()
{
    if (_children.empty()) return;
    _children.clear();
    relayout();
}

// ---------------------------------------------------------------------------- display

composite_base::hit_info
composite_base::hit_element(context const& ctx, point p, bool control) const
{
    auto const n = size();
    for (std::size_t k = 0; k < n; ++k)
    {
        std::size_t const ix = reverse_index() ? n - 1 - k : k;
        rect const        b  = bounds_of(ctx, ix);
        if (!b.includes(p)) continue;

        auto const& e = _children[ix];
        if (control && !e->wants_control()) continue;

        context ectx{ctx, e.get(), b};
        if (e->hit_test(ectx, p, false, control)) return {e, b, static_cast<int>(ix)};
    }
    return {};
}

composite_base::hit_info
composite_base::find(context const& ctx, std::weak_ptr<element> const& tracked) const
{
    auto e = tracked.lock();
    if (!e) return {};
    int const ix = index_of(*e);
    if (ix < 0) return {}; // removed from this composite
    return {std::move(e), bounds_of(ctx, static_cast<std::size_t>(ix)), ix};
}

element*
composite_base::hit_test(context const& ctx, point p, bool leaf, bool control)
{
    auto const hit = hit_element(ctx, p, control);
    if (!hit.element) return nullptr;
    if (!leaf) return this;
    context ectx{ctx, hit.element.get(), hit.bounds};
    return hit.element->hit_test(ectx, p, true, control);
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

// ---------------------------------------------------------------------------- control

bool
composite_base::wants_control() const
{
    return std::any_of(begin(), end(), [](auto const& e) { return e->wants_control(); });
}

bool
composite_base::wants_focus() const
{
    return std::any_of(begin(), end(), [](auto const& e) { return e->wants_focus(); });
}

int
composite_base::focus_index() const
{
    auto const e = _focus.lock();
    return e ? index_of(*e) : -1;
}

bool
composite_base::click(context const& ctx, mouse_button btn)
{
    if (btn.down)
    {
        auto const hit = hit_element(ctx, btn.pos, true);

        // The focus moves to the clicked child if it takes focus, and away
        // from the focused one otherwise (clicking elsewhere blurs a text box).
        set_focus(ctx, hit.element && hit.element->wants_focus() ? hit : hit_info{});
        if (!hit.element) return false;

        context ectx{ctx, hit.element.get(), hit.bounds};
        if (hit.element->click(ectx, btn))
        {
            _click_tracking = hit.element;
            return true;
        }
        return false;
    }

    // button up goes to whoever took the button down, wherever the mouse is now
    auto const hit = find(ctx, _click_tracking);
    _click_tracking.reset();
    if (!hit.element) return false;
    context ectx{ctx, hit.element.get(), hit.bounds};
    hit.element->click(ectx, btn);
    return true;
}

void
composite_base::drag(context const& ctx, mouse_button btn)
{
    auto const hit = find(ctx, _click_tracking);
    if (!hit.element) return;
    context ectx{ctx, hit.element.get(), hit.bounds};
    hit.element->drag(ectx, btn);
}

bool
composite_base::key(context const& ctx, key_info k)
{
    auto const hit = find(ctx, _focus);
    if (!hit.element) return false;
    context ectx{ctx, hit.element.get(), hit.bounds};
    return hit.element->key(ectx, k);
}

bool
composite_base::composition(context const& ctx, composition_info const& info)
{
    auto const hit = find(ctx, _focus);
    if (!hit.element) return false;
    context ectx{ctx, hit.element.get(), hit.bounds};
    return hit.element->composition(ectx, info);
}

void
composite_base::set_focus(context const& ctx, hit_info const& to)
{
    auto const from = find(ctx, _focus);
    if (from.element == to.element) return;
    _focus = to.element;
    if (from.element)
    {
        context ectx{ctx, from.element.get(), from.bounds};
        from.element->end_focus(ectx);
    }
    if (to.element)
    {
        context ectx{ctx, to.element.get(), to.bounds};
        to.element->begin_focus(ectx);
    }
}

bool
composite_base::focus_to(context const& ctx, element const& target)
{
    for (std::size_t ix = 0; ix < _children.size(); ++ix)
    {
        auto const& e = _children[ix];
        rect const  b = bounds_of(ctx, ix);
        context     ectx{ctx, e.get(), b};
        bool const  self = e.get() == &target;
        if (self ? !e->wants_focus() : !e->focus_to(ectx, target))
            continue; // inner focus set by now
        set_focus(ctx, {e, b, int(ix)});
        if (self) e->focus_step(ectx, false); // a container: its first focusable element
        return true;
    }
    return false;
}

bool
composite_base::focus_step(context const& ctx, bool back)
{
    // first within the focused child (a nested composite)
    int ix = focus_index();
    if (ix >= 0)
    {
        auto const& e = _children[std::size_t(ix)];
        context     ectx{ctx, e.get(), bounds_of(ctx, std::size_t(ix))};
        if (e->focus_step(ectx, back)) return true;
    }

    // then the next focusable child
    int const n = static_cast<int>(_children.size());
    for (int j = ix < 0 ? (back ? n - 1 : 0) : ix + (back ? -1 : 1); j >= 0 && j < n;
         j += back ? -1 : 1)
    {
        auto const& e = _children[std::size_t(j)];
        if (!e->wants_focus()) continue;
        hit_info const to{e, bounds_of(ctx, std::size_t(j)), j};
        set_focus(ctx, to);
        context ectx{ctx, e.get(), to.bounds};
        e->focus_step(ectx, back); // a container focuses its first (last) focusable child
        return true;
    }
    set_focus(ctx, {}); // off the end
    return false;
}

void
composite_base::end_focus(context const& ctx)
{
    set_focus(ctx, {});
}

bool
composite_base::text(context const& ctx, text_info info)
{
    auto const hit = find(ctx, _focus);
    if (!hit.element) return false;
    context ectx{ctx, hit.element.get(), hit.bounds};
    return hit.element->text(ectx, info);
}

bool
composite_base::cursor(context const& ctx, point p, cursor_tracking status)
{
    auto leave_tracked = [&] {
        auto const tracked = find(ctx, _cursor_tracking);
        _cursor_tracking.reset();
        if (!tracked.element) return;
        context ectx{ctx, tracked.element.get(), tracked.bounds};
        tracked.element->cursor(ectx, p, cursor_tracking::leaving);
    };

    if (status == cursor_tracking::leaving)
    {
        leave_tracked();
        return false;
    }

    auto const hit  = hit_element(ctx, p, false);
    bool const same = hit.element && hit.element == _cursor_tracking.lock();
    if (!same) leave_tracked();
    if (!hit.element) return false;

    _cursor_tracking = hit.element;
    context ectx{ctx, hit.element.get(), hit.bounds};
    return hit.element->cursor(
        ectx, p, same ? cursor_tracking::hovering : cursor_tracking::entering);
}

bool
composite_base::scroll(context const& ctx, point dir, point p)
{
    auto const hit = hit_element(ctx, p, false);
    if (!hit.element) return false;
    context ectx{ctx, hit.element.get(), hit.bounds};
    return hit.element->scroll(ectx, dir, p);
}
} // namespace pure
