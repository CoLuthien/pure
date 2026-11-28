#include "test.hpp"

#include <pure/gfx/canvas_recorder.hpp>
#include <pure/ui.hpp>

#include <cmath>
#include <cstdint>
#include <vector>

// White-box: the CPU side of images (pixel conversion, change log).
#include "../modules/gfx/src/image_impl.hpp"

namespace
{
struct quiet_view : pure::view
{
    using pure::view::refresh;
    void refresh() override {}
};

bool
eq(float a, float b)
{
    return std::fabs(a - b) < 0.01f;
}
} // namespace

void
image_tests()
{
    using namespace pure;

    // conversion to premultiplied RGBA
    {
        std::uint8_t const rgba[] = {255, 128, 0, 128, 10, 20, 30, 255};
        image const        img{2, 1, rgba, pixel_format::rgba8};
        auto const&        px = img.get_impl()->pixels;
        PURE_CHECK(img.width() == 2 && img.height() == 1 && !img.tinted());
        PURE_CHECK(px[0] == 128 && px[1] == 64 && px[2] == 0 && px[3] == 128); // * alpha
        PURE_CHECK(px[4] == 10 && px[5] == 20 && px[6] == 30 && px[7] == 255);

        std::uint8_t const bgra[] = {30, 20, 10, 255};
        PURE_CHECK(image(1, 1, bgra, pixel_format::bgra8).get_impl()->pixels[0] == 10); // swizzled

        std::uint8_t const gray[] = {77};
        auto const         g      = image(1, 1, gray, pixel_format::gray8).get_impl()->pixels;
        PURE_CHECK(g[0] == 77 && g[2] == 77 && g[3] == 255);

        std::uint8_t const mask[] = {200};
        image const        icon{1, 1, mask, pixel_format::alpha8};
        PURE_CHECK(icon.tinted() && icon.get_impl()->pixels[3] == 200);
    }

    // stride and partial updates: the change log yields the region to upload
    {
        image      img{8, 8};
        auto const d = img.get_impl();
        int        x, y, w, h;
        PURE_CHECK(d->changed_since(0, x, y, w, h) && w == 8 && h == 8); // new copy: everything
        PURE_CHECK(!d->changed_since(d->version, x, y, w, h));           // up to date

        std::uint64_t const       have = d->version;
        std::vector<std::uint8_t> column(8 * 8 + 16, 255); // 1 x 8, stride 8 bytes
        img.update(3, 0, 1, 8, column.data(), pixel_format::rgba8, 8);
        PURE_CHECK(d->changed_since(have, x, y, w, h) && x == 3 && y == 0 && w == 1 && h == 8);
        PURE_CHECK(d->pixels[(0 * 8 + 3) * 4 + 3] == 255 && d->pixels[(0 * 8 + 4) * 4 + 3] == 0);

        img.update(6, 6, 4, 4, column.data(), pixel_format::gray8); // clipped to 2 x 2
        PURE_CHECK(d->changed_since(have, x, y, w, h) && x == 3 && w == 5 && h == 8); // union

        for (int i = 0; i < 40; ++i) // more than the log keeps: an old copy uploads everything
            img.update(0, 0, 1, 1, column.data(), pixel_format::gray8);
        PURE_CHECK(d->changed_since(have, x, y, w, h) && w == 8 && h == 8);
        std::uint64_t const recent = d->version - 1;
        PURE_CHECK(d->changed_since(recent, x, y, w, h) && w == 1 && h == 1);

        image const copy = img; // a handle: shares the pixels
        PURE_CHECK(copy.get_impl() == img.get_impl());
    }

    // canvas records draws with the source rect and paint
    {
        gfx::canvas_recorder rec;
        auto&                c = rec.get_canvas();
        image const          img{100, 50};
        c.translate({10, 0});
        c.draw_image(img, {0, 0, 200, 100}, {.opacity = 0.5f, .corner_radius = 6});
        c.draw_image(img, {50, 0, 100, 50}, {0, 0, 10, 10});
        c.draw_image(image{}, {0, 0, 10, 10}); // null: nothing
        PURE_CHECK(rec.size() == 2);
        auto const a = rec.at(0);
        PURE_CHECK(a.kind == gfx::canvas_recorder::shape::image && eq(a.bounds.left, 10) &&
                   eq(a.radius, 6) && eq(a.paint.alpha, 0.5f) && eq(a.src.right, 100));
        PURE_CHECK(eq(rec.at(1).src.left, 50));

        std::uint8_t const mask[] = {255};
        c.fill_color(rgba(255, 0, 0));
        c.draw_image(image{1, 1, mask, pixel_format::alpha8}, {0, 0, 4, 4});
        PURE_CHECK(eq(rec.at(2).paint.red, 1.0f)); // tinted by the fill color
    }

    // image_view fits
    {
        quiet_view           v;
        gfx::canvas_recorder rec;
        image const          img{200, 100}; // 2:1
        auto                 check_fit = [&](image_fit fit, rect expect_dst, rect expect_src) {
            auto    el = image_view(img, fit);
            context ctx{v, rec.get_canvas(), &el, {0, 0, 100, 100}};
            rec.clear();
            el.draw(ctx);
            auto const cmd = rec.at(0);
            PURE_CHECK(eq(cmd.bounds.left, expect_dst.left) && eq(cmd.bounds.top, expect_dst.top) &&
                       eq(cmd.bounds.right, expect_dst.right) &&
                       eq(cmd.bounds.bottom, expect_dst.bottom));
            PURE_CHECK(eq(cmd.src.left, expect_src.left) && eq(cmd.src.right, expect_src.right));
        };
        check_fit(image_fit::contain, {0, 25, 100, 75}, {0, 0, 200, 100});
        check_fit(image_fit::cover, {0, 0, 100, 100}, {50, 0, 150, 100});
        check_fit(image_fit::fill, {0, 0, 100, 100}, {0, 0, 200, 100});
        check_fit(image_fit::none, {-50, 0, 150, 100}, {0, 0, 200, 100});
        auto const natural = image_view(img, image_fit::none);
        PURE_CHECK(eq(natural.limits(context{v, rec.get_canvas(), nullptr, {}}).min.x, 200));
    }
}
