// Custom elements written by a user of the library: only <pure/ui.hpp>.
//
// An element says how big it wants to be (limits), draws itself with the
// canvas it gets in its context, may handle input (pure::control does the
// hover / press / click bookkeeping), and calls invalidate() when its state
// changes outside of an event.

#include <pure/ui.hpp>

#include <algorithm>
#include <atomic>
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

constexpr float pi = std::numbers::pi_v<float>;

// ---------------------------------------------------------------------------- toggle switch

// pure::control tracks hover / press and calls clicked() on a real click.
class toggle_switch : public pure::control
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
        if (is_hovering())
        {
            c.stroke_color(pure::rgba(255, 255, 255, 60));
            c.line_width(2);
            c.stroke_round_rect(b, r);
        }

        // The knob slides: advance by the frame's time and ask for another
        // frame until it arrives (element animation, at the display's rate).
        float const target = _value ? 1.0f : 0.0f;
        float const step   = float(pure::current_frame().delta) / 0.15f; // 150 ms end to end
        _pos = _pos < target ? std::min(_pos + step, target) : std::max(_pos - step, target);
        if (_pos != target) request_frame();

        float const knob_x = b.left + r + (b.width() - 2 * r) * _pos;
        float const knob_r = is_pressed() ? r - 2 : r - 3;
        c.fill_color(pure::rgba(0, 0, 0, 50)); // shadow
        c.fill_circle({knob_x, b.top + r + 1}, knob_r);
        c.fill_color(colors::text);
        c.fill_circle({knob_x, b.top + r}, knob_r);
    }

protected:
    void clicked(pure::context const& ctx) override
    {
        _value = !_value;
        request_frame(); // start sliding
        if (on_change) on_change(_value);
    }

private:
    bool  _value = true;
    float _pos   = 1.0f; // knob position, 0 (off) .. 1 (on)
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
        return {{104, 104}, {104, 104}};
    }

    void draw(pure::context const& ctx) override
    {
        auto&       c = ctx.canvas;
        auto const& b = ctx.bounds;
        pure::point center{(b.left + b.right) / 2, (b.top + b.bottom) / 2};
        float const r = b.width() / 2 - 12;

        // 270 degrees, from 7:30 to 4:30
        auto angle = [](float t) { return pi * (0.75f + 1.5f * t); };

        // progress ring: track + value, round caps
        c.line_cap(pure::line_cap::round);
        c.line_width(6);
        c.stroke_color(pure::rgba(255, 255, 255, 25));
        c.stroke_arc(center, r + 6, angle(0), angle(1));
        c.stroke_color(_value > 0.8f ? colors::warn : colors::accent);
        if (_value > 0.005f) c.stroke_arc(center, r + 6, angle(0), angle(_value));

        c.fill_color(colors::background);
        c.fill_circle(center, r - 2);

        c.line_cap(pure::line_cap::butt);
        c.stroke_color(colors::dim);
        for (int i = 0; i <= 10; ++i)
        {
            float const a     = angle(i / 10.0f);
            float const inner = i % 5 == 0 ? r - 12 : r - 8;
            c.line_width(i % 5 == 0 ? 2 : 1);
            c.line({center.x + std::cos(a) * inner, center.y + std::sin(a) * inner},
                   {center.x + std::cos(a) * (r - 4), center.y + std::sin(a) * (r - 4)});
        }

        float const a = angle(_value);
        c.line_cap(pure::line_cap::round);
        c.stroke_color(colors::text);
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
        return {{200, 64}, {pure::full_extent, 64}};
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

            pure::path line;
            for (std::size_t i = 0; i < _values.size(); ++i)
                line.line_to(at(i));

            pure::path area = line; // the same polyline, closed down to the bottom
            area.line_to({at(_values.size() - 1).x, b.bottom});
            area.line_to({at(0).x, b.bottom});
            area.close();

            c.fill_color(pure::rgba(90, 190, 110, 50));
            c.fill(area);
            c.stroke_color(colors::on);
            c.line_width(2);
            c.line_join(pure::line_join::round);
            c.stroke(line);
            c.fill_color(colors::on);
            c.fill_circle(at(_values.size() - 1), 3.5f);
        }
        c.restore();
    }

private:
    std::deque<float> _values;
};

// ---------------------------------------------------------------------------- shapes

pure::path
star(pure::point c, float outer, float inner, int points = 5)
{
    pure::path p;
    for (int i = 0; i < points * 2; ++i)
    {
        float const a = -pi / 2 + pi * float(i) / float(points);
        float const r = i % 2 ? inner : outer;
        p.line_to({c.x + r * std::cos(a), c.y + r * std::sin(a)});
    }
    return p.close();
}

