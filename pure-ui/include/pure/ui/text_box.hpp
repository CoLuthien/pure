#pragma once

#include <pure/ui/color.hpp>
#include <pure/ui/element.hpp>
#include <pure/ui/font.hpp>
#include <pure/ui/text_layout.hpp>

#include <cstddef>
#include <functional>
#include <string>
#include <vector>

namespace pure
{
struct text_box_style
{
    color text         = rgba(235, 235, 240);
    color placeholder  = rgba(130, 130, 140);
    color background   = rgba(28, 28, 32);
    color border       = rgba(80, 80, 90);
    color focus_border = rgba(80, 140, 230);
    color selection    = rgba(80, 140, 230, 90);
    color caret        = rgba(235, 235, 240);

    float corner_radius = 6.0f;
    float border_width  = 1.0f;
    float padding_x     = 8.0f;
    float padding_y     = 6.0f;
};

// Single-line text editing: caret, selection (mouse, shift + keys, double
// click = word), clipboard (Ctrl+C/X/V, Ctrl+A), word jumps with Ctrl, and
// input methods (e.g. Hangul is composed inline, underlined, at the caret).
//
// Offsets are byte offsets into the UTF-8 text, always on character
// boundaries. TODO: undo/redo, multi-line.
class PURE_API text_box_element : public element
{
public:
    explicit text_box_element(std::string           text  = {},
                              font_descr const&     font  = {},
                              text_box_style const& style = {});

    std::function<void(std::string const&)> on_change; // after every edit by the user
    std::function<void(std::string const&)>
        on_enter; // Enter pressed (unset: Enter is left to others)

    std::string const& get_text() const { return _text; }
    void               set_text(std::string text); // no on_change
    void               set_placeholder(std::string text);

    bool        is_focused() const { return _focused; }
    std::size_t caret() const { return _caret; }
    std::size_t selection_start() const { return _anchor < _caret ? _anchor : _caret; }
    std::size_t selection_end() const { return _anchor < _caret ? _caret : _anchor; }
    void        select(std::size_t anchor, std::size_t caret);
    void        select_all() { select(0, _text.size()); }

    // Its own edit history (Ctrl+Z / Ctrl+Y / Ctrl+Shift+Z while focused).
    // Typing in a row is one step; set_text() clears it. With nothing left
    // to undo, the keys are left unhandled (window::on_key: the app's undo).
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

private:
    rect               inner(rect const& bounds) const;
    std::size_t        offset_at(context const& ctx, float x) const;
    text_layout const& display() const { return _composition.empty() ? _layout : _display; }
    bool               has_selection() const { return _anchor != _caret; }
    enum class edit_kind
    {
        typing,
        deleting,
        other,
        recorded // already recorded by the caller
    };
    struct snapshot
    {
        std::string text;
        std::size_t caret, anchor;
    };
    static constexpr std::size_t max_history = 200;

    void record(edit_kind kind); // before an edit
    bool restore(std::vector<snapshot>& from, std::vector<snapshot>& to);
    void replace_selection(std::string_view with,
                           edit_kind        kind = edit_kind::other); // the edit primitive
    void edited();                                                    // after the text changed
    void move_caret(std::size_t to, bool extend);
    void restart_blink();

    std::string    _text;
    font_descr     _font;
    text_box_style _style;
    text_layout    _layout;      // _text
    text_layout    _placeholder; // shown when empty
    float          _line_height = 0.0f;

    std::string _composition; // IME preedit, shown at the caret, not part of _text
    std::size_t _composition_caret = 0;
    text_layout _display; // _text with the composition inserted

    std::size_t _caret = 0, _anchor = 0;
    float       _scroll      = 0.0f; // horizontal, keeps the caret visible
    bool        _focused     = false;
    bool        _dragging    = false;
    double      _blink_start = 0.0;

    std::vector<snapshot> _undo, _redo;
    edit_kind             _last_edit      = edit_kind::other;
    double                _last_edit_time = 0.0;
};

inline text_box_element
text_box(std::string text = {}, font_descr const& font = {}, text_box_style const& style = {})
{
    return text_box_element{std::move(text), font, style};
}
} // namespace pure
