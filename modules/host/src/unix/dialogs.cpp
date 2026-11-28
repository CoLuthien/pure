// System dialogs on Linux: not yet (xdg-desktop-portal FileChooser over
// D-Bus is the plan). Until then they behave as if cancelled.

#include <pure/host/dialogs.hpp>

#include <cstdio>

namespace pure::host
{
std::vector<std::filesystem::path>
run_file_dialog(std::uintptr_t, file_dialog_kind, file_dialog_options const&)
{
    std::fprintf(stderr, "pure: file dialogs are not implemented on this platform yet\n");
    return {};
}

message_result
run_message_box(
    std::uintptr_t, std::string_view title, std::string_view text, message_kind, message_buttons)
{
    std::fprintf(stderr,
                 "pure: %.*s: %.*s\n",
                 int(title.size()),
                 title.data(),
                 int(text.size()),
                 text.data());
    return message_result::cancel;
}
} // namespace pure::host
