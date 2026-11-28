#pragma once

#include <pure/ui/export.hpp>
#include <pure/ui/input.hpp>
#include <pure/ui/rect.hpp>

#include <memory>

namespace pure
{
class element;
using element_ptr = std::shared_ptr<element>;

// What elements see of the window that hosts them (pure::window implements
// it). Lets an element ask to be redrawn, e.g. a button changing state.
//
// Every live view is registered (UI thread only), so an element that changes
// outside of an event (element::invalidate / relayout, e.g. from a posted
// function) can reach the views without knowing which one shows it.
class PURE_API view
{
public:
    view();
    view(view const&);
    view& operator=(view const&) { return *this; }
    virtual ~view();

    virtual void refresh() = 0;
    virtual void refresh(rect const& /*area*/) { refresh(); } // logical units

    // Element sizes may have changed: lay out again, then redraw.
    virtual void relayout() { refresh(); }

    // Draw again on the next display frame (animation).
    virtual void request_frame() { refresh(); }

    // Redraw after a delay (e.g. a blinking caret), without animating.
    virtual void refresh_after(double /*seconds*/) {}

    // Text editing support: turn the input method on while text is edited,
    // tell it where the caret is (logical units), set the mouse cursor.
    virtual void text_input(bool /*enable*/) {}
    virtual void text_input_area(rect const& /*caret*/) {}
    virtual void cursor(cursor_type /*type*/) {}

    // Popups: elements drawn above the content (menus, tooltips), at bounds
    // in window coordinates (moved inside the window if they stick out).
    // An interactive popup takes the input over its area, keys, and closes
    // (with any other interactive popup) on a click outside it or Escape; a
    // passive one (tooltip) only shows and closes on any click.
    virtual void open_popup(element_ptr /*popup*/,
                            rect const& /*bounds*/,
                            bool /*interactive*/ = true)
    {
    }
    virtual void close_popup(element const& /*popup*/) {}
    virtual rect bounds() const { return {}; } // the whole view, logical units

    // All live views (UI thread).
    static void refresh_all();
    static void relayout_all();
    static void request_frame_all();
};
} // namespace pure
