#pragma once

#include <pure/element/proxy.hpp>

#include <algorithm>

namespace pure
{
// Adds space around the subject. `margin_` holds left, top, right, bottom.
template <concepts::Element Subject>
class margin_element : public proxy<Subject>
{
public:
    margin_element(rect margin_, Subject subject_)
        : proxy<Subject>(std::move(subject_)), _margin(margin_)
    {
    }

    view_limits limits(basic_context const& ctx) const override
    {
        auto        l = this->subject().limits(ctx);
        float const h = _margin.left + _margin.right;
        float const v = _margin.top + _margin.bottom;
        l.min.x += h;
        l.min.y += v;
        l.max.x = std::min(l.max.x + h, full_extent);
        l.max.y = std::min(l.max.y + v, full_extent);
        return l;
    }

    void prepare_subject(context& ctx) override
    {
        ctx.bounds.left += _margin.left;
        ctx.bounds.top += _margin.top;
        ctx.bounds.right -= _margin.right;
        ctx.bounds.bottom -= _margin.bottom;
    }

private:
    rect _margin;
};

template <concepts::Element Subject>
inline auto
margin(rect margin_, Subject&& subject)
{
    return margin_element<std::remove_cvref_t<Subject>>(margin_, std::forward<Subject>(subject));
}

template <concepts::Element Subject>
inline auto
left_margin(float m, Subject&& subject)
{
    return margin({m, 0, 0, 0}, std::forward<Subject>(subject));
}

template <concepts::Element Subject>
inline auto
top_margin(float m, Subject&& subject)
{
    return margin({0, m, 0, 0}, std::forward<Subject>(subject));
}

template <concepts::Element Subject>
inline auto
right_margin(float m, Subject&& subject)
{
    return margin({0, 0, m, 0}, std::forward<Subject>(subject));
}

template <concepts::Element Subject>
inline auto
bottom_margin(float m, Subject&& subject)
{
    return margin({0, 0, 0, m}, std::forward<Subject>(subject));
}
} // namespace pure
