#pragma once

#include <pure/ui/dialogs.hpp>

#include <cstdint>
#include <filesystem>
#include <vector>

namespace pure::host
{
// Blocking: run the OS dialog (a nested modal loop keeps windows painting and
// posted work running) and return. owner: the native window (HWND / ...), or 0.

enum class file_dialog_kind
{
    open,
    save,
    folder
};

std::vector<std::filesystem::path> run_file_dialog(std::uintptr_t             owner,
                                                   file_dialog_kind           kind,
                                                   file_dialog_options const& options);

message_result run_message_box(std::uintptr_t   owner,
                               std::string_view title,
                               std::string_view text,
                               message_kind     kind,
                               message_buttons  buttons);
} // namespace pure::host
