// Micro benchmarks for the CPU side of rendering. Not a test: run it in a
// Release build, e.g. build/windows-release/bin/pure_bench.exe

#include <pure/text/raster.hpp>
#include <pure/ui.hpp>

#include <chrono>
#include <cmath>
#include <cstdio>
#include <functional>

namespace
{
template <typename F>
void
bench(char const* name, F f)
{
    using clock = std::chrono::steady_clock;
    f(); // warm up
    int        n     = 0;
    auto const start = clock::now();
    auto       now   = start;
    do
    {
        f();
        ++n;
        now = clock::now();
    } while (now - start < std::chrono::milliseconds(300));
    double const us = std::chrono::duration<double, std::micro>(now - start).count() / n;
    std::printf("%-44s %9.1f us\n", name, us);
}

pure::path
polyline(int points, float w, float h)
{
    pure::path p;
    for (int i = 0; i < points; ++i)
    {
        float const t = float(i) / float(points - 1);
        p.line_to({t * w, h * 0.5f + h * 0.4f * std::sin(t * 17.0f) * std::cos(t * 5.0f)});
    }
    return p;
}
} // namespace

int
main()
{
    using namespace pure;
    using namespace pure::text;

    // the widgets sparkline: 60 points, 460 x 48, stroke 2 px round joins + area fill
    auto line = polyline(60, 460, 48);
    auto area = line;
    area.line_to({460, 48}).line_to({0, 48}).close();
    stroke_style const thin{2.0f, 0, 1, 10.0f};

    std::printf("sparkline (460 x 48, 60 points), scale 1\n");
    bench("  stroke  whole mask", [&] { (void)rasterize_stroke(line, 1, 0, 0, thin); });
    bench("  stroke  tiled", [&] { (void)rasterize_stroke_tiled(line, 1, 0, 0, thin); });
    bench("  fill    whole mask",
          [&] { (void)rasterize_fill(area, 1, 0, 0, fill_rule_t::nonzero); });
    bench("  fill    tiled",
          [&] { (void)rasterize_fill_tiled(area, 1, 0, 0, fill_rule_t::nonzero); });

    std::printf("large shapes, scale 1\n");
    path disc;
    disc.add_circle({0, 0}, 500);
    bench("  disc r=500 whole mask",
          [&] { (void)rasterize_fill(disc, 1, 0, 0, fill_rule_t::nonzero); });
    bench("  disc r=500 tiled",
          [&] { (void)rasterize_fill_tiled(disc, 1, 0, 0, fill_rule_t::nonzero); });
    path big;
    big.add_circle({0, 0}, 2000);
    bench("  disc r=2000 tiled",
          [&] { (void)rasterize_fill_tiled(big, 1, 0, 0, fill_rule_t::nonzero); });

    std::printf("text\n");
    bench("  shape \"The quick brown fox\" (text_layout)",
          [] { (void)text_layout{"The quick brown fox jumps over the lazy dog", {.size = 14}}; });
    return 0;
}
