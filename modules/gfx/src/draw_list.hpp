#pragma once

#include <pure/ui/canvas.hpp>
#include <pure/ui/color.hpp>
#include <pure/ui/path.hpp>
#include <pure/ui/rect.hpp>
#include <pure/text/raster.hpp>
#include <pure/text/shaped_text.hpp>
#include <pure/text/text_layout_impl.hpp>

#include "image_impl.hpp"

#include <memory>

#include <cstdint>
#include <vector>

namespace pure::gfx
{
inline constexpr rect no_clip = {-1e30f, -1e30f, 1e30f, 1e30f};

struct draw_state
{
    point           offset;
    rect            clip        = no_clip;
    color           fill        = colors::black;
    color           stroke      = colors::black;
    float           line_width  = 1.0f;
    pure::line_cap  cap         = pure::line_cap::butt;
    pure::line_join join        = pure::line_join::miter;
    float           miter_limit = 10.0f;
    pure::fill_rule rule        = pure::fill_rule::nonzero;
    pure::font      font        = resolve_font({});
    int             text_align  = 0; // canvas::text_alignment flags
};

enum class draw_op
{
    fill_rect, // also round rects (radius > 0) and strokes (line_width > 0)
    ellipse,   // fill or stroke (line_width > 0)
    line,      // from/to in `ends`, width in line_width, cap
    arc,       // ends = {center.x, center.y, start, end}, radius, line_width, cap
    text,
    path, // fill or stroke: draw_list::paths()[index]
    image // draw_list::images()[index]; bounds = destination, radius = corners
};

struct draw_cmd
{
    draw_op       op;
    rect          bounds; // logical, translated (line: bounding box incl. width)
    rect          clip;
    color         paint;
    float         radius     = 0.0f;
    float         line_width = 0.0f; // 0 = fill
    rect          ends       = {};   // line, arc: see draw_op
    std::uint32_t index      = 0;    // text / path: index into texts() / paths()
    int           cap        = 0;    // line_cap
};

struct text_draw
{
    shaped_text text;
    point       origin; // left end of the baseline, logical, translated
};

struct path_draw
{
    pure::path         shape;  // untranslated
    point              offset; // translation, logical
    bool               stroke = false;
    text::fill_rule_t  rule   = text::fill_rule_t::nonzero;
    text::stroke_style style;
};

struct image_draw
{
    std::shared_ptr<image::impl const> img;
    rect                               src; // pixels
    image_filter                       filter = image_filter::linear;
};

// Recorded by canvas, consumed by render_surface (-> instanced quads).
class draw_list
{
public:
    void clear()
    {
        _cmds.clear();
        _texts.clear();
        _paths.clear();
        _images.clear();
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
        cmd.op    = draw_op::text;
        cmd.index = static_cast<std::uint32_t>(_texts.size());
        _texts.push_back(std::move(t));
        _cmds.push_back(cmd);
    }

    void add_path(path_draw p, draw_cmd cmd)
    {
        cmd.op    = draw_op::path;
        cmd.index = static_cast<std::uint32_t>(_paths.size());
        _paths.push_back(std::move(p));
        _cmds.push_back(cmd);
    }

    void add_image(image_draw d, draw_cmd cmd)
    {
        cmd.op    = draw_op::image;
        cmd.index = static_cast<std::uint32_t>(_images.size());
        _images.push_back(std::move(d));
        _cmds.push_back(cmd);
    }

    std::vector<draw_cmd> const&   commands() const { return _cmds; }
    std::vector<image_draw> const& images() const { return _images; }
    std::vector<text_draw> const&  texts() const { return _texts; }
    std::vector<path_draw> const&  paths() const { return _paths; }

private:
    std::vector<draw_cmd>   _cmds;
    std::vector<text_draw>  _texts;
    std::vector<path_draw>  _paths;
    std::vector<image_draw> _images;
    std::vector<draw_state> _stack = std::vector<draw_state>(1);
};
} // namespace pure::gfx
