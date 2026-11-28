#pragma once

// Internal: anti-aliased path rasterization (FreeType's rasterizer/stroker),
// into coverage masks the renderer draws like glyphs.

#include <pure/ui/export.hpp>
#include <pure/ui/path.hpp>

#include <cstdint>
#include <vector>

namespace pure::text
{
enum class fill_rule_t
{
    nonzero,
    even_odd
};

struct stroke_style
{
    float width       = 1.0f; // logical
    int   cap         = 0;    // 0 butt, 1 round, 2 square
    int   join        = 0;    // 0 miter, 1 round, 2 bevel
    float miter_limit = 10.0f;
};

// R8 coverage, rows top to bottom. left/top: position of the mask's top-left
// corner in physical pixels, relative to the path's origin.
struct coverage_mask
{
    int                       left = 0, top = 0, width = 0, height = 0;
    std::vector<std::uint8_t> pixels;
};

// The path's points are scaled by `scale` (logical -> physical) and shifted
// by (dx, dy) physical pixels (the sub-pixel part of the draw position).
PURE_API coverage_mask
rasterize_fill(path const& p, float scale, float dx, float dy, fill_rule_t rule);
PURE_API coverage_mask
rasterize_stroke(path const& p, float scale, float dx, float dy, stroke_style const& style);
} // namespace pure::text
