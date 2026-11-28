#pragma once

#include <pure/core/color.hpp>
#include <pure/element/element.hpp>
#include <pure/text/font.hpp>
#include <pure/text/shaped_text.hpp>

#include <string>

namespace pure
{
// A single line of text. Its size is the text's size (width x line height),
// so wrap it in an aligner to place it (e.g. align_center_middle).
class PURE_API label_element : public element
{
public:
    explicit label_element(std::string text, font_descr const& font = {}, color c = colors::black);

    view_limits limits(basic_context const& ctx) const override;
    void        draw(context const& ctx) override;

    std::string const& get_text() const { return _text; }
    void               set_text(std::string text);

private:
    std::string _text;
    pure::font  _font;
    color       _color;
    shaped_text _shaped;
};

inline label_element
label(std::string text, font_descr const& font = {}, color c = colors::black)
{
    return label_element{std::move(text), font, c};
}
} // namespace pure
