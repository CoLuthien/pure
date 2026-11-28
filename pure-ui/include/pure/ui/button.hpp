#pragma once

#include <pure/ui/control.hpp>
#include <pure/ui/proxy.hpp>

namespace pure
{
// Button behavior around any subject (its visual body): a basic_control that
// draws the subject, then a translucent overlay for hover / pressed.
class PURE_API basic_button : public basic_control<proxy_base>
{
public:
    explicit basic_button(float corner_radius = 0.0f) : _radius(corner_radius) {}

    element* hit_test(context const& ctx, point p, bool leaf, bool control) override;
    void     draw(context const& ctx) override;

private:
    float _radius;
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
