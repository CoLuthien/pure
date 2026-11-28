#pragma once

#include <pure/ui/export.hpp>
#include <pure/ui/rect.hpp>

namespace pure
{
// What elements see of the window that hosts them (pure::window implements
// it). Lets an element ask to be redrawn, e.g. a button changing state.
class PURE_API view
{
public:
    virtual ~view() = default;

    virtual void refresh() = 0;
    virtual void refresh(rect const& /*area*/) { refresh(); } // logical units
};
} // namespace pure
