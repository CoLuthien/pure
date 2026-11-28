#include <pure/text/raster.hpp>

#include "face_impl.hpp"

#include FT_OUTLINE_H
#include FT_STROKER_H

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <memory>

namespace pure::text
{
namespace
{
// FreeType's y axis points up: y is negated, which keeps memory rows of the
// rendered bitmap top to bottom (FT row y = screen row -y - 1).
struct to_ft
{
    float scale, dx, dy;

    FT_Vector operator()(point p) const
    {
        return {FT_Pos(std::lround((p.x * scale + dx) * 64.0f)),
                FT_Pos(std::lround(-(p.y * scale + dy) * 64.0f))};
    }
};

// path -> FT_Outline (contours implicitly closed, as fills are).
struct outline_builder
{
    std::vector<FT_Vector>      points;
    std::vector<unsigned char>  tags;
    std::vector<unsigned short> contours;

    void end_contour()
    {
        auto const first = contours.empty() ? std::size_t{0} : std::size_t(contours.back()) + 1;
        if (points.size() <= first) return;
        if (points.size() - first < 2) // a lone point: nothing to fill
        {
            points.resize(first);
            tags.resize(first);
            return;
        }
        contours.push_back((unsigned short)(points.size() - 1));
    }

    void add(FT_Vector v, unsigned char tag)
    {
        points.push_back(v);
        tags.push_back(tag);
    }

