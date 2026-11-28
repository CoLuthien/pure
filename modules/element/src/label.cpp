#include <pure/element/label.hpp>
#include <pure/gfx/canvas.hpp>

namespace pure
{
label_element::label_element(std::string text, font_descr const& font, color c)
    : _text{std::move(text)}, _font{font}, _color{c}, _shaped{_font, _text}
{
}

view_limits
label_element::limits(basic_context const&) const
{
    float const w = _shaped.width();
    float const h = _font.line_height();
    return {{w, h}, {w, h}};
}

void
label_element::draw(context const& ctx)
{
    auto const m = _font.metrics();
    auto&      c = ctx.canvas;
    c.save();
    c.fill_color(_color);
    c.text_align(gfx::canvas::left | gfx::canvas::baseline);
    c.fill_text(_shaped, {ctx.bounds.left, ctx.bounds.top + m.leading / 2 + m.ascent});
    c.restore();
}

void
label_element::set_text(std::string text)
{
    _text   = std::move(text);
    _shaped = shaped_text{_font, _text};
}
} // namespace pure
