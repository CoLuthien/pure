#include <pure/ui/clipboard.hpp>
#include <pure/ui/input.hpp>

#include <pure/host/native_window.hpp>

namespace pure
{
std::string
clipboard_text()
{
    return host::clipboard_text();
}

void
set_clipboard_text(std::string_view utf8)
{
    host::set_clipboard_text(utf8);
}

int
keyboard_modifiers()
{
    return host::keyboard_modifiers();
}
} // namespace pure
