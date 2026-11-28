#include <pure/host/native_window.hpp>

#include <windows.h>
#include <imm.h>

#include <algorithm>
#include <windowsx.h>

#include <cstdlib>
#include <cstring>
#include <cwchar>
#include <stdexcept>
#include <string>

namespace pure::host
{
namespace
{
constexpr wchar_t  class_name[] = L"pure.window";
constexpr UINT_PTR redraw_timer = 1; // request_redraw_after

LRESULT CALLBACK window_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);

// The module (DLL) that contains this code.
HINSTANCE
this_module()
{
    HMODULE module = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                           GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCWSTR>(&window_proc),
                       &module);
    return module;
}

void
register_window_class()
{
    static bool const registered = [] {
        SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);

        WNDCLASSEXW wc{};
        wc.cbSize        = sizeof(wc);
        wc.style         = CS_DBLCLKS;
        wc.lpfnWndProc   = window_proc;
        wc.hInstance     = this_module();
        wc.hCursor       = LoadCursorW(nullptr, IDC_ARROW);
        wc.lpszClassName = class_name;
        if (!RegisterClassExW(&wc)) throw std::runtime_error("pure: RegisterClassExW failed");
        return true;
    }();
    (void)registered;
}

std::wstring
widen(std::string_view s)
{
    if (s.empty()) return {};
    int const    n = MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0);
    std::wstring w(static_cast<std::size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), w.data(), n);
    return w;
}

std::string
narrow(wchar_t const* w, int n)
{
    if (n <= 0) return {};
    int const   len = WideCharToMultiByte(CP_UTF8, 0, w, n, nullptr, 0, nullptr, nullptr);
    std::string s(static_cast<std::size_t>(len), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w, n, s.data(), len, nullptr, nullptr);
    return s;
}

// The IME's composition string (GCS_COMPSTR / GCS_RESULTSTR) as UTF-16.
std::wstring
ime_string(HIMC imc, DWORD which)
{
    LONG const bytes = ImmGetCompositionStringW(imc, which, nullptr, 0);
    if (bytes <= 0) return {};
    std::wstring w(static_cast<std::size_t>(bytes) / sizeof(wchar_t), L'\0');
    ImmGetCompositionStringW(imc, which, w.data(), DWORD(bytes));
    return w;
}

int
current_modifiers()
{
    int mods = 0;
    if (GetKeyState(VK_SHIFT) < 0) mods |= mod_shift;
    if (GetKeyState(VK_CONTROL) < 0) mods |= mod_control;
    if (GetKeyState(VK_MENU) < 0) mods |= mod_alt;
    if (GetKeyState(VK_LWIN) < 0 || GetKeyState(VK_RWIN) < 0) mods |= mod_super;
    return mods;
}

key_code
translate_key(WPARAM vk)
{
    if ((vk >= '0' && vk <= '9') || (vk >= 'A' && vk <= 'Z')) return static_cast<key_code>(vk);
    switch (vk)
    {
    case VK_SPACE:
        return key_code::space;
    case VK_ESCAPE:
        return key_code::escape;
    case VK_RETURN:
        return key_code::enter;
    case VK_TAB:
        return key_code::tab;
    case VK_BACK:
        return key_code::backspace;
    case VK_LEFT:
        return key_code::left;
    case VK_RIGHT:
        return key_code::right;
    case VK_UP:
        return key_code::up;
    case VK_DOWN:
        return key_code::down;
    case VK_HOME:
        return key_code::home;
    case VK_END:
        return key_code::end;
    case VK_PRIOR:
        return key_code::page_up;
    case VK_NEXT:
        return key_code::page_down;
    case VK_INSERT:
        return key_code::insert;
    case VK_DELETE:
        return key_code::del;
    default:
        return key_code::unknown;
    }
}

