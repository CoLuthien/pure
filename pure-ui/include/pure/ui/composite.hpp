#pragma once

#include <pure/ui/element.hpp>

#include <cstddef>
#include <memory>
#include <vector>

namespace pure
{
// An element with many children, laid out by the derived class (bounds_of).
// Routes input: click/drag go to the child that took the button-down,
// cursor tracks entering/leaving children, key/text go to the focused child.
//
// Children can be added and removed at any time (UI thread), also from an
// event handler of the child itself: the layout is redone and the window
// redrawn automatically, and a child being removed during its own event
// stays alive until that event returns. Input tracking follows the child
// itself, not its position, so it survives insertions and removals.
class PURE_API composite_base : public element
{
public:
    composite_base() = default;
    explicit composite_base(std::vector<element_ptr> children);

    // Children

    std::size_t        size() const { return _children.size(); }
    bool               empty() const { return _children.empty(); }
    element&           at(std::size_t ix) const { return *_children[ix]; }
    element_ptr const& child(std::size_t ix) const { return _children[ix]; }
    auto               begin() const { return _children.begin(); }
    auto               end() const { return _children.end(); }
    int                index_of(element const& e) const; // -1: not a child

    void add(element_ptr e);
    void insert(std::size_t ix, element_ptr e); // ix > size(): appends
    bool remove(element const& e);              // false: not a child
    void remove_at(std::size_t ix);
    void clear();

    template <typename E>
        requires concepts::Element<E> || concepts::ElementPtr<E>
    void add(E&& e)
    {
        add(detail::to_element_ptr(std::forward<E>(e)));
    }
    template <typename E>
        requires concepts::Element<E> || concepts::ElementPtr<E>
    void insert(std::size_t ix, E&& e)
    {
        insert(ix, detail::to_element_ptr(std::forward<E>(e)));
    }

    // Layout (derived classes)

    virtual rect bounds_of(context const& ctx, std::size_t ix) const = 0;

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
    void end_focus(context const& ctx) override; // passes it on to the focused child
    bool composition(context const& ctx, composition_info const& info) override;
    bool focus_step(context const& ctx, bool back) override;
    bool focus_to(context const& ctx, element const& target) override;

    int focus_index() const; // -1: none

protected:
    struct hit_info
    {
        element_ptr element; // shared: stays alive while its event runs
        rect        bounds;
        int         index = -1;
    };

    virtual hit_info hit_element(context const& ctx, point p, bool control) const;
    virtual bool     reverse_index() const { return false; } // true: last child is on top

private:
    hit_info find(context const& ctx, std::weak_ptr<element> const& tracked) const;
    void     set_focus(context const& ctx, hit_info const& to); // to.element null: none

    std::vector<element_ptr> _children;
    std::weak_ptr<element>   _click_tracking;
    std::weak_ptr<element>   _cursor_tracking;
    std::weak_ptr<element>   _focus;
};

// Compatibility with elements' naming: composites store their children as a
// vector of shared elements already.
template <typename Base>
using vector_composite = Base;

namespace detail
{
template <typename Composite, typename... E>
inline Composite
make_composite(E&&... elements)
{
    std::vector<element_ptr> children;
    children.reserve(sizeof...(elements));
    (children.push_back(to_element_ptr(std::forward<E>(elements))), ...);
    return Composite{std::move(children)};
}
} // namespace detail
} // namespace pure
