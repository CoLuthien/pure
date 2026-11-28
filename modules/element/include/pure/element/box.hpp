#pragma once

#include <pure/core/color.hpp>
#include <pure/element/element.hpp>

namespace pure
{
// Fills its bounds with a color (optionally rounded). Takes any size.
class PURE_API box_element : public element
{
public:
    explicit box_element(color c, float radius = 0.0f);
    void draw(context const& ctx) override;

private:
    color _color;
    float _radius;
};

inline box_element
box(color c, float radius = 0.0f)
{
    return box_element{c, radius};
}
} // namespace pure
