#pragma once

#include <pure/ui/export.hpp>
#include <pure/ui/input.hpp>
#include <pure/ui/context.hpp>
#include <pure/ui/view.hpp>

#include <memory>
#include <type_traits>

namespace pure
{
enum class cursor_tracking
{
    entering,
    hovering,
    leaving
};

// Base class of all UI elements (same role and protocol as elements').
//
// Elements are lightweight and hold no coordinates: a parent computes each
// child's bounds and passes them in a context. All units are logical.
class PURE_API element
{
public:
    element()          = default;
    virtual ~element() = default;

    // Display

    virtual view_limits  limits(basic_context const& ctx) const;
    virtual view_stretch stretch() const;
    virtual element* hit_test(context const& ctx, point p, bool leaf = false, bool control = false);
    virtual void     draw(context const& ctx);
    virtual void     layout(context const& ctx);
    void             refresh(context const& ctx); // ask the view to redraw ctx.bounds

    // For state changes outside of an event (no context at hand), e.g. a
    // setter called from app.post(). UI thread only. Requests coalesce: many
    // calls before the next frame cost one redraw.
    void invalidate() const; // appearance changed: redraw
    void relayout() const;   // size may have changed: lay out again, redraw

    // Animation: draw again on the next display frame (vsync). One-shot: call
    // it from draw() for as long as the animation runs, and advance it by
    // current_frame().time / .delta (see frame.hpp).
    void request_frame() const;

    // Control

    virtual bool wants_control() const;
    virtual bool click(context const& ctx, mouse_button btn);
    virtual void drag(context const& ctx, mouse_button btn);
    virtual bool key(context const& ctx, key_info k);
    virtual bool text(context const& ctx, text_info info);
    virtual bool cursor(context const& ctx, point p, cursor_tracking status);
    virtual bool scroll(context const& ctx, point dir, point p);

    // Focus: key, text and composition events go to the focused element. A
    // click moves the focus to the clicked element if it wants_focus(), and
    // away from the previous one (begin_focus / end_focus tell them).
    virtual bool wants_focus() const;
    virtual void begin_focus(context const& ctx);
    virtual void end_focus(context const& ctx);
    virtual bool composition(context const& ctx, composition_info const& info); // IME preedit

    // Keyboard focus traversal (Tab): move the focus to the next (or, back,
    // the previous) focusable element inside this one. Returns false when it
    // runs off the end (the focus is then cleared here, so the next step
    // starts over). Composites and proxies implement it; leaves need not.
    virtual bool focus_step(context const& ctx, bool back);

    // Moves the focus to 	arget if it is inside this element (and wants
    // focus); returns false if it is not found here. Composites and proxies
    // implement it; see view::focus.
    virtual bool focus_to(context const& ctx, element const& target);
};

using element_ptr       = std::shared_ptr<element>;
using element_const_ptr = std::shared_ptr<element const>;

namespace concepts
{
template <typename T>
concept Element = std::is_base_of_v<element, std::remove_cvref_t<T>>;

template <typename T>
concept ElementPtr = requires(T p) {
    { *p } -> std::convertible_to<element&>;
};
} // namespace concepts

// Value -> shared element (keeps the concrete type, e.g. to set on_click).
template <concepts::Element E>
inline auto
share(E&& e)
{
    return std::make_shared<std::remove_cvref_t<E>>(std::forward<E>(e));
}

namespace detail
{
template <concepts::Element E>
inline element_ptr
to_element_ptr(E&& e)
{
    return share(std::forward<E>(e));
}

template <concepts::ElementPtr P>
inline element_ptr
to_element_ptr(P&& p)
{
    return element_ptr(std::forward<P>(p));
}
} // namespace detail
} // namespace pure
