#pragma once

// Internal (not part of the public API; font_descr is).

#include <pure/ui/export.hpp>
#include <pure/ui/font.hpp>

#include <memory>
#include <vector>

namespace pure
{
namespace text
{
class face;
}

// Logical units. Line height = ascent + descent + leading.
struct font_metrics
{
    float ascent  = 0.0f;
    float descent = 0.0f; // positive, below the baseline
    float leading = 0.0f;
};

// A resolved font: the requested face plus fallback faces (for characters it
// lacks, e.g. Hangul in a Latin-only font), at a size. Cheap to copy.
// Font files are looked up once per process and cached.
class PURE_API font
{
public:
    font(); // platform UI font, 14
    explicit font(font_descr const& descr);

    font_descr const& descr() const;
    float             size() const;
    font_metrics      metrics() const;
    float             line_height() const;

    // [0] is the primary face, the rest are fallbacks, in order.
    std::vector<std::shared_ptr<text::face>> const& faces() const;

    struct impl;

private:
    std::shared_ptr<impl const> _impl;
};
} // namespace pure
