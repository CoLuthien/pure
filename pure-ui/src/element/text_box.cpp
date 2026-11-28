// Uses only the public API (the same a user's own element would).

#include <pure/ui/canvas.hpp>
#include <pure/ui/clipboard.hpp>
#include <pure/ui/text_box.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>

namespace pure
{
namespace
{
constexpr double blink_half = 0.53; // seconds the caret is on, then off

double
now()
{
    using clock = std::chrono::steady_clock;
    return std::chrono::duration<double>(clock::now().time_since_epoch()).count();
}

bool
continuation(char c)
{
    return (static_cast<unsigned char>(c) & 0xC0) == 0x80;
}

std::size_t
next_char(std::string const& s, std::size_t i)
{
    if (i >= s.size()) return s.size();
    ++i;
    while (i < s.size() && continuation(s[i]))
        ++i;
    return i;
}

std::size_t
prev_char(std::string const& s, std::size_t i)
{
    if (i == 0) return 0;
    --i;
    while (i > 0 && continuation(s[i]))
        --i;
    return i;
}

bool
is_space(char c)
{
    return c == ' ' || c == '\t';
}

std::size_t
next_word(std::string const& s, std::size_t i) // to the end of the next word
{
    while (i < s.size() && is_space(s[i]))
        i = next_char(s, i);
    while (i < s.size() && !is_space(s[i]))
        i = next_char(s, i);
    return i;
}

std::size_t
prev_word(std::string const& s, std::size_t i) // to the start of the previous word
{
    while (i > 0 && is_space(s[prev_char(s, i)]))
        i = prev_char(s, i);
    while (i > 0 && !is_space(s[prev_char(s, i)]))
        i = prev_char(s, i);
    return i;
}

std::size_t
on_boundary(std::string const& s, std::size_t i)
{
    i = std::min(i, s.size());
    while (i > 0 && i < s.size() && continuation(s[i]))
        --i;
    return i;
}

void
append_utf8(std::string& out, char32_t cp)
{
    if (cp < 0x80)
        out += char(cp);
    else if (cp < 0x800)
    {
        out += char(0xC0 | (cp >> 6));
        out += char(0x80 | (cp & 0x3F));
    }
    else if (cp < 0x10000)
    {
        out += char(0xE0 | (cp >> 12));
        out += char(0x80 | ((cp >> 6) & 0x3F));
        out += char(0x80 | (cp & 0x3F));
    }
    else
    {
        out += char(0xF0 | (cp >> 18));
        out += char(0x80 | ((cp >> 12) & 0x3F));
        out += char(0x80 | ((cp >> 6) & 0x3F));
        out += char(0x80 | (cp & 0x3F));
    }
}
} // namespace

text_box_element::text_box_element(std::string           text,
                                   font_descr const&     font,
                                   text_box_style const& style)
    : _text{std::move(text)}, _font{font}, _style{style}, _layout{_text, _font},
      _line_height{measure_font(_font).line_height()}
{
    _caret = _anchor = _text.size();
}

// ---------------------------------------------------------------------------- state

void
text_box_element::set_text(std::string text)
{
    _text   = std::move(text);
    _caret  = on_boundary(_text, _caret);
    _anchor = on_boundary(_text, _anchor);
    _layout = text_layout{_text, _font};
    clear_history(); // replaced from outside: older edits no longer apply
    invalidate();
}

void
text_box_element::set_placeholder(std::string text)
{
    _placeholder = text_layout{text, _font};
    invalidate();
}

void
text_box_element::select(std::size_t anchor, std::size_t caret)
{
    _anchor    = on_boundary(_text, anchor);
    _caret     = on_boundary(_text, caret);
    _last_edit = edit_kind::other; // the next typing starts a new undo step
    restart_blink();
    invalidate();
}

// ---------------------------------------------------------------------------- undo

void
text_box_element::record(edit_kind kind)
{
    // Typing (or deleting) in a row within a moment is one undo step.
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
text_box_element::restore(std::vector<snapshot>& from, std::vector<snapshot>& to)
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

bool
text_box_element::undo()
{
    return restore(_undo, _redo);
}

bool
text_box_element::redo()
{
    return restore(_redo, _undo);
}

void
text_box_element::clear_history()
{
    _undo.clear();
    _redo.clear();
    _last_edit = edit_kind::other;
}

void
text_box_element::replace_selection(std::string_view with, edit_kind kind)
{
    if (kind != edit_kind::recorded) record(kind);
    std::size_t const from = selection_start(), to = selection_end();
    _text.replace(from, to - from, with);
    _caret = _anchor = from + with.size();
    edited();
}

void
text_box_element::edited()
{
    _layout = text_layout{_text, _font};
    restart_blink();
    if (on_change) on_change(_text);
}

void
text_box_element::move_caret(std::size_t to, bool extend)
{
    _caret = to;
    if (!extend) _anchor = to;
    _last_edit = edit_kind::other; // moving the caret ends a typing run
    restart_blink();
}

void
text_box_element::restart_blink()
{
    _blink_start = now(); // the caret shows right after any action
}

// ---------------------------------------------------------------------------- display

view_limits
text_box_element::limits(basic_context const&) const
{
    float const h = _line_height + 2 * _style.padding_y;
    return {{60.0f, h}, {full_extent, h}};
}

rect
text_box_element::inner(rect const& b) const
{
    return {b.left + _style.padding_x,
            b.top + _style.padding_y,
            b.right - _style.padding_x,
            b.bottom - _style.padding_y};
}

void
text_box_element::draw(context const& ctx)
{
    auto&       c = ctx.canvas;
    auto const& b = ctx.bounds;
    float const h = _style.border_width / 2;

    c.save();
    c.fill_color(_style.background);
    c.fill_round_rect(b, _style.corner_radius);
    c.stroke_color(_focused ? _style.focus_border : _style.border);
    c.line_width(_style.border_width);
    c.stroke_round_rect({b.left + h, b.top + h, b.right - h, b.bottom - h},
                        _style.corner_radius - h);

    rect const  area = inner(b);
    auto const& lay  = display();
    auto const  m    = lay.metrics();
    float const baseline =
        area.top + (area.height() - m.line_height()) / 2 + m.leading / 2 + m.ascent;
    bool const        composing = !_composition.empty();
    std::size_t const caret     = composing ? _caret + _composition_caret : _caret;
    float const       cx        = lay.caret_x(caret);

    // keep the caret in view
    float const avail = area.width();
    if (lay.width() <= avail)
        _scroll = 0;
    else
    {
        if (cx - _scroll > avail - 1) _scroll = cx - avail + 1;
        if (cx - _scroll < 0) _scroll = cx;
        _scroll = std::clamp(_scroll, 0.0f, lay.width() - avail + 1);
    }
    float const ox = area.left - _scroll;

    c.clip({area.left - 1, b.top, area.right + 1, b.bottom}); // room for the caret at the ends
    float const top = baseline - m.ascent, bottom = baseline + m.descent;

    if (_focused && has_selection() && !composing)
    {
        c.fill_color(_style.selection);
        c.fill_rect(
            {ox + lay.caret_x(selection_start()), top, ox + lay.caret_x(selection_end()), bottom});
    }

    c.text_align(canvas::left | canvas::baseline);
    if (lay.empty() && !composing)
    {
        c.fill_color(_style.placeholder);
        c.fill_text(_placeholder, {ox, baseline});
    }
    else
    {
        c.fill_color(_style.text);
        c.fill_text(lay, {ox, baseline});
    }

    if (composing) // the IME's text, underlined
    {
        c.stroke_color(_style.text);
        c.line_width(1);
        c.line({ox + lay.caret_x(_caret), baseline + 2},
               {ox + lay.caret_x(_caret + _composition.size()), baseline + 2});
    }

    if (_focused)
    {
        double const phase = std::fmod(now() - _blink_start, 2 * blink_half);
        bool const   on    = phase < blink_half;
        if (on)
        {
            c.fill_color(_style.caret);
            c.fill_rect({ox + cx - 0.5f, top, ox + cx + 1.0f, bottom});
        }
        ctx.view.refresh_after(on ? blink_half - phase : 2 * blink_half - phase);
        ctx.view.text_input_area({ox + cx, top, ox + cx + 1, bottom});
    }
    c.restore();
}

// ---------------------------------------------------------------------------- focus

void
text_box_element::begin_focus(context const& ctx)
{
    _focused = true;
    ctx.view.text_input(true);
    restart_blink();
    refresh(ctx);
}

void
text_box_element::end_focus(context const& ctx)
{
    _focused = false;
    _composition.clear();
    _dragging = false;
    ctx.view.text_input(false);
    refresh(ctx);
}

// ---------------------------------------------------------------------------- mouse

std::size_t
text_box_element::offset_at(context const& ctx, float x) const
{
    return _layout.hit(x - inner(ctx.bounds).left + _scroll);
}

bool
text_box_element::click(context const& ctx, mouse_button btn)
{
    if (btn.kind != mouse_button_kind::left) return true;
    if (!btn.down)
    {
        _dragging = false;
        return true;
    }

    std::size_t const at = offset_at(ctx, btn.pos.x);
    if (btn.num_clicks >= 2) // select the word under the mouse
    {
        std::size_t from = at, to = at;
        while (from > 0 && !is_space(_text[prev_char(_text, from)]))
            from = prev_char(_text, from);
        while (to < _text.size() && !is_space(_text[to]))
            to = next_char(_text, to);
        _anchor = from;
        _caret  = to;
        restart_blink();
    }
    else
    {
        move_caret(at, (btn.modifiers & mod_shift) != 0);
        _dragging = true;
    }
    refresh(ctx);
    return true;
}

void
text_box_element::drag(context const& ctx, mouse_button btn)
{
    if (!_dragging) return;
    move_caret(offset_at(ctx, btn.pos.x), true);
    refresh(ctx);
}

bool
text_box_element::cursor(context const& ctx, point, cursor_tracking status)
{
    ctx.view.cursor(status == cursor_tracking::leaving ? cursor_type::arrow : cursor_type::ibeam);
    return true;
}

// ---------------------------------------------------------------------------- keyboard

bool
text_box_element::key(context const& ctx, key_info k)
{
    if (k.action == key_action::release) return false;
    if (!_composition.empty()) return true; // the input method owns the keys meanwhile

    bool const shift = (k.modifiers & mod_shift) != 0;
    bool const ctrl  = (k.modifiers & mod_control) != 0;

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
    case key_code::home:
        move_caret(0, shift);
        break;
    case key_code::end:
        move_caret(_text.size(), shift);
        break;
    case key_code::backspace:
        if (_text.empty()) return true;
        record(edit_kind::deleting);
        if (!has_selection()) _anchor = ctrl ? prev_word(_text, _caret) : prev_char(_text, _caret);
        if (has_selection()) replace_selection({}, edit_kind::recorded);
        break;
    case key_code::del:
        if (_caret == _text.size() && !has_selection()) return true;
        record(edit_kind::deleting);
        if (!has_selection()) _anchor = ctrl ? next_word(_text, _caret) : next_char(_text, _caret);
        if (has_selection()) replace_selection({}, edit_kind::recorded);
        break;
    case key_code::enter:
        if (!on_enter) return false; // unused: e.g. a dialog's default button takes it
        on_enter(_text);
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
            std::string paste = clipboard_text();
            std::erase(paste, '\r');
            std::replace(paste.begin(), paste.end(), '\n', ' '); // single line
            std::replace(paste.begin(), paste.end(), '\t', ' ');
            if (!paste.empty()) replace_selection(paste);
            break;
        }
        case 'Z': // Ctrl+Z, Ctrl+Shift+Z; nothing left here: the app's own undo may take it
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
text_box_element::text(context const& ctx, text_info info)
{
    if (info.codepoint < 32 || info.codepoint == 127) return false;
    std::string utf8;
    append_utf8(utf8, info.codepoint);
    replace_selection(
        utf8, info.codepoint == U' ' ? edit_kind::other : edit_kind::typing); // words are steps
    refresh(ctx);
    return true;
}

bool
text_box_element::composition(context const& ctx, composition_info const& info)
{
    if (!info.text.empty() && _composition.empty() && has_selection())
        replace_selection({}); // composing replaces the selection, as typing does

    _composition       = info.text;
    _composition_caret = std::min(info.cursor, info.text.size());
    if (!_composition.empty())
    {
        std::string shown = _text;
        shown.insert(_caret, _composition);
        _display = text_layout{shown, _font};
    }
    restart_blink();
    refresh(ctx);
    return true;
}
} // namespace pure
