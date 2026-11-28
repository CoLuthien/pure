#pragma once

#include <pure/ui/export.hpp>

#include <filesystem>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace pure
{
class view;
class window;

// ---------------------------------------------------------------------------- system dialogs
//
// The operating system's own dialogs, modal to the window. They return
// through the callback (on the UI thread) once closed; the window keeps
// drawing and posted work keeps running meanwhile. pure only picks paths:
// reading and writing the files is the application's.
//
// The owner is a window, or the view in an element's context (ctx.view).

struct file_filter
{
    std::string name;     // e.g. "Audio"
    std::string patterns; // e.g. "*.wav;*.flac"
};

struct file_dialog_options
{
    std::string              title;
    std::vector<file_filter> filters;
    std::filesystem::path    folder;            // where it starts (empty: the system's choice)
    std::string              file_name;         // save: suggested name
    std::string              default_extension; // save: added if the user types none (e.g. "wav")
    bool                     multiple = false;  // open: allow several files
};

using paths_callback = std::function<void(std::vector<std::filesystem::path>)>; // empty: cancelled
using path_callback  = std::function<void(std::filesystem::path)>;              // empty: cancelled

PURE_API void open_file_dialog(view&                      owner,
                               file_dialog_options const& options,
                               paths_callback             done);
PURE_API void save_file_dialog(view& owner, file_dialog_options const& options, path_callback done);
PURE_API void folder_dialog(view& owner, file_dialog_options const& options, path_callback done);

enum class message_kind
{
    info,
    warning,
    error,
    question
};

enum class message_buttons
{
    ok,
    ok_cancel,
    yes_no,
    yes_no_cancel
};

enum class message_result
{
    ok,
    cancel, // also: closed with Escape or the close box
    yes,
    no
};

PURE_API void message_box(view&                               owner,
                          std::string_view                    title,
                          std::string_view                    text,
                          message_kind                        kind    = message_kind::info,
                          message_buttons                     buttons = message_buttons::ok,
                          std::function<void(message_result)> done    = {});

// The same, owned by a window.
PURE_API void open_file_dialog(window&                    owner,
                               file_dialog_options const& options,
                               paths_callback             done);
PURE_API void save_file_dialog(window&                    owner,
                               file_dialog_options const& options,
                               path_callback              done);
PURE_API void folder_dialog(window& owner, file_dialog_options const& options, path_callback done);
PURE_API void message_box(window&                             owner,
                          std::string_view                    title,
                          std::string_view                    text,
                          message_kind                        kind    = message_kind::info,
                          message_buttons                     buttons = message_buttons::ok,
                          std::function<void(message_result)> done    = {});
} // namespace pure
