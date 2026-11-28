#pragma once

#include <pure/ui/element.hpp>

#include <utility>

namespace pure
{
// An element that wraps a single subject and forwards everything to it,
// after letting the derived class adjust the subject's context (bounds).
class PURE_API proxy_base : public element
{
public:
    // Display

    view_limits  limits(basic_context const& ctx) const override;
    view_stretch stretch() const override;
    element*     hit_test(context const& ctx, point p, bool leaf, bool control) override;
    void         draw(context const& ctx) override;
    void         layout(context const& ctx) override;

    virtual void prepare_subject(context& ctx); // adjust ctx.bounds for the subject

    // Control

    bool wants_control() const override;
    bool click(context const& ctx, mouse_button btn) override;
    void drag(context const& ctx, mouse_button btn) override;
    bool key(context const& ctx, key_info k) override;
    bool text(context const& ctx, text_info info) override;
    bool cursor(context const& ctx, point p, cursor_tracking status) override;
    bool scroll(context const& ctx, point dir, point p) override;
    bool wants_focus() const override;
    void begin_focus(context const& ctx) override;
    void end_focus(context const& ctx) override;
    bool composition(context const& ctx, composition_info const& info) override;
    bool focus_step(context const& ctx, bool back) override;
    bool focus_to(context const& ctx, element const& target) override;

    // Subject

    virtual element const& subject() const = 0;
    virtual element&       subject()       = 0;

protected:
    context subject_context(context const& ctx);
};

// Holds the subject by value.
template <concepts::Element Subject, typename Base = proxy_base>
class proxy : public Base
{
public:
    using subject_type = Subject;

    template <typename... T>
    explicit proxy(Subject subject_, T&&... args)
        : Base(std::forward<T>(args)...), _subject(std::move(subject_))
    {
    }

    element const& subject() const override { return _subject; }
    element&       subject() override { return _subject; }
    Subject const& actual_subject() const { return _subject; }
    Subject&       actual_subject() { return _subject; }

private:
    Subject _subject;
};

// Refers to a shared subject: lets one element appear in a value-composed tree
// while the caller keeps a handle to it.
class indirect_element : public proxy_base
{
public:
    explicit indirect_element(element_ptr subject_) : _subject(std::move(subject_)) {}

    element const& subject() const override { return *_subject; }
    element&       subject() override { return *_subject; }

private:
    element_ptr _subject;
};

template <concepts::ElementPtr P>
inline indirect_element
hold(P&& p)
{
    return indirect_element{element_ptr(std::forward<P>(p))};
}
} // namespace pure
