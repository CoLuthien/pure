#pragma once

#include <pure/ui/export.hpp>

#include <string>
#include <string_view>

namespace pure
{
// The system clipboard, as UTF-8 text (UI thread).
PURE_API std::string clipboard_text();
PURE_API void        set_clipboard_text(std::string_view utf8);
} // namespace pure
