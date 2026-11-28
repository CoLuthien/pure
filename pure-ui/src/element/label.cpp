// Uses only the public API (the same a user's own element would).

#include <pure/ui/canvas.hpp>
#include <pure/ui/label.hpp>

namespace pure
{
label_element::label_element(std::string text, font_descr const& font, color c)
    : _layout{text, font}, _color{c}
{
}

view_limits
label_element::limits(basic_context const&) const
{
    auto const  m = _layout.metrics();
    float const h = m.line_height();
    return {{m.width, h}, {m.width, h}};
}

void
label_element::draw(context const& ctx)
{
    auto const m = _layout.metrics();
    auto&      c = ctx.canvas;
    c.save();
    c.fill_color(_color);
    c.text_align(canvas::left | canvas::baseline);
    c.fill_text(_layout, {ctx.bounds.left, ctx.bounds.top + m.leading / 2 + m.ascent});
    c.restore();
}

void
label_element::set_text(std::string text)
{
    _layout = text_layout{text, _layout.font()};
    relayout(); // the width changed
}

void
label_element::set_color(color c)
{
    _color = c;
    invalidate();
}
} // namespace pure
