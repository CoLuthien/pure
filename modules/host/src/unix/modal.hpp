// What the Linux system dialogs need from the window-system backend
// (Wayland, X11), which implements these.
#pragma once

#include <cstdint>
#include <functional>
#include <string>

namespace pure::host
{
// UI thread, from inside the event loop. Runs the loop until done() is
// true (or the loop is stopped): windows keep painting and posted work
// keeps running, but input and close requests are held back, as if the
// windows were disabled by a modal dialog.
void run_modal_loop(std::function<bool()> const& done);

// Any thread: makes the loop look at done() again.
void wake_event_loop();

// The window as the desktop portal names a dialog's parent
// ("x11:<id, hex>" or "wayland:<exported handle>"); empty when it cannot
// be told. Released once the dialog is closed.
std::string acquire_parent_handle(std::uintptr_t owner);
void        release_parent_handle(std::uintptr_t owner);
} // namespace pure::host
