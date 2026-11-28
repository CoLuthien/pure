#pragma once

#include <pure/core/export.hpp>

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace pure::text
{
// 8-bit coverage bitmap, rows top-down, pitch = width.
struct glyph_bitmap
{
    int                       width  = 0;
    int                       height = 0;
    int                       left   = 0; // from the pen position to the left edge
    int                       top    = 0; // from the baseline up to the top edge
    std::vector<std::uint8_t> pixels;
};

// One font file face (FreeType + HarfBuzz). Faces are cached for the life of
// the process, so a face pointer is a stable identity (e.g. for glyph caches).
class PURE_API face
{
public:
    struct impl;

    explicit face(std::unique_ptr<impl> i);
    ~face();
    face(face const&)            = delete;
    face& operator=(face const&) = delete;

    std::string const& family() const;
    bool               has_char(char32_t codepoint) const;

    // Renders a glyph at `pixel_size` (em size in physical pixels).
    glyph_bitmap rasterize(std::uint32_t glyph, float pixel_size) const;

    impl& get_impl() const { return *_impl; } // text module internal

private:
    std::unique_ptr<impl> _impl;
};
} // namespace pure::text
