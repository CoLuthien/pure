#include <pure/element/layer.hpp>

#include <algorithm>

namespace pure
{
view_limits
layer_element::limits(basic_context const& ctx) const
{
    view_limits l{{0.0f, 0.0f}, {full_extent, full_extent}};
    for (std::size_t i = 0; i < size(); ++i)
    {
        auto const el = at(i).limits(ctx);
        l.min.x       = std::max(l.min.x, el.min.x);
        l.min.y       = std::max(l.min.y, el.min.y);
        l.max.x       = std::min(l.max.x, el.max.x);
        l.max.y       = std::min(l.max.y, el.max.y);
    }
    l.max.x = std::max(l.max.x, l.min.x);
    l.max.y = std::max(l.max.y, l.min.y);
    return l;
}

rect
layer_element::bounds_of(context const& ctx, std::size_t) const
{
    return ctx.bounds;
}
} // namespace pure
