#pragma once

#include <pure/ui/color.hpp>
#include <pure/ui/element.hpp>

#include <functional>
#include <string>
#include <vector>

namespace pure
{
class window;

struct dialog_button
{
    std::string           text;
    std::function<void()> action;          // after the dialog closed
    bool                  primary = false; // highlighted; Enter presses it
    bool                  cancel  = false; // Escape presses it
};

struct dialog_style
{
    color background = rgba(40, 40, 46);
    color border     = rgba(70, 70, 80);
    color title      = rgba(235, 235, 240);
    color button     = rgba(64, 64, 74);
    color primary    = rgba(80, 140, 230);
    color text       = rgba(235, 235, 240);
};

// An in-window modal dialog drawn by pure (settings, "save changes?", a
// name to enter...): a title, your content, and a row of buttons on the
// right. The rest of the window is dimmed and gets no input until it closes.
// A button closes the dialog, then runs its action; Enter presses the
// primary button and Escape the cancel one (unless the focused content uses
// the key); Tab moves the focus within it. The first focusable element in
// the content (e.g. a text box) gets the focus.
//
// Returns the dialog, e.g. to close it from the content:
// ctx.view.close_popup(*dialog).
PURE_API element_ptr open_dialog(view&                      owner,
                                 std::string                title,
                                 element_ptr                content,
                                 std::vector<dialog_button> buttons,
                                 float                      width = 420.0f,
                                 dialog_style const&        style = {});

PURE_API element_ptr open_dialog(window&                    owner,
                                 std::string                title,
                                 element_ptr                content,
                                 std::vector<dialog_button> buttons,
                                 float                      width = 420.0f,
                                 dialog_style const&        style = {});
} // namespace pure
