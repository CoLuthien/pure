#pragma once

#include <pure/core/rect.hpp>

namespace pure
{
namespace gfx
{
class canvas;
}

class view;
class element;

inline constexpr float full_extent = 1e30f;

// Size constraints of an element, logical units.
struct view_limits
{
    point min = {0.0f, 0.0f};
    point max = {full_extent, full_extent};
};

// How eagerly an element takes up extra space (0 = never).
struct view_stretch
{
    float x = 1.0f;
    float y = 1.0f;
};

// Elements carry no coordinates; a context supplies them on the fly. This is
// what lets elements be shared and reused (same model as elements).
struct basic_context
{
    pure::view&  view;
    gfx::canvas& canvas;
};

class context : public basic_context
{
public:
    context(pure::view& view_, gfx::canvas& canvas_, pure::element* element_, rect bounds_)
        : basic_context{view_, canvas_}, element{element_}, parent{nullptr}, bounds{bounds_}
    {
    }

    // child context
    context(context const& parent_, pure::element* element_, rect bounds_)
        : basic_context{parent_.view, parent_.canvas}, element{element_}, parent{&parent_},
          bounds{bounds_}
    {
    }

    // same element, different bounds
    context(context const& rhs, rect bounds_)
        : basic_context{rhs.view, rhs.canvas}, element{rhs.element}, parent{rhs.parent},
          bounds{bounds_}
    {
    }

    context(context const&)            = default;
    context& operator=(context const&) = delete;

    // Non-owning: a context only lives for the duration of one call.
    pure::element* element;
    context const* parent;
    rect           bounds;
};
} // namespace pure
