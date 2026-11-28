#include <pure/ui/label.hpp>

#include <pure/gfx/canvas.hpp>
#include <pure/text/font.hpp>
#include <pure/text/shaped_text.hpp>

namespace pure
{
struct label_element::shaped
{
    pure::font  font;
    shaped_text text;
};

std::shared_ptr<label_element::shaped const>
label_element::shape(std::string const& text, font_descr const& descr)
{
    pure::font f{descr};
    return std::make_shared<shaped const>(shaped{f, shaped_text{f, text}});
}

label_element::label_element(std::string text, font_descr const& font, color c)
    : _text{std::move(text)}, _font{font}, _color{c}, _shaped{shape(_text, _font)}
{
}

view_limits
label_element::limits(basic_context const&) const
{
    float const w = _shaped->text.width();
    float const h = _shaped->font.line_height();
    return {{w, h}, {w, h}};
}

void
label_element::draw(context const& ctx)
{
    auto const m = _shaped->font.metrics();
    auto&      c = ctx.canvas;
    c.save();
    c.fill_color(_color);
    c.text_align(gfx::canvas::left | gfx::canvas::baseline);
    c.fill_text(_shaped->text, {ctx.bounds.left, ctx.bounds.top + m.leading / 2 + m.ascent});
    c.restore();
}

void
label_element::set_text(std::string text)
{
    _text   = std::move(text);
    _shaped = shape(_text, _font);
    relayout(); // the width changed
}

void
label_element::set_color(color c)
{
    _color = c;
    invalidate();
}
} // namespace pure