// PURE_SCALE_FACTOR multiplies the DPI scale (debugging aid).
float
user_scale_factor()
{
    static float const factor = [] {
        char buf[32]{};
        if (!GetEnvironmentVariableA("PURE_SCALE_FACTOR", buf, sizeof(buf))) return 1.0f;
        float const f = std::strtof(buf, nullptr);
        return f > 0.0f ? f : 1.0f;
    }();
    return factor;
}

float
dpi_to_scale(UINT dpi)
{
    return dpi / float(USER_DEFAULT_SCREEN_DPI) * user_scale_factor();
}
} // namespace

struct native_window::impl
{
    explicit impl(window_listener& l) : listener{l} {}

    ~impl()
    {
        active = false;
        if (hwnd)
        {
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
            DestroyWindow(hwnd);
        }
    }

    impl(impl const&)            = delete;
    impl& operator=(impl const&) = delete;

    void mouse_button_event(bool down, mouse_button_kind kind, LPARAM lp, int clicks)
    {
        if (down)
            SetCapture(hwnd);
        else
            ReleaseCapture();

        mouse_button btn;
        btn.down       = down;
        btn.kind       = kind;
        btn.num_clicks = clicks;
        btn.modifiers  = current_modifiers();
        btn.pos        = mouse_pos(lp);
        listener.on_mouse_button(btn);
    }

    // client pixels -> logical units
    point to_logical(int x, int y) const { return {x / scale, y / scale}; }
    point mouse_pos(LPARAM lp) const { return to_logical(GET_X_LPARAM(lp), GET_Y_LPARAM(lp)); }

