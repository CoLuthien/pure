// Shared by the Linux backends (Wayland, X11).
#pragma once

#include <pure/ui/input.hpp>

#include <xkbcommon/xkbcommon.h>

#include <cstddef>
#include <cstdlib>
#include <string>
#include <string_view>

namespace pure::host
{
// PURE_SCALE_FACTOR multiplies the output scale (debugging aid).
inline float
user_scale_factor()
{
    static float const factor = [] {
        char const* s = std::getenv("PURE_SCALE_FACTOR");
        if (!s) return 1.0f;
        float const f = std::strtof(s, nullptr);
        return f > 0.0f ? f : 1.0f;
    }();
    return factor;
}

// Decodes UTF-8 (invalid bytes are skipped).
inline std::u32string
decode_utf8(std::string_view s)
{
    std::u32string out;
    for (std::size_t i = 0; i < s.size();)
    {
        auto const b = static_cast<unsigned char>(s[i]);
        int        n = b < 0x80 ? 1 : (b >> 5) == 6 ? 2 : (b >> 4) == 14 ? 3 : (b >> 3) == 30 ? 4 : 0;
        if (n == 0 || i + n > s.size())
        {
            ++i;
            continue;
        }
        char32_t cp = n == 1 ? b : b & (0x7F >> n);
        for (int k = 1; k < n; ++k) cp = (cp << 6) | (static_cast<unsigned char>(s[i + k]) & 0x3F);
        out += cp;
        i += n;
    }
    return out;
}

inline void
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

// The locale that selects the compose (dead key) table.
inline char const*
compose_locale()
{
    char const* locale = std::getenv("LC_ALL");
    if (!locale || !*locale) locale = std::getenv("LC_CTYPE");
    if (!locale || !*locale) locale = std::getenv("LANG");
    if (!locale || !*locale) locale = "C";
    return locale;
}

inline key_code
keysym_to_key(xkb_keysym_t sym)
{
    if (sym >= XKB_KEY_a && sym <= XKB_KEY_z) return static_cast<key_code>('A' + (sym - XKB_KEY_a));
    if (sym >= XKB_KEY_A && sym <= XKB_KEY_Z) return static_cast<key_code>(sym);
    if (sym >= XKB_KEY_0 && sym <= XKB_KEY_9) return static_cast<key_code>(sym);
    switch (sym)
    {
    case XKB_KEY_space:
        return key_code::space;
    case XKB_KEY_Escape:
        return key_code::escape;
    case XKB_KEY_Return:
    case XKB_KEY_KP_Enter:
        return key_code::enter;
    case XKB_KEY_Tab:
    case XKB_KEY_ISO_Left_Tab:
        return key_code::tab;
    case XKB_KEY_BackSpace:
        return key_code::backspace;
    case XKB_KEY_Left:
    case XKB_KEY_KP_Left:
        return key_code::left;
    case XKB_KEY_Right:
    case XKB_KEY_KP_Right:
        return key_code::right;
    case XKB_KEY_Up:
    case XKB_KEY_KP_Up:
        return key_code::up;
    case XKB_KEY_Down:
    case XKB_KEY_KP_Down:
        return key_code::down;
    case XKB_KEY_Home:
    case XKB_KEY_KP_Home:
        return key_code::home;
    case XKB_KEY_End:
    case XKB_KEY_KP_End:
        return key_code::end;
    case XKB_KEY_Page_Up:
    case XKB_KEY_KP_Page_Up:
        return key_code::page_up;
    case XKB_KEY_Page_Down:
    case XKB_KEY_KP_Page_Down:
        return key_code::page_down;
    case XKB_KEY_Insert:
    case XKB_KEY_KP_Insert:
        return key_code::insert;
    case XKB_KEY_Delete:
    case XKB_KEY_KP_Delete:
        return key_code::del;
    default:
        return key_code::unknown;
    }
}
} // namespace pure::host
