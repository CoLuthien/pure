// pure::canvas (public API) records into the internal gfx::draw_list.

#include <pure/ui/canvas.hpp>

#include "draw_list.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <string>
#include <unordered_map>

namespace pure
{
using gfx::draw_cmd;
using gfx::draw_op;

namespace
{
// fill_text(string) is called every frame with mostly the same strings:
// cache the shaping. Bounded by simply starting over when it grows large.
shaped_text const&
shape_cached(pure::font const& f, std::string_view utf8)
{
    static std::unordered_map<std::string, shaped_text> cache;

    auto const& d = f.descr();
    std::string key;
    key.reserve(d.family.size() + utf8.size() + 16);
    key.append(d.family).push_back('\0');
    char nums[12];
    std::memcpy(nums, &d.size, 4);
    std::memcpy(nums + 4, &d.weight, 4);
    int const slant = static_cast<int>(d.slant);
    std::memcpy(nums + 8, &slant, 4);
    key.append(nums, sizeof(nums)).append(utf8);

    if (auto it = cache.find(key); it != cache.end()) return it->second;
    if (cache.size() >= 4096) cache.clear();
    return cache.emplace(std::move(key), shaped_text{f, utf8}).first->second;
}

rect
intersect(rect const& a, rect const& b)
{
    rect r{std::max(a.left, b.left),
           std::max(a.top, b.top),
           std::min(a.right, b.right),
           std::min(a.bottom, b.bottom)};
    if (r.right < r.left) r.right = r.left;
    if (r.bottom < r.top) r.bottom = r.top;
    return r;
}

void
add_text(gfx::draw_list& list, shaped_text const& text, point p)
{
    auto const& s = list.state();
    auto const  m = text.metrics();

    switch (s.text_align & 3)
    {
    case canvas::right:
        p.x -= m.width;
        break;
    case canvas::center:
        p.x -= m.width / 2;
        break;
    default:
        break;
    }
    switch (s.text_align & 12)
    {
    case canvas::top:
        p.y += m.ascent;
        break;
    case canvas::middle:
        p.y += (m.ascent - m.descent) / 2;
        break;
    case canvas::bottom:
        p.y -= m.descent;
        break;
    default:
        break;
    }

    point const origin = p + s.offset;
    rect const  bounds{origin.x, origin.y - m.ascent, origin.x + m.width, origin.y + m.descent};
    list.add_text({text, origin}, {draw_op::text, bounds, s.clip, s.fill});
}
} // namespace

canvas::canvas(gfx::draw_list& list) : _list{list}
{
}

// ---------------------------------------------------------------------------- state

void
canvas::save()
{
    _list.push();
}

void
canvas::restore()
{
    _list.pop();
}

void
canvas::translate(point offset)
{
    auto& s  = _list.state();
    s.offset = s.offset + offset;
}

void
canvas::clip(rect const& r)
{
    auto& s = _list.state();
    s.clip  = intersect(s.clip, r.move(s.offset));
}

rect
canvas::clip_bounds() const
{
    auto const& s = _list.state();
    return s.clip.move({-s.offset.x, -s.offset.y});
}

void
canvas::fill_color(color c)
{
    _list.state().fill = c;
}

void
canvas::stroke_color(color c)
{
    _list.state().stroke = c;
}

void
canvas::line_width(float w)
{
    _list.state().line_width = std::max(w, 0.0f);
}

void
canvas::line_cap(pure::line_cap cap)
{
    _list.state().cap = cap;
}

void
canvas::line_join(pure::line_join join)
{
    _list.state().join = join;
}

void
canvas::miter_limit(float limit)
{
    _list.state().miter_limit = std::max(limit, 1.0f);
}

void
canvas::fill_rule(pure::fill_rule rule)
{
    _list.state().rule = rule;
}

// ---------------------------------------------------------------------------- shapes

void
canvas::fill_rect(rect const& r)
{
    fill_round_rect(r, 0.0f);
}

void
canvas::fill_round_rect(rect const& r, float radius)
{
    auto const& s = _list.state();
    _list.add({draw_op::fill_rect, r.move(s.offset), s.clip, s.fill, radius});
}

void
canvas::fill_ellipse(rect const& b)
{
    auto const& s = _list.state();
    _list.add({draw_op::ellipse, b.move(s.offset), s.clip, s.fill});
}

void
canvas::fill_circle(point c, float r)
{
    fill_ellipse({c.x - r, c.y - r, c.x + r, c.y + r});
}

void
canvas::stroke_rect(rect const& r)
{
    stroke_round_rect(r, 0.0f);
}

void
canvas::stroke_round_rect(rect const& r, float radius)
{
    auto const& s = _list.state();
    if (s.line_width <= 0.0f) return;
    // The shader insets strokes by half the width; grow so the stroke is
    // centered on the outline, as documented.
    float const h = s.line_width / 2;
    rect const  g{r.left - h, r.top - h, r.right + h, r.bottom + h};
    _list.add({draw_op::fill_rect,
               g.move(s.offset),
               s.clip,
               s.stroke,
               radius > 0 ? radius + h : 0.0f,
               s.line_width});
}

void
canvas::stroke_ellipse(rect const& b)
{
    auto const& s = _list.state();
    if (s.line_width <= 0.0f) return;
    float const h = s.line_width / 2;
    rect const  g{b.left - h, b.top - h, b.right + h, b.bottom + h};
    _list.add({draw_op::ellipse, g.move(s.offset), s.clip, s.stroke, 0.0f, s.line_width});
}

void
canvas::stroke_circle(point c, float r)
{
    stroke_ellipse({c.x - r, c.y - r, c.x + r, c.y + r});
}

void
canvas::line(point from, point to)
{
    auto const& s = _list.state();
    if (s.line_width <= 0.0f) return;
    point const a = from + s.offset;
    point const b = to + s.offset;
    // square caps reach half the width beyond the end, also diagonally
    float const h = s.line_width / 2 * (s.cap == pure::line_cap::square ? 1.4143f : 1.0f);
    rect const  box{std::min(a.x, b.x) - h,
                    std::min(a.y, b.y) - h,
                    std::max(a.x, b.x) + h,
                    std::max(a.y, b.y) + h};

    draw_cmd cmd{draw_op::line, box, s.clip, s.stroke, 0.0f, s.line_width};
    cmd.ends = {a.x, a.y, b.x, b.y};
    cmd.cap  = static_cast<int>(s.cap);
    _list.add(cmd);
}

void
canvas::stroke_arc(point center, float radius, float start, float end)
{
    auto const& s = _list.state();
    if (s.line_width <= 0.0f || radius <= 0.0f) return;
    point const c = center + s.offset;
    float const h = s.line_width / 2 * (s.cap == pure::line_cap::square ? 1.4143f : 1.0f);
    float const r = radius + h;
    // TODO: tighter bounds for short arcs (only the swept part)
    draw_cmd cmd{
        draw_op::arc, {c.x - r, c.y - r, c.x + r, c.y + r}, s.clip, s.stroke, radius, s.line_width};
    cmd.ends = {c.x, c.y, start, end};
    cmd.cap  = static_cast<int>(s.cap);
    _list.add(cmd);
}

void
canvas::fill(path const& p)
{
    auto const& s = _list.state();
    if (p.empty()) return;
    gfx::path_draw d;
    d.shape  = p;
    d.offset = s.offset;
    d.rule   = s.rule == pure::fill_rule::even_odd ? text::fill_rule_t::even_odd
                                                   : text::fill_rule_t::nonzero;
    _list.add_path(std::move(d), {draw_op::path, p.bounds().move(s.offset), s.clip, s.fill});
}

void
canvas::stroke(path const& p)
{
    auto const& s = _list.state();
    if (p.empty() || s.line_width <= 0.0f) return;
    gfx::path_draw d;
    d.shape  = p;
    d.offset = s.offset;
    d.stroke = true;
    d.style  = {s.line_width, static_cast<int>(s.cap), static_cast<int>(s.join), s.miter_limit};

    // approximate bounds (miters can reach further; only used for tests/culling)
    float const h = s.line_width / 2;
    rect        b = p.bounds().move(s.offset);
    b             = {b.left - h, b.top - h, b.right + h, b.bottom + h};
    draw_cmd cmd{draw_op::path, b, s.clip, s.stroke, 0.0f, s.line_width};
    _list.add_path(std::move(d), cmd);
}

// ---------------------------------------------------------------------------- text

void
canvas::font(font_descr const& f)
{
    _list.state().font = resolve_font(f);
}

void
canvas::text_align(int align)
{
    _list.state().text_align = align;
}

void
canvas::fill_text(std::string_view utf8, point p)
{
    add_text(_list, shape_cached(_list.state().font, utf8), p);
}

void
canvas::fill_text(text_layout const& text, point p)
{
    add_text(_list, text.get_impl().shaped, p);
}

text_metrics
canvas::measure_text(std::string_view utf8) const
{
    return shape_cached(_list.state().font, utf8).metrics();
}

// ---------------------------------------------------------------------------- images

void
canvas::draw_image(image const& img, rect const& dst, image_paint const& paint)
{
    draw_image(img, {0, 0, float(img.width()), float(img.height())}, dst, paint);
}

void
canvas::draw_image(image const& img, rect const& src, rect const& dst, image_paint const& paint)
{
    if (!img || img.width() == 0 || img.height() == 0 || paint.opacity <= 0.0f) return;
    if (dst.width() <= 0 || dst.height() <= 0 || src.width() <= 0 || src.height() <= 0) return;
    auto const& s = _list.state();
    // premultiplied by the shader: white * opacity, or the fill color for tinted images
    color paint_color = img.tinted() ? s.fill : color{1, 1, 1, 1};
    paint_color.alpha *= paint.opacity;
    _list.add_image({img.get_impl(), src, paint.filter},
                    {draw_op::image,
                     dst.move(s.offset),
                     s.clip,
                     paint_color,
                     std::max(paint.corner_radius, 0.0f)});
}
} // namespace pure
