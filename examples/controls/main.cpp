// Basic widgets: knobs, sliders, tooltips, a context menu, Tab focus, and a
// one-million-sample waveform in a zooming scroller (Ctrl+wheel).
//
// Only <pure/ui.hpp>.

#include <pure/ui.hpp>

#include <cmath>
#include <filesystem>
#include <cstdio>
#include <string>
#include <vector>

namespace colors
{
constexpr auto background = pure::rgba(24, 24, 28);
constexpr auto panel      = pure::rgba(34, 34, 40);
constexpr auto text       = pure::rgba(235, 235, 240);
constexpr auto dim        = pure::rgba(140, 140, 150);
constexpr auto wave       = pure::rgba(90, 200, 160);
} // namespace colors

// A knob with its name and value below, and a tooltip.
template <typename Format>
auto
labeled_knob(char const* name, char const* help, float value, bool bipolar, Format format)
{
    auto k       = pure::share(pure::knob(value, bipolar));
    auto val     = pure::share(pure::label(format(value), {.size = 11}, colors::dim));
    k->on_change = [val, format](float v) { val->set_text(format(v)); };
    return pure::hsize(
        76,
        pure::vtile(
            pure::vsize(56, pure::tooltip(pure::hold(k), help)),
            pure::top_margin(4, pure::align_center(pure::label(name, {.size = 12}, colors::text))),
            pure::align_center(pure::hold(val))));
}

std::string
percent(float v)
{
    return std::to_string(int(std::lround(v * 100))) + "%";
}

std::string
pan(float v)
{
    int const p = int(std::lround((v - 0.5f) * 200));
    return p == 0 ? "C" : (p < 0 ? "L" + std::to_string(-p) : "R" + std::to_string(p));
}

std::string
db(float v)
{
    if (v <= 0.001f) return "-inf dB";
    char buf[16];
    std::snprintf(buf,
                  sizeof buf,
                  "%.1f dB",
                  20.0 * std::log10(v * v * 2.0)); // fader law: v^2, +6 dB at the top
    return buf;
}

// a voice-like test signal: a gliding pitch with syllable envelopes
std::vector<float>
make_voice(int n, int rate)
{
    std::vector<float> s(static_cast<std::size_t>(n));
    double             phase = 0;
    for (int i = 0; i < n; ++i)
    {
        double const t   = double(i) / rate;
        double const f0  = 180 + 40 * std::sin(t * 0.7) + 6 * std::sin(t * 33);
        double const syl = std::fmod(t * 3.1, 1.0);
        double const env = syl < 0.75 ? std::sin(syl / 0.75 * 3.14159) : 0.0;
        phase += f0 / rate;
        double const p    = phase * 6.2831853;
        s[std::size_t(i)] = float(
            env *
            (0.5 * std::sin(p) + 0.25 * std::sin(2 * p + 0.3) + 0.15 * std::sin(3 * p + 1.1)) *
            0.9);
    }
    return s;
}

