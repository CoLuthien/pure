#include <pure/ui/path.hpp>

#include <algorithm>
#include <cmath>
#include <numbers>

namespace pure
{
namespace
{
constexpr float two_pi = 2.0f * std::numbers::pi_v<float>;

point
on_circle(point c, float r, float a)
{
    return {c.x + r * std::cos(a), c.y + r * std::sin(a)};
}
} // namespace

void
path::ensure_start(point p)
{
    if (!_open) move_to(p);
}

path&
path::move_to(point p)
{
    _verbs.push_back(verb::move);
    _points.push_back(p);
    _open = true;
    return *this;
}

path&
path::line_to(point p)
{
    if (!_open) return move_to(p);
    _verbs.push_back(verb::line);
    _points.push_back(p);
    return *this;
}

path&
path::quad_to(point c, point e)
{
    ensure_start(c);
    _verbs.push_back(verb::quad);
    _points.push_back(c);
    _points.push_back(e);
    return *this;
}

path&
path::cubic_to(point c1, point c2, point e)
{
    ensure_start(c1);
    _verbs.push_back(verb::cubic);
    _points.push_back(c1);
    _points.push_back(c2);
    _points.push_back(e);
    return *this;
}

path&
path::close()
{
    if (_open)
    {
        _verbs.push_back(verb::close);
        _open = false;
    }
    return *this;
}

path&
path::arc(point c, float r, float start, float end, bool ccw)
{
    // sweep: positive = clockwise on screen
    float sweep = end - start;
    if (!ccw)
    {
        while (sweep < 0)
            sweep += two_pi;
    }
    else
    {
        while (sweep > 0)
            sweep -= two_pi;
    }
    sweep = std::clamp(sweep, -two_pi, two_pi);

    line_to(on_circle(c, r, start)); // move_to when there is no current point
    if (r <= 0 || sweep == 0) return *this;

    // cubic Beziers of at most 90 degrees each
    int const n =
        std::max(1, int(std::ceil(std::fabs(sweep) / (std::numbers::pi_v<float> / 2) - 1e-4f)));
    float const step = sweep / float(n);
    float const k    = 4.0f / 3.0f * std::tan(step / 4); // control point distance (unit circle)
    float       a    = start;
    for (int i = 0; i < n; ++i)
    {
        float const b  = a + step;
        point const p0 = on_circle(c, r, a);
        point const p1 = on_circle(c, r, b);
        cubic_to({p0.x - k * r * std::sin(a), p0.y + k * r * std::cos(a)},
                 {p1.x + k * r * std::sin(b), p1.y - k * r * std::cos(b)},
                 p1);
        a = b;
    }
    return *this;
}

path&
path::add_rect(rect const& r)
{
    move_to({r.left, r.top});
    line_to({r.right, r.top});
    line_to({r.right, r.bottom});
    line_to({r.left, r.bottom});
    return close();
}

path&
path::add_round_rect(rect const& r, float radius)
{
    radius = std::min({radius, r.width() / 2, r.height() / 2});
    if (radius <= 0) return add_rect(r);

    constexpr float pi = std::numbers::pi_v<float>;
    _open              = false; // a new subpath
    arc({r.right - radius, r.top + radius}, radius, -pi / 2, 0);
    arc({r.right - radius, r.bottom - radius}, radius, 0, pi / 2);
    arc({r.left + radius, r.bottom - radius}, radius, pi / 2, pi);
    arc({r.left + radius, r.top + radius}, radius, pi, 3 * pi / 2);
    return close();
}

path&
path::add_ellipse(rect const& b)
{
    // a unit circle of 4 cubics, scaled
    float const cx = (b.left + b.right) / 2, cy = (b.top + b.bottom) / 2;
    float const rx = b.width() / 2, ry = b.height() / 2;
    float const k = 0.5522847498f;
    _open         = false;
    move_to({cx + rx, cy});
    cubic_to({cx + rx, cy + k * ry}, {cx + k * rx, cy + ry}, {cx, cy + ry});
    cubic_to({cx - k * rx, cy + ry}, {cx - rx, cy + k * ry}, {cx - rx, cy});
    cubic_to({cx - rx, cy - k * ry}, {cx - k * rx, cy - ry}, {cx, cy - ry});
    cubic_to({cx + k * rx, cy - ry}, {cx + rx, cy - k * ry}, {cx + rx, cy});
    return close();
}

path&
path::add_circle(point c, float r)
{
    return add_ellipse({c.x - r, c.y - r, c.x + r, c.y + r});
}

void
path::clear()
{
    _verbs.clear();
    _points.clear();
    _open = false;
}

rect
path::bounds() const
{
    if (_points.empty()) return {};
    rect r{_points[0].x, _points[0].y, _points[0].x, _points[0].y};
    for (auto const& p : _points)
    {
        r.left   = std::min(r.left, p.x);
        r.top    = std::min(r.top, p.y);
        r.right  = std::max(r.right, p.x);
        r.bottom = std::max(r.bottom, p.y);
    }
    return r;
}
} // namespace pure
