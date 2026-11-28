#pragma once

#include <pure/ui/color.hpp>
#include <pure/ui/element.hpp>
#include <pure/ui/font.hpp>

#include <memory>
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
    void               set_text(std::string text); // redraws (and re-lays out) by itself
    color              get_color() const { return _color; }
    void               set_color(color c); // redraws by itself

private:
    struct shaped; // resolved font + shaped text (internal)
    static std::shared_ptr<shaped const> shape(std::string const& text, font_descr const& font);

    std::string                   _text;
    font_descr                    _font;
    color                         _color;
    std::shared_ptr<shaped const> _shaped;
};

inline label_element
label(std::string text, font_descr const& font = {}, color c = colors::black)
{
    return label_element{std::move(text), font, c};
}
} // namespace pure
