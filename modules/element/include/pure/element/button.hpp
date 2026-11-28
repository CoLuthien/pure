#pragma once

#include <pure/element/proxy.hpp>

#include <functional>

namespace pure
{
// Button behavior around any subject (its visual body).
//
//  - press: button-down inside; release inside fires on_click, release
//    outside cancels (dragging back in re-arms it)
//  - draws the subject, then a translucent overlay for hover / pressed
class PURE_API basic_button : public proxy_base
{
public:
    using button_function = std::function<void(bool)>;

    explicit basic_button(float corner_radius = 0.0f) : _radius(corner_radius) {}

    element* hit_test(context const& ctx, point p, bool leaf, bool control) override;
    void     draw(context const& ctx) override;

    bool wants_control() const override { return true; }
    bool click(context const& ctx, mouse_button btn) override;
    void drag(context const& ctx, mouse_button btn) override;
    bool cursor(context const& ctx, point p, cursor_tracking status) override;

    bool is_pressed() const { return _pressed; }
    bool is_hovering() const { return _hovering; }

    button_function on_click;

private:
    float _radius;
    bool  _tracking = false; // got the button-down
    bool  _pressed  = false; // tracking and the mouse is inside
    bool  _hovering = false;
};

template <concepts::Element Subject>
using button_element = proxy<Subject, basic_button>;

template <concepts::Element Subject>
inline auto
button(Subject&& body, float corner_radius = 0.0f)
{
    return button_element<std::remove_cvref_t<Subject>>(std::forward<Subject>(body), corner_radius);
}
} // namespace pure
