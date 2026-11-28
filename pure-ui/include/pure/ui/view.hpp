#pragma once

#include <pure/ui/export.hpp>
#include <pure/ui/input.hpp>
#include <pure/ui/rect.hpp>

#include <cstdint>
#include <memory>

namespace pure
{
class element;
using element_ptr = std::shared_ptr<element>;

enum class popup_kind
{
    menu,
    passive,
    modal
};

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

    // Popups: elements drawn above the content, at bounds in window
    // coordinates (moved inside the window if they stick out).
    //  - menu: takes the input over its area and the keyboard; a click
    //    outside (which does nothing else) or Escape closes it
    //  - passive (tooltips): only shows; closes on any click, key or wheel
    //  - modal (dialogs): centered (bounds give the size; height 0: the
    //    element's minimum), over a dimmed window; everything else gets no
    //    input until it closes itself (close_popup)
    virtual void open_popup(element_ptr /*popup*/,
                            rect const& /*bounds*/,
                            popup_kind /*kind*/ = popup_kind::menu)
    {
    }
    virtual void close_popup(element const& /*popup*/) {}

    // Keyboard focus from the program (e.g. Ctrl+F to a find box): moves it to
    // element wherever it is in the content (or in the open dialog), if it
    // wants focus. Returns false if not found.
    virtual bool focus(element const& /*e*/) { return false; }
    virtual void clear_focus() {}

    // The OS window (HWND, X11 window, wl_surface), for OS features pure
    // does not cover. 0 if there is none (e.g. a test view).
    virtual std::uintptr_t native_handle() const { return 0; }
    virtual rect           bounds() const { return {}; } // the whole view, logical units

    // All live views (UI thread).
    static void refresh_all();
    static void relayout_all();
    static void request_frame_all();
};
} // namespace pure
