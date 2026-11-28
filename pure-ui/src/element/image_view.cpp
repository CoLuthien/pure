// Uses only the public API (the same a user's own element would).

#include <pure/ui/image_view.hpp>

#include <algorithm>

namespace pure
{
void
image_view_element::set_image(image img)
{
    bool const resized = img.width() != _image.width() || img.height() != _image.height();
    _image             = std::move(img);
    if (resized && _fit == image_fit::none)
        relayout();
    else
        invalidate();
}

view_limits
image_view_element::limits(basic_context const&) const
{
    if (_fit == image_fit::none)
    {
        point const size{float(_image.width()), float(_image.height())};
        return {size, size};
    }
    return {{0, 0}, {full_extent, full_extent}};
}

void
image_view_element::draw(context const& ctx)
{
    if (!_image) return;
    auto const& b  = ctx.bounds;
    float const iw = float(_image.width()), ih = float(_image.height());
    if (iw <= 0 || ih <= 0 || b.width() <= 0 || b.height() <= 0) return;

    rect  src{0, 0, iw, ih};
    rect  dst = b;
    float cx = (b.left + b.right) / 2, cy = (b.top + b.bottom) / 2;
    switch (_fit)
    {
    case image_fit::fill:
        break;
    case image_fit::contain: {
        float const s = std::min(b.width() / iw, b.height() / ih);
        dst           = {cx - iw * s / 2, cy - ih * s / 2, cx + iw * s / 2, cy + ih * s / 2};
        break;
    }
    case image_fit::cover: { // crop the source rather than overdraw (rounded corners stay on the
                             // bounds)
        float const s  = std::max(b.width() / iw, b.height() / ih);
        float const sw = b.width() / s, sh = b.height() / s;
        src = {(iw - sw) / 2, (ih - sh) / 2, (iw + sw) / 2, (ih + sh) / 2};
        break;
    }
    case image_fit::none:
        dst = {cx - iw / 2, cy - ih / 2, cx + iw / 2, cy + ih / 2};
        break;
    }
    ctx.canvas.draw_image(_image, src, dst, _paint);
}
} // namespace pure
