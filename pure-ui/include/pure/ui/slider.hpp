#pragma once

#include <pure/ui/color.hpp>
#include <pure/ui/element.hpp>

#include <functional>

namespace pure
{
struct value_style
{
    color track = rgba(60, 60, 70);
    color fill  = rgba(80, 140, 230);
    color thumb = rgba(235, 235, 240);
    color focus = rgba(80, 140, 230, 110); // focus ring
};

// Common behavior of controls that edit one value in [0, 1] (map it to your
// parameter's range yourself):
//
//  - drag (Shift: 10x finer), wheel (Shift: finer), double-click: default
//  - when focused: arrows (step), Page Up/Down (10 steps), Home / End
//  - steps > 1: the value snaps to steps positions (e.g. a switch, a choice)
//  - on_begin_edit / on_end_edit bracket a gesture (one undo step, or an
//    automation touch); on_change reports each new value in between
//
// value(v) sets it from the program: no callbacks, redraws.
class PURE_API value_control : public element
{
public:
    explicit value_control(float value = 0.0f, value_style const& style = {});

    std::function<void(float)> on_change;
    std::function<void()>      on_begin_edit;
    std::function<void()>      on_end_edit;

    float default_value = 0.0f;
    int   steps         = 0;     // 0: continuous
    float step          = 0.01f; // keys and wheel notches

    float get_value() const { return _value; }
    void  value(float v);

    bool is_hovering() const { return _hovering; }
    bool is_dragging() const { return _dragging; }
    bool is_focused() const { return _focused; }

    // element
    bool wants_control() const override { return true; }
    bool wants_focus() const override { return true; }
    void begin_focus(context const& ctx) override;
    void end_focus(context const& ctx) override;
    bool click(context const& ctx, mouse_button btn) override;
    void drag(context const& ctx, mouse_button btn) override;
    bool scroll(context const& ctx, point dir, point p) override;
    bool key(context const& ctx, key_info k) override;
    bool cursor(context const& ctx, point p, cursor_tracking status) override;

protected:
    // Mouse mapping of a derived control: the value for a press at p (or
    // NaN to keep it: relative dragging), and the value change per logical
    // unit of mouse movement along x and y.
    virtual float press_value(context const& ctx, point p) const = 0;
    virtual point drag_rate(context const& ctx) const            = 0;

    // A user edit: quantized, clamped, reported if it changed.
    void edit(context const& ctx, float v);
    void gesture(context const& ctx, float v); // begin + edit + end (keys, wheel, reset)

    value_style _style;

private:
    float quantize(float v) const;

    float _value;
    float _drag_value = 0; // unclamped while dragging, so going past an end and back works
    point _last;
    bool  _hovering = false, _dragging = false, _focused = false;
};

// A horizontal or vertical slider.
class PURE_API slider_element : public value_control
{
public:
    explicit slider_element(float              value    = 0.0f,
                            bool               vertical = false,
                            value_style const& style    = {})
        : value_control{value, style}, _vertical{vertical}
    {
    }

    view_limits limits(basic_context const& ctx) const override;
    void        draw(context const& ctx) override;

protected:
    float press_value(context const& ctx, point p) const override;
    point drag_rate(context const& ctx) const override;

private:
    rect track(rect const& b) const; // where the thumb's center travels
    bool _vertical;
};

// A rotary knob: drag up / right to turn it up. bipolar: the arc grows from
// the middle (pan, pitch offset).
class PURE_API knob_element : public value_control
{
public:
    explicit knob_element(float value = 0.0f, bool bipolar = false, value_style const& style = {})
        : value_control{value, style}, _bipolar{bipolar}
    {
        if (bipolar) default_value = 0.5f;
    }

    float travel = 200.0f; // logical units of drag for the full range

    view_limits limits(basic_context const& ctx) const override;
    void        draw(context const& ctx) override;

protected:
    float press_value(context const& ctx, point p) const override;
    point drag_rate(context const& ctx) const override;

private:
    bool _bipolar;
};

inline slider_element
slider(float value = 0.0f, value_style const& style = {})
{
    return slider_element{value, false, style};
}

inline slider_element
vslider(float value = 0.0f, value_style const& style = {})
{
    return slider_element{value, true, style};
}

inline knob_element
knob(float value = 0.0f, bool bipolar = false, value_style const& style = {})
{
    return knob_element{value, bipolar, style};
}
} // namespace pure
