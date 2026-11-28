#pragma once

#include <pure/ui/export.hpp>
#include <pure/ui/font.hpp>

#include <memory>
#include <string>
#include <string_view>

namespace pure
{
// A line of UTF-8 text resolved against a font and shaped, ready to measure
// and draw (canvas::fill_text). Shaping is the expensive part of text, so
// keep a text_layout for text you draw every frame. Immutable, cheap to copy.
//
// Single line, left-to-right only for now (no bidi, no line breaking).
// Characters the font lacks fall back to other installed fonts.
class PURE_API text_layout
{
public:
    text_layout(); // empty
    explicit text_layout(std::string_view utf8, font_descr const& font = {});

    std::string const& text() const;
    font_descr const&  font() const;
    text_metrics       metrics() const;
    float              width() const { return metrics().width; }
    bool               empty() const { return text().empty(); }

    // Caret positions, for editing: the x (from the text's left end) of a
    // byte offset into text(), and the caret byte offset nearest to x.
    float       caret_x(std::size_t byte_offset) const;
    std::size_t hit(float x) const;

    struct impl;
    impl const& get_impl() const; // internal

private:
    std::shared_ptr<impl const> _impl;
};

// Size of a line of text (shapes it; prefer text_layout for repeated use).
PURE_API text_metrics measure_text(std::string_view utf8, font_descr const& font = {});

// Vertical metrics of a font (ascent, descent, leading, line height).
PURE_API font_metrics measure_font(font_descr const& font = {});
} // namespace pure
