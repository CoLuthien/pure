#pragma once

#include <pure/core/color.hpp>
#include <pure/core/export.hpp>
#include <pure/core/rect.hpp>

#include <cstddef>
#include <memory>

namespace pure::gfx
{
class canvas;
class draw_list;

// A canvas that only records: no GPU, no window. For headless tests and for
// contexts that need a canvas outside a frame.
class PURE_API canvas_recorder
{
public:
    struct command
    {
        rect        bounds; // logical units, translation applied (text: its ink box)
        color       paint;
        float       radius;
        float       line_width; // 0 = fill
        bool        is_text;
        std::size_t glyphs; // text: number of glyphs
    };

    canvas_recorder();
    ~canvas_recorder();
    canvas_recorder(canvas_recorder const&)            = delete;
    canvas_recorder& operator=(canvas_recorder const&) = delete;

    gfx::canvas& get_canvas();
    void         clear();
    std::size_t  size() const;
    command      at(std::size_t i) const;

private:
    std::unique_ptr<draw_list>   _list;
    std::unique_ptr<gfx::canvas> _canvas;
};
} // namespace pure::gfx
