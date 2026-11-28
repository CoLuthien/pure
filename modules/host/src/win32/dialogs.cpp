// System dialogs on Win32: the Common Item Dialog (IFileOpenDialog /
// IFileSaveDialog) and MessageBoxW.

#include <pure/host/dialogs.hpp>

#include <windows.h>
#include <shobjidl.h>

#include <string>

namespace pure::host
{
namespace
{
std::wstring
widen(std::string_view s)
{
    if (s.empty()) return {};
    int const    n = MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0);
    std::wstring w(std::size_t(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), w.data(), n);
    return w;
}

HWND
owner_window(std::uintptr_t owner)
{
    HWND const h = reinterpret_cast<HWND>(owner);
    return h && IsWindow(h) ? h : nullptr;
}

// COM for the calling (UI) thread, apartment-threaded as the shell needs.
struct com_scope
{
    HRESULT hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    ~com_scope()
    {
        if (SUCCEEDED(hr)) CoUninitialize();
    }
};

template <typename T>
struct com_ptr
{
    T* p = nullptr;
    ~com_ptr()
    {
        if (p) p->Release();
    }
    T*  operator->() const { return p; }
    T** put() { return &p; }
};

std::filesystem::path
path_of(IShellItem* item)
{
    std::filesystem::path result;
    PWSTR                 name = nullptr;
    if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &name)))
    {
        result = std::filesystem::path{name};
        CoTaskMemFree(name);
    }
    return result;
}
} // namespace

std::vector<std::filesystem::path>
run_file_dialog(std::uintptr_t owner, file_dialog_kind kind, file_dialog_options const& o)
{
    std::vector<std::filesystem::path> result;
    com_scope                          com;

    com_ptr<IFileDialog> dlg;
    REFCLSID clsid = kind == file_dialog_kind::save ? CLSID_FileSaveDialog : CLSID_FileOpenDialog;
    if (FAILED(CoCreateInstance(clsid,
                                nullptr,
                                CLSCTX_INPROC_SERVER,
                                IID_IFileDialog,
                                reinterpret_cast<void**>(dlg.put()))))
        return result;

    FILEOPENDIALOGOPTIONS flags = 0;
    dlg->GetOptions(&flags);
    flags |= FOS_FORCEFILESYSTEM | FOS_NOCHANGEDIR;
    if (kind == file_dialog_kind::folder) flags |= FOS_PICKFOLDERS;
    if (kind == file_dialog_kind::open && o.multiple) flags |= FOS_ALLOWMULTISELECT;
    if (kind == file_dialog_kind::save) flags |= FOS_OVERWRITEPROMPT;
    dlg->SetOptions(flags);

    if (!o.title.empty()) dlg->SetTitle(widen(o.title).c_str());

    // filters (kept alive until Show returns)
    std::vector<std::wstring>      names, specs;
    std::vector<COMDLG_FILTERSPEC> filters;
    if (kind != file_dialog_kind::folder && !o.filters.empty())
    {
        for (auto const& f : o.filters)
        {
            names.push_back(widen(f.name));
            specs.push_back(widen(f.patterns));
        }
        for (std::size_t i = 0; i < names.size(); ++i)
            filters.push_back({names[i].c_str(), specs[i].c_str()});
        dlg->SetFileTypes(UINT(filters.size()), filters.data());
        dlg->SetFileTypeIndex(1);
    }
    if (!o.default_extension.empty())
    {
        std::string ext = o.default_extension;
        if (ext.front() == '.') ext.erase(0, 1);
        dlg->SetDefaultExtension(widen(ext).c_str());
    }
    if (!o.file_name.empty()) dlg->SetFileName(widen(o.file_name).c_str());
    if (!o.folder.empty())
    {
        com_ptr<IShellItem> folder;
        if (SUCCEEDED(SHCreateItemFromParsingName(o.folder.wstring().c_str(),
                                                  nullptr,
                                                  IID_IShellItem,
                                                  reinterpret_cast<void**>(folder.put()))))
            dlg->SetFolder(folder.p);
    }

    if (FAILED(dlg->Show(owner_window(owner)))) return result; // cancelled (or failed)

    if (kind == file_dialog_kind::open && o.multiple)
    {
        com_ptr<IFileOpenDialog> open;
        com_ptr<IShellItemArray> items;
        if (SUCCEEDED(
                dlg->QueryInterface(IID_IFileOpenDialog, reinterpret_cast<void**>(open.put()))) &&
            SUCCEEDED(open->GetResults(items.put())))
        {
            DWORD count = 0;
            items->GetCount(&count);
            for (DWORD i = 0; i < count; ++i)
            {
                com_ptr<IShellItem> item;
                if (SUCCEEDED(items->GetItemAt(i, item.put())))
                    if (auto p = path_of(item.p); !p.empty()) result.push_back(std::move(p));
            }
        }
    }
    else
    {
        com_ptr<IShellItem> item;
        if (SUCCEEDED(dlg->GetResult(item.put())))
            if (auto p = path_of(item.p); !p.empty()) result.push_back(std::move(p));
    }
    return result;
}

message_result
run_message_box(std::uintptr_t   owner,
                std::string_view title,
                std::string_view text,
                message_kind     kind,
                message_buttons  buttons)
{
    UINT flags = MB_SETFOREGROUND;
    switch (kind)
    {
    case message_kind::info:
        flags |= MB_ICONINFORMATION;
        break;
    case message_kind::warning:
        flags |= MB_ICONWARNING;
        break;
    case message_kind::error:
        flags |= MB_ICONERROR;
        break;
    case message_kind::question:
        flags |= MB_ICONQUESTION;
        break;
    }
    switch (buttons)
    {
    case message_buttons::ok:
        flags |= MB_OK;
        break;
    case message_buttons::ok_cancel:
        flags |= MB_OKCANCEL;
        break;
    case message_buttons::yes_no:
        flags |= MB_YESNO;
        break;
    case message_buttons::yes_no_cancel:
        flags |= MB_YESNOCANCEL;
        break;
    }
    HWND const h = owner_window(owner);
    flags |= h ? MB_APPLMODAL : MB_TASKMODAL;
    switch (MessageBoxW(h, widen(text).c_str(), widen(title).c_str(), flags))
    {
    case IDOK:
        return message_result::ok;
    case IDYES:
        return message_result::yes;
    case IDNO:
        return message_result::no;
    default:
        return message_result::cancel;
    }
}
} // namespace pure::host
