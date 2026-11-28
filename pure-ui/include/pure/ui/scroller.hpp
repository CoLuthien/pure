#pragma once

#include <pure/ui/proxy.hpp>

#include <functional>

namespace pure
{
struct scroller_options
{
    bool  horizontal = true;  // scroll along x
    bool  vertical   = true;  // scroll along y
    bool  zoom_x     = false; // Ctrl+wheel zooms along x
    bool  zoom_y     = false; // Ctrl+wheel (Ctrl+Shift+wheel if both) zooms along y
    float min_zoom   = 0.05f;
    float max_zoom   = 64.0f;
    bool  scrollbars = true;
    float wheel_step = 48.0f; // logical units per wheel notch
};

// Shows part of a subject larger than itself: the subject is laid out at its
// full (content) size, shifted by the scroll offset and clipped.
//
//  - wheel: vertical; Shift+wheel or a horizontal wheel: horizontal
//  - middle-button drag: pan
//  - scrollbars: drag the thumb, click the track to page
//  - zoom (opt-in): the content box grows, the subject is laid out again at
//    the new size (nothing is stretched: text stays crisp), and the point
//    under the mouse stays put. A timeline maps time to x by its bounds.
//
// Content size per axis: the subject's minimum size times the zoom, at least
// the viewport. The subject gets wheel events first (e.g. a knob inside).
// Use canvas::clip_bounds() in a big subject to draw only what is visible.
class PURE_API basic_scroller : public proxy_base
{
public:
    explicit basic_scroller(scroller_options const& options = {}) : _options{options} {}

    point  offset() const { return _offset; }
    point  zoom() const { return _zoom; }
    extent content_size() const { return _content; } // as of the last layout/draw
    rect   viewport() const { return _viewport; }

    void scroll_to(point offset);                            // clamped to the content
    void set_zoom(point zoom);                               // keeps the viewport's center
    void zoom_at(point pos, float factor_x, float factor_y); // pos: window coordinates

    // After every change of offset or zoom (e.g. to keep a ruler in sync).
    std::function<void(basic_scroller const&)> on_view_change;

    // element
    view_limits limits(basic_context const& ctx) const override;
    void        prepare_subject(context& ctx) override;
    void        draw(context const& ctx) override;
    element*    hit_test(context const& ctx, point p, bool leaf, bool control) override;
    bool        wants_control() const override { return true; }
    bool        click(context const& ctx, mouse_button btn) override;
    void        drag(context const& ctx, mouse_button btn) override;
    bool        cursor(context const& ctx, point p, cursor_tracking status) override;
    bool        scroll(context const& ctx, point dir, point p) override;

private:
    struct bar
    {
        bool visible = false;
        rect track, thumb;
    };
    struct bars
    {
        bar v, h;
    };

    void geometry(basic_context const& ctx, rect const& viewport); // content size, clamp
    bars scrollbars() const;
    bool set_offset(point offset); // true if it changed
    void changed(context const* ctx);

    enum class drag_mode
    {
        none,
        vbar,
        hbar,
        pan,
        subject
    };

    scroller_options _options;
    point            _offset;
    point            _zoom = {1.0f, 1.0f};
    extent           _content;
    rect             _viewport;

    drag_mode _drag = drag_mode::none;
    point     _drag_start, _drag_offset; // pan: mouse / offset at the start
    float     _grab    = 0;              // thumb drag: mouse offset in the thumb
    bool      _hover_v = false, _hover_h = false;
};

template <concepts::Element Subject>
using scroller_element = proxy<Subject, basic_scroller>;

template <concepts::Element Subject>
inline auto
scroller(Subject&& subject, scroller_options const& options = {})
{
    return scroller_element<std::remove_cvref_t<Subject>>(std::forward<Subject>(subject), options);
}
} // namespace pure