pure::path
pentagram(pure::point c, float r) // self-intersecting: fill rules differ in the middle
{
    pure::path p;
    for (int i = 0; i < 5; ++i)
    {
        float const a = -pi / 2 + 4 * pi * float(i) / 5;
        p.line_to({c.x + r * std::cos(a), c.y + r * std::sin(a)});
    }
    return p.close();
}

class shapes : public pure::element
{
public:
    pure::view_limits limits(pure::basic_context const&) const override
    {
        return {{560, 64}, {pure::full_extent, 64}};
    }

    void draw(pure::context const& ctx) override
    {
        auto& c = ctx.canvas;
        c.save();
        c.translate(ctx.bounds.top_left());

        // star (nonzero), pentagram nonzero vs even-odd
        c.fill_color(colors::accent);
        c.fill(star({28, 30}, 26, 11));
        c.fill_color(colors::on);
        c.fill(pentagram({90, 32}, 27));
        c.fill_rule(pure::fill_rule::even_odd);
        c.fill(pentagram({150, 32}, 27));
        c.fill_rule(pure::fill_rule::nonzero);

        // a curvy outline: quadratic + cubic, stroked with round joins
        pure::path wave;
        wave.move_to({190, 40})
            .quad_to({205, 0}, {220, 30})
            .cubic_to({230, 60}, {245, 0}, {262, 22});
        c.stroke_color(colors::text);
        c.line_width(3);
        c.line_join(pure::line_join::round);
        c.line_cap(pure::line_cap::round);
        c.stroke(wave);

        // joins: miter, round, bevel on the same zigzag
        pure::line_join const joins[] = {
            pure::line_join::miter, pure::line_join::round, pure::line_join::bevel};
        c.line_cap(pure::line_cap::butt);
        c.line_width(7);
        c.stroke_color(colors::warn);
        for (int i = 0; i < 3; ++i)
        {
            float const x = 286.0f + i * 48;
            pure::path  z;
            z.move_to({x, 48}).line_to({x + 14, 12}).line_to({x + 28, 48});
            c.line_join(joins[i]);
            c.stroke(z);
        }

        // caps on arcs: butt, round, square
        pure::line_cap const caps[] = {
            pure::line_cap::butt, pure::line_cap::round, pure::line_cap::square};
        c.stroke_color(colors::accent);
        c.line_width(8);
        for (int i = 0; i < 3; ++i)
        {
            c.line_cap(caps[i]);
            c.stroke_arc({450.0f + i * 44, 32}, 16, -pi * 0.9f, -pi * 0.1f);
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
    pure::window win{app, "Custom widgets", {680, 500}};

    auto toggle = pure::share(toggle_switch{});
    auto state  = pure::share(pure::label("live", {.size = 14}, colors::text));
    auto gauge  = pure::share(dial{});
    auto spark  = pure::share(sparkline{});

    bool live         = true;
    toggle->on_change = [&](bool v) {
        live = v;
        state->set_text(v ? "live" : "paused");
        if (v) win.animate(); // on_frame went idle while paused: wake it
    };

    auto toggle_row = pure::htile(pure::hold(toggle),
                                  pure::left_margin(12, pure::align_middle(pure::hold(state))));

    auto content = pure::vtile(
        caption("toggle_switch: a pure::control (click it)"),
        pure::bottom_margin(20, pure::align_left(toggle_row)),
        caption("dial (stroke_arc) + sparkline (paths): engine data pulled every display frame"),
        pure::bottom_margin(
            20,
            pure::htile(pure::hold(gauge),
                        pure::left_margin(20, pure::align_middle(pure::hold(spark))))),
        caption("paths: star, pentagram nonzero / even-odd, curves; joins; arc caps"),
        shapes{});

    win.content(pure::layer(
        pure::box(colors::background),
        pure::margin({20, 20, 20, 20},
                     pure::layer(pure::box(colors::panel, 10),
                                 pure::margin({24, 20, 24, 20}, pure::align_top(content))))));

    // A pretend engine thread: produces a value much faster than the display
    // refreshes. It only publishes the latest value; the UI pulls it once per
    // display frame (on_frame), so the UI runs at vsync whatever the engine's
    // rate, and nothing is posted per sample.
    std::atomic<float> latest{0.5f};
    std::jthread       engine([&latest](std::stop_token stop) {
        std::mt19937 rng{42};
        float        v = 0.5f;
        while (!stop.stop_requested())
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
            v = std::clamp(
                v + std::uniform_real_distribution<float>(-0.01f, 0.01f)(rng), 0.0f, 1.0f);
            latest.store(v, std::memory_order_relaxed);
        }
    });

    win.on_frame([&](pure::frame_info const&) {
        if (!live) return false; // paused: stop the frames (idle, no CPU)
        float const v = latest.load(std::memory_order_relaxed);
        gauge->set(v);
        spark->push(v);
        return true;
    });

    return app.run();
}
