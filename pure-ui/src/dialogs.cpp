// System dialogs: run by the host from the event loop (not inside the
// element event that asked for them), then reported through the callback.

#include <pure/ui/dialogs.hpp>
#include <pure/ui/view.hpp>
#include <pure/ui/window.hpp>

#include <pure/host/dialogs.hpp>
#include <pure/host/native_window.hpp>

namespace pure
{
namespace
{
void
run_files(view&                      owner,
          host::file_dialog_kind     kind,
          file_dialog_options const& options,
          paths_callback             done)
{
    std::uintptr_t const h = owner.native_handle();
    host::post([h, kind, options, done = std::move(done)] {
        auto paths = host::run_file_dialog(h, kind, options);
        if (done) done(std::move(paths));
    });
}
} // namespace

void
open_file_dialog(view& owner, file_dialog_options const& options, paths_callback done)
{
    run_files(owner, host::file_dialog_kind::open, options, std::move(done));
}

void
save_file_dialog(view& owner, file_dialog_options const& options, path_callback done)
{
    run_files(owner, host::file_dialog_kind::save, options, [done = std::move(done)](auto paths) {
        if (done) done(paths.empty() ? std::filesystem::path{} : paths.front());
    });
}

void
folder_dialog(view& owner, file_dialog_options const& options, path_callback done)
{
    run_files(owner, host::file_dialog_kind::folder, options, [done = std::move(done)](auto paths) {
        if (done) done(paths.empty() ? std::filesystem::path{} : paths.front());
    });
}

void
message_box(view&                               owner,
            std::string_view                    title,
            std::string_view                    text,
            message_kind                        kind,
            message_buttons                     buttons,
            std::function<void(message_result)> done)
{
    std::uintptr_t const h = owner.native_handle();
    host::post([h,
                title = std::string(title),
                text  = std::string(text),
                kind,
                buttons,
                done = std::move(done)] {
        auto const r = host::run_message_box(h, title, text, kind, buttons);
        if (done) done(r);
    });
}

void
open_file_dialog(window& owner, file_dialog_options const& options, paths_callback done)
{
    open_file_dialog(owner.get_view(), options, std::move(done));
}

void
save_file_dialog(window& owner, file_dialog_options const& options, path_callback done)
{
    save_file_dialog(owner.get_view(), options, std::move(done));
}

void
folder_dialog(window& owner, file_dialog_options const& options, path_callback done)
{
    folder_dialog(owner.get_view(), options, std::move(done));
}

void
message_box(window&                             owner,
            std::string_view                    title,
            std::string_view                    text,
            message_kind                        kind,
            message_buttons                     buttons,
            std::function<void(message_result)> done)
{
    message_box(owner.get_view(), title, text, kind, buttons, std::move(done));
}
} // namespace pure