    FT_Outline outline(bool even_odd)
    {
        FT_Outline o{};
        o.n_points   = short(points.size());
        o.n_contours = short(contours.size());
        o.points     = points.data();
        o.tags       = tags.data();
        o.contours   = contours.data();
        o.flags      = even_odd ? FT_OUTLINE_EVEN_ODD_FILL : FT_OUTLINE_NONE;
        return o;
    }
};

// Calls f(FT_Library, FT_Outline&) with the fill outline of p; returns R{}
// if there is nothing to render.
template <typename R, typename F>
R
with_fill_outline(path const& p, float scale, float dx, float dy, fill_rule_t rule, F f)
{
    auto const lib = ft_library();
    if (!lib || p.empty()) return R{};

    to_ft const     ft{scale, dx, dy};
    outline_builder b;
    auto const&     pts = p.points();
    std::size_t     i   = 0;
    for (auto v : p.verbs())
    {
        switch (v)
        {
        case path::verb::move:
            b.end_contour();
            b.add(ft(pts[i++]), FT_CURVE_TAG_ON);
            break;
        case path::verb::line:
            b.add(ft(pts[i++]), FT_CURVE_TAG_ON);
            break;
        case path::verb::quad:
            b.add(ft(pts[i++]), FT_CURVE_TAG_CONIC);
            b.add(ft(pts[i++]), FT_CURVE_TAG_ON);
            break;
        case path::verb::cubic:
            b.add(ft(pts[i++]), FT_CURVE_TAG_CUBIC);
            b.add(ft(pts[i++]), FT_CURVE_TAG_CUBIC);
            b.add(ft(pts[i++]), FT_CURVE_TAG_ON);
            break;
        case path::verb::close:
            b.end_contour();
            break;
        }
    }
    b.end_contour();
    if (b.points.empty() || b.points.size() > 32767) return R{}; // FT_Outline limit

    auto outline = b.outline(rule == fill_rule_t::even_odd);
    return f(lib.get(), outline);
}

// Same for the outline of p's stroke (FreeType's stroker).
template <typename R, typename F>
R
with_stroke_outline(path const& p, float scale, float dx, float dy, stroke_style const& style, F f)
{
    auto const lib = ft_library();
    if (!lib || p.empty() || style.width <= 0) return R{};

    FT_Stroker stroker = nullptr;
    if (FT_Stroker_New(lib.get(), &stroker) != 0) return R{};
    std::unique_ptr<FT_StrokerRec_, decltype(&FT_Stroker_Done)> guard{stroker, &FT_Stroker_Done};

    static constexpr FT_Stroker_LineCap caps[] = {
        FT_STROKER_LINECAP_BUTT, FT_STROKER_LINECAP_ROUND, FT_STROKER_LINECAP_SQUARE};
    static constexpr FT_Stroker_LineJoin joins[] = {
        FT_STROKER_LINEJOIN_MITER_FIXED, FT_STROKER_LINEJOIN_ROUND, FT_STROKER_LINEJOIN_BEVEL};
    FT_Stroker_Set(stroker,
                   FT_Fixed(std::lround(style.width * scale * 0.5f * 64.0f)),
                   caps[std::clamp(style.cap, 0, 2)],
                   joins[std::clamp(style.join, 0, 2)],
                   FT_Fixed(std::lround(std::max(style.miter_limit, 1.0f) * 65536.0f)));

    // Feed the subpaths; each knows whether it is closed (verb::close).
    to_ft const ft{scale, dx, dy};
    auto const& verbs = p.verbs();
    auto const& pts   = p.points();
    std::size_t vi = 0, pi = 0;
    while (vi < verbs.size())
    {
        // find this subpath's extent and whether it closes
        std::size_t ve = vi + 1, pe = pi + 1, segments = 0;
        bool        closed = false;
        for (; ve < verbs.size() && verbs[ve] != path::verb::move; ++ve)
        {
            switch (verbs[ve])
            {
            case path::verb::line:
                pe += 1;
                ++segments;
                break;
            case path::verb::quad:
                pe += 2;
                ++segments;
                break;
            case path::verb::cubic:
                pe += 3;
                ++segments;
                break;
            case path::verb::close:
                closed = true;
                break;
            default:
                break;
            }
        }

        if (segments > 0)
        {
            FT_Vector start = ft(pts[pi]);
            FT_Stroker_BeginSubPath(stroker, &start, closed ? 0 : 1);
            std::size_t k = pi + 1;
            for (std::size_t v = vi + 1; v < ve; ++v)
            {
                switch (verbs[v])
                {
                case path::verb::line: {
                    FT_Vector to = ft(pts[k++]);
                    FT_Stroker_LineTo(stroker, &to);
                    break;
                }
                case path::verb::quad: {
                    FT_Vector c  = ft(pts[k++]);
                    FT_Vector to = ft(pts[k++]);
                    FT_Stroker_ConicTo(stroker, &c, &to);
                    break;
                }
                case path::verb::cubic: {
                    FT_Vector c1 = ft(pts[k++]);
                    FT_Vector c2 = ft(pts[k++]);
                    FT_Vector to = ft(pts[k++]);
                    FT_Stroker_CubicTo(stroker, &c1, &c2, &to);
                    break;
                }
                default:
                    break;
                }
            }
            FT_Stroker_EndSubPath(stroker);
        }
        vi = ve;
        pi = pe;
    }

    FT_UInt n_points = 0, n_contours = 0;
    if (FT_Stroker_GetCounts(stroker, &n_points, &n_contours) != 0 || n_points == 0) return R{};
    if (n_points > 32767 || n_contours > 32767) return R{};

    FT_Outline outline{};
    if (FT_Outline_New(lib.get(), n_points, FT_Int(n_contours), &outline) != 0) return R{};
    outline.n_points   = 0;
    outline.n_contours = 0;
    FT_Stroker_Export(stroker, &outline);
    outline.flags = FT_OUTLINE_NONE; // strokes are non-zero filled
    R result      = f(lib.get(), outline);
    FT_Outline_Done(lib.get(), &outline);
    return result;
}

// ---------------------------------------------------------------------------- whole mask

coverage_mask
render(FT_Library lib, FT_Outline& outline)
{
    coverage_mask m;
    if (outline.n_points == 0 || outline.n_contours == 0) return m;

    FT_BBox box;
    FT_Outline_Get_CBox(&outline, &box);
    long const x0 = box.xMin >> 6;        // floor
    long const y0 = box.yMin >> 6;        // floor
    long const x1 = (box.xMax + 63) >> 6; // ceil
    long const y1 = (box.yMax + 63) >> 6; // ceil
    long const w = x1 - x0, h = y1 - y0;
    if (w <= 0 || h <= 0 || w > 8192 || h > 8192) return m;

    FT_Outline_Translate(&outline, -x0 * 64, -y0 * 64);

    m.left   = int(x0);
    m.top    = int(-y1); // y was negated
    m.width  = int(w);
    m.height = int(h);
    m.pixels.assign(std::size_t(w) * std::size_t(h), 0);

    FT_Bitmap bitmap{};
    bitmap.rows       = unsigned(h);
    bitmap.width      = unsigned(w);
    bitmap.pitch      = int(w); // > 0: first row is the top
    bitmap.buffer     = m.pixels.data();
    bitmap.num_grays  = 256;
    bitmap.pixel_mode = FT_PIXEL_MODE_GRAY; // anti-aliased
    if (FT_Outline_Get_Bitmap(lib, &outline, &bitmap) != 0) return {};
    return m;
}

// ---------------------------------------------------------------------------- tiles

constexpr int T = tiled_mask::tile;
static_assert(T == 32, "full_rows is a 32-bit row mask");

int
floor_div(int a, int b)
{
    return a >= 0 ? a / b : -((-a + b - 1) / b);
}

// Spans from FreeType's rasterizer, sorted into tiles as they arrive. Fully
// covered rows of a tile only set a bit; a tile gets pixels once anything
// partial touches it, so interiors cost no memory.
struct tile_sorter
{
    struct tile_state
    {
        std::uint32_t             full_rows = 0; // rows fully covered (bit = row in tile)
        std::vector<std::uint8_t> pixels;        // allocated on first partial coverage

