#pragma once

#include <pure/ui/element.hpp>

#include <functional>

namespace pure
{
// Hover / press / click handling for interactive elements: derive from it
// and draw according to is_hovering() / is_pressed().
//
//  - press: button-down inside; release inside clicks, release outside
//    cancels (dragging back in re-arms it)
//  - redraws whenever hover or press changes (override state_changed)
//  - clicking calls clicked(), which calls on_click by default
//  - "inside" is the element's bounds; override contains() for other shapes
//
// Base is element by default; any element class works (e.g. proxy_base for
// a control wrapping a subject, as basic_button does).
template <typename Base = element>
class basic_control : public Base
{
public:
    using Base::Base;

    std::function<void()> on_click;

    bool is_hovering() const { return _hovering; }
    bool is_pressed() const { return _pressed; }

    bool wants_control() const override { return true; }

    bool click(context const& ctx, mouse_button btn) override
    {
        if (btn.down)
        {
            if (!contains(ctx, btn.pos)) return false;
            _tracking = true;
            set_pressed(ctx, true);
            return true;
        }
        if (!_tracking) return false;
        bool const fire = _pressed && contains(ctx, btn.pos);
        _tracking       = false;
        set_pressed(ctx, false);
        if (fire) clicked(ctx); // last: the handler may even remove this element
        return true;
    }

    void drag(context const& ctx, mouse_button btn) override
    {
        if (_tracking) set_pressed(ctx, contains(ctx, btn.pos));
    }

    bool cursor(context const& ctx, point p, cursor_tracking status) override
    {
        set_hovering(ctx, status != cursor_tracking::leaving && contains(ctx, p));
        return true;
    }

protected:
    virtual bool contains(context const& ctx, point p) const { return ctx.bounds.includes(p); }
    virtual void clicked(context const& /*ctx*/)
    {
        if (on_click) on_click();
    }
    virtual void state_changed(context const& ctx) { this->refresh(ctx); }

private:
    void set_pressed(context const& ctx, bool v)
    {
        if (v == _pressed) return;
        _pressed = v;
        state_changed(ctx);
    }
    void set_hovering(context const& ctx, bool v)
    {
        if (v == _hovering) return;
        _hovering = v;
        state_changed(ctx);
    }

    bool _tracking = false; // got the button-down
    bool _pressed  = false; // tracking and the mouse is inside
    bool _hovering = false;
};

using control = basic_control<element>;
} // namespace pure
