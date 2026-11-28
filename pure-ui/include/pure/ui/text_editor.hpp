#pragma once

#include <pure/ui/color.hpp>
#include <pure/ui/element.hpp>
#include <pure/ui/font.hpp>
#include <pure/ui/text_box.hpp> // text_box_style
#include <pure/ui/text_layout.hpp>

#include <cstddef>
#include <functional>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace pure
{
// Multi-line text editing (e.g. lyrics): paragraphs separated by '\n',
// wrapped at spaces to the width (a word longer than a line breaks
// anywhere), or not wrapped (horizontal scrolling) with word_wrap = false.
// Scrolls itself vertically (wheel; the caret is kept in view).
//
//  - keys: arrows (Ctrl: words), Up / Down keep the column, Home / End
//    (the visual line; Ctrl: the text), Page Up / Down, Backspace / Delete
//    (Ctrl: words), Enter: new line, Ctrl+Enter: on_submit, Ctrl+A/C/X/V,
//    undo / redo (Ctrl+Z / Ctrl+Y / Ctrl+Shift+Z); Tab moves the focus on
//  - mouse: click, Shift+click, drag; double click: word, triple: paragraph
//  - input methods compose inline at the caret
//
// Offsets are byte offsets into the UTF-8 text, on character boundaries.
// Each paragraph's shaping and wrapping is cached: an edit re-lays out only
// the paragraphs it changed.
class PURE_API text_editor_element : public element
{
public:
    explicit text_editor_element(std::string           text  = {},
                                 font_descr const&     font  = {},
                                 text_box_style const& style = {});

    std::function<void(std::string const&)> on_change; // after every edit by the user
    std::function<void(std::string const&)> on_submit; // Ctrl+Enter

    bool word_wrap         = true;
    bool show_line_numbers = false; // per paragraph, in a gutter on the left
    int  min_rows          = 4;     // minimum height, in lines

    std::string const& get_text() const { return _text; }
    void               set_text(std::string text); // no on_change; clears the undo history
    void               set_placeholder(std::string text);

    bool        is_focused() const { return _focused; }
    std::size_t caret() const { return _caret; }
    std::size_t selection_start() const { return std::min(_anchor, _caret); }
    std::size_t selection_end() const { return std::max(_anchor, _caret); }
    void        select(std::size_t anchor, std::size_t caret);
    void        select_all() { select(0, _text.size()); }
    std::size_t line_count() const { return _lines.size(); } // visual lines, as of the last layout

    // Editing from the program, recorded for undo like the user's edits
    // (e.g. find and replace). The caret goes after the new text.
    void replace(std::size_t from, std::size_t to, std::string_view text);

    // Edits between begin and end are one undo step (e.g. "replace all"),
    // and on_change is called once, at the end. Nestable.
    void begin_edit_group();
    void end_edit_group();

    // Ranges [from, to) drawn behind the text (e.g. search matches). They do
    // not follow edits: set them again from on_change if they should.
    void set_highlights(std::vector<std::pair<std::size_t, std::size_t>> ranges,
                        color c = rgba(230, 180, 60, 90));

    bool undo();
    bool redo();
    bool can_undo() const { return !_undo.empty(); }
    bool can_redo() const { return !_redo.empty(); }
    void clear_history();

    // element
    view_limits limits(basic_context const& ctx) const override;
    void        draw(context const& ctx) override;
    bool        wants_control() const override { return true; }
    bool        wants_focus() const override { return true; }
    void        begin_focus(context const& ctx) override;
    void        end_focus(context const& ctx) override;
    bool        click(context const& ctx, mouse_button btn) override;
    void        drag(context const& ctx, mouse_button btn) override;
    bool        key(context const& ctx, key_info k) override;
    bool        text(context const& ctx, text_info info) override;
    bool        composition(context const& ctx, composition_info const& info) override;
    bool        cursor(context const& ctx, point p, cursor_tracking status) override;
    bool        scroll(context const& ctx, point dir, point p) override;

private:
    struct line
    {
        std::size_t begin, end; // byte range in the displayed text, without the '\n'
        text_layout layout;
        int         paragraph = -1; // on a paragraph's first line: its index
    };
    struct segment // a wrapped line of one paragraph, relative to it
    {
        std::size_t begin, end;
        text_layout layout;
    };
    enum class edit_kind
    {
        typing,
        deleting,
        other,
        recorded
    };
    struct snapshot
    {
        std::string text;
        std::size_t caret, anchor;
    };

    // layout
    rect                 inner(rect const& bounds) const;
    float                gutter_width() const;
    void                 build(float width) const; // _lines for the displayed text at width
    void                 build(context const& ctx) const { build(inner(ctx.bounds).width()); }
    std::vector<segment> wrap(std::string const& paragraph, float width) const;
    std::string          displayed() const; // the text, with the composition at the caret
    std::size_t          line_of(std::size_t offset, bool upstream) const;
    point       caret_point(std::size_t offset, bool upstream) const; // relative to the text origin
    std::size_t offset_at(context const& ctx, point p, bool& upstream) const;
    bool        soft_break_after(std::size_t line) const; // wrapped, not a '\n'

    // editing
    bool has_selection() const { return _anchor != _caret; }
    void replace_selection(std::string_view with, edit_kind kind = edit_kind::other);
    void edited();
    void move_caret(std::size_t to, bool extend, bool keep_column = false, bool upstream = false);
    void record(edit_kind kind);
    bool restore(std::vector<snapshot>& from, std::vector<snapshot>& to);
    int  visible_rows(context const& ctx) const;

    std::string    _text;
    font_descr     _font;
    text_box_style _style;
    float          _line_height = 0, _ascent = 0, _descent = 0, _leading = 0;
    text_layout    _placeholder;

    std::string _composition;
    std::size_t _composition_caret = 0;

    std::size_t _caret = 0, _anchor = 0;
    bool        _upstream = false; // at a soft line break: the end of the upper line
    float       _column   = -1;    // Up / Down keep this x (-1: take the caret's)
    point       _scroll;
    bool        _reveal = true; // scroll the caret into view at the next draw

    bool        _focused = false, _dragging = false, _hovering = false;
    double      _blink_start = 0;
    std::size_t _drag_origin = 0;

    std::vector<snapshot> _undo, _redo;
    edit_kind             _last_edit        = edit_kind::other;
    double                _last_edit_time   = 0;
    int                   _group_depth      = 0;
    bool                  _changed_in_group = false;

    std::vector<std::pair<std::size_t, std::size_t>> _highlights;
    color                                            _highlight_color;
    float                                            _digit_width = 0;

    mutable std::vector<line> _lines;
    mutable std::string       _built_text;
    mutable float             _built_width = -2;
    mutable bool              _built_wrap  = true;
    mutable std::unordered_map<std::string, std::vector<segment>>
        _wrap_cache; // per paragraph, at _built_width
};

inline text_editor_element
text_editor(std::string text = {}, font_descr const& font = {}, text_box_style const& style = {})
{
    return text_editor_element{std::move(text), font, style};
}
} // namespace pure
