// app.post() on Win32: a message-only window on the UI thread is woken with
// PostMessage. A window message (unlike PostThreadMessage) is also delivered
// while the OS runs a modal loop, e.g. during a live window resize.

#include <pure/host/native_window.hpp>

#include "../post_queue.hpp"

#include <windows.h>

#include <mutex>
#include <stdexcept>

namespace pure::host
{
namespace
{
constexpr wchar_t class_name[] = L"pure.dispatcher";
constexpr UINT    wm_post      = WM_APP + 1;

post_queue queue;
std::mutex hwnd_mutex;
HWND       dispatcher_hwnd = nullptr; // guarded by hwnd_mutex

LRESULT CALLBACK
dispatcher_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    if (msg == wm_post)
    {
        queue.run();
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

HINSTANCE
this_module()
{
    HMODULE module = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                           GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCWSTR>(&dispatcher_proc),
                       &module);
    return module;
}
} // namespace

void
init_event_loop()
{
    std::lock_guard lock{hwnd_mutex};
    if (dispatcher_hwnd) return;

    static bool const registered = [] {
        WNDCLASSEXW wc{};
        wc.cbSize        = sizeof(wc);
        wc.lpfnWndProc   = dispatcher_proc;
        wc.hInstance     = this_module();
        wc.lpszClassName = class_name;
        return RegisterClassExW(&wc) != 0;
    }();
    if (!registered) throw std::runtime_error("pure: RegisterClassExW (dispatcher) failed");

    dispatcher_hwnd = CreateWindowExW(
        0, class_name, L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, this_module(), nullptr);
    if (!dispatcher_hwnd) throw std::runtime_error("pure: CreateWindowExW (dispatcher) failed");
}

void
shutdown_event_loop()
{
    std::lock_guard lock{hwnd_mutex};
    if (dispatcher_hwnd) DestroyWindow(dispatcher_hwnd);
    dispatcher_hwnd = nullptr;
    queue.clear();
}

void
post(std::function<void()> fn)
{
    std::lock_guard lock{hwnd_mutex}; // keeps the window alive while posting
    if (!dispatcher_hwnd) return;     // no event loop (yet / anymore): dropped
    if (queue.push(std::move(fn))) PostMessageW(dispatcher_hwnd, wm_post, 0, 0);
}
} // namespace pure::host
