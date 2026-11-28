// Custom elements written by a user of the library: only <pure/ui.hpp>.
//
// An element says how big it wants to be (limits), draws itself with the
// canvas it gets in its context, may handle input, and calls invalidate()
// when its state changes outside of an event.

#include <pure/ui.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <deque>
#include <functional>
#include <numbers>
#include <random>
#include <string>
#include <thread>

namespace colors
{
constexpr auto background = pure::rgba(28, 28, 32);
constexpr auto panel      = pure::rgba(44, 44, 50);
constexpr auto text       = pure::rgba(235, 235, 240);
constexpr auto dim        = pure::rgba(140, 140, 150);
constexpr auto accent     = pure::rgba(80, 140, 230);
constexpr auto on         = pure::rgba(90, 190, 110);
constexpr auto off        = pure::rgba(90, 90, 100);
constexpr auto warn       = pure::rgba(230, 90, 80);
} // namespace colors

// ---------------------------------------------------------------------------- toggle switch

class toggle_switch : public pure::element
{
public:
    std::function<void(bool)> on_change;

    bool value() const { return _value; }

    pure::view_limits limits(pure::basic_context const&) const override
    {
        return {{44, 24}, {44, 24}};
    }

    void draw(pure::context const& ctx) override
    {
        auto&       c = ctx.canvas;
        auto const& b = ctx.bounds;
        float const r = b.height() / 2;

        c.fill_color(_value ? colors::on : colors::off);
        c.fill_round_rect(b, r);
        if (_hover)
        {
            c.stroke_color(pure::rgba(255, 255, 255, 60));
            c.line_width(2);
            c.stroke_round_rect(b, r);
        }

        float const knob_x = _value ? b.right - r : b.left + r;
        c.fill_color(pure::rgba(0, 0, 0, 50)); // shadow
        c.fill_circle({knob_x, b.top + r + 1}, r - 3);
        c.fill_color(colors::text);
        c.fill_circle({knob_x, b.top + r}, r - 3);
    }

    bool wants_control() const override { return true; }

    bool click(pure::context const& ctx, pure::mouse_button btn) override
    {
        if (!btn.down && ctx.bounds.includes(btn.pos))
        {
            _value = !_value;
            refresh(ctx);
            if (on_change) on_change(_value);
        }
        return true;
    }

    bool cursor(pure::context const& ctx, pure::point, pure::cursor_tracking status) override
    {
        bool const hover = status != pure::cursor_tracking::leaving;
        if (hover != _hover)
        {
            _hover = hover;
            refresh(ctx);
        }
        return true;
    }

private:
    bool _value = true;
    bool _hover = false;
};

// ---------------------------------------------------------------------------- dial gauge

class dial : public pure::element
{
public:
    void set(float v) // 0..1
    {
        _value = std::clamp(v, 0.0f, 1.0f);
        _text  = pure::text_layout{std::to_string(int(_value * 100)) + "%", {.size = 13}};
        invalidate();
    }

    pure::view_limits limits(pure::basic_context const&) const override
    {
        return {{96, 96}, {96, 96}};
    }

    void draw(pure::context const& ctx) override
    {
        auto&       c = ctx.canvas;
        auto const& b = ctx.bounds;
        pure::point center{(b.left + b.right) / 2, (b.top + b.bottom) / 2};
        float const r = b.width() / 2 - 4;

        c.fill_color(colors::background);
        c.fill_circle(center, r);
        c.stroke_color(colors::dim);
        c.line_width(2);
        c.stroke_circle(center, r);

        // ticks over 270 degrees, from 7:30 to 4:30
        auto angle = [](float t) { return float(std::numbers::pi) * (0.75f + 1.5f * t); };
        for (int i = 0; i <= 10; ++i)
        {
            float const a     = angle(i / 10.0f);
            float const inner = i % 5 == 0 ? r - 12 : r - 8;
            c.line_width(i % 5 == 0 ? 2 : 1);
            c.line({center.x + std::cos(a) * inner, center.y + std::sin(a) * inner},
                   {center.x + std::cos(a) * (r - 3), center.y + std::sin(a) * (r - 3)});
        }

        float const a = angle(_value);
        c.stroke_color(_value > 0.8f ? colors::warn : colors::accent);
        c.line_width(3);
        c.line(center, {center.x + std::cos(a) * (r - 14), center.y + std::sin(a) * (r - 14)});
        c.fill_color(colors::text);
        c.fill_circle(center, 4);

        c.text_align(pure::canvas::center | pure::canvas::middle);
        c.fill_text(_text, {center.x, center.y + r * 0.55f});
    }

private:
    float             _value = 0;
    pure::text_layout _text{"0%", {.size = 13}};
};

// ---------------------------------------------------------------------------- sparkline

