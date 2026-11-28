// A piano roll, as a singing-synthesis editor would have: a scroller with
// Ctrl+wheel zoom along time, a ruler and a keyboard kept in sync with it,
// notes with (Korean) lyrics, and a playhead driven by on_frame.
//
// Only <pure/ui.hpp>. The roll draws only what is visible (clip_bounds), so
// its size does not matter.

#include <pure/ui.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace colors
{
constexpr auto background = pure::rgba(24, 24, 28);
constexpr auto white_key  = pure::rgba(40, 40, 46);
constexpr auto black_key  = pure::rgba(32, 32, 37);
constexpr auto beat_line  = pure::rgba(255, 255, 255, 18);
constexpr auto bar_line   = pure::rgba(255, 255, 255, 45);
constexpr auto note       = pure::rgba(80, 140, 230);
constexpr auto note_edge  = pure::rgba(140, 185, 255);
constexpr auto text       = pure::rgba(235, 235, 240);
constexpr auto dim        = pure::rgba(140, 140, 150);
constexpr auto playhead   = pure::rgba(240, 90, 80);
} // namespace colors

// time in beats, pitch as MIDI note numbers
constexpr int   bars          = 64;
constexpr int   beats_per_bar = 4;
constexpr float beat_width    = 48.0f; // logical units per beat at zoom 1
constexpr int   lowest_key    = 36;    // C2
constexpr int   key_count     = 61;    // .. C7
constexpr float row_height    = 18.0f;

struct note_event
{
    float       start, length; // beats
    int         key;
    std::string lyric;
};

bool
is_black(int key)
{
    int const k = key % 12;
    return k == 1 || k == 3 || k == 6 || k == 8 || k == 10;
}

