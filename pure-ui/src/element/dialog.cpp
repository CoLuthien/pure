// Uses only the public API (the same a user's own element would).

#include <pure/ui/align.hpp>
#include <pure/ui/box.hpp>
#include <pure/ui/button.hpp>
#include <pure/ui/canvas.hpp>
#include <pure/ui/dialog.hpp>
#include <pure/ui/label.hpp>
#include <pure/ui/layer.hpp>
#include <pure/ui/margin.hpp>
#include <pure/ui/size.hpp>
#include <pure/ui/text_layout.hpp>
#include <pure/ui/tile.hpp>
#include <pure/ui/window.hpp>

#include <algorithm>

namespace pure
{
namespace
{
class dialog_element : public proxy_base
{
public:
    dialog_element(view& v, std::vector<dialog_button> buttons)
        : _view{v}, _buttons{std::move(buttons)}
    {
    }

    void build(std::string const& title, element_ptr content, dialog_style const& style)
    {
        auto row = htile(); // right-aligned buttons
        for (std::size_t i = 0; i < _buttons.size(); ++i)
        {
            auto const& b = _buttons[i];
            float const w =
                std::max(88.0f, measure_text(b.text, font_descr{}.sized(13)).width + 32);
            auto btn      = share(button(
                layer(box(b.primary ? style.primary : style.button, 6),
                      align_center_middle(label(b.text, font_descr{}.sized(13), style.text))),
                6));
            btn->on_click = [this, i] { press(i); };
            row.add(share(left_margin(8, hsize(w, vsize(32, hold(btn))))));
        }
        _body  = share(margin({20, 18, 20, 18},
                              vtile(label(title, font_descr{}.sized(15).bold(), style.title),
                                    top_margin(14, hold(std::move(content))),
                                    top_margin(18, align_right(std::move(row))))));
        _style = style;
    }

    element const& subject() const override { return *_body; }
    element&       subject() override { return *_body; }

    void draw(context const& ctx) override
    {
        auto&       c = ctx.canvas;
        auto const& b = ctx.bounds;
        c.save();
        c.fill_color(rgba(0, 0, 0, 80)); // shadow
        c.fill_round_rect(b.move({0, 6}), 12);
        c.fill_color(_style.background);
        c.fill_round_rect(b, 10);
        c.stroke_color(_style.border);
        c.line_width(1);
        c.stroke_round_rect({b.left + 0.5f, b.top + 0.5f, b.right - 0.5f, b.bottom - 0.5f}, 9.5f);
        c.restore();
        proxy_base::draw(ctx);
    }

    bool key(context const& ctx, key_info k) override
    {
        if (proxy_base::key(ctx, k)) return true; // the focused content first
        if (k.action != key_action::press) return false;
        for (std::size_t i = 0; i < _buttons.size(); ++i)
            if ((k.key == key_code::enter && _buttons[i].primary) ||
                (k.key == key_code::escape && _buttons[i].cancel))
            {
                press(i);
                return true;
            }
        if (k.key == key_code::escape) // no cancel button: just close
        {
            _view.close_popup(*this);
            return true;
        }
        return false;
    }

private:
    void press(std::size_t i)
    {
        auto action = _buttons[i].action; // copy: closing may end this dialog
        _view.close_popup(*this);
        if (action) action();
    }

    view&                      _view;
    std::vector<dialog_button> _buttons;
    element_ptr                _body;
    dialog_style               _style;
};
} // namespace

element_ptr
open_dialog(view&                      owner,
            std::string                title,
            element_ptr                content,
            std::vector<dialog_button> buttons,
            float                      width,
            dialog_style const&        style)
{
    auto d = std::make_shared<dialog_element>(owner, std::move(buttons));
    d->build(title, content ? std::move(content) : share(element{}), style);
    owner.open_popup(d, {0, 0, width, 0}, popup_kind::modal);
    return d;
}

element_ptr
open_dialog(window&                    owner,
            std::string                title,
            element_ptr                content,
            std::vector<dialog_button> buttons,
            float                      width,
            dialog_style const&        style)
{
    return open_dialog(
        owner.get_view(), std::move(title), std::move(content), std::move(buttons), width, style);
}
} // namespace pure
