#pragma once

// Internal: what a public pure::text_layout holds.

#include <pure/ui/text_layout.hpp>
#include <pure/text/font.hpp>
#include <pure/text/shaped_text.hpp>

#include <string>

namespace pure
{
struct text_layout::impl
{
    std::string text;
    font_descr  descr;
    pure::font  font;
    shaped_text shaped;
};

// Resolved fonts, cached by description (UI thread).
pure::font const& resolve_font(font_descr const& descr);
} // namespace pure
