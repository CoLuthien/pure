#pragma once

#include <pure/core/color.hpp>
#include <pure/core/export.hpp>
#include <pure/core/rect.hpp>

namespace pure::gfx
{
class draw_list;

// Immediate-mode 2D drawing API (the counterpart of elements' artist canvas).
// Calls only record commands into a draw_list. render_surface later batches
// them into Vulkan draw calls. This header deliberately avoids Vulkan.
class PURE_API canvas
{
public:
    explicit canvas(draw_list& list);
    canvas(canvas const&)            = delete;
    canvas& operator=(canvas const&) = delete;

    // state
    void save();
    void restore();
    void translate(point offset);
    void clip(rect const& r);

    // fill
    void fill_color(color c);
    void fill_rect(rect const& r);
    void fill_round_rect(rect const& r, float radius);

    // stroke
    void stroke_color(color c);
    void line_width(float width);
    void stroke_rect(rect const& r);

    // TODO: paths, text (FreeType/HarfBuzz), images

private:
    draw_list& _list;
};
} // namespace pure::gfx
