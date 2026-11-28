#pragma once

#include <pure/ui/export.hpp>

#include <cstddef>
#include <memory>

namespace pure
{
// Layout of the pixel bytes handed to an image. pure does not decode files
// (PNG, JPEG, ...): decode with the library of your choice and pass the result.
enum class pixel_format
{
    rgba8,               // R G B A bytes, straight alpha (what most decoders produce)
    bgra8,               // B G R A bytes, straight alpha (Windows bitmaps, many video frames)
    rgba8_premultiplied, // as rgba8, color already multiplied by alpha
    bgra8_premultiplied,
    gray8, // one byte per pixel, opaque
    alpha8 // one byte per pixel, coverage only: drawn in the fill color (icons, masks)
};

// A picture in memory, drawn with canvas::draw_image. The pixels are copied
// in; the GPU copy is made when it is first drawn and refreshed after
// update(), uploading only the changed region (e.g. one new column of a
// scrolling spectrogram per frame).
//
// A handle: copies share the same pixels (and update() is seen by all).
// UI thread only, like the rest of the UI.
class PURE_API image
{
public:
    image() = default;            // null: draws nothing
    image(int width, int height); // transparent
    image(int width, int height, void const* pixels, pixel_format format, std::size_t stride = 0);

    int      width() const;
    int      height() const;
    bool     tinted() const; // alpha8: drawn in the fill color
    explicit operator bool() const { return _impl != nullptr; }

    // Replaces a region (pixels: w x h in `format`; stride in bytes between
    // rows, 0 = tightly packed). The region is clipped to the image.
    void update(int          x,
                int          y,
                int          w,
                int          h,
                void const*  pixels,
                pixel_format format,
                std::size_t  stride = 0);
    void update(void const* pixels, pixel_format format, std::size_t stride = 0); // the whole image

    struct impl;
    std::shared_ptr<impl const> get_impl() const { return _impl; } // internal

private:
    std::shared_ptr<impl> _impl;
};
} // namespace pure
