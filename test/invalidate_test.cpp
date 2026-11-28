#include "test.hpp"

#include <pure/ui.hpp>

// Elements changed outside of an event reach every live view by themselves.
void
invalidate_tests()
{
    struct counting_view : pure::view
    {
        using pure::view::refresh;
        void refresh() override { ++refreshes; }
        void relayout() override { ++relayouts; }
        void request_frame() override { ++frames; }
        int  refreshes = 0;
        int  relayouts = 0;
        int  frames    = 0;
    };

    auto lbl = pure::label("before");

    {
        counting_view a, b;

        lbl.set_text("after, and longer");
        PURE_CHECK(lbl.get_text() == "after, and longer");
        PURE_CHECK(a.relayouts == 1 && b.relayouts == 1);
        PURE_CHECK(a.refreshes == 0);

        lbl.set_color(pure::colors::white);
        PURE_CHECK(a.refreshes == 1 && b.refreshes == 1);
        PURE_CHECK(a.relayouts == 1);

        lbl.request_frame(); // animation: the views get a frame request, nothing else
        PURE_CHECK(a.frames == 1 && b.frames == 1 && a.refreshes == 1);
        PURE_CHECK(pure::current_frame().index == 0); // no window drew a frame

        {
            counting_view c;
            lbl.invalidate();
            PURE_CHECK(c.refreshes == 1);
        }
        lbl.invalidate(); // c is gone: must not be touched
        PURE_CHECK(a.refreshes == 3);

        // A copy is a separate, registered view.
        counting_view d = a;
        d.refreshes     = 0;
        lbl.invalidate();
        PURE_CHECK(d.refreshes == 1 && a.refreshes == 4);
    }

    lbl.set_text("no views at all"); // no-op, no crash
}
