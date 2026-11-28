#pragma once

#include <pure/core/color.hpp>
#include <pure/core/rect.hpp>

#include <vector>

namespace pure::gfx
{
struct draw_state
{
    point offset;
    rect  clip       = {-1e30f, -1e30f, 1e30f, 1e30f};
    color fill       = colors::black;
    color stroke     = colors::black;
    float line_width = 1.0f;
};

enum class draw_op
{
    fill_rect,
    fill_round_rect,
    stroke_rect
};

struct draw_cmd
{
    draw_op op;
    rect    bounds;
    rect    clip;
    color   paint;
    float   radius     = 0.0f;
    float   line_width = 0.0f;
};

// Recorded by canvas, consumed by render_surface (-> instanced quads).
class draw_list
{
public:
    void clear()
    {
        _cmds.clear();
        _stack.assign(1, draw_state{});
    }
    draw_state& state() { return _stack.back(); }
    void        push() { _stack.push_back(_stack.back()); }
    void        pop()
    {
        if (_stack.size() > 1) _stack.pop_back();
    }
    void add(draw_cmd const& cmd) { _cmds.push_back(cmd); }

    std::vector<draw_cmd> const& commands() const { return _cmds; }

private:
    std::vector<draw_cmd>   _cmds;
    std::vector<draw_state> _stack = std::vector<draw_state>(1);
};
} // namespace pure::gfx
