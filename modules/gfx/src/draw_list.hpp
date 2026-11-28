#pragma once

#include <pure/core/color.hpp>
#include <pure/core/rect.hpp>
#include <pure/text/shaped_text.hpp>

#include <cstdint>
#include <vector>

namespace pure::gfx
{
inline pure::font const&
default_font()
{
    static pure::font const f;
    return f;
}

struct draw_state
{
    point      offset;
    rect       clip       = {-1e30f, -1e30f, 1e30f, 1e30f};
    color      fill       = colors::black;
    color      stroke     = colors::black;
    float      line_width = 1.0f;
    pure::font font       = default_font();
    int        text_align = 0; // canvas::text_alignment flags
};

enum class draw_op
{
    fill_rect,
    fill_round_rect,
    stroke_rect,
    text
};

struct draw_cmd
{
    draw_op       op;
    rect          bounds; // logical, translated
    rect          clip;
    color         paint;
    float         radius     = 0.0f;
    float         line_width = 0.0f;
    std::uint32_t text       = 0; // op == text: index into draw_list::texts()
};

struct text_draw
{
    shaped_text text;
    point       origin; // left end of the baseline, logical, translated
};

// Recorded by canvas, consumed by render_surface (-> instanced quads).
class draw_list
{
public:
    void clear()
    {
        _cmds.clear();
        _texts.clear();
        _stack.assign(1, draw_state{});
    }

    draw_state& state() { return _stack.back(); }
    void        push() { _stack.push_back(_stack.back()); }
    void        pop()
    {
        if (_stack.size() > 1) _stack.pop_back();
    }

    void add(draw_cmd const& cmd) { _cmds.push_back(cmd); }

    void add_text(text_draw t, draw_cmd cmd)
    {
        cmd.op   = draw_op::text;
        cmd.text = static_cast<std::uint32_t>(_texts.size());
        _texts.push_back(std::move(t));
        _cmds.push_back(cmd);
    }

    std::vector<draw_cmd> const&  commands() const { return _cmds; }
    std::vector<text_draw> const& texts() const { return _texts; }

private:
    std::vector<draw_cmd>   _cmds;
    std::vector<text_draw>  _texts;
    std::vector<draw_state> _stack = std::vector<draw_state>(1);
};
} // namespace pure::gfx
