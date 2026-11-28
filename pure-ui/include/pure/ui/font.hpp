#pragma once

#include <string>

namespace pure
{
enum class font_slant
{
    normal,
    italic
};

namespace font_weight
{
inline constexpr int thin        = 100;
inline constexpr int extra_light = 200;
inline constexpr int light       = 300;
inline constexpr int normal      = 400;
inline constexpr int medium      = 500;
inline constexpr int semibold    = 600;
inline constexpr int bold        = 700;
inline constexpr int extra_bold  = 800;
inline constexpr int black       = 900;
} // namespace font_weight

// What font to use. `family` empty = the platform UI font; it may also be a
// path to a .ttf/.otf/.ttc file. Characters the font lacks (e.g. Hangul in a
// Latin-only font) fall back to other installed fonts automatically.
struct font_descr
{
    std::string family;
    float       size   = 14.0f; // logical units (pixels at 96 DPI)
    int         weight = font_weight::normal;
    font_slant  slant  = font_slant::normal;

    font_descr sized(float s) const
    {
        return with([&](font_descr& d) { d.size = s; });
    }
    font_descr weighted(int w) const
    {
        return with([&](font_descr& d) { d.weight = w; });
    }
    font_descr bold() const { return weighted(font_weight::bold); }
    font_descr italic() const
    {
        return with([](font_descr& d) { d.slant = font_slant::italic; });
    }

    friend bool operator==(font_descr const&, font_descr const&) = default;

private:
    template <typename F>
    font_descr with(F f) const
    {
        auto d = *this;
        f(d);
        return d;
    }
};

// Logical units. Line height = ascent + descent + leading.
struct font_metrics
{
    float ascent  = 0.0f;
    float descent = 0.0f; // positive, below the baseline
    float leading = 0.0f;

    float line_height() const { return ascent + descent + leading; }
};

// A line of text: its advance width plus its font's vertical metrics.
struct text_metrics : font_metrics
{
    float width = 0.0f;
};
} // namespace pure
