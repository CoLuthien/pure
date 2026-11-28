#pragma once

#include <pure/element/proxy.hpp>

namespace pure
{
// Fixes the subject's size (logical units).
template <concepts::Element Subject>
class size_element : public proxy<Subject>
{
public:
    size_element(extent size_, Subject subject_) : proxy<Subject>(std::move(subject_)), _size(size_)
    {
    }

    view_limits limits(basic_context const&) const override
    {
        return {{_size.width, _size.height}, {_size.width, _size.height}};
    }

    void prepare_subject(context& ctx) override
    {
        ctx.bounds.right  = ctx.bounds.left + _size.width;
        ctx.bounds.bottom = ctx.bounds.top + _size.height;
    }

private:
    extent _size;
};

// Fixes only the width.
template <concepts::Element Subject>
class hsize_element : public proxy<Subject>
{
public:
    hsize_element(float width_, Subject subject_)
        : proxy<Subject>(std::move(subject_)), _width(width_)
    {
    }

    view_limits limits(basic_context const& ctx) const override
    {
        auto const l = this->subject().limits(ctx);
        return {{_width, l.min.y}, {_width, l.max.y}};
    }

    void prepare_subject(context& ctx) override { ctx.bounds.right = ctx.bounds.left + _width; }

private:
    float _width;
};

// Fixes only the height.
template <concepts::Element Subject>
class vsize_element : public proxy<Subject>
{
public:
    vsize_element(float height_, Subject subject_)
        : proxy<Subject>(std::move(subject_)), _height(height_)
    {
    }

    view_limits limits(basic_context const& ctx) const override
    {
        auto const l = this->subject().limits(ctx);
        return {{l.min.x, _height}, {l.max.x, _height}};
    }

    void prepare_subject(context& ctx) override { ctx.bounds.bottom = ctx.bounds.top + _height; }

private:
    float _height;
};

// Overrides the subject's stretch factor on one axis.
template <concepts::Element Subject>
class stretch_element : public proxy<Subject>
{
public:
    stretch_element(view_stretch stretch_, bool horizontal_, Subject subject_)
        : proxy<Subject>(std::move(subject_)), _stretch(stretch_), _horizontal(horizontal_)
    {
    }

    view_stretch stretch() const override
    {
        auto s = this->subject().stretch();
        if (_horizontal)
            s.x = _stretch.x;
        else
            s.y = _stretch.y;
        return s;
    }

private:
    view_stretch _stretch;
    bool         _horizontal;
};

template <concepts::Element Subject>
inline auto
fixed_size(extent size_, Subject&& subject)
{
    return size_element<std::remove_cvref_t<Subject>>(size_, std::forward<Subject>(subject));
}

template <concepts::Element Subject>
inline auto
hsize(float width, Subject&& subject)
{
    return hsize_element<std::remove_cvref_t<Subject>>(width, std::forward<Subject>(subject));
}

template <concepts::Element Subject>
inline auto
vsize(float height, Subject&& subject)
{
    return vsize_element<std::remove_cvref_t<Subject>>(height, std::forward<Subject>(subject));
}

template <concepts::Element Subject>
inline auto
hstretch(float stretch, Subject&& subject)
{
    return stretch_element<std::remove_cvref_t<Subject>>(
        {stretch, 1.0f}, true, std::forward<Subject>(subject));
}

template <concepts::Element Subject>
inline auto
vstretch(float stretch, Subject&& subject)
{
    return stretch_element<std::remove_cvref_t<Subject>>(
        {1.0f, stretch}, false, std::forward<Subject>(subject));
}
} // namespace pure
