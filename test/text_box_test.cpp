#include "test.hpp"

#include <pure/gfx/canvas_recorder.hpp>
#include <pure/ui.hpp>

#include <cmath>
#include <string>

namespace
{
struct input_view : pure::view
{
    using pure::view::refresh;
    void       refresh() override {}
    void       text_input(bool enable) override { ime_on = enable; }
    void       text_input_area(pure::rect const& r) override { area = r; }
    bool       ime_on = false;
    pure::rect area;
};

pure::key_info
key(pure::key_code k, int mods = 0)
{
    return {k, pure::key_action::press, mods};
}

pure::mouse_button
click_at(bool down, float x, float y)
{
    pure::mouse_button b;
    b.down = down;
    b.pos  = {x, y};
    return b;
}
} // namespace

void
text_box_tests()
{
    using namespace pure;

    // caret positions from shaping
    {
        text_layout const hello{"Hello"};
        PURE_CHECK(hello.caret_x(0) == 0 && std::fabs(hello.caret_x(5) - hello.width()) < 0.01f);
        for (std::size_t i = 1; i <= 5; ++i)
            PURE_CHECK(hello.caret_x(i) > hello.caret_x(i - 1));
        PURE_CHECK(hello.hit(-10) == 0 && hello.hit(hello.width() + 10) == 5);
        PURE_CHECK(hello.hit(hello.caret_x(2) + 0.4f) == 2);

        text_layout const hangul{"안녕"}; // 3 bytes per syllable
        PURE_CHECK(hangul.caret_x(3) > 0 && hangul.caret_x(6) > hangul.caret_x(3));
        PURE_CHECK(hangul.hit(hangul.caret_x(3)) == 3);
    }

    input_view           v;
    gfx::canvas_recorder rec;

    // a text box next to a button: clicks move the focus
    auto       box = share(text_box());
    auto       btn = share(button(pure::box(colors::black)));
    auto       row = htile(hsize(200, hold(box)), hold(btn));
    rect const b   = {0, 0, 300, 40};
    context    ctx{v, rec.get_canvas(), &row, b};
    row.layout(ctx);

    int changes    = 0;
    box->on_change = [&](std::string const&) { ++changes; };
    std::string entered;
    box->on_enter = [&](std::string const& t) { entered = t; };

    row.click(ctx, click_at(true, 50, 20));
    row.click(ctx, click_at(false, 50, 20));
    PURE_CHECK(box->is_focused() && v.ime_on);

    // typing goes to the focused box (through the composite)
    for (char32_t c : std::u32string{U"abc"})
        row.text(ctx, {c, 0});
    PURE_CHECK(box->get_text() == "abc" && box->caret() == 3 && changes == 3);

    row.key(ctx, key(key_code::left));
    PURE_CHECK(box->caret() == 2);
    row.key(ctx, key(key_code::home, mod_shift)); // select "ab"
    PURE_CHECK(box->selection_start() == 0 && box->selection_end() == 2);
    row.key(ctx, key(key_code::backspace));
    PURE_CHECK(box->get_text() == "c" && box->caret() == 0);
    row.key(ctx, key(key_code::del));
    PURE_CHECK(box->get_text().empty());

    // words
    for (char32_t c : std::u32string{U"one two three"})
        row.text(ctx, {c, 0});
    row.key(ctx, key(key_code::left, mod_control));
    PURE_CHECK(box->caret() == 8); // before "three"
    row.key(ctx, key(key_code::backspace, mod_control));
    PURE_CHECK(box->get_text() == "one three");

    // select all, type over
    row.key(ctx, key(key_code('A'), mod_control));
    PURE_CHECK(box->selection_start() == 0 && box->selection_end() == 9);
    row.text(ctx, {U'X', 0});
    PURE_CHECK(box->get_text() == "X");

    // IME: a Hangul syllable is composed (not in the text yet), then committed
    row.composition(ctx, {"ㄱ", 3});
    PURE_CHECK(box->get_text() == "X");
    row.composition(ctx, {"가", 3});
    PURE_CHECK(box->get_text() == "X" && box->caret() == 1);
    row.composition(ctx, {});  // the IME commits:
    row.text(ctx, {U'간', 0}); // ... as a text event
    PURE_CHECK(box->get_text() == "X간" && box->caret() == 4);
    row.key(ctx, key(key_code::left));
    PURE_CHECK(box->caret() == 1); // a whole syllable (3 bytes) at once

    // drawing tells the IME where the caret is
    row.draw(ctx);
    PURE_CHECK(v.area.left > 0 && v.area.bottom > v.area.top);

    row.key(ctx, key(key_code::enter));
    PURE_CHECK(entered == "X간");

    // clicking elsewhere (the button) blurs the box and turns the IME off
    row.click(ctx, click_at(true, 250, 20));
    row.click(ctx, click_at(false, 250, 20));
    PURE_CHECK(!box->is_focused() && !v.ime_on);
    row.text(ctx, {U'z', 0}); // no longer goes to the box
    PURE_CHECK(box->get_text() == "X간");

    // undo / redo: a run of typing is one step, a space starts the next word
    {
        input_view v2;
        auto       tb = share(text_box());
        context    tctx{v2, rec.get_canvas(), tb.get(), {0, 0, 200, 30}};
        auto       type = [&](std::u32string const& s) {
            for (char32_t ch : s)
                tb->text(tctx, {ch, 0});
        };
        type(U"hello world");
        PURE_CHECK(tb->get_text() == "hello world" && tb->can_undo());
        PURE_CHECK(tb->key(tctx, key(key_code('Z'), mod_control)));
        PURE_CHECK(tb->get_text() == "hello "); // "world" was one step
        tb->key(tctx, key(key_code('Z'), mod_control));
        PURE_CHECK(tb->get_text() == "hello");
        tb->key(tctx, key(key_code('Y'), mod_control));
        PURE_CHECK(tb->get_text() == "hello ");
        tb->key(tctx, key(key_code('Z'), mod_control | mod_shift)); // also redo
        PURE_CHECK(tb->get_text() == "hello world" && !tb->can_redo());

        tb->key(tctx, key(key_code::backspace));
        tb->key(tctx, key(key_code::backspace)); // deleting in a row: one step
        PURE_CHECK(tb->get_text() == "hello wor");
        tb->key(tctx, key(key_code('Z'), mod_control));
        PURE_CHECK(tb->get_text() == "hello world" && tb->caret() == 11);

        type(U"!"); // a new edit drops the redo history
        PURE_CHECK(!tb->can_redo());

        // nothing left: Ctrl+Z is not used (the app's undo gets it)
        while (tb->undo())
        {
        }
        PURE_CHECK(tb->get_text().empty() && !tb->key(tctx, key(key_code('Z'), mod_control)));

        tb->set_text("from the program"); // clears the history
        PURE_CHECK(!tb->can_undo() && !tb->can_redo());
    }
}