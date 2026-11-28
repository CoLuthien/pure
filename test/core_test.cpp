#include "test.hpp"

#include <pure/ui.hpp>

void
core_tests()
{
    // Exported from the DLL/.so: verifies the export/whole-archive setup.
    auto v = pure::version();
    PURE_CHECK(v.major >= 0);

    pure::rect r{10, 20, 110, 70};
    PURE_CHECK(r.width() == 100);
    PURE_CHECK(r.height() == 50);
    PURE_CHECK(r.includes({50, 50}));
    PURE_CHECK(!r.includes({0, 0}));
}
