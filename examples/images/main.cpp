// Images from raw pixels (pure decodes nothing: pass the bytes your decoder
// produced), drawn with fits, rounded corners, tinting and filters; and a
// scrolling spectrogram that updates one column per frame (only that column
// is uploaded to the GPU).
//
// Only <pure/ui.hpp>.

#include <pure/ui.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace colors
{
constexpr auto background = pure::rgba(24, 24, 28);
constexpr auto panel      = pure::rgba(34, 34, 40);
constexpr auto text       = pure::rgba(235, 235, 240);
constexpr auto dim        = pure::rgba(140, 140, 150);
} // namespace colors

// ---------------------------------------------------------------------------- pixels

// A "photo": RGBA with straight alpha, as a decoder would hand it over.
pure::image
make_photo(int w, int h)
{
    std::vector<std::uint8_t> px(std::size_t(w) * h * 4);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
        {
            float const u = float(x) / w, v = float(y) / h;
            float const sun  = std::max(0.0f, 1.0f - std::hypot(u - 0.7f, v - 0.35f) * 4.0f);
            bool const  hill = v > 0.65f + 0.08f * std::sin(u * 9.0f);
            auto*       p    = &px[(std::size_t(y) * w + x) * 4];
            p[0]             = std::uint8_t(hill ? 40 : std::min(255.0f, 60 + 180 * v + 200 * sun));
            p[1] = std::uint8_t(hill ? 110 + 40 * v : std::min(255.0f, 80 + 90 * v + 160 * sun));
            p[2] = std::uint8_t(hill ? 60 : std::min(255.0f, 170 - 60 * v + 40 * sun));
            p[3] = 255;
        }
    return pure::image(w, h, px.data(), pure::pixel_format::rgba8);
}

// An icon as a coverage mask (alpha8): drawn in whatever fill color is set.
pure::image
make_note_icon(int n)
{
    std::vector<std::uint8_t> px(std::size_t(n) * n);
    auto                      cover = [&](float x, float y) {
        float const s    = float(n);
        float const head = 0.16f * s - std::hypot(x - 0.36f * s, y - 0.72f * s); // note head
        float const stem =
            std::min(0.05f * s - std::abs(x - 0.49f * s), std::min(y - 0.18f * s, 0.72f * s - y));
        float const flag = std::min(0.06f * s - std::abs(y - (0.18f * s + (x - 0.49f * s) * 0.6f)),
                                    std::min(x - 0.49f * s, 0.78f * s - x));
        return std::clamp(std::max({head, stem, flag}) + 0.5f, 0.0f, 1.0f);
    };
    for (int y = 0; y < n; ++y)
        for (int x = 0; x < n; ++x)
            px[std::size_t(y) * n + x] = std::uint8_t(255 * cover(x + 0.5f, y + 0.5f));
    return pure::image(n, n, px.data(), pure::pixel_format::alpha8);
}

pure::image
make_checker()
{
    std::uint8_t px[8 * 8];
    for (int i = 0; i < 64; ++i)
        px[i] = ((i % 8) + (i / 8)) % 2 ? 230 : 60;
    return pure::image(8, 8, px, pure::pixel_format::gray8);
}

// ---------------------------------------------------------------------------- spectrogram

// A ring buffer of columns: column `head` is the newest. Drawn as two parts
// so the newest column is at the right edge.
class spectrogram : public pure::element
{
public:
    static constexpr int columns = 512, bins = 256;

    spectrogram() : _img{columns, bins}, _column(bins * 4) {}

    // one frame of synthetic "singing": a gliding pitch with harmonics and
    // formants, plus noise
    void advance(double t)
    {
        float const f0 =
            0.11f + 0.04f * float(std::sin(t * 1.3)) + 0.01f * float(std::sin(t * 31.0)); // vibrato
        for (int b = 0; b < bins; ++b)
        {
            float const f = float(bins - 1 - b) / bins; // low frequencies at the bottom
            float       e = 0.02f + 0.03f * noise();
            for (int h = 1; h <= 12; ++h)
            {
                float const fh      = f0 * float(h) * 0.5f;
                float const formant = std::exp(-std::pow((fh - 0.18f) / 0.06f, 2.0f)) +
                                      0.6f * std::exp(-std::pow((fh - 0.42f) / 0.08f, 2.0f));
                e += (0.25f + formant) / float(h) * std::exp(-std::pow((f - fh) * 220.0f, 2.0f));
            }
            auto const c = heat(std::clamp(std::log10(1.0f + 9.0f * e), 0.0f, 1.0f));
            std::copy(c.begin(), c.end(), &_column[std::size_t(b) * 4]);
        }
        _head = (_head + 1) % columns;
        _img.update(_head, 0, 1, bins, _column.data(), pure::pixel_format::rgba8); // one column
    }

    pure::view_limits limits(pure::basic_context const&) const override
    {
        return {{200, 120}, {pure::full_extent, pure::full_extent}};
    }

