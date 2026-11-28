#pragma once

#include <pure/element/proxy.hpp>

#include <algorithm>

namespace pure
{
// Horizontal alignment: the subject gets its preferred width (min, grown up
// to its max), placed at `align` (0 = left, 0.5 = center, 1 = right) within
// the available width. The aligner itself is horizontally unbounded.
template <concepts::Element Subject>
class halign_element : public proxy<Subject>
{
public:
    halign_element(float align_, Subject subject_)
        : proxy<Subject>(std::move(subject_)), _align(align_)
    {
    }

    view_limits limits(basic_context const& ctx) const override
    {
        auto const l = this->subject().limits(ctx);
        return {{l.min.x, l.min.y}, {full_extent, l.max.y}};
    }

    void prepare_subject(context& ctx) override
    {
        auto const  l         = this->subject().limits(ctx);
        float const available = ctx.bounds.width();
        float       w         = l.min.x;
        if (available > w) w = std::min(available, l.max.x);
        ctx.bounds.left += (available - w) * _align;
        ctx.bounds.right = ctx.bounds.left + w;
    }

private:
    float _align;
};

// Vertical alignment (0 = top, 0.5 = middle, 1 = bottom).
template <concepts::Element Subject>
class valign_element : public proxy<Subject>
{
public:
    valign_element(float align_, Subject subject_)
        : proxy<Subject>(std::move(subject_)), _align(align_)
    {
    }

    view_limits limits(basic_context const& ctx) const override
    {
        auto const l = this->subject().limits(ctx);
        return {{l.min.x, l.min.y}, {l.max.x, full_extent}};
    }

    void prepare_subject(context& ctx) override
    {
        auto const  l         = this->subject().limits(ctx);
        float const available = ctx.bounds.height();
        float       h         = l.min.y;
        if (available > h) h = std::min(available, l.max.y);
        ctx.bounds.top += (available - h) * _align;
        ctx.bounds.bottom = ctx.bounds.top + h;
    }

private:
    float _align;
};

template <concepts::Element Subject>
inline auto
halign(float align_, Subject&& subject)
{
    return halign_element<std::remove_cvref_t<Subject>>(align_, std::forward<Subject>(subject));
}

template <concepts::Element Subject>
inline auto
valign(float align_, Subject&& subject)
{
    return valign_element<std::remove_cvref_t<Subject>>(align_, std::forward<Subject>(subject));
}

// clang-format off
template <concepts::Element S> inline auto align_left(S&& s)   { return halign(0.0f, std::forward<S>(s)); }
template <concepts::Element S> inline auto align_center(S&& s) { return halign(0.5f, std::forward<S>(s)); }
template <concepts::Element S> inline auto align_right(S&& s)  { return halign(1.0f, std::forward<S>(s)); }
template <concepts::Element S> inline auto align_top(S&& s)    { return valign(0.0f, std::forward<S>(s)); }
template <concepts::Element S> inline auto align_middle(S&& s) { return valign(0.5f, std::forward<S>(s)); }
template <concepts::Element S> inline auto align_bottom(S&& s) { return valign(1.0f, std::forward<S>(s)); }

template <concepts::Element S> inline auto align_center_middle(S&& s) { return align_center(align_middle(std::forward<S>(s))); }
// clang-format on
} // namespace pure
