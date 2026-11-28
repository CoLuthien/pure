#pragma once

#include <pure/ui/color.hpp>
#include <pure/ui/element.hpp>

#include <cstddef>
#include <memory>
#include <span>
#include <utility>

namespace pure
{
class canvas;

// Audio samples with min/max peaks at several resolutions (blocks of 16, 64,
// 256, ... samples), so a waveform of any length draws fast at any zoom: one
// column needs a handful of lookups, not a scan of its samples.
//
// A handle: copies share the data (e.g. the element showing it and the code
// appending a recording). UI thread, like the rest of the UI.
class PURE_API waveform_peaks
{
public:
    waveform_peaks();
    explicit waveform_peaks(std::span<float const> samples);

    void append(std::span<float const> samples); // e.g. while recording
    void clear();

    std::size_t size() const;
    float       sample(std::size_t i) const;

    // min and max of the samples in [begin, end)
    std::pair<float, float> range(std::size_t begin, std::size_t end) const;

    struct data;

private:
    std::shared_ptr<data> _data;
};

// Draws samples [first, last) of `peaks` across `bounds` (amplitude -1..1
// spans its height), only where the canvas is not clipped: zoomed out as
// min/max columns, zoomed in past one sample per unit as a line.
PURE_API void draw_waveform(canvas&               c,
                            waveform_peaks const& peaks,
                            rect const&           bounds,
                            double                first,
                            double                last,
                            color                 fill);

// Shows a whole waveform_peaks in its bounds. samples_per_unit > 0 gives it a
// minimum width (size / samples_per_unit), e.g. inside a zooming scroller.
class PURE_API waveform_element : public element
{
public:
    explicit waveform_element(waveform_peaks peaks,
                              color          fill             = rgba(80, 140, 230),
                              double         samples_per_unit = 0)
        : _peaks{std::move(peaks)}, _fill{fill}, _spu{samples_per_unit}
    {
    }

    waveform_peaks const& peaks() const { return _peaks; }

    view_limits limits(basic_context const& ctx) const override;
    void        draw(context const& ctx) override;

private:
    waveform_peaks _peaks;
    color          _fill;
    double         _spu;
};

inline waveform_element
waveform(waveform_peaks peaks, color fill = rgba(80, 140, 230), double samples_per_unit = 0)
{
    return waveform_element{std::move(peaks), fill, samples_per_unit};
}
} // namespace pure
