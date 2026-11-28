#pragma once

#include <pure/ui/export.hpp>
#include <pure/ui/rect.hpp>

#include <cstdint>
#include <vector>

namespace pure
{
// A 2D shape outline made of subpaths (lines and quadratic / cubic Bezier
// curves), for canvas::fill and canvas::stroke. Logical units.
//
// Angles are in radians, 0 pointing right (+x); positive angles go clockwise
// on screen (y points down), as in HTML canvas.
class PURE_API path
{
public:
    enum class verb : std::uint8_t
    {
        move,  // 1 point
        line,  // 1 point
        quad,  // 2 points: control, end
        cubic, // 3 points: control 1, control 2, end
        close  // 0 points: back to the subpath's start
    };

    path& move_to(point p);
    path& line_to(point p); // without a current point, acts as move_to
    path& quad_to(point control, point end);
    path& cubic_to(point control1, point control2, point end);
    path& close();

    // Circular arc from `start` to `end` angle, clockwise unless
    // counter_clockwise. Joined to the current point with a line, if any.
    path& arc(point center, float radius, float start, float end, bool counter_clockwise = false);

    // Closed subpaths.
    path& add_rect(rect const& r);
    path& add_round_rect(rect const& r, float radius);
    path& add_ellipse(rect const& bounds);
    path& add_circle(point center, float radius);

    void clear();
    bool empty() const { return _verbs.empty(); }
    rect bounds() const; // of all points, control points included

    std::vector<verb> const&  verbs() const { return _verbs; }
    std::vector<point> const& points() const { return _points; }

private:
    void ensure_start(point p);

    std::vector<verb>  _verbs;
    std::vector<point> _points;
    bool               _open = false; // a subpath has started (and is not closed)
};
} // namespace pure
