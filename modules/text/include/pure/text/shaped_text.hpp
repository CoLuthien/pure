#pragma once

#include <pure/ui/export.hpp>
#include <pure/text/font.hpp>

#include <cstdint>
#include <memory>
#include <string_view>
#include <vector>

namespace pure
{
// A glyph positioned relative to the text origin (left end of the baseline),
// logical units, y down.
struct shaped_glyph
{
    std::uint32_t index;
    float         x;
    float         y;
};

// Consecutive glyphs from one face.
struct glyph_run
{
    std::shared_ptr<text::face> face;
    std::vector<shaped_glyph>   glyphs;
};

// UTF-8 text shaped with a font (HarfBuzz), split into runs by fallback face.
// Immutable and cheap to copy: shape once, draw many times.
//
// Single line, left-to-right only for now (no bidi, no line breaking).
class PURE_API shaped_text
{
public:
    shaped_text();
    shaped_text(pure::font const& f, std::string_view utf8);

    pure::font const&             get_font() const;
    float                         width() const;
    text_metrics                  metrics() const;
    std::vector<glyph_run> const& runs() const;
    bool                          empty() const;

    // Caret: x of a byte offset in the text (offsets inside a cluster, e.g. a
    // ligature, map to the cluster's start), and the caret offset nearest to x.
    float       caret_x(std::size_t byte_offset) const;
    std::size_t hit(float x) const;

private:
    struct data;
    std::shared_ptr<data const> _data;
};
} // namespace pure
