#pragma once

#include <pure/core/point.hpp>

namespace pure
{
enum modifier : int
{
    mod_shift   = 1 << 0,
    mod_control = 1 << 1,
    mod_alt     = 1 << 2,
    mod_super   = 1 << 3,
};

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
    escape = 256,
    enter,
    tab,
    backspace,
    left,
    right,
    up,
    down,
    // TODO: complete key table
};

struct key_info
{
    key_code   key       = key_code::unknown;
    key_action action    = key_action::press;
    int        modifiers = 0;
};

struct text_info
{
    char32_t codepoint = 0;
    int      modifiers = 0;
};
} // namespace pure
