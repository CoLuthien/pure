#pragma once

#include <array>
#include <chrono>
#include <cstdio>
#include <cstdlib>

namespace pure::gfx
{
// Per-phase frame timings, printed to stderr every 2 s when the PURE_PROFILE
// environment variable is set. Costs two clock reads per phase otherwise.
class frame_profile
{
    using clock = std::chrono::steady_clock;

public:
    enum phase
    {
        wait,   // fence + acquire (blocking, not CPU)
        draw,   // element tree -> draw list
        build,  // draw list -> instances (glyph / path rasterization included)
        record, // command buffer, atlas uploads
        submit, // submit + present
        count
    };

    // counters bumped by the renderer
    unsigned rasterized_glyphs = 0;
    unsigned rasterized_paths  = 0;
    unsigned atlas_resets      = 0;
    unsigned uploaded_bytes    = 0;
    double   raster_us         = 0; // path rasterization (inside build)

    // RAII: adds the scope's duration to out (when profiling).
    struct scope
    {
        frame_profile&    prof;
        double&           out;
        clock::time_point start = prof._enabled ? clock::now() : clock::time_point{};
        ~scope()
        {
            if (prof._enabled)
                out += std::chrono::duration<double, std::micro>(clock::now() - start).count();
        }
    };

    frame_profile()
    {
        char const* v = std::getenv("PURE_PROFILE");
        _enabled      = v && *v && *v != '0';
    }

    bool enabled() const { return _enabled; }

    void begin_frame()
    {
        if (!_enabled) return;
        _last = clock::now();
        if (_frames == 0) _window = _last;
    }

    void mark(phase p)
    {
        if (!_enabled) return;
        auto const now = clock::now();
        _sum[p] += std::chrono::duration<double, std::micro>(now - _last).count();
        _last = now;
    }

    void end_frame(std::size_t instances, std::size_t commands)
    {
        if (!_enabled) return;
        ++_frames;
        _instances += instances;
        _commands += commands;
        double const elapsed = std::chrono::duration<double>(clock::now() - _window).count();
        if (elapsed < 2.0) return;

        double const n = double(_frames);
        std::fprintf(
            stderr,
            "pure: %4.1f fps | us/frame: wait %6.0f  draw %5.0f  build %5.0f  record %5.0f  "
            "submit %5.0f (raster %5.0f) | cmds %4.0f inst %5.0f | raster glyphs %u paths %u, "
            "resets %u, "
            "upload %u KB\n",
            n / elapsed,
            _sum[wait] / n,
            _sum[draw] / n,
            _sum[build] / n,
            _sum[record] / n,
            _sum[submit] / n,
            raster_us / n,
            double(_commands) / n,
            double(_instances) / n,
            rasterized_glyphs,
            rasterized_paths,
            atlas_resets,
            uploaded_bytes / 1024);
        *this = frame_profile{};
    }

private:
    bool                      _enabled = false;
    clock::time_point         _last, _window;
    std::array<double, count> _sum{};
    unsigned                  _frames    = 0;
    std::size_t               _instances = 0, _commands = 0;
};
} // namespace pure::gfx
