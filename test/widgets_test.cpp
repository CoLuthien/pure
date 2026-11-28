#include "test.hpp"

#include <pure/gfx/canvas_recorder.hpp>
#include <pure/ui.hpp>

#include <cmath>
#include <cstdlib>
#include <string>
#include <vector>

namespace
{
struct popup_view : pure::view
{
    using pure::view::refresh;
    void refresh() override {}
    void open_popup(pure::element_ptr e, pure::rect const& b, pure::popup_kind kind) override
    {
        opened.push_back({e, b, kind != pure::popup_kind::passive, kind});
    }
    void close_popup(pure::element const& e) override
    {
        std::erase_if(opened, [&](auto const& p) { return p.e.get() == &e; });
    }
    struct entry
    {
        pure::element_ptr e;
        pure::rect        bounds;
        bool              interactive;
        pure::popup_kind  kind;
    };
    std::vector<entry> opened;
};

bool
eq(float a, float b, float eps = 0.01f)
{
    return std::fabs(a - b) < eps;
}

pure::mouse_button
mouse(bool down, float x, float y, int clicks = 1, int mods = 0)
{
    pure::mouse_button b;
    b.down       = down;
    b.pos        = {x, y};
    b.num_clicks = clicks;
    b.modifiers  = mods;
    return b;
}

pure::key_info
key(pure::key_code k, int mods = 0)
{
    return {k, pure::key_action::press, mods};
}

// a focusable leaf that records focus
struct focus_probe : pure::element
{
    explicit focus_probe(int id_) : id{id_} {}
    bool wants_control() const override { return true; }
    bool wants_focus() const override { return true; }
    void begin_focus(pure::context const&) override { focused = true; }
    void end_focus(pure::context const&) override { focused = false; }
    int  id;
    bool focused = false;
};
} // namespace

