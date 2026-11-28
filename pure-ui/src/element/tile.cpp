#include <pure/ui/tile.hpp>

#include <algorithm>

namespace pure
{
namespace
{
struct tile_info
{
    float min;
    float max;
    float stretch;
};

// Gives each tile its minimum, then shares the remaining space by stretch
// factor, never exceeding a tile's maximum (space a capped tile can't take
// is re-shared among the others). Returns the edges: n + 1 offsets.
std::vector<float>
distribute(std::vector<tile_info> const& tiles, float available)
{
    std::size_t const  n = tiles.size();
    std::vector<float> sizes(n);
    float              remaining = available;
    for (std::size_t i = 0; i < n; ++i)
    {
        sizes[i] = tiles[i].min;
        remaining -= tiles[i].min;
    }

    for (std::size_t pass = 0; pass <= n && remaining > 0.001f; ++pass)
    {
        float total_stretch = 0.0f;
        for (std::size_t i = 0; i < n; ++i)
            if (tiles[i].stretch > 0.0f && sizes[i] < tiles[i].max)
                total_stretch += tiles[i].stretch;
        if (total_stretch <= 0.0f) break;

        float used = 0.0f;
        for (std::size_t i = 0; i < n; ++i)
        {
            if (tiles[i].stretch <= 0.0f || sizes[i] >= tiles[i].max) continue;
            float const grown =
                std::min(sizes[i] + remaining * tiles[i].stretch / total_stretch, tiles[i].max);
            used += grown - sizes[i];
            sizes[i] = grown;
        }
        remaining -= used;
    }

    std::vector<float> edges(n + 1, 0.0f);
    for (std::size_t i = 0; i < n; ++i)
        edges[i + 1] = edges[i] + sizes[i];
    return edges;
}

rect
tile_bounds(std::vector<float> const& edges, std::size_t ix, rect const& b, bool vertical)
{
    if (ix + 1 >= edges.size()) return b; // not laid out yet
    if (vertical) return {b.left, b.top + edges[ix], b.right, b.top + edges[ix + 1]};
    return {b.left + edges[ix], b.top, b.left + edges[ix + 1], b.bottom};
}
} // namespace

// ---------------------------------------------------------------------------- vtile

view_limits
vtile_element::limits(basic_context const& ctx) const
{
    if (empty()) return {{0.0f, 0.0f}, {0.0f, 0.0f}}; // nothing to show: takes no space

    view_limits l{{0.0f, 0.0f}, {full_extent, 0.0f}};
    for (std::size_t i = 0; i < size(); ++i)
    {
        auto const el = at(i).limits(ctx);
        l.min.y += el.min.y;
        l.max.y += el.max.y;
        l.min.x = std::max(l.min.x, el.min.x);
        l.max.x = std::min(l.max.x, el.max.x);
    }
    l.max.x = std::max(l.max.x, l.min.x);
    l.max.y = std::min(l.max.y, full_extent);
    return l;
}

void
vtile_element::layout(context const& ctx)
{
    std::vector<tile_info> tiles;
    tiles.reserve(size());
    for (std::size_t i = 0; i < size(); ++i)
    {
        auto const el = at(i).limits(ctx);
        tiles.push_back({el.min.y, el.max.y, at(i).stretch().y});
    }
    _tiles = distribute(tiles, ctx.bounds.height());
    composite_base::layout(ctx);
}

rect
vtile_element::bounds_of(context const& ctx, std::size_t index) const
{
    return tile_bounds(_tiles, index, ctx.bounds, true);
}

// ---------------------------------------------------------------------------- htile

view_limits
htile_element::limits(basic_context const& ctx) const
{
    if (empty()) return {{0.0f, 0.0f}, {0.0f, 0.0f}}; // nothing to show: takes no space

    view_limits l{{0.0f, 0.0f}, {0.0f, full_extent}};
    for (std::size_t i = 0; i < size(); ++i)
    {
        auto const el = at(i).limits(ctx);
        l.min.x += el.min.x;
        l.max.x += el.max.x;
        l.min.y = std::max(l.min.y, el.min.y);
        l.max.y = std::min(l.max.y, el.max.y);
    }
    l.max.y = std::max(l.max.y, l.min.y);
    l.max.x = std::min(l.max.x, full_extent);
    return l;
}

void
htile_element::layout(context const& ctx)
{
    std::vector<tile_info> tiles;
    tiles.reserve(size());
    for (std::size_t i = 0; i < size(); ++i)
    {
        auto const el = at(i).limits(ctx);
        tiles.push_back({el.min.x, el.max.x, at(i).stretch().x});
    }
    _tiles = distribute(tiles, ctx.bounds.width());
    composite_base::layout(ctx);
}

rect
htile_element::bounds_of(context const& ctx, std::size_t index) const
{
    return tile_bounds(_tiles, index, ctx.bounds, false);
}
} // namespace pure