std::string
key_name(int key)
{
    static char const* const names[] = {
        "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    return names[key % 12] + std::to_string(key / 12 - 1);
}

// ---------------------------------------------------------------------------- roll

struct roll_state
{
    std::vector<note_event> notes;
    float                   playhead = 0; // beats
};

class piano_roll : public pure::element
{
public:
    explicit piano_roll(roll_state& s) : _s{s} {}

    pure::view_limits limits(pure::basic_context const&) const override
    {
        pure::point const size{bars * beats_per_bar * beat_width, key_count * row_height};
        return {size, {pure::full_extent, size.y}};
    }

    void draw(pure::context const& ctx) override
    {
        auto&       c = ctx.canvas;
        auto const& b = ctx.bounds; // the whole roll (zoomed), mostly off screen
        rect_       visible{c.clip_bounds(), b};
        float const beat = b.width() / float(bars * beats_per_bar); // zoomed beat width
        auto        x_of = [&](float beats) { return b.left + beats * beat; };
        auto        y_of = [&](int key) {
            return b.top + float(lowest_key + key_count - 1 - key) * row_height;
        };

        // rows: only the visible keys
        int const first_row = std::max(0, int((visible.r.top - b.top) / row_height));
        int const last_row  = std::min(key_count - 1, int((visible.r.bottom - b.top) / row_height));
        for (int row = first_row; row <= last_row; ++row)
        {
            int const   key = lowest_key + key_count - 1 - row;
            float const y   = b.top + row * row_height;
            c.fill_color(is_black(key) ? colors::black_key : colors::white_key);
            c.fill_rect({visible.r.left, y, visible.r.right, y + row_height - 1});
        }

        // beat / bar lines: only the visible ones (fewer when zoomed out)
        int const step  = beat < 6 ? beats_per_bar : 1;
        int const first = std::max(0, int((visible.r.left - b.left) / beat) / step * step);
        int const last = std::min(bars * beats_per_bar, int((visible.r.right - b.left) / beat) + 1);
        for (int i = first; i <= last; i += step)
        {
            c.fill_color(i % beats_per_bar == 0 ? colors::bar_line : colors::beat_line);
            float const x = std::round(x_of(float(i)));
            c.fill_rect({x, visible.r.top, x + 1, visible.r.bottom});
        }

        // notes with lyrics
        c.font({.size = 12});
        c.text_align(pure::canvas::left | pure::canvas::middle);
        for (auto const& n : _s.notes)
        {
            pure::rect const r{x_of(n.start) + 1,
                               y_of(n.key) + 1,
                               x_of(n.start + n.length) - 1,
                               y_of(n.key) + row_height - 2};
            if (r.right < visible.r.left || r.left > visible.r.right || r.bottom < visible.r.top ||
                r.top > visible.r.bottom)
                continue;
            c.fill_color(colors::note);
            c.fill_round_rect(r, 3);
            c.stroke_color(colors::note_edge);
            c.line_width(1);
            c.stroke_round_rect(r, 3);
            if (r.width() > 14)
            {
                c.save();
                c.clip(r);
                c.fill_color(colors::text);
                c.fill_text(n.lyric, {r.left + 4, (r.top + r.bottom) / 2});
                c.restore();
            }
        }

        // playhead
        float const px = x_of(_s.playhead);
        c.fill_color(colors::playhead);
        c.fill_rect({px - 1, visible.r.top, px + 1, visible.r.bottom});
    }

    // Editing: double-click an empty spot adds a note (snapped to the beat),
    // right-click a note removes it. The notes are plain app data: change
    // them, then invalidate().
    bool wants_control() const override { return true; }

    bool click(pure::context const& ctx, pure::mouse_button btn) override
    {
        if (!btn.down) return true;
        auto const& b    = ctx.bounds;
        float const beat = b.width() / float(bars * beats_per_bar);
        float const at   = (btn.pos.x - b.left) / beat;
        int const   row  = int((btn.pos.y - b.top) / row_height);
        int const   key  = lowest_key + key_count - 1 - row;
        auto under       = std::find_if(_s.notes.begin(), _s.notes.end(), [&](note_event const& n) {
            return n.key == key && at >= n.start && at < n.start + n.length;
        });

        if (btn.kind == pure::mouse_button_kind::right && under != _s.notes.end())
        {
            _s.notes.erase(under);
            invalidate();
        }
        else if (btn.kind == pure::mouse_button_kind::left && btn.num_clicks >= 2 &&
                 under == _s.notes.end())
        {
            static char const* const syllables[] = {"라", "랄", "루", "나", "아"};
            _s.notes.push_back({std::floor(at), 0.95f, key, syllables[_s.notes.size() % 5]});
            invalidate();
        }
        return true;
    }

private:
    struct rect_
    {
        pure::rect r;
        rect_(pure::rect clip, pure::rect const& b)
            : r{std::max(clip.left, b.left),
                std::max(clip.top, b.top),
                std::min(clip.right, b.right),
                std::min(clip.bottom, b.bottom)}
        {
        }
    };

    roll_state& _s;
};

// ---------------------------------------------------------------------------- ruler / keyboard

// Both follow the roll's scroller (offset and zoom) rather than scrolling themselves.
using roll_scroller = pure::scroller_element<piano_roll>;

class ruler : public pure::element
{
public:
    ruler(roll_scroller const& sc, roll_state const& s) : _sc{sc}, _s{s} {}

    pure::view_limits limits(pure::basic_context const&) const override
    {
        return {{0, 24}, {pure::full_extent, 24}};
    }

    void draw(pure::context const& ctx) override
    {
        auto&       c    = ctx.canvas;
        auto const& b    = ctx.bounds;
        float const beat = _sc.content_size().width / float(bars * beats_per_bar);
        float const x0   = b.left - _sc.offset().x;

        c.save();
        c.clip(b);
        c.fill_color(colors::background);
        c.fill_rect(b);
        c.font({.size = 11});
        c.text_align(pure::canvas::left | pure::canvas::middle);
        int const label_every = beat * beats_per_bar < 40 ? 4 : 1; // bars between labels
        for (int bar = 0; bar < bars; ++bar)
        {
            float const x = std::round(x0 + float(bar * beats_per_bar) * beat);
            if (x > b.right) break;
            if (x + beat * beats_per_bar < b.left) continue;
            c.fill_color(colors::bar_line);
            c.fill_rect({x, b.top + 10, x + 1, b.bottom});
            if (bar % label_every == 0)
            {
                c.fill_color(colors::dim);
                c.fill_text(std::to_string(bar + 1), {x + 4, b.top + 9});
            }
        }
        float const px = x0 + _s.playhead * beat;
        c.fill_color(colors::playhead);
        pure::path tri;
        tri.move_to({px - 5, b.bottom - 8})
            .line_to({px + 5, b.bottom - 8})
            .line_to({px, b.bottom})
            .close();
        c.fill(tri);
        c.restore();
    }

private:
    roll_scroller const& _sc;
    roll_state const&    _s;
};

class keyboard : public pure::element
{
public:
    explicit keyboard(roll_scroller const& sc) : _sc{sc} {}

    pure::view_limits limits(pure::basic_context const&) const override
    {
        return {{52, 0}, {52, pure::full_extent}};
    }

    void draw(pure::context const& ctx) override
    {
        auto&       c  = ctx.canvas;
        auto const& b  = ctx.bounds;
        float const y0 = b.top - _sc.offset().y;
        c.save();
        c.clip(b);
        c.fill_color(colors::background);
        c.fill_rect(b);
        c.font({.size = 10});
        c.text_align(pure::canvas::right | pure::canvas::middle);
        for (int row = 0; row < key_count; ++row)
        {
            float const y = y0 + row * row_height;
            if (y + row_height < b.top || y > b.bottom) continue;
            int const key = lowest_key + key_count - 1 - row;
            c.fill_color(is_black(key) ? pure::rgba(20, 20, 24) : pure::rgba(205, 205, 212));
            c.fill_rect({b.left, y, b.right - 1, y + row_height - 1});
            if (key % 12 == 0)
            {
                c.fill_color(pure::rgba(40, 40, 46));
                c.fill_text(key_name(key), {b.right - 5, y + row_height / 2});
            }
        }
        c.restore();
    }

private:
    roll_scroller const& _sc;
};

// ---------------------------------------------------------------------------- app

std::vector<note_event>
make_song()
{
    // "반짝반짝 작은 별" style melody repeated, with Korean lyrics
    static int const   melody[]  = {60, 60, 67, 67, 69, 69, 67, 65, 65, 64, 64, 62, 62, 60};
    static float const lengths[] = {1, 1, 1, 1, 1, 1, 2, 1, 1, 1, 1, 1, 1, 2};
    static char const* lyrics[]  = {
        "반", "짝", "반", "짝", "작", "은", "별", "아", "름", "답", "게", "비", "치", "네"};
    std::vector<note_event> notes;
    float                   t = 0;
    for (int verse = 0; verse < 14; ++verse)
    {
        int const transpose = (verse % 4) * 2 - 2;
        for (int i = 0; i < 14; ++i)
        {
            notes.push_back({t, lengths[i] * 0.95f, melody[i] + transpose, lyrics[i]});
            t += lengths[i];
        }
        t += 2;
    }
    return notes;
}

int
main(int argc, char* argv[])
{
    pure::app    app{argc, argv, "pianoroll"};
    pure::window win{app, "Piano roll", {960, 620}};

    roll_state state;
    state.notes = make_song();

    pure::scroller_options opts;
    opts.zoom_x          = true;
    auto roll            = pure::share(pure::scroller(piano_roll{state}, opts));
    auto top             = pure::share(ruler{*roll, state});
    auto side            = pure::share(keyboard{*roll});
    roll->on_view_change = [&](pure::basic_scroller const&) {
        top->invalidate(); // ruler and keyboard follow the roll
    };

    // start at middle C
    roll->scroll_to({0, float(lowest_key + key_count - 1 - 72) * row_height});

    bool playing = false;
    auto play =
        pure::share(pure::button(pure::layer(pure::box(pure::rgba(60, 60, 70), 6),
                                             pure::align_center_middle(pure::label(
                                                 "▶ 재생 / 정지", {.size = 13}, colors::text))),
                                 6));
    play->on_click = [&] {
        playing = !playing;
        if (playing) win.animate();
    };
    auto hint = pure::label(
        "더블클릭: 노트 추가   우클릭: 삭제   Shift+휠: 가로   Ctrl+휠: 줌   가운데 드래그: 이동",
        {.size = 12},
        colors::dim);

    auto toolbar = pure::vsize(36,
                               pure::htile(pure::hsize(140, pure::hold(play)),
                                           pure::left_margin(16, pure::align_middle(hint))));
    auto editor =
        pure::htile(pure::vtile(pure::vsize(24, pure::box(colors::background)), pure::hold(side)),
                    pure::vtile(pure::hold(top), pure::hold(roll)));

    win.content(pure::layer(
        pure::box(colors::background),
        pure::margin({12, 12, 12, 12}, pure::vtile(pure::bottom_margin(10, toolbar), editor))));

    // playhead: 120 BPM while playing, follows the view when it leaves it
    win.on_frame([&](pure::frame_info const& f) {
        if (!playing) return false;
        state.playhead += float(f.delta * 2.0); // beats per second
        if (state.playhead > bars * beats_per_bar) state.playhead = 0;
        float const beat = roll->content_size().width / float(bars * beats_per_bar);
        float const x    = state.playhead * beat;
        if (x > roll->offset().x + roll->viewport().width() * 0.8f || x < roll->offset().x)
            roll->scroll_to({x - roll->viewport().width() * 0.2f, roll->offset().y});
        roll->invalidate();
        return true;
    });

    return app.run();
}
