#include <pure/ui.hpp>

#include <array>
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
    b->on_click = [text]() {
        std::printf("%s clicked\n", text);
        std::fflush(stdout);
    };
    return b;
}

// A small numbered chip that removes itself from `list` when clicked.
pure::element_ptr
make_chip(pure::composite_base& list, int n)
{
    auto const chip_colors = std::array{colors::red, colors::green, colors::blue};
    auto       body        = pure::layer(
        pure::box(chip_colors[static_cast<std::size_t>(n) % chip_colors.size()], 6),
        pure::align_center_middle(pure::label(std::to_string(n), {.size = 14}, colors::text)));
    auto btn = pure::share(pure::button(std::move(body), 6));

    auto chip =
        pure::share(pure::right_margin(6, pure::hsize(40, pure::vsize(32, pure::hold(btn)))));
    btn->on_click = [&list, self = chip.get()]() { list.remove(*self); };
    return chip;
}

int
main(int argc, char* argv[])
{
    pure::app    app{argc, argv, "hello"};
    pure::window win{app, "Hello, pure", {640, 480}};

    // Grows and shrinks at run time.
    auto chips = pure::share(pure::htile());
    int  next  = 1;

    auto add      = make_button(colors::green, "추가 (+)");
    add->on_click = [&]() { chips->add(make_chip(*chips, next++)); };

    auto remove      = make_button(colors::red, "삭제 (−)");
    remove->on_click = [&]() {
        if (!chips->empty()) chips->remove_at(chips->size() - 1);
    };

    auto buttons = pure::vsize(48,
                               pure::htile(pure::right_margin(10, pure::hold(add)),
                                           pure::right_margin(10, pure::hold(remove)),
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

    auto panel_body = pure::vtile(text,
                                  pure::top_margin(24, pure::align_center(pure::hold(status))),
                                  pure::top_margin(16, pure::align_center(pure::hold(chips))));

    auto panel = pure::top_margin(
        20, pure::layer(pure::box(colors::panel, 8), pure::align_center_middle(panel_body)));

    // Text input (Hangul via the IME); Enter adds the text as a chip label.
    auto lyrics = pure::share(pure::text_box({}, {.size = 15}));
    auto echo   = pure::share(pure::label("입력: ", {.size = 13}, colors::dim_text));
    lyrics->set_placeholder("가사를 입력하세요 (Enter: 출력)");
    lyrics->on_change = [&](std::string const& t) { echo->set_text("입력: " + t); };
    lyrics->on_enter  = [&](std::string const& t) {
        std::printf("enter: %s\n", t.c_str());
        std::fflush(stdout);
    };

    auto input = pure::top_margin(
        16,
        pure::htile(pure::hold(lyrics),
                    pure::left_margin(12, pure::hsize(220, pure::align_middle(pure::hold(echo))))));

    win.content(pure::layer(pure::box(colors::background),
                            pure::margin({20, 20, 20, 20}, pure::vtile(buttons, input, panel))));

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