void
widgets_tests()
{
    using namespace pure;
    popup_view           v;
    gfx::canvas_recorder rec;

    // ---------------------------------------------------------------- slider
    {
        auto       s = share(slider(0.25f));
        rect const b{0, 0, 220, 20}; // track from 10 to 210 (200 units)
        context    ctx{v, rec.get_canvas(), s.get(), b};
        int        begins = 0, ends = 0, changes = 0;
        s->on_begin_edit = [&] { ++begins; };
        s->on_end_edit   = [&] { ++ends; };
        s->on_change     = [&](float) { ++changes; };

        s->click(ctx, mouse(true, 110, 10)); // jumps to the press
        PURE_CHECK(eq(s->get_value(), 0.5f) && begins == 1 && changes == 1);
        s->drag(ctx, mouse(true, 150, 10)); // +40 units = +0.2
        PURE_CHECK(eq(s->get_value(), 0.7f));
        s->drag(ctx, mouse(true, 190, 10, 1, mod_shift)); // fine: +40 * 0.1
        PURE_CHECK(eq(s->get_value(), 0.72f));
        s->drag(ctx, mouse(true, 400, 10)); // past the end
        PURE_CHECK(eq(s->get_value(), 1.0f));
        s->drag(ctx, mouse(true, 380, 10)); // way back: still at the end until the mouse returns
        PURE_CHECK(eq(s->get_value(), 1.0f));
        s->click(ctx, mouse(false, 380, 10));
        PURE_CHECK(ends == 1 && !s->is_dragging());

        s->default_value = 0.3f;
        s->click(ctx, mouse(true, 50, 10, 2)); // double-click: default
        PURE_CHECK(eq(s->get_value(), 0.3f));
        s->click(ctx, mouse(false, 50, 10));

        s->key(ctx, key(key_code::right));
        PURE_CHECK(eq(s->get_value(), 0.31f));
        s->key(ctx, key(key_code::end));
        PURE_CHECK(eq(s->get_value(), 1.0f));

        s->steps = 5; // 0, .25, .5, .75, 1
        s->key(ctx, key(key_code::left));
        PURE_CHECK(eq(s->get_value(), 0.75f));
        s->value(0.6f); // from the program: snapped, no callback
        PURE_CHECK(eq(s->get_value(), 0.5f));
    }

    // ---------------------------------------------------------------- knob
    {
        auto       k = share(knob(0.5f));
        rect const b{0, 0, 48, 48};
        context    ctx{v, rec.get_canvas(), k.get(), b};
        k->click(ctx, mouse(true, 10, 10)); // no jump
        PURE_CHECK(eq(k->get_value(), 0.5f));
        k->drag(ctx, mouse(true, 10, -30)); // up 40 of 200
        PURE_CHECK(eq(k->get_value(), 0.7f));
        k->click(ctx, mouse(false, 10, -30));
        k->scroll(ctx, {0, -1}, {24, 24}); // a notch down
        PURE_CHECK(k->get_value() < 0.7f);
        k->draw(ctx); // smoke
    }

    // ---------------------------------------------------------------- menu
    {
        std::string ran;
        auto        root = share(pure::box(colors::black));
        context     ctx{v, rec.get_canvas(), root.get(), {0, 0, 800, 600}};
        open_menu(ctx,
                  {{"잘라내기", [&] { ran = "cut"; }, "Ctrl+X"},
                   menu_item::separator(),
                   {"복사", [&] { ran = "copy"; }, "Ctrl+C"},
                   {"비활성", [&] { ran = "disabled"; }, "", false}},
                  {100, 50});
        PURE_CHECK(v.opened.size() == 1 && v.opened[0].interactive);
        auto       menu = std::static_pointer_cast<menu_element>(v.opened[0].e);
        rect const mb   = v.opened[0].bounds;
        PURE_CHECK(eq(mb.left, 100) && eq(mb.top, 50) && mb.width() >= 120);
        context mctx{v, rec.get_canvas(), menu.get(), mb};
        menu->draw(mctx);

        // keys: down skips the separator; Enter runs the item and closes the menu
        menu->key(mctx, key(key_code::down));
        menu->key(mctx, key(key_code::down));
        menu->key(mctx, key(key_code::enter));
        PURE_CHECK(ran == "copy" && v.opened.empty());

        // a click on a disabled item does nothing
        open_menu(ctx, {{"a", [&] { ran = "a"; }}, {"b", [&] { ran = "b"; }, "", false}}, {0, 0});
        auto        m2 = std::static_pointer_cast<menu_element>(v.opened[0].e);
        context     m2ctx{v, rec.get_canvas(), m2.get(), v.opened[0].bounds};
        float const second_y = 4 + 26 + 13;
        m2->click(m2ctx, mouse(false, 40, second_y));
        PURE_CHECK(ran == "copy" && v.opened.size() == 1);
        m2->click(m2ctx, mouse(false, 40, 4 + 13));
        PURE_CHECK(ran == "a" && v.opened.empty());
    }

    // ---------------------------------------------------------------- tooltip
    {
        auto       t = share(tooltip(pure::box(colors::black), "도움말", 0.0));
        rect const b{0, 0, 100, 30};
        context    ctx{v, rec.get_canvas(), t.get(), b};
        t->cursor(ctx, {20, 10}, cursor_tracking::entering);
        t->draw(ctx); // delay 0: shows now
        PURE_CHECK(v.opened.size() == 1 && !v.opened[0].interactive &&
                   eq(v.opened[0].bounds.left, 30));
        t->cursor(ctx, {20, 10}, cursor_tracking::leaving);
        PURE_CHECK(v.opened.empty());
    }

    // ---------------------------------------------------------------- Tab focus
    {
        auto a = share(focus_probe{1}), b = share(focus_probe{2}), c = share(focus_probe{3});
        // nested: [a, [label, b], c]
        auto    row = htile(hold(a), htile(label("x"), hold(b)), hold(c));
        context ctx{v, rec.get_canvas(), &row, {0, 0, 300, 30}};
        row.layout(ctx);
        auto focused = [&] { return a->focused ? 1 : b->focused ? 2 : c->focused ? 3 : 0; };

        PURE_CHECK(row.focus_step(ctx, false) && focused() == 1);
        PURE_CHECK(row.focus_step(ctx, false) && focused() == 2); // into the nested tile
        PURE_CHECK(row.focus_step(ctx, false) && focused() == 3);
        PURE_CHECK(!row.focus_step(ctx, false) && focused() == 0); // off the end (the window wraps)
        PURE_CHECK(row.focus_step(ctx, true) && focused() == 3);   // Shift+Tab from the end
        PURE_CHECK(row.focus_step(ctx, true) && focused() == 2);

        // focus from the program: straight to an element, nested or not
        PURE_CHECK(row.focus_to(ctx, *c) && focused() == 3);
        PURE_CHECK(row.focus_to(ctx, *b) && focused() == 2 &&
                   !c->focused); // end_focus on the old one
        PURE_CHECK(row.focus_to(ctx, *a) && focused() == 1 &&
                   !b->focused); // out of the nested tile
        auto stranger = share(focus_probe{9});
        PURE_CHECK(!row.focus_to(ctx, *stranger) && focused() == 1); // not in the tree: unchanged
        row.end_focus(ctx);
        PURE_CHECK(focused() == 0);

        // inside a scroller (a proxy), and a text box
        auto    tb  = share(text_box());
        auto    col = vtile(hold(a), scroller(hold(tb)));
        context cctx{v, rec.get_canvas(), &col, {0, 0, 300, 200}};
        col.layout(cctx);
        PURE_CHECK(col.focus_to(cctx, *tb) && tb->is_focused() && !a->focused);
    }

    // ---------------------------------------------------------------- modal dialog
    {
        std::string log;
        auto        name = share(text_box("새 트랙"));
        auto d = open_dialog(v,
                             "트랙 이름",
                             name,
                             {{"취소", [&] { log += "cancel;"; }, false, true},
                              {"확인", [&] { log += "ok:" + name->get_text() + ";"; }, true}});
        PURE_CHECK(v.opened.size() == 1 && v.opened[0].kind == popup_kind::modal);
        PURE_CHECK(eq(v.opened[0].bounds.width(), 420)); // the view centers it
        context dctx{v, rec.get_canvas(), d.get(), {0, 0, 420, 200}};
        d->layout(dctx);
        d->draw(dctx);
        PURE_CHECK(d->limits(dctx).min.y > 80); // title + content + buttons

        d->key(dctx, key(key_code::enter)); // primary: closes, then runs
        PURE_CHECK(log == "ok:새 트랙;" && v.opened.empty());

        auto d2 =
            open_dialog(v,
                        "확인",
                        nullptr,
                        {{"취소", [&] { log += "cancel;"; }, false, true}, {"확인", {}, true}});
        context d2ctx{v, rec.get_canvas(), d2.get(), {0, 0, 420, 150}};
        d2->key(d2ctx, key(key_code::escape)); // the cancel button
        PURE_CHECK(log == "ok:새 트랙;cancel;" && v.opened.empty());
    }

    // ---------------------------------------------------------------- waveform
    {
        std::vector<float> s(100000);
        std::uint32_t      seed = 7;
        for (auto& x : s)
        {
            seed = seed * 1664525u + 1013904223u;
            x    = float(seed >> 8) / float(1u << 23) - 1.0f;
        }
        waveform_peaks const peaks{s};
        bool                 exact = true;
        for (auto [b0, e0] : {std::pair{0, 100000},
                              {3, 17},
                              {15, 16},
                              {1000, 70001},
                              {12345, 54321},
                              {99990, 100000}})
        {
            float lo = 1e9f, hi = -1e9f;
            for (int i = b0; i < e0; ++i)
                lo = std::min(lo, s[i]), hi = std::max(hi, s[i]);
            auto const r = peaks.range(std::size_t(b0), std::size_t(e0));
            exact &= r.first == lo && r.second == hi;
        }
        PURE_CHECK(exact);

        // appending (recording) keeps the peaks exact
        waveform_peaks rec_peaks;
        for (std::size_t i = 0; i < s.size(); i += 4410)
            rec_peaks.append(
                std::span<float const>{s}.subspan(i, std::min<std::size_t>(4410, s.size() - i)));
        auto const all = rec_peaks.range(0, s.size());
        PURE_CHECK(rec_peaks.size() == s.size() && all == peaks.range(0, s.size()));

        // drawing: one column per half unit, only inside the clip
        rec.clear();
        auto& cv = rec.get_canvas();
        cv.save();
        cv.clip({100, 0, 200, 100});
        draw_waveform(cv, peaks, {0, 0, 1000, 100}, 0, double(s.size()), colors::black);
        cv.restore();
        PURE_CHECK(rec.size() >= 190 && rec.size() <= 202);

        // zoomed in past one sample per unit: lines
        rec.clear();
        draw_waveform(cv, peaks, {0, 0, 1000, 100}, 0, 100, colors::black);
        PURE_CHECK(rec.size() > 0 && rec.at(0).kind == gfx::canvas_recorder::shape::line);
    }
}
