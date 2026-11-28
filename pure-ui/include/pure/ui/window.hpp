#pragma once

#include <pure/ui/export.hpp>
#include <pure/ui/point.hpp>
#include <pure/ui/element.hpp>
#include <pure/ui/frame.hpp>

#include <cstdint>
#include <functional>
#include <memory>
#include <string_view>

namespace pure
{
class app;

// Top-level window: OS window (host) + Vulkan surface (gfx) + element tree.
// `size` and all element coordinates are logical units (1 = 1/96 inch).
class PURE_API window
{
public:
    window(app& a, std::string_view title, extent size = {800, 600});
    ~window();
    window(window const&)            = delete;
    window& operator=(window const&) = delete;

    void content(element_ptr e);

    template <concepts::Element E>
    void content(E&& e)
    {
        content(element_ptr(share(std::forward<E>(e))));
    }

    void on_close(std::function<void()> f); // default: app.stop()

    // Keys no element used (the focused element gets them first, e.g. a text
    // box takes Ctrl+Z while it has something to undo): the place for the
    // application's shortcuts such as its own undo. Return true if handled.
    // Not called while a menu or dialog is open.
    void on_key(std::function<bool(key_info const&)> f);

    // Called once per display frame, before drawing. Returning true asks for
    // the next frame too, so the window redraws at the display's refresh rate
    // (vsync) for as long as it returns true; return false to go idle. The
    // place to pull live data (e.g. meters from an engine thread) into the
    // elements. Set it, or call animate(), to start the frames.
    void on_frame(std::function<bool(frame_info const&)> f);
    void animate(); // request the next frame (e.g. after on_frame went idle)

    // Keyboard focus from the program (see view::focus).
    bool focus(element const& e);
    void clear_focus();

    // What elements see of this window (ctx.view): popups, dialogs, redraws.
    pure::view& get_view();

    // The OS window (HWND on Windows), for OS features pure does not cover.
    std::uintptr_t native_handle() const;

    struct impl;

private:
    std::unique_ptr<impl> _impl;
};
} // namespace pure
