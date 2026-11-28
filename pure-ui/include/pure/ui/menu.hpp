#pragma once

#include <pure/ui/color.hpp>
#include <pure/ui/element.hpp>
#include <pure/ui/font.hpp>
#include <pure/ui/text_layout.hpp>

#include <functional>
#include <string>
#include <vector>

namespace pure
{
struct menu_item
{
    std::string           text;
    std::function<void()> action;
    std::string shortcut; // shown on the right, e.g. "Ctrl+C" (the key itself is up to you)
    bool        enabled = true;
    bool        checked = false;

    static menu_item separator() { return {}; } // an item without text
    bool             is_separator() const { return text.empty(); }
};

struct menu_style
{
    color background  = rgba(40, 40, 46);
    color border      = rgba(70, 70, 80);
    color highlight   = rgba(80, 140, 230);
    color text        = rgba(235, 235, 240);
    color dim         = rgba(140, 140, 150);
    float item_height = 26.0f;
    float font_size   = 13.0f;
};

// A popup menu: hover or arrow keys highlight, click or Enter runs the item's
// action (after the menu closed), Escape or a click outside closes it.
class PURE_API menu_element : public element
{
public:
    explicit menu_element(std::vector<menu_item> items, menu_style const& style = {});

    extent size() const; // what the menu needs

    view_limits limits(basic_context const& ctx) const override;
    void        draw(context const& ctx) override;
    bool        wants_control() const override { return true; }
    bool        click(context const& ctx, mouse_button btn) override;
    bool        cursor(context const& ctx, point p, cursor_tracking status) override;
    bool        key(context const& ctx, key_info k) override;

private:
    int  item_at(context const& ctx, point p) const;
    rect item_rect(context const& ctx, int i) const;
    void activate(context const& ctx, int i);
    void move(int dir);

    struct row
    {
        menu_item   item;
        text_layout label, shortcut;
    };
    std::vector<row> _rows;
    menu_style       _style;
    float            _label_width = 0, _shortcut_width = 0;
    int              _hot = -1;
};

// Opens a menu with its top-left corner at `at` (e.g. the mouse position of a
// right click, or below a button), kept inside the window.
PURE_API void open_menu(context const&         ctx,
                        std::vector<menu_item> items,
                        point                  at,
                        menu_style const&      style = {});
} // namespace pure