    LRESULT handle(UINT msg, WPARAM wp, LPARAM lp)
    {
        switch (msg)
        {
        case WM_ERASEBKGND:
            return 1; // Vulkan paints everything

        case WM_PAINT:
            ValidateRect(hwnd, nullptr);
            listener.on_paint();
            return 0;

        case WM_TIMER:
            if (wp == redraw_timer)
            {
                KillTimer(hwnd, redraw_timer);
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            break;

        case WM_SIZE:
            if (wp == SIZE_MINIMIZED)
                listener.on_resize({0.0f, 0.0f});
            else
                listener.on_resize({float(LOWORD(lp)), float(HIWORD(lp))});
            return 0;

        case WM_DPICHANGED: {
            scale = dpi_to_scale(LOWORD(wp));
            listener.on_scale(scale);
            // then resize to the suggested rect (-> WM_SIZE)
            auto const* r = reinterpret_cast<RECT const*>(lp);
            SetWindowPos(hwnd,
                         nullptr,
                         r->left,
                         r->top,
                         r->right - r->left,
                         r->bottom - r->top,
                         SWP_NOZORDER | SWP_NOACTIVATE);
            return 0;
        }

        case WM_CLOSE:
            listener.on_close();
            return 0; // the owner decides

        case WM_MOUSEMOVE:
            if (!tracking_leave)
            {
                TRACKMOUSEEVENT tme{sizeof(tme), TME_LEAVE, hwnd, 0};
                tracking_leave = TrackMouseEvent(&tme) != FALSE;
            }
            listener.on_cursor(mouse_pos(lp));
            return 0;

        case WM_MOUSELEAVE:
            tracking_leave = false;
            listener.on_mouse_leave();
            return 0;

        case WM_LBUTTONDOWN:
            mouse_button_event(true, mouse_button_kind::left, lp, 1);
            return 0;
        case WM_LBUTTONDBLCLK:
            mouse_button_event(true, mouse_button_kind::left, lp, 2);
            return 0;
        case WM_LBUTTONUP:
            mouse_button_event(false, mouse_button_kind::left, lp, 1);
            return 0;
        case WM_MBUTTONDOWN:
            mouse_button_event(true, mouse_button_kind::middle, lp, 1);
            return 0;
        case WM_MBUTTONUP:
            mouse_button_event(false, mouse_button_kind::middle, lp, 1);
            return 0;
        case WM_RBUTTONDOWN:
            mouse_button_event(true, mouse_button_kind::right, lp, 1);
            return 0;
        case WM_RBUTTONDBLCLK:
            mouse_button_event(true, mouse_button_kind::right, lp, 2);
            return 0;
        case WM_RBUTTONUP:
            mouse_button_event(false, mouse_button_kind::right, lp, 1);
            return 0;

        case WM_MOUSEWHEEL:
        case WM_MOUSEHWHEEL: {
            float const delta = GET_WHEEL_DELTA_WPARAM(wp) / float(WHEEL_DELTA);
            POINT       p{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)}; // screen coords
            ScreenToClient(hwnd, &p);
            point const d = msg == WM_MOUSEWHEEL ? point{0.0f, delta} : point{delta, 0.0f};
            listener.on_scroll(d, to_logical(p.x, p.y));
            return 0;
        }

        case WM_KEYDOWN:
        case WM_SYSKEYDOWN:
        case WM_KEYUP:
        case WM_SYSKEYUP: {
            if (wp == VK_PROCESSKEY) break; // the IME consumed it (composition messages follow)
            bool const up = msg == WM_KEYUP || msg == WM_SYSKEYUP;
            key_info   k;
            k.key       = translate_key(wp);
            k.action    = up                 ? key_action::release
                          : (lp & (1 << 30)) ? key_action::repeat
                                             : key_action::press;
            k.modifiers = current_modifiers();
            listener.on_key(k);
            if (msg == WM_SYSKEYDOWN || msg == WM_SYSKEYUP) break; // keep Alt+F4 etc.
            return 0;
        }

        case WM_CHAR: {
            auto const unit = static_cast<char32_t>(wp);
            if (unit >= 0xD800 && unit <= 0xDBFF) // high surrogate
            {
                high_surrogate = unit;
                return 0;
            }
            char32_t cp = unit;
            if (unit >= 0xDC00 && unit <= 0xDFFF && high_surrogate)
                cp = 0x10000 + ((high_surrogate - 0xD800) << 10) + (unit - 0xDC00);
            high_surrogate = 0;
            if (cp >= 32 && cp != 127) listener.on_text(cp);
            return 0;
        }

            // ------------------------------------------------------------ IME
            // The composition is drawn by the text element itself (inline), so
            // the IME's own composition window is suppressed; its candidate
            // window stays, placed at the caret.

        case WM_SYSCOMMAND:
            // Alt pressed alone would enter menu mode and swallow the next key
            // (there is no menu bar). Alt+Space (window menu) and Alt+F4 stay.
            if ((wp & 0xFFF0) == SC_KEYMENU && lp == 0) return 0;
            break;

        case WM_IME_SETCONTEXT:
            lp &= ~LPARAM(ISC_SHOWUICOMPOSITIONWINDOW);
            break; // DefWindowProc with the composition window hidden

        case WM_IME_STARTCOMPOSITION:
            place_ime_windows();
            return 0; // no default composition window

        case WM_IME_COMPOSITION: {
            HIMC imc = ImmGetContext(hwnd);
            if (!imc) break;
            if (lp & GCS_RESULTSTR) // committed: deliver as text
            {
                auto const result = ime_string(imc, GCS_RESULTSTR);
                listener.on_composition({}); // the preedit is replaced by the text
                for (std::size_t i = 0; i < result.size(); ++i)
                {
                    char32_t cp = result[i];
                    if (cp >= 0xD800 && cp <= 0xDBFF && i + 1 < result.size())
                        cp = 0x10000 + ((cp - 0xD800) << 10) + (char32_t(result[++i]) - 0xDC00);
                    if (cp >= 32) listener.on_text(cp);
                }
            }
            if (lp & GCS_COMPSTR)
            {
                auto const       comp = ime_string(imc, GCS_COMPSTR);
                composition_info info;
                info.text      = narrow(comp.data(), int(comp.size()));
                LONG const pos = (lp & GCS_CURSORPOS)
                                     ? ImmGetCompositionStringW(imc, GCS_CURSORPOS, nullptr, 0)
                                     : LONG(comp.size());
                info.cursor = narrow(comp.data(), std::clamp(int(pos), 0, int(comp.size()))).size();
                listener.on_composition(info);
            }
            ImmReleaseContext(hwnd, imc);
            place_ime_windows();
            return 0; // handled: no WM_IME_CHAR / WM_CHAR for the result
        }

        case WM_IME_ENDCOMPOSITION:
            listener.on_composition({});
            return 0;

        case WM_SETCURSOR:
            if (LOWORD(lp) == HTCLIENT)
            {
                SetCursor(cursor);
                return TRUE;
            }
            break;
        }
        return DefWindowProcW(hwnd, msg, wp, lp);
    }

