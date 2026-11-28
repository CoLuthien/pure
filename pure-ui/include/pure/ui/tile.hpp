#pragma once

#include <pure/ui/composite.hpp>

#include <vector>

namespace pure
{
// Stacks children vertically. Each child gets at least its minimum height;
// extra space is shared by stretch().y, up to each child's maximum.
class PURE_API vtile_element : public composite_base
{
public:
    using composite_base::composite_base;

    view_limits limits(basic_context const& ctx) const override;
    void        layout(context const& ctx) override;
    rect        bounds_of(context const& ctx, std::size_t index) const override;

private:
    std::vector<float> _tiles; // child edges, relative to the top (size()+1)
};

// Places children side by side horizontally (see vtile_element).
class PURE_API htile_element : public composite_base
{
public:
    using composite_base::composite_base;

    view_limits limits(basic_context const& ctx) const override;
    void        layout(context const& ctx) override;
    rect        bounds_of(context const& ctx, std::size_t index) const override;

private:
    std::vector<float> _tiles; // child edges, relative to the left (size()+1)
};

using vtile_composite = vector_composite<vtile_element>;
using htile_composite = vector_composite<htile_element>;

template <typename... E>
inline vtile_composite
vtile(E&&... elements)
{
    return detail::make_composite<vtile_composite>(std::forward<E>(elements)...);
}

template <typename... E>
inline htile_composite
htile(E&&... elements)
{
    return detail::make_composite<htile_composite>(std::forward<E>(elements)...);
}
} // namespace pure
