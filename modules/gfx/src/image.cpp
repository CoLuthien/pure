#include "image_impl.hpp"

#include <algorithm>
#include <atomic>
#include <cstring>

namespace pure
{
namespace
{
std::uint64_t
next_id()
{
    static std::atomic<std::uint64_t> counter{0};
    return ++counter;
}

std::size_t
bytes_per_pixel(pixel_format f)
{
    return f == pixel_format::gray8 || f == pixel_format::alpha8 ? 1 : 4;
}

inline std::uint8_t
mul(unsigned c, unsigned a)
{
    unsigned const t = c * a + 128;
    return std::uint8_t((t + (t >> 8)) >> 8); // c * a / 255, rounded
}

// One row of `count` pixels -> premultiplied RGBA8.
void
convert_row(std::uint8_t const* src, pixel_format f, std::uint8_t* dst, int count)
{
    switch (f)
    {
    case pixel_format::rgba8_premultiplied:
        std::memcpy(dst, src, std::size_t(count) * 4);
        break;
    case pixel_format::rgba8:
        for (int i = 0; i < count; ++i, src += 4, dst += 4)
        {
            unsigned const a = src[3];
            dst[0] = mul(src[0], a), dst[1] = mul(src[1], a), dst[2] = mul(src[2], a),
            dst[3] = std::uint8_t(a);
        }
        break;
    case pixel_format::bgra8:
        for (int i = 0; i < count; ++i, src += 4, dst += 4)
        {
            unsigned const a = src[3];
            dst[0] = mul(src[2], a), dst[1] = mul(src[1], a), dst[2] = mul(src[0], a),
            dst[3] = std::uint8_t(a);
        }
        break;
    case pixel_format::bgra8_premultiplied:
        for (int i = 0; i < count; ++i, src += 4, dst += 4)
            dst[0] = src[2], dst[1] = src[1], dst[2] = src[0], dst[3] = src[3];
        break;
    case pixel_format::gray8:
        for (int i = 0; i < count; ++i, ++src, dst += 4)
            dst[0] = dst[1] = dst[2] = *src, dst[3] = 255;
        break;
    case pixel_format::alpha8: // white * coverage: the shader multiplies by the fill color
        for (int i = 0; i < count; ++i, ++src, dst += 4)
            dst[0] = dst[1] = dst[2] = dst[3] = *src;
        break;
    }
}
} // namespace

image::image(int width, int height) : _impl{std::make_shared<impl>()}
{
    _impl->id     = next_id();
    _impl->width  = std::max(width, 0);
    _impl->height = std::max(height, 0);
    _impl->pixels.assign(std::size_t(_impl->width) * std::size_t(_impl->height) * 4, 0);
}

image::image(int width, int height, void const* pixels, pixel_format format, std::size_t stride)
    : image(width, height)
{
    _impl->tinted = format == pixel_format::alpha8;
    if (pixels) update(0, 0, width, height, pixels, format, stride);
    _impl->version     = 1; // the initial content is not a change
    _impl->logged_from = 1;
    _impl->changes.clear();
}

int
image::width() const
{
    return _impl ? _impl->width : 0;
}

int
image::height() const
{
    return _impl ? _impl->height : 0;
}

bool
image::tinted() const
{
    return _impl && _impl->tinted;
}

void
image::update(
    int x, int y, int w, int h, void const* pixels, pixel_format format, std::size_t stride)
{
    if (!_impl || !pixels) return;
    auto&             d   = *_impl;
    std::size_t const bpp = bytes_per_pixel(format);
    if (stride == 0) stride = std::size_t(std::max(w, 0)) * bpp;

    // clip to the image, moving the source along
    auto const* src = static_cast<std::uint8_t const*>(pixels);
    if (x < 0) src += std::size_t(-x) * bpp, w += x, x = 0;
    if (y < 0) src += std::size_t(-y) * stride, h += y, y = 0;
    w = std::min(w, d.width - x);
    h = std::min(h, d.height - y);
    if (w <= 0 || h <= 0) return;

    for (int row = 0; row < h; ++row)
        convert_row(src + std::size_t(row) * stride,
                    format,
                    d.pixels.data() +
                        (std::size_t(y + row) * std::size_t(d.width) + std::size_t(x)) * 4,
                    w);

    ++d.version;
    d.changes.push_back({d.version, x, y, w, h});
    if (d.changes.size() > impl::max_changes)
    {
        d.logged_from = d.changes.front().version; // older copies upload everything
        d.changes.erase(d.changes.begin());
    }
}

void
image::update(void const* pixels, pixel_format format, std::size_t stride)
{
    update(0, 0, width(), height(), pixels, format, stride);
}
} // namespace pure