    // Composition / candidate windows at the caret (ime_area, logical units).
    void place_ime_windows()
    {
        HIMC imc = ImmGetContext(hwnd);
        if (!imc) return;
        LONG const left   = LONG(ime_area.left * scale);
        LONG const top    = LONG(ime_area.top * scale);
        LONG const bottom = LONG(ime_area.bottom * scale);

        COMPOSITIONFORM comp{};
        comp.dwStyle      = CFS_POINT;
        comp.ptCurrentPos = {left, top};
        ImmSetCompositionWindow(imc, &comp);

        CANDIDATEFORM cand{};
        cand.dwIndex      = 0;
        cand.dwStyle      = CFS_EXCLUDE; // below the caret, never over it
        cand.ptCurrentPos = {left, bottom};
        cand.rcArea       = {left, top, left + 1, bottom};
        ImmSetCandidateWindow(imc, &cand);
        ImmReleaseContext(hwnd, imc);
    }

    window_listener& listener;
    HWND             hwnd           = nullptr;
    float            scale          = 1.0f;  // logical -> physical
    bool             active         = false; // dispatch events only after show()
    char32_t         high_surrogate = 0;
    bool             tracking_leave = false; // TrackMouseEvent(TME_LEAVE) armed
    rect             ime_area;               // caret, logical units
    HCURSOR          cursor = LoadCursorW(nullptr, IDC_ARROW);
};

namespace
{
LRESULT CALLBACK
window_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    if (msg == WM_NCCREATE)
    {
        auto* self =
            static_cast<native_window::impl*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
        self->hwnd = hwnd;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }

    auto* self = reinterpret_cast<native_window::impl*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (self && self->active) return self->handle(msg, wp, lp);

    if (msg == WM_PAINT) ValidateRect(hwnd, nullptr); // avoid a WM_PAINT storm
    return DefWindowProcW(hwnd, msg, wp, lp);
}
} // namespace

