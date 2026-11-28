// Uses only the public API (the same a user's own element would).

#include <pure/ui/canvas.hpp>
#include <pure/ui/slider.hpp>

#include <algorithm>
#include <cmath>
#include <limits>

namespace pure
{
namespace
{
constexpr float pi        = 3.14159265358979f;
constexpr float thumb_r   = 8.0f;
constexpr float track_h   = 4.0f;
constexpr float knob_from = 0.75f * pi; // 7:30 o'clock
constexpr float knob_span = 1.5f * pi;  // to 4:30, clockwise
} // namespace

// ---------------------------------------------------------------------------- value_control

value_control::value_control(float value, value_style const& style)
    : _style{style}, _value{std::clamp(value, 0.0f, 1.0f)}
{
}

float
value_control::quantize(float v) const
{
    v = std::clamp(v, 0.0f, 1.0f);
    if (steps > 1) v = std::round(v * float(steps - 1)) / float(steps - 1);
    return v;
}

void
value_control::value(float v)
{
    v = quantize(v);
    if (v == _value) return;
    _value = v;
    invalidate();
}

void
value_control::edit(context const& ctx, float v)
{
    v = quantize(v);
    if (v == _value) return;
    _value = v;
    refresh(ctx);
    if (on_change) on_change(_value);
}

void
value_control::gesture(context const& ctx, float v)
{
    if (on_begin_edit) on_begin_edit();
    edit(ctx, v);
    if (on_end_edit) on_end_edit();
}

void
value_control::begin_focus(context const& ctx)
{
    _focused = true;
    refresh(ctx);
}

void
value_control::end_focus(context const& ctx)
{
    _focused = false;
    refresh(ctx);
}

bool
value_control::click(context const& ctx, mouse_button btn)
{
    if (btn.kind != mouse_button_kind::left) return false;
    if (!btn.down)
    {
        if (!_dragging) return true;
        _dragging = false;
        refresh(ctx);
        if (on_end_edit) on_end_edit();
        return true;
    }
    if (btn.num_clicks >= 2)
    {
        gesture(ctx, default_value);
        return true;
    }
    _dragging = true;
    _last     = btn.pos;
    if (on_begin_edit) on_begin_edit();
    float const v = press_value(ctx, btn.pos);
    if (!std::isnan(v)) edit(ctx, v);
    _drag_value = _value;
    refresh(ctx);
    return true;
}

void
value_control::drag(context const& ctx, mouse_button btn)
{
    if (!_dragging) return;
    point const rate = drag_rate(ctx);
    float const fine = (btn.modifiers & mod_shift) ? 0.1f : 1.0f;
    _drag_value += ((btn.pos.x - _last.x) * rate.x + (btn.pos.y - _last.y) * rate.y) * fine;
    _last = btn.pos;
    // past an end the drag value keeps going, so the way back starts where the mouse turns
    _drag_value = std::clamp(_drag_value, -0.5f, 1.5f);
    edit(ctx, _drag_value);
}

bool
value_control::scroll(context const& ctx, point dir, point)
{
    float const notch = dir.y != 0 ? dir.y : dir.x;
    if (notch == 0) return false;
    float const fine = (keyboard_modifiers() & mod_shift) ? 0.2f : 1.0f;
    float const unit = steps > 1 ? 1.0f / float(steps - 1) : step * 2.0f * fine;
    gesture(ctx, _value + notch * unit);
    return true;
}

bool
value_control::key(context const& ctx, key_info k)
{
    if (k.action == key_action::release) return false;
    float const unit = steps > 1 ? 1.0f / float(steps - 1) : step;
    float       v    = _value;
    switch (k.key)
    {
    case key_code::up:
    case key_code::right:
        v += unit;
        break;
    case key_code::down:
    case key_code::left:
        v -= unit;
        break;
    case key_code::page_up:
        v += unit * 10;
        break;
    case key_code::page_down:
        v -= unit * 10;
        break;
    case key_code::home:
        v = 0;
        break;
    case key_code::end:
        v = 1;
        break;
    default:
        return false;
    }
    gesture(ctx, v);
    return true;
}

bool
value_control::cursor(context const& ctx, point p, cursor_tracking status)
{
    bool const h = status != cursor_tracking::leaving && ctx.bounds.includes(p);
    if (h != _hovering)
    {
        _hovering = h;
        refresh(ctx);
    }
    return true;
}

// ---------------------------------------------------------------------------- slider

view_limits
slider_element::limits(basic_context const&) const
{
    float const thick = thumb_r * 2 + 4;
    if (_vertical) return {{thick, 60}, {thick, full_extent}};
    return {{60, thick}, {full_extent, thick}};
}

rect
slider_element::track(rect const& b) const
{
    float const cx = (b.left + b.right) / 2, cy = (b.top + b.bottom) / 2;
    float const m = thumb_r + 2;
    if (_vertical) return {cx, b.top + m, cx, b.bottom - m};
    return {b.left + m, cy, b.right - m, cy};
}

float
slider_element::press_value(context const& ctx, point p) const
{
    rect const t = track(ctx.bounds);
    if (_vertical) return t.height() > 0 ? (t.bottom - p.y) / t.height() : get_value();
    return t.width() > 0 ? (p.x - t.left) / t.width() : get_value();
}

point
slider_element::drag_rate(context const& ctx) const
{
    rect const t = track(ctx.bounds);
    if (_vertical) return {0, t.height() > 0 ? -1.0f / t.height() : 0};
    return {t.width() > 0 ? 1.0f / t.width() : 0, 0};
}

void
slider_element::draw(context const& ctx)
{
    auto&       c = ctx.canvas;
    rect const  t = track(ctx.bounds);
    float const v = get_value();
    float const h = track_h / 2;

    point const thumb =
        _vertical ? point{t.left, t.bottom - v * t.height()} : point{t.left + v * t.width(), t.top};
    rect const full = _vertical ? rect{t.left - h, t.top, t.left + h, t.bottom}
                                : rect{t.left, t.top - h, t.right, t.top + h};
    rect const part = _vertical ? rect{t.left - h, thumb.y, t.left + h, t.bottom}
                                : rect{t.left, t.top - h, thumb.x, t.top + h};

    c.fill_color(_style.track);
    c.fill_round_rect(full, h);
    c.fill_color(_style.fill);
    c.fill_round_rect(part, h);

    if (is_focused())
    {
        c.fill_color(_style.focus);
        c.fill_circle(thumb, thumb_r + 3);
    }
    float const r = thumb_r * (is_dragging() ? 0.85f : (is_hovering() ? 1.05f : 1.0f));
    c.fill_color(_style.thumb);
    c.fill_circle(thumb, r);
}

// ---------------------------------------------------------------------------- knob

view_limits
knob_element::limits(basic_context const&) const
{
    return {{32, 32}, {full_extent, full_extent}};
}

float
knob_element::press_value(context const&, point) const
{
    return std::numeric_limits<float>::quiet_NaN(); // relative: no jump
}

point
knob_element::drag_rate(context const&) const
{
    float const r = travel > 0 ? 1.0f / travel : 0;
    return {r, -r}; // up and right turn it up
}

void
knob_element::draw(context const& ctx)
{
    auto&       c  = ctx.canvas;
    auto const& b  = ctx.bounds;
    float const d  = std::min(b.width(), b.height());
    point const ce = {(b.left + b.right) / 2, (b.top + b.bottom) / 2};
    float const lw = std::max(3.0f, d * 0.09f);
    float const r  = d / 2 - lw / 2 - 1;
    float const v  = get_value();
    float const a  = knob_from + v * knob_span;

    c.line_cap(line_cap::round);
    c.line_width(lw);
    c.stroke_color(_style.track);
    c.stroke_arc(ce, r, knob_from, knob_from + knob_span);

    float const from = _bipolar ? knob_from + knob_span / 2 : knob_from;
    if (std::abs(a - from) > 1e-3f)
    {
        c.stroke_color(_style.fill);
        c.stroke_arc(ce, r, std::min(from, a), std::max(from, a));
    }

    // body and pointer
    float const body = r - lw / 2 - 3;
    c.fill_color(is_hovering() || is_dragging() ? rgba(58, 58, 68) : rgba(48, 48, 56));
    c.fill_circle(ce, body);
    if (is_focused())
    {
        c.stroke_color(_style.focus);
        c.line_width(2);
        c.stroke_circle(ce, body - 1);
    }
    c.stroke_color(_style.thumb);
    c.line_width(std::max(2.0f, lw * 0.6f));
    c.line({ce.x + std::cos(a) * body * 0.35f, ce.y + std::sin(a) * body * 0.35f},
           {ce.x + std::cos(a) * body * 0.85f, ce.y + std::sin(a) * body * 0.85f});
}
} // namespace pure
