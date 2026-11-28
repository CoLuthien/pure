#pragma once

#include <pure/ui/canvas.hpp>
#include <pure/ui/element.hpp>
#include <pure/ui/image.hpp>

namespace pure
{
enum class image_fit
{
    fill,    // stretched to the bounds
    contain, // scaled to fit inside, aspect kept (letterboxed)
    cover,   // scaled to fill, aspect kept (cropped)
    none     // natural size (1 pixel = 1 logical unit), centered
};

// Shows an image. Size: flexible, except with image_fit::none (the image's
// size). set_image() swaps the picture (e.g. a new album cover).
class PURE_API image_view_element : public element
{
public:
    explicit image_view_element(image              img,
                                image_fit          fit   = image_fit::contain,
                                image_paint const& paint = {})
        : _image{std::move(img)}, _fit{fit}, _paint{paint}
    {
    }

    image const& get_image() const { return _image; }
    void         set_image(image img);

    view_limits limits(basic_context const& ctx) const override;
    void        draw(context const& ctx) override;

private:
    image       _image;
    image_fit   _fit;
    image_paint _paint;
};

inline image_view_element
image_view(image img, image_fit fit = image_fit::contain, image_paint const& paint = {})
{
    return image_view_element{std::move(img), fit, paint};
}
} // namespace pure