int
main(int argc, char* argv[])
{
    pure::app    app{argc, argv, "controls"};
    pure::window win{app, "Controls", {960, 640}};

    // ---- channel strip: knobs and a fader
    auto knobs =
        pure::htile(labeled_knob("Gain", "입력 게인 (더블클릭: 초기화)", 0.5f, false, percent),
                    labeled_knob("Pan", "좌우 위치 (양극형)", 0.5f, true, pan),
                    labeled_knob("Breath", "숨소리 양", 0.2f, false, percent),
                    labeled_knob("Tension", "성대 긴장도", 0.65f, false, percent));

    auto fader_val       = pure::share(pure::label(db(0.7f), {.size = 11}, colors::dim));
    auto fader           = pure::share(pure::vslider(0.7f));
    fader->default_value = 0.7f;
    fader->on_change     = [fader_val](float v) { fader_val->set_text(db(v)); };

    auto pitch_val       = pure::share(pure::label("0 st", {.size = 12}, colors::dim));
    auto pitch           = pure::share(pure::slider(0.5f));
    pitch->steps         = 25; // -12 .. +12 semitones
    pitch->default_value = 0.5f;
    pitch->on_change     = [pitch_val](float v) {
        int const st = int(std::lround(v * 24)) - 12;
        pitch_val->set_text((st > 0 ? "+" : "") + std::to_string(st) + " st");
    };
    int  edits         = 0;
    auto edits_lb      = pure::share(pure::label("편집 제스처: 0", {.size = 12}, colors::dim));
    pitch->on_end_edit = [&] { edits_lb->set_text("편집 제스처: " + std::to_string(++edits)); };
    fader->on_end_edit = pitch->on_end_edit;

    auto name = pure::share(pure::text_box("보컬 1", {.size = 13}));

    auto strip = pure::vtile(
        pure::htile(pure::hsize(220, pure::hold(name)),
                    pure::left_margin(
                        16,
                        pure::align_middle(pure::label(
                            "Tab: 포커스 이동, 방향키: 값 조절", {.size = 12}, colors::dim)))),
        pure::top_margin(
            14,
            pure::htile(
                knobs,
                pure::left_margin(
                    24,
                    pure::hsize(40,
                                pure::vtile(pure::vsize(110, pure::align_center(pure::hold(fader))),
                                            pure::align_center(pure::hold(fader_val))))),
                pure::left_margin(
                    24,
                    pure::vtile(pure::label("피치 (반음 단위)", {.size = 12}, colors::text),
                                pure::top_margin(6, pure::hsize(240, pure::hold(pitch))),
                                pure::hold(pitch_val),
                                pure::top_margin(10, pure::hold(edits_lb)))))));

    // ---- waveform: 1M samples, Ctrl+wheel zooms down to single samples
    constexpr int        rate  = 44100;
    auto const           voice = make_voice(1'000'000, rate);
    pure::waveform_peaks peaks{voice};

    pure::scroller_options opts;
    opts.vertical = false;
    opts.zoom_x   = true;
    opts.max_zoom = 4000;
    auto wave     = pure::share(pure::scroller(pure::waveform(peaks, colors::wave, 1000.0), opts));
    auto status   = pure::share(
        pure::label("우클릭: 메뉴   Ctrl+휠: 줌   휠: 이동", {.size = 12}, colors::dim));

    struct wave_area : pure::proxy_base // right click: a context menu
    {
        explicit wave_area(pure::element_ptr s, std::shared_ptr<pure::label_element> st)
            : sub{std::move(s)}, status{std::move(st)}
        {
        }
        pure::element const& subject() const override { return *sub; }
        pure::element&       subject() override { return *sub; }
        bool                 wants_control() const override { return true; }
        bool                 click(pure::context const& ctx, pure::mouse_button btn) override
        {
            if (btn.kind == pure::mouse_button_kind::right && btn.down)
            {
                auto        st = status;
                pure::view& v  = ctx.view;
                pure::open_menu(
                    ctx,
                    {{"파일 열기…",
                      [st, &v] {
                          pure::open_file_dialog(
                              v,
                              {.title    = "오디오 열기",
                               .filters  = {{"오디오", "*.wav;*.flac;*.mp3"}, {"모든 파일", "*.*"}},
                               .multiple = true},
                              [st](std::vector<std::filesystem::path> files) {
                                  st->set_text(
                                      files.empty()
                                          ? std::string("열기: 취소")
                                          : "열기: " + std::to_string(files.size()) + "개, " +
                                                reinterpret_cast<char const*>(
                                                    files.front().filename().u8string().c_str()));
                              });
                      },
                      "Ctrl+O"},
                     {"다른 이름으로 저장…",
                      [st, &v] {
                          pure::save_file_dialog(
                              v,
                              {.title             = "프로젝트 저장",
                               .filters           = {{"프로젝트", "*.vsp"}},
                               .file_name         = "새 프로젝트",
                               .default_extension = "vsp"},
                              [st](std::filesystem::path path) {
                                  st->set_text(path.empty()
                                                   ? std::string("저장: 취소")
                                                   : "저장: " +
                                                         std::string(reinterpret_cast<char const*>(
                                                             path.u8string().c_str())));
                              });
                      },
                      "Ctrl+S"},
                     {"트랙 이름 바꾸기…",
                      [st, &v] {
                          auto name = pure::share(pure::text_box("보컬 1", {.size = 14}));
                          pure::open_dialog(
                              v,
                              "트랙 이름",
                              pure::share(pure::vtile(
                                  pure::label("새 이름을 입력하세요.", {.size = 13}, colors::dim),
                                  pure::top_margin(10, pure::hold(name)))),
                              {{"취소", {}, false, true},
                               {"확인",
                                [st, name] { st->set_text("이름: " + name->get_text()); },
                                true}});
                      }},
                     {"정보…",
                      [&v] {
                          pure::message_box(v,
                                            "pure",
                                            "pure 컨트롤 예제\nVulkan + HarfBuzz + FreeType",
                                            pure::message_kind::info);
                      }},
                     pure::menu_item::separator(),
                     {"선택 영역 재생", [st] { st->set_text("메뉴: 재생"); }, "Space"},
                     {"정규화", [st] { st->set_text("메뉴: 정규화"); }},
                     {"페이드 인", [st] { st->set_text("메뉴: 페이드 인"); }},
                     pure::menu_item::separator(),
                     {"스냅", [st] { st->set_text("메뉴: 스냅 전환"); }, "S", true, true},
                     {"분리 (준비 중)", nullptr, "", false}},
                    btn.pos);
                return true;
            }
            return proxy_base::click(ctx, btn);
        }
        pure::element_ptr                    sub;
        std::shared_ptr<pure::label_element> status;
    };

    auto body = pure::vtile(
        pure::layer(pure::box(colors::panel, 8), pure::margin({16, 16, 16, 16}, strip)),
        pure::top_margin(14, pure::vsize(20, pure::hold(status))),
        pure::top_margin(6, pure::layer(pure::box(colors::panel, 8), wave_area{wave, status})));

    win.content(pure::layer(pure::box(colors::background), pure::margin({16, 16, 16, 16}, body)));

    // closing asks first (an in-window modal dialog)
    bool asking = false;
    win.on_close([&] {
        if (asking) return;
        asking = true;
        pure::open_dialog(win,
                          "종료",
                          pure::share(pure::label("저장하지 않은 변경 사항이 있습니다. 종료할까요?",
                                                  {.size = 13},
                                                  colors::text)),
                          {{"취소", [&] { asking = false; }, false, true},
                           {"저장 안 함", [&] { app.stop(); }},
                           {"저장 후 종료", [&] { app.stop(); }, true}},
                          440);
    });
    return app.run();
}
