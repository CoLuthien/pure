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

// A coverage mask cut into tiles of `tile` x `tile` physical pixels, on a
// grid aligned to the path's origin: only tiles crossed by an edge carry
// pixels; fully covered tiles become solid runs, empty ones are left out. So
// memory (and atlas space) follows the outline's length, not its area.
//
// Small masks (up to whole_mask_limit pixels) are not worth cutting: they
// come back as a single edge 'tile' of the mask's own size.
struct tiled_mask
{
    static constexpr int tile = 32;

    struct edge_tile
    {
        int                       x, y, w, h; // physical pixels (a tile, or a whole small mask)
        std::vector<std::uint8_t> pixels;     // w x h, rows top to bottom
    };
    struct solid_run
    {
        int ty, tx0, tx1; // tiles [tx0, tx1) on row ty are fully covered
    };

    std::vector<edge_tile> edges;
    std::vector<solid_run> solids;

    bool empty() const { return edges.empty() && solids.empty(); }
};

// The path's points are scaled by `scale` (logical -> physical) and shifted
// by (dx, dy) physical pixels (the sub-pixel part of the draw position).
// Whole masks rasterize faster (one pass, no sorting); tiles save atlas space.
inline constexpr std::size_t whole_mask_limit = 256 * 256;

PURE_API tiled_mask rasterize_fill_tiled(path const& p,
                                         float       scale,
                                         float       dx,
                                         float       dy,
                                         fill_rule_t rule,
                                         std::size_t whole_limit = whole_mask_limit);
PURE_API tiled_mask rasterize_stroke_tiled(path const&         p,
                                           float               scale,
                                           float               dx,
                                           float               dy,
                                           stroke_style const& style,
                                           std::size_t         whole_limit = whole_mask_limit);

// Whole masks (tests, small shapes).
PURE_API coverage_mask
rasterize_fill(path const& p, float scale, float dx, float dy, fill_rule_t rule);
PURE_API coverage_mask
rasterize_stroke(path const& p, float scale, float dx, float dy, stroke_style const& style);
} // namespace pure::text
