#include <pure/text/raster.hpp>

#include "face_impl.hpp"

#include FT_OUTLINE_H
#include FT_STROKER_H

#include <algorithm>
#include <cmath>
#include <cstring>
#include <memory>

namespace pure::text
{
namespace
{
// FreeType's y axis points up: y is negated, which keeps memory rows of the
// rendered bitmap top to bottom.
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
        auto const n     = points.size() - first;
        if (points.size() <= first) return;
        if (n < 2) // a lone point: nothing to fill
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
} // namespace

coverage_mask
rasterize_fill(path const& p, float scale, float dx, float dy, fill_rule_t rule)
{
    auto const lib = ft_library();
    if (!lib || p.empty()) return {};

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
    if (b.points.size() > 32767) return {}; // FT_Outline limit

    auto outline = b.outline(rule == fill_rule_t::even_odd);
    return render(lib.get(), outline);
}

coverage_mask
rasterize_stroke(path const& p, float scale, float dx, float dy, stroke_style const& style)
{
    auto const lib = ft_library();
    if (!lib || p.empty() || style.width <= 0) return {};

    FT_Stroker stroker = nullptr;
    if (FT_Stroker_New(lib.get(), &stroker) != 0) return {};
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
    if (FT_Stroker_GetCounts(stroker, &n_points, &n_contours) != 0 || n_points == 0) return {};
    if (n_points > 32767 || n_contours > 32767) return {};

    FT_Outline outline{};
    if (FT_Outline_New(lib.get(), n_points, FT_Int(n_contours), &outline) != 0) return {};
    outline.n_points   = 0;
    outline.n_contours = 0;
    FT_Stroker_Export(stroker, &outline);
    outline.flags = FT_OUTLINE_NONE; // strokes are non-zero filled
    auto mask     = render(lib.get(), outline);
    FT_Outline_Done(lib.get(), &outline);
    return mask;
}
} // namespace pure::text