    void draw(pure::context const& ctx) override
    {
        auto const& b     = ctx.bounds;
        float const split = float(columns - 1 - _head); // columns after head: the oldest
        float const x_mid = b.left + b.width() * split / columns;
        pure::image_paint const p{.corner_radius = 0, .filter = filter};
        // oldest part: (head, end) on the left, newest part: [0, head] on the right
        ctx.canvas.draw_image(_img,
                              {float(_head + 1), 0, float(columns), float(bins)},
                              {b.left, b.top, x_mid, b.bottom},
                              p);
        ctx.canvas.draw_image(
            _img, {0, 0, float(_head + 1), float(bins)}, {x_mid, b.top, b.right, b.bottom}, p);
    }

    pure::image_filter filter = pure::image_filter::linear;

private:
    static std::array<std::uint8_t, 4> heat(float v) // black -> purple -> orange -> yellow
    {
        float const r = std::clamp(v * 2.2f, 0.0f, 1.0f);
        float const g = std::clamp(v * 2.0f - 0.8f, 0.0f, 1.0f);
        float const b = std::clamp(0.35f + v * 1.2f - v * v * 2.2f, 0.0f, 1.0f) *
                        std::clamp(v * 4.0f, 0.0f, 1.0f);
        return {std::uint8_t(r * 255), std::uint8_t(g * 255), std::uint8_t(b * 255), 255};
    }
    float noise()
    {
        _seed = _seed * 1664525u + 1013904223u;
        return float(_seed >> 8) / float(1u << 24);
    }

    pure::image               _img;
    std::vector<std::uint8_t> _column;
    int                       _head = 0;
    std::uint32_t             _seed = 12345;
};

// ---------------------------------------------------------------------------- app

auto
caption(char const* text)
{
    return pure::top_margin(6, pure::align_center(pure::label(text, {.size = 12}, colors::dim)));
}

int
main(int argc, char* argv[])
{
    pure::app    app{argc, argv, "images"};
    pure::window win{app, "Images", {900, 640}};

    auto const photo   = make_photo(320, 200);
    auto const icon    = make_note_icon(48);
    auto const checker = make_checker();

    auto tile_of = [](auto&& el, char const* text) {
        return pure::margin(
            {8, 8, 8, 8},
            pure::vtile(pure::vsize(110, std::forward<decltype(el)>(el)), caption(text)));
    };

    // icons: one mask, tinted per use
    struct icons : pure::element
    {
        explicit icons(pure::image i) : img{std::move(i)} {}
        pure::image       img;
        pure::view_limits limits(pure::basic_context const&) const override
        {
            return {{0, 0}, {pure::full_extent, pure::full_extent}};
        }
        void draw(pure::context const& ctx) override
        {
            pure::color const tints[] = {pure::rgba(80, 140, 230),
                                         pure::rgba(240, 90, 80),
                                         pure::rgba(90, 200, 120),
                                         pure::rgba(235, 235, 240)};
            float const       s = 40, y = (ctx.bounds.top + ctx.bounds.bottom - s) / 2;
            for (int i = 0; i < 4; ++i)
            {
                float const x = ctx.bounds.left + 8 + i * (s + 6);
                ctx.canvas.fill_color(tints[i]);
                ctx.canvas.draw_image(img, {x, y, x + s, y + s});
            }
        }
    };

    auto row = pure::htile(
        tile_of(pure::image_view(photo, pure::image_fit::contain), "contain"),
        tile_of(pure::image_view(photo, pure::image_fit::cover, {.corner_radius = 14}),
                "cover + 둥근 모서리"),
        tile_of(pure::image_view(photo, pure::image_fit::fill, {.opacity = 0.5f}), "fill, 50%"),
        tile_of(icons{icon}, "alpha8 아이콘 색칠"),
        tile_of(pure::htile(
                    pure::right_margin(6,
                                       pure::image_view(checker,
                                                        pure::image_fit::contain,
                                                        {.filter = pure::image_filter::nearest})),
                    pure::image_view(checker, pure::image_fit::contain)),
                "nearest / linear"));

    auto spec = pure::share(spectrogram{});

    bool live   = true;
    auto toggle = pure::share(
        pure::button(pure::layer(pure::box(pure::rgba(60, 60, 70), 6),
                                 pure::align_center_middle(pure::label(
                                     "필터: linear ↔ nearest", {.size = 13}, colors::text))),
                     6));
    auto toggle_lb = pure::share(
        pure::label("스펙트로그램: 매 프레임 1열(1 KB)만 업로드", {.size = 12}, colors::dim));
    toggle->on_click = [&] {
        spec->filter = spec->filter == pure::image_filter::linear ? pure::image_filter::nearest
                                                                  : pure::image_filter::linear;
        spec->invalidate();
    };

    auto body = pure::vtile(
        pure::layer(pure::box(colors::panel, 8), pure::margin({4, 4, 4, 4}, row)),
        pure::top_margin(
            12,
            pure::vsize(
                36,
                pure::htile(pure::hsize(180, pure::hold(toggle)),
                            pure::left_margin(16, pure::align_middle(pure::hold(toggle_lb)))))),
        pure::top_margin(10, pure::hold(spec)));
    win.content(pure::layer(pure::box(colors::background), pure::margin({16, 16, 16, 16}, body)));

    win.on_frame([&](pure::frame_info const& f) {
        if (!live) return false;
        spec->advance(f.time);
        spec->invalidate();
        return true;
    });
    win.animate();

    return app.run();
}