        void materialize()
        {
            if (!pixels.empty()) return;
            pixels.assign(std::size_t(T) * T, 0);
            for (int r = 0; r < T; ++r)
                if (full_rows & (1u << r)) std::memset(&pixels[std::size_t(r) * T], 255, T);
        }
    };

    int                     tx0, ty0, tw, th; // tile grid covering the outline
    int                     ox, oy;           // FreeType pixel origin the outline was moved by
    std::vector<tile_state> tiles;

    tile_state& at(int tx, int ty)
    {
        return tiles[std::size_t(ty - ty0) * std::size_t(tw) + std::size_t(tx - tx0)];
    }

    void span(int row, int x, int len, std::uint8_t coverage)
    {
        int const ty = floor_div(row, T);
        if (len <= 0 || ty < ty0 || ty >= ty0 + th || floor_div(x, T) < tx0 ||
            floor_div(x + len - 1, T) >= tx0 + tw)
            return; // outside the clip box: cannot happen, but never write out of bounds
        int const r  = row - ty * T;
        int const x1 = x + len;
        for (int tx = floor_div(x, T); tx * T < x1; ++tx)
        {
            int const lo = std::max(x, tx * T);
            int const hi = std::min(x1, tx * T + T);
            auto&     t  = at(tx, ty);
            if (coverage == 255 && lo == tx * T && hi == tx * T + T && t.pixels.empty())
            {
                t.full_rows |= 1u << r;
                continue;
            }
            t.materialize();
            std::memset(&t.pixels[std::size_t(r) * T + std::size_t(lo - tx * T)],
                        coverage,
                        std::size_t(hi - lo));
        }
    }

    static void callback(int y, int count, FT_Span const* spans, void* user)
    {
        // Span coordinates are unsigned (FreeType 2.14), so the outline was
        // moved to positive coordinates: move them back.
        auto&     self = *static_cast<tile_sorter*>(user);
        int const row  = -(y + self.oy) - 1; // FreeType rows go up
        for (int i = 0; i < count; ++i)
            self.span(row, int(spans[i].x) + self.ox, spans[i].len, spans[i].coverage);
    }

