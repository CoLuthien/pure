// Uses only the public API (the same a user's own element would).

#include <pure/ui/canvas.hpp>
#include <pure/ui/tooltip.hpp>

#include <chrono>

namespace pure
{
namespace
{
double
now()
{
    using clock = std::chrono::steady_clock;
    return std::chrono::duration<double>(clock::now().time_since_epoch()).count();
}

constexpr float pad_x = 8.0f, pad_y = 5.0f;
} // namespace

struct basic_tooltip::bubble : element
{
    text_layout text;

    extent size() const
    {
        auto const m = text.metrics();
        return {m.width + 2 * pad_x, m.line_height() + 2 * pad_y};
    }

    void draw(context const& ctx) override
    {
        auto&       c = ctx.canvas;
        auto const& b = ctx.bounds;
        c.save();
        c.fill_color(rgba(0, 0, 0, 50));
        c.fill_round_rect(b.move({0, 2}), 6);
        c.fill_color(rgba(52, 52, 60));
        c.fill_round_rect(b, 5);
        c.fill_color(rgba(235, 235, 240));
        c.text_align(canvas::left | canvas::middle);
        c.fill_text(text, {b.left + pad_x, (b.top + b.bottom) / 2});
        c.restore();
    }
};

basic_tooltip::basic_tooltip(std::string text, double delay)
    : _bubble{std::make_shared<bubble>()}, _delay{delay}
{
    _bubble->text = text_layout{text, font_descr{}.sized(12)};
}

void
basic_tooltip::set_text(std::string text)
{
    _bubble->text = text_layout{text, font_descr{}.sized(12)};
    if (_shown) invalidate();
}

std::string const&
basic_tooltip::get_text() const
{
    return _bubble->text.text();
}

void
basic_tooltip::hide(context const& ctx)
{
    _pending = false;
    if (_shown) ctx.view.close_popup(*_bubble);
    _shown = false;
}

void
basic_tooltip::draw(context const& ctx)
{
    proxy_base::draw(ctx);
    if (!_pending) return;
    double const left = _delay - (now() - _since);
    if (left > 0)
    {
        ctx.view.refresh_after(left);
        return;
    }
    // below-right of the mouse, kept inside the window by the view
    _pending     = false;
    _shown       = true;
    auto const s = _bubble->size();
    rect       r{_mouse.x + 10, _mouse.y + 20, _mouse.x + 10 + s.width, _mouse.y + 20 + s.height};
    ctx.view.open_popup(_bubble, r, popup_kind::passive);
}

bool
basic_tooltip::click(context const& ctx, mouse_button btn)
{
    hide(ctx);
    return proxy_base::click(ctx, btn);
}

bool
basic_tooltip::cursor(context const& ctx, point p, cursor_tracking status)
{
    bool const handled = proxy_base::cursor(ctx, p, status);
    if (status == cursor_tracking::leaving || !ctx.bounds.includes(p))
        hide(ctx);
    else if (!_shown)
    {
        _mouse   = p;
        _since   = now(); // restarts while the mouse moves: shows once it rests
        _pending = !_bubble->text.empty();
        if (_pending) ctx.view.refresh_after(_delay);
    }
    return handled || true;
}
} // namespace pure
