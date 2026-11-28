// Uses only the public API (the same a user's own element would).

#include <pure/ui/canvas.hpp>
#include <pure/ui/clipboard.hpp>
#include <pure/ui/text_editor.hpp>

#include "text_edit_util.hpp"

#include <algorithm>
#include <cmath>

namespace pure
{
using namespace text_edit;

namespace
{
constexpr std::size_t max_history = 200;
constexpr std::size_t max_cache   = 4096; // paragraphs
constexpr float       bar_w       = 4.0f; // scroll indicator
} // namespace

text_editor_element::text_editor_element(std::string           text,
                                         font_descr const&     font,
                                         text_box_style const& style)
    : _text{std::move(text)}, _font{font}, _style{style}
{
    auto const m = measure_font(_font);
    _line_height = m.line_height();
    _ascent      = m.ascent;
    _descent     = m.descent;
    _leading     = m.leading;
    _digit_width = measure_text("0", _font).width;
    _caret = _anchor = _text.size();
}

// ---------------------------------------------------------------------------- layout

rect
text_editor_element::inner(rect const& b) const
{
    return {b.left + gutter_width() + _style.padding_x,
            b.top + _style.padding_y,
            b.right - _style.padding_x - bar_w,
            b.bottom - _style.padding_y};
}

float
text_editor_element::gutter_width() const
{
    if (!show_line_numbers) return 0;
    int digits = 1;
    for (auto n = std::count(_text.begin(), _text.end(), '\n') + 1; n >= 10; n /= 10)
        ++digits;
    return float(std::max(digits, 2)) * _digit_width + 16;
}

std::string
text_editor_element::displayed() const
{
    if (_composition.empty()) return _text;
    std::string s = _text;
    s.insert(_caret, _composition);
    return s;
}

std::vector<text_editor_element::segment>
text_editor_element::wrap(std::string const& p, float width) const
{
    std::vector<segment> out;
    text_layout          full{p, _font};
    if (!word_wrap || width <= 0 || full.width() <= width)
    {
        out.push_back({0, p.size(), std::move(full)});
        return out;
    }

    // greedy: break after the last space that fits, else after the last
    // character that fits; spaces may hang past the edge
    std::size_t b = 0;
    while (b < p.size())
    {
        float const x0    = full.caret_x(b);
        std::size_t fit   = b;
        std::size_t space = std::string::npos;
        for (std::size_t i = b; i < p.size();)
        {
            std::size_t const j  = next_char(p, i);
            bool const        sp = p[i] == ' ';
            if (!sp && full.caret_x(j) - x0 > width && fit > b) break;
            fit = j;
            if (sp) space = j;
            i = j;
        }
        std::size_t e = fit;
        if (fit < p.size() && space != std::string::npos && space > b) e = space;
        if (e == b) e = next_char(p, b);
        out.push_back({b, e, text_layout{std::string_view{p}.substr(b, e - b), _font}});
        b = e;
    }
    return out;
}

void
text_editor_element::build(float width) const
{
    if (!word_wrap) width = -1;
    std::string const shown = displayed();
    if (width == _built_width && word_wrap == _built_wrap && shown == _built_text &&
        !_lines.empty())
        return;
    if (width != _built_width || word_wrap != _built_wrap) _wrap_cache.clear();
    if (_wrap_cache.size() > max_cache) _wrap_cache.clear();
    _built_width = width;
    _built_wrap  = word_wrap;
    _built_text  = shown;

    _lines.clear();
    std::size_t pb    = 0;
    int         index = 0; // paragraph
    while (true)
    {
        std::size_t pe = shown.find('\n', pb);
        if (pe == std::string::npos) pe = shown.size();
        std::string para = shown.substr(pb, pe - pb);
        auto        it   = _wrap_cache.find(para);
        if (it == _wrap_cache.end()) it = _wrap_cache.emplace(para, wrap(para, width)).first;
        for (auto const& s : it->second)
            _lines.push_back({pb + s.begin, pb + s.end, s.layout, s.begin == 0 ? index : -1});
        if (pe == shown.size()) break;
        pb = pe + 1;
        ++index;
    }
}

bool
text_editor_element::soft_break_after(std::size_t k) const
{
    return k + 1 < _lines.size() && _lines[k].end == _lines[k + 1].begin;
}

std::size_t
text_editor_element::line_of(std::size_t offset, bool upstream) const
{
    auto it =
        std::upper_bound(_lines.begin(), _lines.end(), offset, [](std::size_t o, line const& l) {
            return o < l.begin;
        });
    std::size_t k = it == _lines.begin() ? 0 : std::size_t(it - _lines.begin()) - 1;
    if (upstream && k > 0 && _lines[k].begin == offset && soft_break_after(k - 1)) --k;
    return k;
}

point
text_editor_element::caret_point(std::size_t offset, bool upstream) const
{
    std::size_t const k = line_of(offset, upstream);
    auto const&       l = _lines[k];
    return {l.layout.caret_x(std::min(offset, l.end) - l.begin), float(k) * _line_height};
}

std::size_t
text_editor_element::offset_at(context const& ctx, point p, bool& upstream) const
{
    build(ctx);
    rect const        area = inner(ctx.bounds);
    float const       y    = p.y - area.top + _scroll.y;
    std::size_t const k =
        std::size_t(std::clamp(int(std::floor(y / _line_height)), 0, int(_lines.size()) - 1));
    auto const&       l = _lines[k];
    std::size_t const o = l.begin + l.layout.hit(p.x - area.left + _scroll.x);
    upstream            = o == l.end && soft_break_after(k);
    return o;
}

int
text_editor_element::visible_rows(context const& ctx) const
{
    return std::max(1, int(inner(ctx.bounds).height() / _line_height));
}

// ---------------------------------------------------------------------------- state

void
text_editor_element::set_text(std::string text)
{
    _text   = std::move(text);
    _caret  = on_boundary(_text, _caret);
    _anchor = on_boundary(_text, _anchor);
    clear_history();
    invalidate();
}

void
text_editor_element::set_placeholder(std::string text)
{
    _placeholder = text_layout{text, _font};
    invalidate();
}

void
text_editor_element::select(std::size_t anchor, std::size_t caret)
{
    _anchor    = on_boundary(_text, anchor);
    _caret     = on_boundary(_text, caret);
    _upstream  = false;
    _column    = -1;
    _last_edit = edit_kind::other;
    _reveal    = true;
    invalidate();
}

void
text_editor_element::move_caret(std::size_t to, bool extend, bool keep_column, bool upstream)
{
    _caret = to;
    if (!extend) _anchor = to;
    _upstream = upstream;
    if (!keep_column) _column = -1;
    _last_edit   = edit_kind::other;
    _reveal      = true;
    _blink_start = now();
}

void
text_editor_element::record(edit_kind kind)
{
    if (_group_depth > 0) return; // recorded once when the group began
    double const t   = now();
    bool const   run = kind != edit_kind::other && kind == _last_edit && t - _last_edit_time < 1.5;
    _last_edit       = kind;
    _last_edit_time  = t;
    _redo.clear();
    if (run) return;
    _undo.push_back({_text, _caret, _anchor});
    if (_undo.size() > max_history) _undo.erase(_undo.begin());
}

bool
text_editor_element::restore(std::vector<snapshot>& from, std::vector<snapshot>& to)
{
    if (from.empty()) return false;
    to.push_back({_text, _caret, _anchor});
    auto s = std::move(from.back());
    from.pop_back();
    _text      = std::move(s.text);
    _caret     = s.caret;
    _anchor    = s.anchor;
    _last_edit = edit_kind::other;
    edited();
    return true;
}

void
text_editor_element::replace(std::size_t from, std::size_t to, std::string_view text)
{
    from = on_boundary(_text, from);
    to   = on_boundary(_text, std::max(from, to));
    record(edit_kind::other);
    _text.replace(from, to - from, text);
    _caret = _anchor = from + text.size();
    edited();
    invalidate();
}

void
text_editor_element::begin_edit_group()
{
    if (_group_depth++ == 0)
    {
        _last_edit = edit_kind::other;
        _redo.clear();
        _undo.push_back({_text, _caret, _anchor});
        if (_undo.size() > max_history) _undo.erase(_undo.begin());
    }
}

void
text_editor_element::end_edit_group()
{
    if (_group_depth == 0) return;
    _last_edit = edit_kind::other;
    if (--_group_depth == 0 && std::exchange(_changed_in_group, false) && on_change)
        on_change(_text);
}

void
text_editor_element::set_highlights(std::vector<std::pair<std::size_t, std::size_t>> ranges,
                                    color                                            c)
{
    _highlights      = std::move(ranges);
    _highlight_color = c;
    std::sort(_highlights.begin(), _highlights.end());
    invalidate();
}

bool
text_editor_element::undo()
{
    return restore(_undo, _redo);
}

bool
text_editor_element::redo()
{
    return restore(_redo, _undo);
}

void
text_editor_element::clear_history()
{
    _undo.clear();
    _redo.clear();
    _last_edit = edit_kind::other;
}

void
text_editor_element::replace_selection(std::string_view with, edit_kind kind)
{
    if (kind != edit_kind::recorded) record(kind);
    std::size_t const from = selection_start(), to = selection_end();
    _text.replace(from, to - from, with);
    _caret = _anchor = from + with.size();
    edited();
}

void
text_editor_element::edited()
{
    _upstream    = false;
    _column      = -1;
    _reveal      = true;
    _blink_start = now();
    if (_group_depth > 0)
        _changed_in_group = true; // reported once, when the group ends
    else if (on_change)
        on_change(_text);
}

// ---------------------------------------------------------------------------- display

view_limits
text_editor_element::limits(basic_context const&) const
{
    float const h = float(std::max(min_rows, 1)) * _line_height + 2 * _style.padding_y;
    return {{100.0f, h}, {full_extent, full_extent}};
}

void
text_editor_element::draw(context const& ctx)
{
    auto&       c = ctx.canvas;
    auto const& b = ctx.bounds;
    float const h = _style.border_width / 2;
    build(ctx);

    c.save();
    c.fill_color(_style.background);
    c.fill_round_rect(b, _style.corner_radius);
    c.stroke_color(_focused ? _style.focus_border : _style.border);
    c.line_width(_style.border_width);
    c.stroke_round_rect({b.left + h, b.top + h, b.right - h, b.bottom - h},
                        _style.corner_radius - h);

    rect const        area      = inner(b);
    bool const        composing = !_composition.empty();
    std::size_t const caret     = composing ? _caret + _composition_caret : _caret;
    point const       cp        = caret_point(caret, _upstream && !composing);
    float const       content_h = float(_lines.size()) * _line_height;

    // keep the caret in view after it moved (not when the wheel scrolled)
    if (_reveal)
    {
        if (cp.y < _scroll.y) _scroll.y = cp.y;
        if (cp.y + _line_height > _scroll.y + area.height())
            _scroll.y = cp.y + _line_height - area.height();
        if (!word_wrap)
        {
            if (cp.x - _scroll.x > area.width() - 1) _scroll.x = cp.x - area.width() + 1;
            if (cp.x < _scroll.x) _scroll.x = cp.x;
        }
        _reveal = false;
    }
    _scroll.y = std::clamp(_scroll.y, 0.0f, std::max(0.0f, content_h - area.height()));
    if (word_wrap) _scroll.x = 0;
    _scroll.x = std::max(0.0f, _scroll.x);

    float const ox = area.left - _scroll.x, oy = area.top - _scroll.y;
    c.clip({area.left - 1, area.top, area.right + 1, area.bottom});
    c.text_align(canvas::left | canvas::baseline);

    std::size_t const first = std::size_t(std::max(0.0f, std::floor(_scroll.y / _line_height)));
    std::size_t const last  = std::min(
        _lines.size(), std::size_t(std::ceil((_scroll.y + area.height()) / _line_height)) + 1);
    std::size_t const ss = selection_start(), se = selection_end();
    for (std::size_t k = first; k < last; ++k)
    {
        auto const& l        = _lines[k];
        float const top      = oy + float(k) * _line_height;
        float const baseline = top + _leading / 2 + _ascent;

        if (!composing) // highlights (search matches), sorted
        {
            auto it = std::lower_bound(_highlights.begin(),
                                       _highlights.end(),
                                       l.begin,
                                       [](auto const& h, std::size_t o) { return h.second <= o; });
            for (; it != _highlights.end() && it->first <= l.end; ++it)
            {
                std::size_t const a = std::max(it->first, l.begin), e = std::min(it->second, l.end);
                if (a >= e) continue;
                c.fill_color(_highlight_color);
                c.fill_rect({ox + l.layout.caret_x(a - l.begin),
                             top + 1,
                             ox + l.layout.caret_x(e - l.begin),
                             top + _line_height - 1});
            }
        }
        if (ss != se && !composing && ss <= l.end && se >= l.begin) // fainter while not focused
        {
            std::size_t const a = std::max(ss, l.begin), e = std::min(se, l.end);
            float             x1 = l.layout.caret_x(e - l.begin);
            if (se > l.end && !soft_break_after(k)) x1 += 6; // the line break is selected too
            float const x0 = l.layout.caret_x(a - l.begin);
            if (x1 > x0)
            {
                color sel = _style.selection;
                if (!_focused) sel.alpha *= 0.7f;
                c.fill_color(sel);
                c.fill_rect({ox + x0, top, ox + x1, top + _line_height});
            }
        }
        c.fill_color(_style.text);
        c.fill_text(l.layout, {ox, baseline});

        if (composing) // the input method's text, underlined
        {
            std::size_t const a = std::max(_caret, l.begin),
                              e = std::min(_caret + _composition.size(), l.end);
            if (a < e)
            {
                c.stroke_color(_style.text);
                c.line_width(1);
                c.line({ox + l.layout.caret_x(a - l.begin), baseline + 2},
                       {ox + l.layout.caret_x(e - l.begin), baseline + 2});
            }
        }
    }
    if (_text.empty() && !composing)
    {
        c.fill_color(_style.placeholder);
        c.fill_text(_placeholder, {ox, oy + _leading / 2 + _ascent});
    }

    if (_focused)
    {
        float const  top   = oy + cp.y;
        double const phase = std::fmod(now() - _blink_start, 2 * blink_half);
        bool const   on    = phase < blink_half;
        if (on)
        {
            c.fill_color(_style.caret);
            c.fill_rect({ox + cp.x - 0.5f,
                         top + _leading / 2,
                         ox + cp.x + 1.0f,
                         top + _leading / 2 + _ascent + _descent});
        }
        ctx.view.refresh_after(on ? blink_half - phase : 2 * blink_half - phase);
        ctx.view.text_input_area({ox + cp.x, top, ox + cp.x + 1, top + _line_height});
    }
    c.restore();

    if (show_line_numbers) // the gutter: a number on each paragraph's first line
    {
        float const gw = gutter_width();
        c.save();
        c.clip({b.left, area.top, b.left + gw, area.bottom});
        c.fill_color(rgba(255, 255, 255, 8));
        c.fill_rect({b.left + 1, b.top + 1, b.left + gw, b.bottom - 1});
        c.font(_font);
        c.text_align(canvas::right | canvas::baseline);
        int cur_par = -1; // the caret's paragraph
        if (!composing)
            for (std::size_t k = line_of(_caret, _upstream) + 1; k-- > 0;)
                if (_lines[k].paragraph >= 0)
                {
                    cur_par = _lines[k].paragraph;
                    break;
                }
        for (std::size_t k = first; k < last; ++k)
        {
            if (_lines[k].paragraph < 0) continue;
            float const baseline = oy + float(k) * _line_height + _leading / 2 + _ascent;
            c.fill_color(_lines[k].paragraph == cur_par && _focused ? _style.text
                                                                    : _style.placeholder);
            c.fill_text(std::to_string(_lines[k].paragraph + 1), {b.left + gw - 8, baseline});
        }
        c.restore();
    }

    if (content_h > area.height()) // scroll position
    {
        float const track = b.height() - 8;
        float const len   = std::max(20.0f, track * area.height() / content_h);
        float const y     = b.top + 4 + (track - len) * _scroll.y / (content_h - area.height());
        c.fill_color(rgba(255, 255, 255, _hovering ? 70 : 40));
        c.fill_round_rect({b.right - bar_w - 3, y, b.right - 3, y + len}, bar_w / 2);
    }
}

// ---------------------------------------------------------------------------- focus

void
text_editor_element::begin_focus(context const& ctx)
{
    _focused     = true;
    _blink_start = now();
    ctx.view.text_input(true);
    refresh(ctx);
}

void
text_editor_element::end_focus(context const& ctx)
{
    _focused = false;
    _composition.clear();
    _dragging = false;
    ctx.view.text_input(false);
    refresh(ctx);
}

// ---------------------------------------------------------------------------- mouse

bool
text_editor_element::click(context const& ctx, mouse_button btn)
{
    if (btn.kind != mouse_button_kind::left) return true;
    if (!btn.down)
    {
        _dragging = false;
        return true;
    }
    bool              up = false;
    std::size_t const at = offset_at(ctx, btn.pos, up);
    if (btn.num_clicks == 2) // word
    {
        std::size_t from = at, to = at;
        while (from > 0 && !is_space(_text[prev_char(_text, from)]))
            from = prev_char(_text, from);
        while (to < _text.size() && !is_space(_text[to]))
            to = next_char(_text, to);
        select(from, to);
    }
    else if (btn.num_clicks >= 3) // paragraph
    {
        std::size_t const from = _text.rfind('\n', at == 0 ? 0 : at - 1);
        std::size_t       to   = _text.find('\n', at);
        select(from == std::string::npos || (at == 0) ? 0 : from + 1,
               to == std::string::npos ? _text.size() : to);
    }
    else
    {
        move_caret(at, (btn.modifiers & mod_shift) != 0, false, up);
        _dragging    = true;
        _drag_origin = _anchor;
    }
    refresh(ctx);
    return true;
}

void
text_editor_element::drag(context const& ctx, mouse_button btn)
{
    if (!_dragging) return;
    bool              up = false;
    std::size_t const at = offset_at(ctx, btn.pos, up);
    _anchor              = _drag_origin;
    move_caret(at, true, false, up);
    refresh(ctx);
}

bool
text_editor_element::cursor(context const& ctx, point p, cursor_tracking status)
{
    bool const h = status != cursor_tracking::leaving && ctx.bounds.includes(p);
    ctx.view.cursor(h ? cursor_type::ibeam : cursor_type::arrow);
    if (h != _hovering)
    {
        _hovering = h;
        refresh(ctx);
    }
    return true;
}

bool
text_editor_element::scroll(context const& ctx, point dir, point)
{
    build(ctx);
    rect const  area = inner(ctx.bounds);
    float const max  = std::max(0.0f, float(_lines.size()) * _line_height - area.height());
    float const y    = std::clamp(_scroll.y - dir.y * 3 * _line_height, 0.0f, max);
    if (y == _scroll.y) return false; // at the end: let a parent scroll
    _scroll.y = y;
    refresh(ctx);
    return true;
}

// ---------------------------------------------------------------------------- keyboard

bool
text_editor_element::key(context const& ctx, key_info k)
{
    if (k.action == key_action::release) return false;
    if (!_composition.empty()) return true; // the input method owns the keys meanwhile
    build(ctx);

    bool const shift = (k.modifiers & mod_shift) != 0;
    bool const ctrl  = (k.modifiers & mod_control) != 0;

    // vertical moves keep the column
    auto vertical = [&](int rows) {
        std::size_t const cur = line_of(_caret, _upstream);
        if (_column < 0) _column = caret_point(_caret, _upstream).x;
        int const target = int(cur) + rows;
        if (target < 0)
            move_caret(0, shift, true);
        else if (target >= int(_lines.size()))
            move_caret(_text.size(), shift, true);
        else
        {
            auto const&       l = _lines[std::size_t(target)];
            std::size_t const o = l.begin + l.layout.hit(_column);
            move_caret(o, shift, true, o == l.end && soft_break_after(std::size_t(target)));
        }
    };

    switch (k.key)
    {
    case key_code::left:
        if (has_selection() && !shift)
            move_caret(selection_start(), false);
        else
            move_caret(ctrl ? prev_word(_text, _caret) : prev_char(_text, _caret), shift);
        break;
    case key_code::right:
        if (has_selection() && !shift)
            move_caret(selection_end(), false);
        else
            move_caret(ctrl ? next_word(_text, _caret) : next_char(_text, _caret), shift);
        break;
    case key_code::up:
        vertical(-1);
        break;
    case key_code::down:
        vertical(1);
        break;
    case key_code::page_up:
        vertical(-visible_rows(ctx));
        break;
    case key_code::page_down:
        vertical(visible_rows(ctx));
        break;
    case key_code::home:
        move_caret(ctrl ? 0 : _lines[line_of(_caret, _upstream)].begin, shift);
        break;
    case key_code::end:
        if (ctrl)
            move_caret(_text.size(), shift);
        else
        {
            std::size_t const kk = line_of(_caret, _upstream);
            move_caret(_lines[kk].end, shift, false, soft_break_after(kk));
        }
        break;
    case key_code::backspace:
        if (_text.empty() || (_caret == 0 && !has_selection())) return true;
        record(edit_kind::deleting);
        if (!has_selection()) _anchor = ctrl ? prev_word(_text, _caret) : prev_char(_text, _caret);
        replace_selection({}, edit_kind::recorded);
        break;
    case key_code::del:
        if (_caret == _text.size() && !has_selection()) return true;
        record(edit_kind::deleting);
        if (!has_selection()) _anchor = ctrl ? next_word(_text, _caret) : next_char(_text, _caret);
        replace_selection({}, edit_kind::recorded);
        break;
    case key_code::enter:
        if (ctrl)
        {
            if (!on_submit) return false;
            on_submit(_text);
        }
        else
            replace_selection("\n");
        break;
    default:
        if (!ctrl) return false;
        switch (static_cast<int>(k.key))
        {
        case 'A':
            _anchor = 0;
            move_caret(_text.size(), true);
            break;
        case 'C':
        case 'X':
            if (!has_selection()) return true;
            set_clipboard_text(std::string_view{_text}.substr(selection_start(),
                                                              selection_end() - selection_start()));
            if (k.key == key_code('X')) replace_selection({});
            break;
        case 'V': {
            std::string const paste = clean_paste(clipboard_text(), true);
            if (!paste.empty()) replace_selection(paste);
            break;
        }
        case 'Z':
            if (!(shift ? redo() : undo())) return false;
            break;
        case 'Y':
            if (!redo()) return false;
            break;
        default:
            return false;
        }
    }
    refresh(ctx);
    return true;
}

bool
text_editor_element::text(context const& ctx, text_info info)
{
    if (info.codepoint < 32 || info.codepoint == 127) return false;
    std::string utf8;
    append_utf8(utf8, info.codepoint);
    replace_selection(utf8, info.codepoint == U' ' ? edit_kind::other : edit_kind::typing);
    refresh(ctx);
    return true;
}

bool
text_editor_element::composition(context const& ctx, composition_info const& info)
{
    if (!info.text.empty() && _composition.empty() && has_selection())
        replace_selection({}); // composing replaces the selection, as typing does
    _composition       = info.text;
    _composition_caret = std::min(info.cursor, info.text.size());
    _reveal            = true;
    _blink_start       = now();
    refresh(ctx);
    return true;
}
} // namespace pure
