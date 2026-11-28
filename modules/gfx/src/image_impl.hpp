#pragma once

#include <pure/ui/image.hpp>

#include <algorithm>
#include <cstdint>
#include <vector>

namespace pure
{
// CPU side of an image: premultiplied RGBA8, tightly packed, plus a short log
// of changed regions so each window's GPU copy uploads only what changed.
struct image::impl
{
    struct change
    {
        std::uint64_t version; // the version this change produced
        int           x, y, w, h;
    };

    std::uint64_t             id    = 0; // unique for the process (cache key)
    int                       width = 0, height = 0;
    bool                      tinted = false;
    std::vector<std::uint8_t> pixels;

    std::uint64_t       version     = 1;
    std::uint64_t       logged_from = 1; // changes after this version are in `changes`
    std::vector<change> changes;

    static constexpr std::size_t max_changes = 32;

    // The region to upload for a copy at version `have` (0: none yet).
    // Returns false if nothing changed; full = the whole image.
    bool changed_since(std::uint64_t have, int& x, int& y, int& w, int& h) const
    {
        if (have == version) return false;
        if (have == 0 || have < logged_from)
        {
            x = y = 0, w = width, h = height;
            return true;
        }
        int x0 = width, y0 = height, x1 = 0, y1 = 0;
        for (auto const& c : changes)
        {
            if (c.version <= have) continue;
            x0 = std::min(x0, c.x), y0 = std::min(y0, c.y);
            x1 = std::max(x1, c.x + c.w), y1 = std::max(y1, c.y + c.h);
        }
        if (x1 <= x0 || y1 <= y0) return false;
        x = x0, y = y0, w = x1 - x0, h = y1 - y0;
        return true;
    }
};
} // namespace pure
