#include "test.hpp"

#include <pure/gfx/canvas_recorder.hpp>
#include <pure/ui.hpp>

#include <cmath>
#include <string>

namespace
{
struct editor_view : pure::view
{
    using pure::view::refresh;
    void refresh() override {}
};

pure::key_info
key(pure::key_code k, int mods = 0)
{
    return {k, pure::key_action::press, mods};
}

pure::mouse_button
mouse(bool down, float x, float y, int clicks = 1)
{
    pure::mouse_button b;
    b.down       = down;
    b.pos        = {x, y};
    b.num_clicks = clicks;
    return b;
}
} // namespace

void
text_editor_tests()
{
    using namespace pure;
    editor_view          v;
    gfx::canvas_recorder rec;

    auto       ed = share(text_editor());
    rect const b{0, 0, 300, 200};
    context    ctx{v, rec.get_canvas(), ed.get(), b};
    auto       type = [&](std::u32string const& s) {
        for (char32_t ch : s)
            if (ch == U'\n')
                ed->key(ctx, key(key_code::enter));
            else
                ed->text(ctx, {ch, 0});
    };
    auto shown = [&] {
        rec.clear();
        ed->draw(ctx);
    };

    // paragraphs and Enter
    type(U"첫 줄\n둘째 줄");
    shown();
    PURE_CHECK(ed->get_text() == "첫 줄\n둘째 줄" && ed->line_count() == 2);

    // Up / Down keep the column; Home / End
    ed->key(ctx, key(key_code::up));
    PURE_CHECK(ed->caret() > 0 && ed->caret() <= std::string("첫 줄").size());
    ed->key(ctx, key(key_code::end));
    PURE_CHECK(ed->caret() == std::string("첫 줄").size());
    ed->key(ctx, key(key_code::home));
    PURE_CHECK(ed->caret() == 0);
    ed->key(ctx, key(key_code::up)); // past the top: the start
    PURE_CHECK(ed->caret() == 0);
    ed->key(ctx, key(key_code::end, mod_control));
    PURE_CHECK(ed->caret() == ed->get_text().size());

    // word wrap at spaces, to the width
    ed->select_all();
    type(U"one two three four five six seven eight nine ten eleven twelve thirteen fourteen "
         U"fifteen sixteen seventeen eighteen nineteen twenty twenty-one twenty-two");
    shown();
    std::size_t const wrapped = ed->line_count();
    PURE_CHECK(wrapped >= 3);
    ed->word_wrap = false;
    shown();
    PURE_CHECK(ed->line_count() == 1);
    ed->word_wrap = true;
    shown();
    PURE_CHECK(ed->line_count() == wrapped);

    // End on a wrapped line stays on it (before the break), typing goes there
    ed->key(ctx, key(key_code::home, mod_control));
    ed->key(ctx, key(key_code::end));
    std::size_t const first_end = ed->caret();
    PURE_CHECK(first_end > 0 && first_end < ed->get_text().size());
    PURE_CHECK(ed->get_text()[first_end - 1] == ' '); // the break is after a space
    ed->key(ctx, key(key_code::down));
    PURE_CHECK(ed->caret() > first_end);

    // a word longer than a line breaks anywhere
    ed->select_all();
    type(std::u32string(120, U'가'));
    shown();
    PURE_CHECK(ed->line_count() >= 3);

    // clicks: a position on the second line; triple click: the paragraph
    ed->select_all();
    type(U"abc\ndef ghi\njkl");
    shown();
    ed->click(ctx, mouse(true, 300, 8 + 18 + 9)); // right of the second line
    ed->click(ctx, mouse(false, 300, 35));
    PURE_CHECK(ed->caret() == std::string("abc\ndef ghi").size());
    ed->click(ctx, mouse(true, 20, 35, 3));
    ed->click(ctx, mouse(false, 20, 35, 3));
    PURE_CHECK(ed->selection_start() == 4 && ed->selection_end() == 11);
    ed->click(ctx, mouse(true, 15, 35, 2)); // double click: the word
    ed->click(ctx, mouse(false, 15, 35, 2));
    PURE_CHECK(ed->selection_start() == 4 && ed->selection_end() == 7);

    // a selection across lines, replaced by typing
    ed->select(2, 9);
    type(U"X");
    PURE_CHECK(ed->get_text() == "abXhi\njkl");
    shown(); // selection drawn across lines without trouble

    // undo / redo
    PURE_CHECK(ed->key(ctx, key(key_code('Z'), mod_control)) &&
               ed->get_text() == "abc\ndef ghi\njkl");
    PURE_CHECK(ed->key(ctx, key(key_code('Y'), mod_control)) && ed->get_text() == "abXhi\njkl");

    // IME composition spans the displayed text but not get_text()
    ed->key(ctx, key(key_code::end, mod_control));
    ed->composition(ctx, {"가", 3});
    shown();
    PURE_CHECK(ed->get_text() == "abXhi\njkl");
    ed->composition(ctx, {});
    ed->text(ctx, {U'가', 0});
    PURE_CHECK(ed->get_text() == "abXhi\njkl가");

    // Ctrl+Enter: submit (if set), else unused
    PURE_CHECK(!ed->key(ctx, key(key_code::enter, mod_control)));
    std::string submitted;
    ed->on_submit = [&](std::string const& t) { submitted = t; };
    PURE_CHECK(ed->key(ctx, key(key_code::enter, mod_control)) && submitted == ed->get_text());

    // many lines: the wheel scrolls; at the end it is left to a parent
    std::u32string many;
    for (int i = 0; i < 40; ++i)
        many += U"line\n";
    ed->select_all();
    type(many);
    shown();
    ed->key(ctx, key(key_code::home, mod_control));
    shown();
    PURE_CHECK(!ed->scroll(ctx, {0, 1}, {10, 10})); // at the top already
    PURE_CHECK(ed->scroll(ctx, {0, -1}, {10, 10}));
    PURE_CHECK(ed->limits(ctx).min.y >= 4 * 18);
}
