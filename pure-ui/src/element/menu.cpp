// Uses only the public API (the same a user's own element would).

#include <pure/ui/canvas.hpp>
#include <pure/ui/menu.hpp>

#include <algorithm>

namespace pure
{
namespace
{
constexpr float pad_y       = 4.0f;
constexpr float pad_x       = 10.0f;
constexpr float check_w     = 18.0f; // room for a check mark
constexpr float gap         = 28.0f; // label to shortcut
constexpr float separator_h = 9.0f;
} // namespace

menu_element::menu_element(std::vector<menu_item> items, menu_style const& style) : _style{style}
{
    font_descr const f = font_descr{}.sized(style.font_size);
    for (auto& it : items)
    {
        row r{std::move(it), {}, {}};
        if (!r.item.is_separator())
        {
            r.label         = text_layout{r.item.text, f};
            r.shortcut      = text_layout{r.item.shortcut, f};
            _label_width    = std::max(_label_width, r.label.width());
            _shortcut_width = std::max(_shortcut_width, r.shortcut.width());
        }
        _rows.push_back(std::move(r));
    }
}

extent
menu_element::size() const
{
    float h = 2 * pad_y;
    for (auto const& r : _rows)
        h += r.item.is_separator() ? separator_h : _style.item_height;
    float const w =
        pad_x * 2 + check_w + _label_width + (_shortcut_width > 0 ? gap + _shortcut_width : 0);
    return {std::max(w, 120.0f), h};
}

view_limits
menu_element::limits(basic_context const&) const
{
    auto const s = size();
    return {{s.width, s.height}, {s.width, s.height}};
}

rect
menu_element::item_rect(context const& ctx, int i) const
{
    float y = ctx.bounds.top + pad_y;
    for (int k = 0; k < i; ++k)
        y += _rows[std::size_t(k)].item.is_separator() ? separator_h : _style.item_height;
    float const h = _rows[std::size_t(i)].item.is_separator() ? separator_h : _style.item_height;
    return {ctx.bounds.left + 4, y, ctx.bounds.right - 4, y + h};
}

int
menu_element::item_at(context const& ctx, point p) const
{
    for (int i = 0; i < int(_rows.size()); ++i)
    {
        auto const& it = _rows[std::size_t(i)].item;
        if (item_rect(ctx, i).includes(p)) return it.is_separator() || !it.enabled ? -1 : i;
    }
    return -1;
}

void
menu_element::draw(context const& ctx)
{
    auto&       c = ctx.canvas;
    auto const& b = ctx.bounds;
    c.save();
    c.fill_color(rgba(0, 0, 0, 60)); // shadow
    c.fill_round_rect(b.move({0, 3}), 8);
    c.fill_color(_style.background);
    c.fill_round_rect(b, 6);
    c.stroke_color(_style.border);
    c.line_width(1);
    c.stroke_round_rect({b.left + 0.5f, b.top + 0.5f, b.right - 0.5f, b.bottom - 0.5f}, 5.5f);

    c.text_align(canvas::left | canvas::middle);
    for (int i = 0; i < int(_rows.size()); ++i)
    {
        auto const& r  = _rows[std::size_t(i)];
        rect const  ir = item_rect(ctx, i);
        float const cy = (ir.top + ir.bottom) / 2;
        if (r.item.is_separator())
        {
            c.fill_color(_style.border);
            c.fill_rect({ir.left + 6, cy, ir.right - 6, cy + 1});
            continue;
        }
        bool const hot = i == _hot;
        if (hot)
        {
            c.fill_color(_style.highlight);
            c.fill_round_rect(ir, 4);
        }
        color const tc = !r.item.enabled ? _style.dim : _style.text;
        if (r.item.checked)
        {
            c.stroke_color(tc);
            c.line_width(1.6f);
            c.line_cap(line_cap::round);
            float const x = ir.left + pad_x - 4;
            c.line({x, cy}, {x + 3.5f, cy + 3.5f});
            c.line({x + 3.5f, cy + 3.5f}, {x + 10, cy - 4});
        }
        c.fill_color(tc);
        c.fill_text(r.label, {ir.left + pad_x - 4 + check_w, cy});
        if (!r.shortcut.empty())
        {
            c.fill_color(hot ? _style.text : _style.dim);
            c.fill_text(r.shortcut, {ir.right - pad_x + 4 - r.shortcut.width(), cy});
        }
    }
    c.restore();
}

void
menu_element::activate(context const& ctx, int i)
{
    if (i < 0) return;
    auto action = _rows[std::size_t(i)].item.action; // copy: closing may destroy this menu
    ctx.view.close_popup(*this);
    if (action) action();
}

bool
menu_element::click(context const& ctx, mouse_button btn)
{
    if (!btn.down && btn.kind != mouse_button_kind::middle) activate(ctx, item_at(ctx, btn.pos));
    return true;
}

bool
menu_element::cursor(context const& ctx, point p, cursor_tracking status)
{
    int const hot = status == cursor_tracking::leaving ? -1 : item_at(ctx, p);
    if (hot != _hot)
    {
        _hot = hot;
        refresh(ctx);
    }
    return true;
}

void
menu_element::move(int dir)
{
    int const n = int(_rows.size());
    for (int k = 1; k <= n; ++k)
    {
        int const i = ((_hot < 0 ? (dir > 0 ? -1 : 0) : _hot) + dir * k + n * 2) % n;
        if (!_rows[std::size_t(i)].item.is_separator() && _rows[std::size_t(i)].item.enabled)
        {
            _hot = i;
            return;
        }
    }
}

bool
menu_element::key(context const& ctx, key_info k)
{
    if (k.action == key_action::release) return true;
    switch (k.key)
    {
    case key_code::down:
        move(1);
        break;
    case key_code::up:
        move(-1);
        break;
    case key_code::enter:
    case key_code::space:
        activate(ctx, _hot);
        return true;
    default:
        return k.key != key_code::escape; // Escape: the window closes the menu
    }
    refresh(ctx);
    return true;
}

void
open_menu(context const& ctx, std::vector<menu_item> items, point at, menu_style const& style)
{
    auto       m = std::make_shared<menu_element>(std::move(items), style);
    auto const s = m->size();
    ctx.view.open_popup(m, {at.x, at.y, at.x + s.width, at.y + s.height}, popup_kind::menu);
}
} // namespace pure
