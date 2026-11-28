#pragma once

#include <pure/ui/export.hpp>
#include <pure/ui/point.hpp>

#include <cstddef>
#include <string>

namespace pure
{
enum modifier : int
{
    mod_shift   = 1 << 0,
    mod_control = 1 << 1,
    mod_alt     = 1 << 2,
    mod_super   = 1 << 3,
};

// Modifier keys held right now (mod_* flags), e.g. for Ctrl+wheel in scroll().
PURE_API int keyboard_modifiers();

enum class mouse_button_kind
{
    left,
    middle,
    right
};

struct mouse_button
{
    bool              down       = false;
    int               num_clicks = 0;
    mouse_button_kind kind       = mouse_button_kind::left;
    int               modifiers  = 0;
    point             pos;
};

enum class key_action
{
    release,
    press,
    repeat
};

enum class key_code : int
{
    unknown = -1,
    space   = 32,
    // printable keys follow ASCII ...
    // letters are their upper-case ASCII code ('A'..'Z'), digits '0'..'9'
    escape = 256,
    enter,
    tab,
    backspace,
    left,
    right,
    up,
    down,
    home,
    end,
    page_up,
    page_down,
    insert,
    del, // Delete
    // TODO: function keys, keypad
};

struct key_info
{
    key_code   key       = key_code::unknown;
    key_action action    = key_action::press;
    int        modifiers = 0;
};

// A committed character (typed, or the result of an input method).
struct text_info
{
    char32_t codepoint = 0;
    int      modifiers = 0;
};

// Text being composed by an input method (e.g. a Hangul syllable before it
// is complete). Not part of the text yet: show it at the caret, underlined.
// It is replaced by text events when committed; empty text ends composition.
struct composition_info
{
    std::string text;       // UTF-8
    std::size_t cursor = 0; // byte offset of the IME's cursor within `text`
};

enum class cursor_type
{
    arrow,
    ibeam,
    hand,
    h_resize,
    v_resize,
};
} // namespace pure
