#pragma once

#include <pure/core/point.hpp>

namespace pure
{
struct rect
{
    float left   = 0.0f;
    float top    = 0.0f;
    float right  = 0.0f;
    float bottom = 0.0f;

    constexpr float  width() const { return right - left; }
    constexpr float  height() const { return bottom - top; }
    constexpr extent size() const { return {width(), height()}; }
    constexpr point  top_left() const { return {left, top}; }

    constexpr bool includes(point p) const
    {
        return p.x >= left && p.x <= right && p.y >= top && p.y <= bottom;
    }

    constexpr rect move(point d) const
    {
        return {left + d.x, top + d.y, right + d.x, bottom + d.y};
    }

    friend constexpr bool operator==(rect const&, rect const&) = default;
};
} // namespace pure