native_window::native_window(window_options const& options, window_listener& listener)
    : _impl{std::make_unique<impl>(listener)}
{
    register_window_class();

    DWORD style = WS_OVERLAPPEDWINDOW;
    if (!options.resizable) style &= ~(WS_THICKFRAME | WS_MAXIMIZEBOX);

    // options.size is in logical units -> outer window size in pixels at `dpi`
    auto const outer_size = [&](UINT dpi) {
        float const s = dpi_to_scale(dpi);
        RECT        r{0, 0, LONG(options.size.width * s), LONG(options.size.height * s)};
        AdjustWindowRectExForDpi(&r, style, FALSE, 0, dpi);
        return r;
    };

    UINT const dpi   = GetDpiForSystem();
    RECT const r     = outer_size(dpi);
    auto const title = widen(options.title);
    HWND       hwnd  = CreateWindowExW(0,
                                       class_name,
                                       title.c_str(),
                                       style,
                                       CW_USEDEFAULT,
                                       CW_USEDEFAULT,
                                       r.right - r.left,
                                       r.bottom - r.top,
                                       nullptr,
                                       nullptr,
                                       this_module(),
                                       _impl.get());
    if (!hwnd) throw std::runtime_error("pure: CreateWindowExW failed");
    ImmAssociateContextEx(hwnd, nullptr, 0); // IME off until text is edited

    // The window may have landed on a monitor whose DPI differs from the system's.
    UINT const window_dpi = GetDpiForWindow(hwnd);
    _impl->scale          = dpi_to_scale(window_dpi);
    if (window_dpi != dpi)
    {
        RECT const wr = outer_size(window_dpi);
        SetWindowPos(hwnd,
                     nullptr,
                     0,
                     0,
                     wr.right - wr.left,
                     wr.bottom - wr.top,
                     SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    }
}

native_window::~native_window() = default;

native_window_handle
native_window::handle() const
{
    return {native_platform::win32, this_module(), reinterpret_cast<std::uintptr_t>(_impl->hwnd)};
}

extent
native_window::size() const
{
    RECT r{};
    GetClientRect(_impl->hwnd, &r);
    return {float(r.right - r.left), float(r.bottom - r.top)};
}

float
native_window::scale() const
{
    return _impl->scale;
}

void
native_window::show()
{
    _impl->active = true;
    ShowWindow(_impl->hwnd, SW_SHOW);
    UpdateWindow(_impl->hwnd); // first WM_PAINT right away
}

void
native_window::title(std::string_view title)
{
    SetWindowTextW(_impl->hwnd, widen(title).c_str());
}

void
native_window::request_redraw()
{
    InvalidateRect(_impl->hwnd, nullptr, FALSE);
}

void
native_window::request_redraw_after(int milliseconds)
{
    SetTimer(_impl->hwnd, redraw_timer, UINT(std::max(milliseconds, 1)), nullptr);
}

void
native_window::enable_text_input(bool enable)
{
    // No input context = no IME: keys arrive as plain keys (shortcuts work in
    // any input language); the default context comes back for text editing.
    ImmAssociateContextEx(_impl->hwnd, nullptr, enable ? IACE_DEFAULT : 0);
}

void
native_window::text_input_area(rect const& area)
{
    if (area == _impl->ime_area) return;
    _impl->ime_area = area;
    _impl->place_ime_windows();
}

void
native_window::cursor(cursor_type type)
{
    LPCWSTR id = IDC_ARROW;
    switch (type)
    {
    case cursor_type::arrow:
        id = IDC_ARROW;
        break;
    case cursor_type::ibeam:
        id = IDC_IBEAM;
        break;
    case cursor_type::hand:
        id = IDC_HAND;
        break;
    case cursor_type::h_resize:
        id = IDC_SIZEWE;
        break;
    case cursor_type::v_resize:
        id = IDC_SIZENS;
        break;
    }
    _impl->cursor = LoadCursorW(nullptr, id);
    SetCursor(_impl->cursor); // now, not at the next mouse move
}

int
keyboard_modifiers()
{
    return current_modifiers();
}

std::string
clipboard_text()
{
    std::string text;
    if (!OpenClipboard(nullptr)) return text;
    if (HANDLE data = GetClipboardData(CF_UNICODETEXT))
    {
        if (auto const* w = static_cast<wchar_t const*>(GlobalLock(data)))
        {
            text = narrow(w, int(wcslen(w)));
            GlobalUnlock(data);
        }
    }
    CloseClipboard();
    return text;
}

void
set_clipboard_text(std::string_view utf8)
{
    auto const w = widen(utf8);
    if (!OpenClipboard(nullptr)) return;
    EmptyClipboard();
    if (HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, (w.size() + 1) * sizeof(wchar_t)))
    {
        auto* dst = static_cast<wchar_t*>(GlobalLock(mem));
        std::memcpy(dst, w.c_str(), (w.size() + 1) * sizeof(wchar_t));
        GlobalUnlock(mem);
        if (!SetClipboardData(CF_UNICODETEXT, mem))
            GlobalFree(mem); // owned by the system on success
    }
    CloseClipboard();
}

int
run_event_loop()
{
    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0)
    {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return static_cast<int>(msg.wParam);
}

void
stop_event_loop()
{
    PostQuitMessage(0);
}
} // namespace pure::host