class sparkline : public pure::element
{
public:
    void push(float v) // 0..1
    {
        _values.push_back(v);
        if (_values.size() > 60) _values.pop_front();
        invalidate();
    }

    pure::view_limits limits(pure::basic_context const&) const override
    {
        return {{200, 60}, {pure::full_extent, 60}};
    }

    void draw(pure::context const& ctx) override
    {
        auto&       c = ctx.canvas;
        auto const& b = ctx.bounds;

        c.save();
        c.clip(b);
        c.fill_color(colors::background);
        c.fill_round_rect(b, 6);

        c.stroke_color(pure::rgba(255, 255, 255, 20)); // grid
        c.line_width(1);
        for (int i = 1; i < 4; ++i)
        {
            float const y = b.top + b.height() * i / 4;
            c.line({b.left + 6, y}, {b.right - 6, y});
        }

        if (_values.size() >= 2)
        {
            float const step = (b.width() - 16) / 59;
            auto        at   = [&](std::size_t i) {
                float const x = b.right - 8 - step * float(_values.size() - 1 - i);
                return pure::point{x, b.bottom - 8 - _values[i] * (b.height() - 16)};
            };
            c.stroke_color(colors::on);
            c.line_width(2);
            for (std::size_t i = 1; i < _values.size(); ++i)
                c.line(at(i - 1), at(i));
            c.fill_color(colors::on);
            c.fill_circle(at(_values.size() - 1), 3.5f);
        }
        c.restore();
    }

private:
    std::deque<float> _values;
};

// ---------------------------------------------------------------------------- shapes row

class shapes : public pure::element
{
public:
    pure::view_limits limits(pure::basic_context const&) const override
    {
        return {{320, 56}, {pure::full_extent, 56}};
    }

    void draw(pure::context const& ctx) override
    {
        auto& c = ctx.canvas;
        c.save();
        c.translate(ctx.bounds.top_left());

        c.fill_color(colors::accent);
        c.fill_ellipse({0, 8, 70, 48});
        c.stroke_color(colors::on);
        c.line_width(3);
        c.stroke_ellipse({84, 8, 154, 48});
        c.stroke_color(colors::warn);
        c.stroke_round_rect({168, 8, 228, 48}, 10);
        c.fill_color(colors::text);
        c.fill_circle({262, 28}, 20);

        c.stroke_color(colors::dim);
        for (int i = 0; i < 4; ++i)
        {
            c.line_width(1.0f + i * 2);
            float const x = 300.0f + i * 18;
            c.line({x, 46}, {x + 12, 10});
        }
        c.restore();
    }
};

// ---------------------------------------------------------------------------- app

auto
caption(char const* text)
{
    return pure::bottom_margin(8, pure::label(text, {.size = 13}, colors::dim));
}

int
main(int argc, char* argv[])
{
    pure::app    app{argc, argv, "widgets"};
    pure::window win{app, "Custom widgets", {640, 480}};

    auto toggle = pure::share(toggle_switch{});
    auto state  = pure::share(pure::label("live", {.size = 14}, colors::text));
    auto gauge  = pure::share(dial{});
    auto spark  = pure::share(sparkline{});

    bool live         = true;
    toggle->on_change = [&](bool v) {
        live = v;
        state->set_text(v ? "live" : "paused");
    };

    auto toggle_row = pure::htile(pure::hold(toggle),
                                  pure::left_margin(12, pure::align_middle(pure::hold(state))));

    auto content = pure::vtile(
        caption("toggle_switch (click it)"),
        pure::bottom_margin(20, pure::align_left(toggle_row)),
        caption("dial + sparkline, fed by a worker thread"),
        pure::bottom_margin(
            20,
            pure::htile(pure::hold(gauge),
                        pure::left_margin(20, pure::align_middle(pure::hold(spark))))),
        caption("shapes: ellipse, stroked ellipse, stroked round rect, circle, lines 1-7px"),
        shapes{});

    win.content(pure::layer(
        pure::box(colors::background),
        pure::margin({20, 20, 20, 20},
                     pure::layer(pure::box(colors::panel, 10),
                                 pure::margin({24, 20, 24, 20}, pure::align_top(content))))));

    // A pretend sensor: values from a worker thread, applied on the UI thread.
    std::jthread worker([&app, &live, gauge, spark](std::stop_token stop) {
        std::mt19937 rng{42};
        float        v = 0.5f;
        while (!stop.stop_requested())
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
            v = std::clamp(
                v + std::uniform_real_distribution<float>(-0.08f, 0.08f)(rng), 0.0f, 1.0f);
            app.post([&live, gauge, spark, v] {
                if (!live) return;
                gauge->set(v);
                spark->push(v);
            });
        }
    });

    return app.run();
}
