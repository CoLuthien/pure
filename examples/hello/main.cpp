#include <pure/ui.hpp>

#include <chrono>
#include <cstdio>
#include <string>
#include <thread>

// Everything here is in logical units (1 = 1/96 inch); pure scales it to the
// monitor's DPI. Try: set PURE_SCALE_FACTOR=2 before running.

namespace colors
{
constexpr auto background = pure::rgba(35, 35, 37);
constexpr auto panel      = pure::rgba(50, 50, 54);
constexpr auto text       = pure::rgba(235, 235, 240);
constexpr auto dim_text   = pure::rgba(160, 160, 168);
constexpr auto red        = pure::rgba(230, 90, 80);
constexpr auto green      = pure::rgba(90, 190, 110);
constexpr auto blue       = pure::rgba(80, 140, 230);
} // namespace colors

auto
make_button(pure::color c, char const* text)
{
    auto const font = pure::font_descr{}.sized(16).weighted(pure::font_weight::semibold);
    auto       body = pure::layer(pure::box(c, 8),
                                  pure::align_center_middle(pure::label(text, font, colors::text)));

    auto b      = pure::share(pure::button(std::move(body), 8));
    b->on_click = [text](bool) {
        std::printf("%s clicked\n", text);
        std::fflush(stdout);
    };
    return b;
}

int
main(int argc, char* argv[])
{
    pure::app    app{argc, argv, "hello"};
    pure::window win{app, "Hello, pure", {640, 480}};

    auto buttons = pure::vsize(
        48,
        pure::htile(pure::right_margin(10, pure::hold(make_button(colors::red, "Red"))),
                    pure::right_margin(10, pure::hold(make_button(colors::green, "Green"))),
                    make_button(colors::blue, "파랑")));

    auto text = pure::vtile(
        pure::align_center(
            pure::label("Hello, pure", pure::font_descr{}.sized(36).bold(), colors::text)),
        pure::top_margin(6,
                         pure::align_center(pure::label("Vulkan 텍스트 렌더링: HarfBuzz + FreeType",
                                                        {.size = 18},
                                                        colors::text))),
        pure::top_margin(18,
                         pure::align_center(
                             pure::label("The quick brown fox jumps over the lazy dog. 0123456789",
                                         {.size = 12},
                                         colors::dim_text))),
        pure::top_margin(4,
                         pure::align_center(pure::label("다람쥐 헌 쳇바퀴에 타고파. Italic",
                                                        pure::font_descr{}.sized(12).italic(),
                                                        colors::dim_text))));

    // Updated from a worker thread: the label redraws itself once posted.
    auto status = pure::share(pure::label("worker: starting", {.size = 14}, colors::green));

    auto panel_body =
        pure::vtile(text, pure::top_margin(24, pure::align_center(pure::hold(status))));

    auto panel = pure::top_margin(
        20, pure::layer(pure::box(colors::panel, 8), pure::align_center_middle(panel_body)));

    win.content(pure::layer(pure::box(colors::background),
                            pure::margin({20, 20, 20, 20}, pure::vtile(buttons, panel))));

    // Declared after app/win, so it stops (and joins) before they go away.
    std::jthread worker([&app, status](std::stop_token stop) {
        for (int tick = 1; !stop.stop_requested(); ++tick)
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(500));
            std::string msg = "worker: tick " + std::to_string(tick);
            for (int i = 0; i < tick % 4; ++i)
                msg += " ●";
            app.post([status, msg] { status->set_text(msg); });
        }
    });

    return app.run();
}