    tiled_mask finish()
    {
        tiled_mask m;
        for (int ty = ty0; ty < ty0 + th; ++ty)
        {
            int  run_start = 0;
            bool in_run    = false;
            auto end_run   = [&](int tx) {
                if (in_run) m.solids.push_back({ty, run_start, tx});
                in_run = false;
            };
            for (int tx = tx0; tx < tx0 + tw; ++tx)
            {
                auto& t     = at(tx, ty);
                bool  solid = false;
                if (t.pixels.empty())
                {
                    if (t.full_rows == 0xffffffffu)
                        solid = true;
                    else if (t.full_rows != 0)
                        t.materialize();
                }
                else
                {
                    solid = std::all_of(
                        t.pixels.begin(), t.pixels.end(), [](std::uint8_t v) { return v == 255; });
                    if (!solid && std::all_of(t.pixels.begin(), t.pixels.end(), [](std::uint8_t v) {
                            return v == 0;
                        }))
                        t.pixels.clear();
                }

                if (solid)
                {
                    if (!in_run) run_start = tx;
                    in_run = true;
                    continue;
                }
                end_run(tx);
                if (!t.pixels.empty())
                    m.edges.push_back({tx * T, ty * T, T, T, std::move(t.pixels)});
            }
            end_run(tx0 + tw);
        }
        return m;
    }
};

tiled_mask
render_tiled(FT_Library lib, FT_Outline& outline, std::size_t whole_limit)
{
    if (outline.n_points == 0 || outline.n_contours == 0) return {};

    FT_BBox box;
    FT_Outline_Get_CBox(&outline, &box);
    long const x0 = box.xMin >> 6, y0 = box.yMin >> 6;               // FreeType pixels
    long const x1 = (box.xMax + 63) >> 6, y1 = (box.yMax + 63) >> 6; // (exclusive)
    if (x1 <= x0 || y1 <= y0 || x1 - x0 > 30000 || y1 - y0 > 30000) return {};

    // small: one whole mask is cheaper than sorting spans into tiles
    if (std::size_t(x1 - x0) * std::size_t(y1 - y0) <= whole_limit && x1 - x0 < 1024 &&
        y1 - y0 < 1024)
    {
        auto       whole = render(lib, outline);
        tiled_mask m;
        if (whole.width > 0)
            m.edges.push_back(
                {whole.left, whole.top, whole.width, whole.height, std::move(whole.pixels)});
        return m;
    }

    // screen rows: [-y1, -y0)
    tile_sorter s;
    s.tx0 = floor_div(int(x0), T);
    s.ty0 = floor_div(int(-y1), T);
    s.tw  = floor_div(int(x1) - 1, T) - s.tx0 + 1;
    s.th  = floor_div(int(-y0) - 1, T) - s.ty0 + 1;
    s.tiles.resize(std::size_t(s.tw) * std::size_t(s.th));
    s.ox = int(x0);
    s.oy = int(y0);
    FT_Outline_Translate(&outline, -x0 * 64, -y0 * 64);

    FT_Raster_Params params{};
    params.source     = &outline;
    params.flags      = FT_RASTER_FLAG_AA | FT_RASTER_FLAG_DIRECT | FT_RASTER_FLAG_CLIP;
    params.gray_spans = &tile_sorter::callback;
    params.user       = &s;
    params.clip_box   = {0, 0, FT_Pos(x1 - x0), FT_Pos(y1 - y0)};
    if (FT_Outline_Render(lib, &outline, &params) != 0) return {};
    return s.finish();
}
} // namespace

coverage_mask
rasterize_fill(path const& p, float scale, float dx, float dy, fill_rule_t rule)
{
    return with_fill_outline<coverage_mask>(p, scale, dx, dy, rule, render);
}

coverage_mask
rasterize_stroke(path const& p, float scale, float dx, float dy, stroke_style const& style)
{
    return with_stroke_outline<coverage_mask>(p, scale, dx, dy, style, render);
}

tiled_mask
rasterize_fill_tiled(
    path const& p, float scale, float dx, float dy, fill_rule_t rule, std::size_t whole_limit)
{
    return with_fill_outline<tiled_mask>(
        p, scale, dx, dy, rule, [&](FT_Library lib, FT_Outline& o) {
            return render_tiled(lib, o, whole_limit);
        });
}

tiled_mask
rasterize_stroke_tiled(path const&         p,
                       float               scale,
                       float               dx,
                       float               dy,
                       stroke_style const& style,
                       std::size_t         whole_limit)
{
    return with_stroke_outline<tiled_mask>(
        p, scale, dx, dy, style, [&](FT_Library lib, FT_Outline& o) {
            return render_tiled(lib, o, whole_limit);
        });
}
} // namespace pure::text
