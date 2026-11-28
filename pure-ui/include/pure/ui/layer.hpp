#pragma once

#include <pure/ui/composite.hpp>

namespace pure
{
// Stacks children on top of each other, all with the same bounds. The last
// child is drawn last and is hit-tested first (it is on top).
class PURE_API layer_element : public composite_base
{
public:
    using composite_base::composite_base;

    view_limits limits(basic_context const& ctx) const override;
    rect        bounds_of(context const& ctx, std::size_t index) const override;

protected:
    bool reverse_index() const override { return true; }
};

using layer_composite = vector_composite<layer_element>;

template <typename... E>
inline layer_composite
layer(E&&... elements)
{
    return detail::make_composite<layer_composite>(std::forward<E>(elements)...);
}
} // namespace pure
