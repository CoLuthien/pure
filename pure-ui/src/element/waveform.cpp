// Uses only the public API (the same a user's own element would).

#include <pure/ui/canvas.hpp>
#include <pure/ui/waveform.hpp>

#include <algorithm>
#include <cmath>
#include <vector>

namespace pure
{
namespace
{
constexpr std::size_t base   = 16; // samples per block at level 0
constexpr std::size_t factor = 4;  // blocks per block of the next level
} // namespace

struct waveform_peaks::data
{
    using minmax = std::pair<float, float>;

    std::vector<float>               samples;
    std::vector<std::vector<minmax>> levels; // levels[l][k]: block k of base * factor^l samples

    std::size_t block(std::size_t level) const
    {
        std::size_t b = base;
        for (std::size_t l = 0; l < level; ++l)
            b *= factor;
        return b;
    }

    // (Re)builds the blocks from sample `from` on (appending touches only the tail).
    void rebuild(std::size_t from)
    {
        std::size_t n     = samples.size();
        std::size_t level = 0;
        std::size_t bs    = base;
        std::size_t first = from / bs; // first block to redo
        while (n > bs || level == 0)
        {
            if (levels.size() <= level) levels.emplace_back();
            auto&             lv     = levels[level];
            std::size_t const blocks = (n + bs - 1) / bs;
            lv.resize(blocks);
            for (std::size_t k = first; k < blocks; ++k)
            {
                minmax m{1e30f, -1e30f};
                if (level == 0)
                {
                    std::size_t const e = std::min(n, (k + 1) * bs);
                    for (std::size_t i = k * bs; i < e; ++i)
                        m = {std::min(m.first, samples[i]), std::max(m.second, samples[i])};
                }
                else
                {
                    auto const&       below = levels[level - 1];
                    std::size_t const e     = std::min(below.size(), (k + 1) * factor);
                    for (std::size_t i = k * factor; i < e; ++i)
                        m = {std::min(m.first, below[i].first),
                             std::max(m.second, below[i].second)};
                }
                lv[k] = m;
            }
            if (blocks <= 1) break;
            ++level;
            bs *= factor;
            first /= factor;
        }
        levels.resize(level + 1);
    }

    // min/max of [b, e) using level `level` and finer ones for the partial ends
    minmax range(int level, std::size_t b, std::size_t e) const
    {
        minmax m{1e30f, -1e30f};
        if (b >= e) return m;
        if (level < 0)
        {
            for (std::size_t i = b; i < e; ++i)
                m = {std::min(m.first, samples[i]), std::max(m.second, samples[i])};
            return m;
        }
        std::size_t const bs = block(std::size_t(level));
        std::size_t const fb = (b + bs - 1) / bs, lb = e / bs; // whole blocks [fb, lb)
        if (fb >= lb) return range(level - 1, b, e);
        auto const& lv = levels[std::size_t(level)];
        for (std::size_t k = fb; k < lb; ++k)
            m = {std::min(m.first, lv[k].first), std::max(m.second, lv[k].second)};
        auto const l = range(level - 1, b, fb * bs);
        auto const r = range(level - 1, lb * bs, e);
        return {std::min({m.first, l.first, r.first}), std::max({m.second, l.second, r.second})};
    }
};

waveform_peaks::waveform_peaks() : _data{std::make_shared<data>()}
{
}

waveform_peaks::waveform_peaks(std::span<float const> samples) : waveform_peaks()
{
    append(samples);
}

void
waveform_peaks::append(std::span<float const> samples)
{
    if (samples.empty()) return;
    std::size_t const from = _data->samples.size();
    _data->samples.insert(_data->samples.end(), samples.begin(), samples.end());
    _data->rebuild(from);
}

void
waveform_peaks::clear()
{
    _data->samples.clear();
    _data->levels.clear();
}

std::size_t
waveform_peaks::size() const
{
    return _data->samples.size();
}

float
waveform_peaks::sample(std::size_t i) const
{
    return i < _data->samples.size() ? _data->samples[i] : 0.0f;
}

std::pair<float, float>
waveform_peaks::range(std::size_t begin, std::size_t end) const
{
    auto const& d = *_data;
    end           = std::min(end, d.samples.size());
    if (begin >= end) return {0.0f, 0.0f};
    // the coarsest level whose blocks fit in the range
    int level = -1;
    while (std::size_t(level + 1) < d.levels.size() &&
           d.block(std::size_t(level + 1)) <= end - begin)
        ++level;
    return d.range(level, begin, end);
}

void
draw_waveform(
    canvas& c, waveform_peaks const& peaks, rect const& b, double first, double last, color fill)
{
    double const n = double(peaks.size());
    if (n == 0 || last <= first || b.width() <= 0) return;
    rect const  clip = c.clip_bounds();
    float const x0 = std::max(b.left, clip.left), x1 = std::min(b.right, clip.right);
    if (x1 <= x0) return;

    double const per_unit = (last - first) / double(b.width()); // samples per logical unit
    float const  mid = (b.top + b.bottom) / 2, half = b.height() / 2;
    auto         y_of = [&](float v) { return mid - std::clamp(v, -1.0f, 1.0f) * half; };
    auto         s_of = [&](float x) { return first + (double(x) - double(b.left)) * per_unit; };

    c.save();
    c.fill_color(fill);
    if (per_unit >= 1.0)
    {
        // columns of half a unit (crisp at 2x scale); each reaches one sample
        // into the next so the columns connect
        constexpr float step = 0.5f;
        for (float x = std::floor(x0 / step) * step; x < x1; x += step)
        {
            double const s0 = std::clamp(s_of(x), 0.0, n),
                         s1 = std::clamp(s_of(x + step) + 1, 0.0, n);
            if (s1 <= s0) continue;
            auto const [lo, hi] = peaks.range(std::size_t(s0), std::size_t(std::ceil(s1)));
            float top = y_of(hi), bottom = y_of(lo);
            if (bottom - top < 1)
                top = (top + bottom) / 2 - 0.5f, bottom = top + 1; // at least a hairline
            c.fill_rect({x, top, x + step, bottom});
        }
    }
    else
    {
        // zoomed in: a line through the samples (and dots once they are far apart)
        c.stroke_color(fill);
        c.line_width(1.5f);
        c.line_cap(line_cap::round);
        auto const i0 = std::size_t(std::max(0.0, std::floor(s_of(x0)) - 1));
        auto const i1 = std::size_t(std::min(n - 1, std::ceil(s_of(x1)) + 1));
        auto x_of = [&](std::size_t i) { return b.left + float((double(i) - first) / per_unit); };
        for (std::size_t i = i0; i < i1; ++i)
            c.line({x_of(i), y_of(peaks.sample(i))}, {x_of(i + 1), y_of(peaks.sample(i + 1))});
        if (per_unit < 0.15)
            for (std::size_t i = i0; i <= i1; ++i)
                c.fill_circle({x_of(i), y_of(peaks.sample(i))}, 2.5f);
    }
    c.restore();
}

view_limits
waveform_element::limits(basic_context const&) const
{
    float const w = _spu > 0 ? float(double(_peaks.size()) / _spu) : 0.0f;
    return {{w, 20}, {full_extent, full_extent}};
}

void
waveform_element::draw(context const& ctx)
{
    draw_waveform(ctx.canvas, _peaks, ctx.bounds, 0.0, double(_peaks.size()), _fill);
}
} // namespace pure
