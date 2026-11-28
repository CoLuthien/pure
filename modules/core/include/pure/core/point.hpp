#pragma once

namespace pure
{
struct point
{
    float x = 0.0f;
    float y = 0.0f;

    friend constexpr point operator+(point a, point b) { return {a.x + b.x, a.y + b.y}; }
    friend constexpr point operator-(point a, point b) { return {a.x - b.x, a.y - b.y}; }
    friend constexpr bool  operator==(point, point) = default;
};

struct extent
{
    float width  = 0.0f;
    float height = 0.0f;

    friend constexpr bool operator==(extent, extent) = default;
};
} // namespace pure
