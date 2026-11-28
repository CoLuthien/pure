// Uses only the public API (the same a user's own element would).

#include <pure/ui/canvas.hpp>
#include <pure/ui/scroller.hpp>

#include <algorithm>
#include <cmath>

namespace pure
{
namespace
{
constexpr float bar_thickness = 8.0f;
constexpr float bar_margin    = 2.0f;
constexpr float min_thumb     = 24.0f;
} // namespace

// ---------------------------------------------------------------------------- geometry

void
basic_scroller::geometry(basic_context const& ctx, rect const& vp)
{
    _viewport      = vp;
    auto const  sl = subject().limits(ctx);
    float const w  = _options.horizontal ? std::max(vp.width(), sl.min.x * _zoom.x) : vp.width();
    float const h  = _options.vertical ? std::max(vp.height(), sl.min.y * _zoom.y) : vp.height();
    _content       = {w, h};
    _offset.x      = std::clamp(_offset.x, 0.0f, std::max(0.0f, w - vp.width()));
    _offset.y      = std::clamp(_offset.y, 0.0f, std::max(0.0f, h - vp.height()));
}

basic_scroller::bars
basic_scroller::scrollbars() const
{
    bars        b;
    auto const& vp = _viewport;
    if (!_options.scrollbars) return b;
    b.v.visible = _options.vertical && _content.height > vp.height() + 0.5f;
    b.h.visible = _options.horizontal && _content.width > vp.width() + 0.5f;

    if (b.v.visible)
    {
        float const bottom =
            vp.bottom - bar_margin - (b.h.visible ? bar_thickness + bar_margin : 0);
        b.v.track         = {vp.right - bar_margin - bar_thickness,
                             vp.top + bar_margin,
                             vp.right - bar_margin,
                             bottom};
        float const len   = b.v.track.height();
        float const thumb = std::min(len, std::max(min_thumb, len * vp.height() / _content.height));
        float const range = _content.height - vp.height();
        float const top   = b.v.track.top + (len - thumb) * (range > 0 ? _offset.y / range : 0);
        b.v.thumb         = {b.v.track.left, top, b.v.track.right, top + thumb};
    }
    if (b.h.visible)
    {
        float const right = vp.right - bar_margin - (b.v.visible ? bar_thickness + bar_margin : 0);
        b.h.track         = {vp.left + bar_margin,
                             vp.bottom - bar_margin - bar_thickness,
                             right,
                             vp.bottom - bar_margin};
        float const len   = b.h.track.width();
        float const thumb = std::min(len, std::max(min_thumb, len * vp.width() / _content.width));
        float const range = _content.width - vp.width();
        float const left  = b.h.track.left + (len - thumb) * (range > 0 ? _offset.x / range : 0);
        b.h.thumb         = {left, b.h.track.top, left + thumb, b.h.track.bottom};
    }
    return b;
}

void
basic_scroller::prepare_subject(context& ctx)
{
    rect const vp = ctx.bounds;
    geometry(ctx, vp);
    ctx.bounds = {vp.left - _offset.x,
                  vp.top - _offset.y,
                  vp.left - _offset.x + _content.width,
                  vp.top - _offset.y + _content.height};
}

view_limits
basic_scroller::limits(basic_context const& ctx) const
{
    auto const  sl = subject().limits(ctx);
    view_limits l  = sl;
    if (_options.horizontal)
    {
        l.min.x = std::min(sl.min.x, 32.0f);
        l.max.x = full_extent;
    }
    if (_options.vertical)
    {
        l.min.y = std::min(sl.min.y, 32.0f);
        l.max.y = full_extent;
    }
    return l;
}

// ---------------------------------------------------------------------------- view changes

bool
basic_scroller::set_offset(point o)
{
    o.x = std::clamp(o.x, 0.0f, std::max(0.0f, _content.width - _viewport.width()));
    o.y = std::clamp(o.y, 0.0f, std::max(0.0f, _content.height - _viewport.height()));
    if (o.x == _offset.x && o.y == _offset.y) return false;
    _offset = o;
    return true;
}

void
basic_scroller::changed(context const* ctx)
{
    if (ctx)
        refresh(*ctx);
    else
        invalidate();
    if (on_view_change) on_view_change(*this);
}

void
basic_scroller::scroll_to(point o)
{
    _offset = o; // clamped by the next layout / draw, when the content size is known
    changed(nullptr);
}

void
basic_scroller::zoom_at(point pos, float fx, float fy)
{
    point const old = _zoom;
    if (_options.zoom_x) _zoom.x = std::clamp(_zoom.x * fx, _options.min_zoom, _options.max_zoom);
    if (_options.zoom_y) _zoom.y = std::clamp(_zoom.y * fy, _options.min_zoom, _options.max_zoom);
    if (_zoom.x == old.x && _zoom.y == old.y) return;

    // keep the content point under `pos` in place
    point const local{pos.x - _viewport.left, pos.y - _viewport.top};
    _offset.x = (_offset.x + local.x) * (_zoom.x / old.x) - local.x;
    _offset.y = (_offset.y + local.y) * (_zoom.y / old.y) - local.y;
    _content  = {_content.width * _zoom.x / old.x, _content.height * _zoom.y / old.y};
    relayout(); // the subject's size changed; clamped at the next layout
    if (on_view_change) on_view_change(*this);
}

void
basic_scroller::set_zoom(point zoom)
{
    point const center{(_viewport.left + _viewport.right) / 2,
                       (_viewport.top + _viewport.bottom) / 2};
    zoom_at(center, zoom.x / _zoom.x, zoom.y / _zoom.y);
}

// ---------------------------------------------------------------------------- display

void
basic_scroller::draw(context const& ctx)
{
    auto& c = ctx.canvas;
    c.save();
    c.clip(ctx.bounds);
    subject().draw(subject_context(ctx));
    c.restore();

    auto const b        = scrollbars();
    auto       draw_bar = [&](bar const& br, bool hover) {
        if (!br.visible) return;
        c.fill_color(rgba(255, 255, 255, hover ? 120 : 60));
        c.fill_round_rect(br.thumb, bar_thickness / 2);
    };
    draw_bar(b.v, _hover_v || _drag == drag_mode::vbar);
    draw_bar(b.h, _hover_h || _drag == drag_mode::hbar);
}

element*
basic_scroller::hit_test(context const& ctx, point p, bool leaf, bool control)
{
    if (!ctx.bounds.includes(p)) return nullptr; // clipped away: nothing to hit
    if (!leaf) return this;                      // the viewport is ours (pan, scrollbars)
    auto const b = scrollbars();
    if ((b.v.visible && b.v.track.includes(p)) || (b.h.visible && b.h.track.includes(p)))
        return this;
    auto* hit = proxy_base::hit_test(ctx, p, true, control);
    return hit ? hit : this;
}

// ---------------------------------------------------------------------------- input

bool
basic_scroller::click(context const& ctx, mouse_button btn)
{
    auto const  sctx = subject_context(ctx); // updates the geometry
    auto const  b    = scrollbars();
    point const p    = btn.pos;

    if (!btn.down)
    {
        auto const mode = _drag;
        _drag           = drag_mode::none;
        if (mode == drag_mode::subject) subject().click(sctx, btn);
        if (mode == drag_mode::vbar || mode == drag_mode::hbar) refresh(ctx);
        return mode != drag_mode::none;
    }

    auto on_bar = [&](bar const& br, bool vertical) {
        if (!br.visible || !br.track.includes(p)) return false;
        if (br.thumb.includes(p))
        {
            _drag = vertical ? drag_mode::vbar : drag_mode::hbar;
            _grab = vertical ? p.y - br.thumb.top : p.x - br.thumb.left;
            refresh(ctx);
        }
        else // page toward the click
        {
            point o = _offset;
            if (vertical)
                o.y += (p.y < br.thumb.top ? -1 : 1) * _viewport.height() * 0.9f;
            else
                o.x += (p.x < br.thumb.left ? -1 : 1) * _viewport.width() * 0.9f;
            if (set_offset(o)) changed(&ctx);
        }
        return true;
    };
    if (on_bar(b.v, true) || on_bar(b.h, false)) return true;

    if (!ctx.bounds.includes(p)) return false;
    if (btn.kind == mouse_button_kind::middle)
    {
        _drag        = drag_mode::pan;
        _drag_start  = p;
        _drag_offset = _offset;
        return true;
    }
    if (subject().click(sctx, btn))
    {
        _drag = drag_mode::subject;
        return true;
    }
    return false;
}

void
basic_scroller::drag(context const& ctx, mouse_button btn)
{
    auto const  sctx = subject_context(ctx);
    point const p    = btn.pos;
    switch (_drag)
    {
    case drag_mode::vbar:
    case drag_mode::hbar: {
        auto const  b     = scrollbars();
        bool const  vert  = _drag == drag_mode::vbar;
        auto const& br    = vert ? b.v : b.h;
        float const len   = vert ? br.track.height() : br.track.width();
        float const thumb = vert ? br.thumb.height() : br.thumb.width();
        float const pos   = (vert ? p.y - br.track.top : p.x - br.track.left) - _grab;
        float const t     = len > thumb ? std::clamp(pos / (len - thumb), 0.0f, 1.0f) : 0.0f;
        point       o     = _offset;
        if (vert)
            o.y = t * (_content.height - _viewport.height());
        else
            o.x = t * (_content.width - _viewport.width());
        if (set_offset(o)) changed(&ctx);
        break;
    }
    case drag_mode::pan:
        if (set_offset(
                {_drag_offset.x - (p.x - _drag_start.x), _drag_offset.y - (p.y - _drag_start.y)}))
            changed(&ctx);
        break;
    case drag_mode::subject:
        subject().drag(sctx, btn);
        break;
    default:
        break;
    }
}

bool
basic_scroller::cursor(context const& ctx, point p, cursor_tracking status)
{
    auto const sctx = subject_context(ctx);
    auto const b    = scrollbars();
    bool const live = status != cursor_tracking::leaving;
    bool const hv   = live && b.v.visible && b.v.track.includes(p);
    bool const hh   = live && b.h.visible && b.h.track.includes(p);
    if (hv != _hover_v || hh != _hover_h)
    {
        _hover_v = hv;
        _hover_h = hh;
        refresh(ctx);
    }
    bool const over_bar = hv || hh;
    return subject().cursor(sctx, p, over_bar ? cursor_tracking::leaving : status) || over_bar;
}

bool
basic_scroller::scroll(context const& ctx, point dir, point p)
{
    if (!ctx.bounds.includes(p)) return false;
    auto const sctx = subject_context(ctx);
    if (subject().scroll(sctx, dir, p)) return true; // e.g. a knob in the content

    int const mods = keyboard_modifiers();
    if ((mods & mod_control) && (_options.zoom_x || _options.zoom_y))
    {
        float const f      = std::pow(1.15f, dir.y + dir.x);
        bool const  y_only = (mods & mod_shift) || !_options.zoom_x;
        zoom_at(p, y_only ? 1.0f : f, y_only ? f : 1.0f);
        return true;
    }

    point d{dir.x * _options.wheel_step, -dir.y * _options.wheel_step};
    if ((mods & mod_shift) || !_options.vertical) // the vertical wheel scrolls x
    {
        d.x = d.x != 0 ? d.x : d.y;
        d.y = 0;
    }
    if (!set_offset({_offset.x + d.x, _offset.y + d.y}))
        return false; // at the end: let a parent scroll
    changed(&ctx);
    return true;
}
} // namespace pure
