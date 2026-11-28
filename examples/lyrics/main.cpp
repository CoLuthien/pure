// A lyrics editor: multi-line text editing with word wrap, Hangul input,
// undo, and Ctrl+Enter to apply.
//
// Only <pure/ui.hpp>.

#include <pure/ui.hpp>

#include <string>

namespace colors
{
constexpr auto background = pure::rgba(24, 24, 28);
constexpr auto text       = pure::rgba(235, 235, 240);
constexpr auto dim        = pure::rgba(140, 140, 150);
} // namespace colors

// syllables = non-space characters (Hangul syllables are one each)
std::string
stats(std::string const& t)
{
    int lines = 1, chars = 0;
    for (std::size_t i = 0; i < t.size(); ++i)
    {
        unsigned char const c = static_cast<unsigned char>(t[i]);
        if (c == '\n')
            ++lines;
        else if ((c & 0xC0) != 0x80 && c != ' ')
            ++chars;
    }
    return std::to_string(lines) + "줄, " + std::to_string(chars) + "글자";
}

int
main(int argc, char* argv[])
{
    pure::app    app{argc, argv, "lyrics"};
    pure::window win{app, "Lyrics", {720, 560}};

    std::string const initial =
        "반짝반짝 작은 별 아름답게 비치네\n"
        "동쪽 하늘에서도 서쪽 하늘에서도\n"
        "반짝반짝 작은 별 아름답게 비치네\n"
        "\n"
        "Twinkle, twinkle, little star, how I wonder what you are! Up above the world so high, "
        "like a diamond in the sky.";

    auto editor = pure::share(pure::text_editor(initial, {.size = 16}));
    editor->set_placeholder("가사를 입력하세요");
    editor->min_rows = 8;

    auto info         = pure::share(pure::label(stats(initial), {.size = 12}, colors::dim));
    auto applied      = pure::share(pure::label("Ctrl+Enter: 적용", {.size = 12}, colors::dim));
    editor->on_change = [&](std::string const& t) { info->set_text(stats(t)); };
    editor->on_submit = [&](std::string const& t) { applied->set_text("적용됨: " + stats(t)); };

    auto body = pure::vtile(
        pure::label("가사", pure::font_descr{}.sized(15).bold(), colors::text),
        pure::top_margin(10, pure::hold(editor)),
        pure::top_margin(
            8,
            pure::vsize(18,
                        pure::htile(pure::hold(info), pure::align_right(pure::hold(applied))))));
    win.content(pure::layer(pure::box(colors::background), pure::margin({20, 20, 20, 20}, body)));
    return app.run();
}
