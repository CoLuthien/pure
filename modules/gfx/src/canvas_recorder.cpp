#include <pure/gfx/canvas.hpp>
#include <pure/gfx/canvas_recorder.hpp>

#include "draw_list.hpp"

namespace pure::gfx
{
canvas_recorder::canvas_recorder()
    : _list{std::make_unique<draw_list>()}, _canvas{std::make_unique<gfx::canvas>(*_list)}
{
}

canvas_recorder::~canvas_recorder() = default;

gfx::canvas&
canvas_recorder::get_canvas()
{
    return *_canvas;
}

void
canvas_recorder::clear()
{
    _list->clear();
}

std::size_t
canvas_recorder::size() const
{
    return _list->commands().size();
}

canvas_recorder::command
canvas_recorder::at(std::size_t i) const
{
    auto const& c = _list->commands().at(i);
    if (c.op != draw_op::text) return {c.bounds, c.paint, c.radius, c.line_width, false, 0};

    std::size_t glyphs = 0;
    for (auto const& run : _list->texts().at(c.text).text.runs())
        glyphs += run.glyphs.size();
    return {c.bounds, c.paint, 0.0f, 0.0f, true, glyphs};
}
} // namespace pure::gfx
