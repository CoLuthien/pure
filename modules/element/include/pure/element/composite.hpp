#pragma once

#include <pure/element/element.hpp>

#include <cstddef>
#include <vector>

namespace pure
{
// An element with many children, laid out by the derived class (bounds_of).
// Routes input: click/drag go to the child that took the button-down,
// cursor tracks entering/leaving children, key/text go to the focused child.
class PURE_API composite_base : public element
{
public:
    // Storage

    virtual std::size_t size() const                                        = 0;
    virtual element&    at(std::size_t ix) const                            = 0;
    virtual rect        bounds_of(context const& ctx, std::size_t ix) const = 0;

    // Display

    element* hit_test(context const& ctx, point p, bool leaf, bool control) override;
    void     draw(context const& ctx) override;
    void     layout(context const& ctx) override;

    // Control

    bool wants_control() const override;
    bool click(context const& ctx, mouse_button btn) override;
    void drag(context const& ctx, mouse_button btn) override;
    bool key(context const& ctx, key_info k) override;
    bool text(context const& ctx, text_info info) override;
    bool cursor(context const& ctx, point p, cursor_tracking status) override;
    bool scroll(context const& ctx, point dir, point p) override;
    bool wants_focus() const override;

    int focus_index() const { return _focus; }

protected:
    struct hit_info
    {
        element* element_ptr = nullptr;
        rect     bounds;
        int      index = -1;
    };

    virtual hit_info hit_element(context const& ctx, point p, bool control) const;
    virtual bool     reverse_index() const { return false; } // true: last child is on top

private:
    bool valid(int ix) const { return ix >= 0 && static_cast<std::size_t>(ix) < size(); }

    int _click_tracking  = -1;
    int _cursor_tracking = -1;
    int _focus           = -1;
};

// Children as a vector of shared elements.
template <typename Base>
class vector_composite : public Base, public std::vector<element_ptr>
{
public:
    using base_type      = Base;
    using container_type = std::vector<element_ptr>;
    using Base::Base;

    std::size_t size() const override { return container_type::size(); }
    element&    at(std::size_t ix) const override { return *(*this)[ix]; }
    using container_type::empty;
};

namespace detail
{
template <typename Composite, typename... E>
inline Composite
make_composite(E&&... elements)
{
    Composite c;
    c.reserve(sizeof...(elements));
    (c.push_back(to_element_ptr(std::forward<E>(elements))), ...);
    return c;
}
} // namespace detail
} // namespace pure
