#pragma once

// UTF-8 and timing helpers shared by the text editing elements (internal).

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <string>

namespace pure::text_edit
{
constexpr double blink_half = 0.53; // seconds the caret is on, then off

inline double
now()
{
    using clock = std::chrono::steady_clock;
    return std::chrono::duration<double>(clock::now().time_since_epoch()).count();
}

inline bool
continuation(char c)
{
    return (static_cast<unsigned char>(c) & 0xC0) == 0x80;
}

inline std::size_t
next_char(std::string const& s, std::size_t i)
{
    if (i >= s.size()) return s.size();
    ++i;
    while (i < s.size() && continuation(s[i]))
        ++i;
    return i;
}

inline std::size_t
prev_char(std::string const& s, std::size_t i)
{
    if (i == 0) return 0;
    --i;
    while (i > 0 && continuation(s[i]))
        --i;
    return i;
}

inline bool
is_space(char c)
{
    return c == ' ' || c == '\t' || c == '\n';
}

inline std::size_t
next_word(std::string const& s, std::size_t i) // to the end of the next word
{
    while (i < s.size() && is_space(s[i]))
        i = next_char(s, i);
    while (i < s.size() && !is_space(s[i]))
        i = next_char(s, i);
    return i;
}

inline std::size_t
prev_word(std::string const& s, std::size_t i) // to the start of the previous word
{
    while (i > 0 && is_space(s[prev_char(s, i)]))
        i = prev_char(s, i);
    while (i > 0 && !is_space(s[prev_char(s, i)]))
        i = prev_char(s, i);
    return i;
}

inline std::size_t
on_boundary(std::string const& s, std::size_t i)
{
    i = std::min(i, s.size());
    while (i > 0 && i < s.size() && continuation(s[i]))
        --i;
    return i;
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

// Clipboard text for editing: CRLF / CR -> LF; single line: newlines and tabs -> spaces.
inline std::string
clean_paste(std::string s, bool multiline)
{
    std::string out;
    out.reserve(s.size());
    for (std::size_t i = 0; i < s.size(); ++i)
    {
        char c = s[i];
        if (c == '\r')
        {
            if (i + 1 < s.size() && s[i + 1] == '\n') continue;
            c = '\n';
        }
        if (!multiline && c == '\n') c = ' ';
        if (c == '\t') c = ' ';
        out += c;
    }
    return out;
}
} // namespace pure::text_edit
