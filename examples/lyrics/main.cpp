// A lyrics editor: multi-line text editing with line numbers, word wrap,
// Hangul input, undo, Ctrl+Enter to apply, and find / replace.
//
// Find / replace is application code (what matches, how, and what "replace
// all" covers is the app's call); the editor provides the pieces: select()
// (scrolls the match into view), replace() (undoable), edit groups (replace
// all = one undo step) and highlights.
//
// Only <pure/ui.hpp>.

#include <pure/ui.hpp>

#include <algorithm>
#include <string>
#include <utility>
#include <vector>

namespace colors
{
constexpr auto background = pure::rgba(24, 24, 28);
constexpr auto text       = pure::rgba(235, 235, 240);
constexpr auto dim        = pure::rgba(140, 140, 150);
constexpr auto button     = pure::rgba(60, 60, 70);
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

// ---------------------------------------------------------------------------- find / replace (app)

using range = std::pair<std::size_t, std::size_t>;

std::vector<range>
find_all(std::string const& text, std::string const& what)
{
    std::vector<range> out;
    if (what.empty()) return out;
    for (std::size_t i = text.find(what); i != std::string::npos;
         i             = text.find(what, i + what.size()))
        out.push_back({i, i + what.size()});
    return out;
}

auto
small_button(char const* text)
{
    return pure::share(pure::button(
        pure::layer(pure::box(colors::button, 6),
                    pure::align_center_middle(pure::label(text, {.size = 12}, colors::text))),
        6));
}

int
main(int argc, char* argv[])
{
    pure::app    app{argc, argv, "lyrics"};
    pure::window win{app, "Lyrics", {760, 600}};

    std::string const initial =
        "반짝반짝 작은 별 아름답게 비치네\n"
        "동쪽 하늘에서도 서쪽 하늘에서도\n"
        "반짝반짝 작은 별 아름답게 비치네\n"
        "\n"
        "Twinkle, twinkle, little star, how I wonder what you are! Up above the world so high, "
        "like a diamond in the sky.";

    auto editor = pure::share(pure::text_editor(initial, {.size = 16}));
    editor->set_placeholder("가사를 입력하세요");
    editor->min_rows          = 8;
    editor->show_line_numbers = true;

    auto info = pure::share(pure::label(stats(initial), {.size = 12}, colors::dim));
    auto applied =
        pure::share(pure::label("Ctrl+F: 찾기   Ctrl+Enter: 적용", {.size = 12}, colors::dim));

    // find bar
    auto find_box    = pure::share(pure::text_box({}, {.size = 13}));
    auto replace_box = pure::share(pure::text_box({}, {.size = 13}));
    auto matches_lb  = pure::share(pure::label("", {.size = 12}, colors::dim));
    auto next_btn    = small_button("다음");
    auto all_btn     = small_button("모두 바꾸기");
    find_box->set_placeholder("찾기");
    replace_box->set_placeholder("바꿀 내용");

    std::vector<range> matches;
    auto               update_matches = [&] { // whenever the text or the search changes
        matches = find_all(editor->get_text(), find_box->get_text());
        editor->set_highlights(matches);
        matches_lb->set_text(find_box->get_text().empty() ? std::string{}
                                                          : std::to_string(matches.size()) + "개");
    };
    auto find_next = [&] {
        if (matches.empty()) return;
        std::size_t const from = editor->selection_end();
        auto              it =
            std::find_if(matches.begin(), matches.end(), [&](range r) { return r.first >= from; });
        if (it == matches.end()) it = matches.begin(); // wrap around
        editor->select(it->first, it->second);         // and scrolled into view
        auto others = matches; // the current one shows as the selection instead
        others.erase(others.begin() + (it - matches.begin()));
        editor->set_highlights(std::move(others));
    };
    auto replace_all = [&] {
        if (matches.empty()) return;
        auto const targets = matches; // a copy: on_change recomputes matches
        editor->begin_edit_group();   // one undo step, one on_change
        // from the end, so the earlier offsets stay valid
        for (auto it = targets.rbegin(); it != targets.rend(); ++it)
            editor->replace(it->first, it->second, replace_box->get_text());
        editor->end_edit_group();
    };

    editor->on_change = [&](std::string const& t) {
        info->set_text(stats(t));
        update_matches();
    };
    editor->on_submit   = [&](std::string const& t) { applied->set_text("적용됨: " + stats(t)); };
    find_box->on_change = [&](std::string const&) { update_matches(); };
    find_box->on_enter  = [&](std::string const&) { find_next(); };
    next_btn->on_click  = find_next;
    all_btn->on_click   = replace_all;

    auto find_bar =
        pure::vsize(32,
                    pure::htile(pure::hsize(180, pure::hold(find_box)),
                                pure::left_margin(
                                    8, pure::hsize(56, pure::align_middle(pure::hold(matches_lb)))),
                                pure::hsize(56, pure::hold(next_btn)),
                                pure::left_margin(16, pure::hsize(180, pure::hold(replace_box))),
                                pure::left_margin(8, pure::hsize(96, pure::hold(all_btn)))));

    auto body = pure::vtile(
        pure::label("가사", pure::font_descr{}.sized(15).bold(), colors::text),
        pure::top_margin(10, find_bar),
        pure::top_margin(10, pure::hold(editor)),
        pure::top_margin(
            8,
            pure::vsize(18,
                        pure::htile(pure::hold(info), pure::align_right(pure::hold(applied))))));
    win.content(pure::layer(pure::box(colors::background), pure::margin({20, 20, 20, 20}, body)));

    // Ctrl+F: to the find box (its text selected, to type over); Escape: back
    win.on_key([&](pure::key_info const& k) {
        if (k.action == pure::key_action::release) return false;
        if (k.key == pure::key_code('F') && (k.modifiers & pure::mod_control))
        {
            win.focus(*find_box);
            find_box->select_all();
            return true;
        }
        if (k.key == pure::key_code::escape) return win.focus(*editor);
        return false;
    });
    win.focus(*editor); // start typing right away
    return app.run();
}
