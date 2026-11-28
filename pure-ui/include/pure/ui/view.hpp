#pragma once

#include <pure/ui/export.hpp>
#include <pure/ui/rect.hpp>

namespace pure
{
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

    // All live views (UI thread).
    static void refresh_all();
    static void relayout_all();
    static void request_frame_all();
};
} // namespace pure
