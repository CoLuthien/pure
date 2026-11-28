#include <pure/ui.hpp>

#include <cstdio>

// Everything here is in logical units (1 = 1/96 inch); pure scales it to the
// monitor's DPI. Try: set PURE_SCALE_FACTOR=2 before running.

namespace colors
{
constexpr auto background = pure::rgba(35, 35, 37);
constexpr auto panel      = pure::rgba(50, 50, 54);
constexpr auto red        = pure::rgba(230, 90, 80);
constexpr auto green      = pure::rgba(90, 190, 110);
constexpr auto blue       = pure::rgba(80, 140, 230);
} // namespace colors

auto
make_button(pure::color c, char const* name)
{
    auto b      = pure::share(pure::button(pure::box(c, 8), 8));
    b->on_click = [name](bool) {
        std::printf("%s clicked\n", name);
        std::fflush(stdout);
    };
    return b;
}

int
main(int argc, char* argv[])
{
    pure::app    app{argc, argv, "hello"};
    pure::window win{app, "Hello, pure", {640, 480}};

    // 3 buttons in a row (fixed height, equal widths with 10 gaps), and a panel
    // taking the rest of the space below.
    auto buttons = pure::vsize(
        48,
        pure::htile(pure::right_margin(10, pure::hold(make_button(colors::red, "red"))),
                    pure::right_margin(10, pure::hold(make_button(colors::green, "green"))),
                    make_button(colors::blue, "blue")));

    auto panel =
        pure::top_margin(20,
                         pure::layer(pure::box(colors::panel, 8),
                                     pure::align_center_middle(pure::fixed_size(
                                         {120, 120}, pure::box(colors::blue.opacity(0.5f), 60)))));

    win.content(pure::layer(pure::box(colors::background),
                            pure::margin({20, 20, 20, 20}, pure::vtile(buttons, panel))));

    return app.run();
}
