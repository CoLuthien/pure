#include <pure/ui/proxy.hpp>

namespace pure
{
context
proxy_base::subject_context(context const& ctx)
{
    context sctx{ctx, &subject(), ctx.bounds};
    prepare_subject(sctx);
    return sctx;
}

void
proxy_base::prepare_subject(context&)
{
}

view_limits
proxy_base::limits(basic_context const& ctx) const
{
    return subject().limits(ctx);
}

view_stretch
proxy_base::stretch() const
{
    return subject().stretch();
}

element*
proxy_base::hit_test(context const& ctx, point p, bool leaf, bool control)
{
    auto  sctx = subject_context(ctx);
    auto* hit  = subject().hit_test(sctx, p, leaf, control);
    return leaf ? hit : (hit ? this : nullptr);
}

void
proxy_base::draw(context const& ctx)
{
    subject().draw(subject_context(ctx));
}

void
proxy_base::layout(context const& ctx)
{
    subject().layout(subject_context(ctx));
}

bool
proxy_base::wants_control() const
{
    return subject().wants_control();
}

bool
proxy_base::click(context const& ctx, mouse_button btn)
{
    return subject().click(subject_context(ctx), btn);
}

void
proxy_base::drag(context const& ctx, mouse_button btn)
{
    subject().drag(subject_context(ctx), btn);
}

bool
proxy_base::key(context const& ctx, key_info k)
{
    return subject().key(subject_context(ctx), k);
}

bool
proxy_base::text(context const& ctx, text_info info)
{
    return subject().text(subject_context(ctx), info);
}

bool
proxy_base::cursor(context const& ctx, point p, cursor_tracking status)
{
    return subject().cursor(subject_context(ctx), p, status);
}

bool
proxy_base::scroll(context const& ctx, point dir, point p)
{
    return subject().scroll(subject_context(ctx), dir, p);
}

bool
proxy_base::wants_focus() const
{
    return subject().wants_focus();
}

void
proxy_base::begin_focus(context const& ctx)
{
    subject().begin_focus(subject_context(ctx));
}

void
proxy_base::end_focus(context const& ctx)
{
    subject().end_focus(subject_context(ctx));
}

bool
proxy_base::focus_to(context const& ctx, element const& target)
{
    // the subject itself: the parent focuses this proxy, which passes begin_focus on
    if (&subject() == &target) return target.wants_focus();
    return subject().focus_to(subject_context(ctx), target);
}

bool
proxy_base::focus_step(context const& ctx, bool back)
{
    return subject().focus_step(subject_context(ctx), back);
}

bool
proxy_base::composition(context const& ctx, composition_info const& info)
{
    return subject().composition(subject_context(ctx), info);
}
} // namespace pure
