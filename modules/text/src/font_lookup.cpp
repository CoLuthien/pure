#include "font_lookup.hpp"

#include <algorithm>
#include <cctype>
#include <climits>
#include <cstdlib>
#include <filesystem>
#include <map>
#include <string_view>

#if defined(_WIN32)
#include <windows.h>
#endif

namespace pure::text
{
namespace
{
std::string
to_lower(std::string_view s)
{
    std::string out(s);
    for (auto& c : out)
        c = char(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

bool
ends_with(std::string_view s, std::string_view suffix)
{
    return s.size() >= suffix.size() && s.substr(s.size() - suffix.size()) == suffix;
}

struct installed_font
{
    std::string family; // lowercase
    int         weight = 400;
    bool        italic = false;
    font_file   file;
};

// "Segoe UI Semibold Italic" -> family "segoe ui", weight 600, italic.
// Style words are peeled off the end of the name.
void
parse_font_name(std::string_view name, installed_font& out)
{
    static std::map<std::string, int> const weights = {
        {"thin", 100},
        {"hairline", 100},
        {"extralight", 200},
        {"ultralight", 200},
        {"light", 300},
        {"semilight", 350},
        {"demilight", 350},
        {"regular", 400},
        {"normal", 400},
        {"book", 400},
        {"medium", 500},
        {"semibold", 600},
        {"demibold", 600},
        {"bold", 700},
        {"extrabold", 800},
        {"ultrabold", 800},
        {"black", 900},
        {"heavy", 900},
    };

    std::vector<std::string> words;
    std::size_t              start = 0;
    while (start < name.size())
    {
        auto const end = std::min(name.find(' ', start), name.size());
        if (end > start) words.emplace_back(name.substr(start, end - start));
        start = end + 1;
    }

    out.weight = 400;
    out.italic = false;
    while (words.size() > 1)
    {
        auto const w = to_lower(words.back());
        if (w == "italic" || w == "oblique")
            out.italic = true;
        else if (auto it = weights.find(w); it != weights.end())
            out.weight = it->second;
        else
            break;
        words.pop_back();
    }

    std::string family;
    for (auto const& w : words)
        family += (family.empty() ? "" : " ") + w;
    out.family = to_lower(family);
}

#if defined(_WIN32)

std::string
to_utf8(std::wstring_view w)
{
    if (w.empty()) return {};
    int const n =
        WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), nullptr, 0, nullptr, nullptr);
    std::string s(std::size_t(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), s.data(), n, nullptr, nullptr);
    return s;
}

std::string
windows_fonts_dir()
{
    wchar_t buf[MAX_PATH]{};
    UINT    n = GetWindowsDirectoryW(buf, MAX_PATH);
    return to_utf8(std::wstring_view(buf, n)) + "\\Fonts\\";
}

// Reads "<Name> (TrueType)" = "<file>" entries from the registry. HKLM holds
// system fonts (file names relative to %WINDIR%\Fonts), HKCU per-user fonts
// (full paths).
void
read_registry_fonts(HKEY root, std::vector<installed_font>& out)
{
    HKEY key = nullptr;
    if (RegOpenKeyExW(
            root, L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\Fonts", 0, KEY_READ, &key) !=
        ERROR_SUCCESS)
        return;

    std::string const fonts_dir = windows_fonts_dir();
    for (DWORD i = 0;; ++i)
    {
        wchar_t name[512];
        BYTE    data[1024];
        DWORD   name_len = 512, data_len = sizeof(data) - sizeof(wchar_t), type = 0;
        LONG    r = RegEnumValueW(key, i, name, &name_len, nullptr, &type, data, &data_len);
        if (r == ERROR_NO_MORE_ITEMS) break;
        if (r != ERROR_SUCCESS || type != REG_SZ) continue;

        std::string display = to_utf8(std::wstring_view(name, name_len));
        std::string file    = to_utf8(std::wstring_view(
            reinterpret_cast<wchar_t const*>(data),
            wcsnlen(reinterpret_cast<wchar_t const*>(data), data_len / sizeof(wchar_t))));
        if (file.find('\\') == std::string::npos && file.find('/') == std::string::npos)
            file = fonts_dir + file;

        // strip " (TrueType)" / " (OpenType)"
        if (auto paren = display.rfind(" ("); paren != std::string::npos) display.resize(paren);

        // "Cambria & Cambria Math" -> one face index per name in a collection
        int         index = 0;
        std::size_t start = 0;
        while (start <= display.size())
        {
            auto const     end = std::min(display.find(" & ", start), display.size());
            installed_font f;
            parse_font_name(std::string_view(display).substr(start, end - start), f);
            f.file = {file, index++};
            if (!f.family.empty()) out.push_back(std::move(f));
            start = end + 3;
        }
    }
    RegCloseKey(key);
}

std::vector<installed_font> const&
installed_fonts()
{
    static std::vector<installed_font> const fonts = [] {
        std::vector<installed_font> v;
        read_registry_fonts(HKEY_LOCAL_MACHINE, v);
        read_registry_fonts(HKEY_CURRENT_USER, v);
        return v;
    }();
    return fonts;
}

#else // Linux

// TODO: fontconfig. Until then, a few well-known locations.
std::vector<installed_font> const&
installed_fonts()
{
    static std::vector<installed_font> const fonts = [] {
        struct candidate
        {
            char const* family;
            int         weight;
            bool        italic;
            char const* path;
        };
        static candidate const candidates[] = {
            {"dejavu sans", 400, false, "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf"},
            {"dejavu sans", 700, false, "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf"},
            {"dejavu sans", 400, false, "/usr/share/fonts/TTF/DejaVuSans.ttf"},
            {"dejavu sans", 700, false, "/usr/share/fonts/TTF/DejaVuSans-Bold.ttf"},
            {"noto sans", 400, false, "/usr/share/fonts/truetype/noto/NotoSans-Regular.ttf"},
            {"noto sans", 700, false, "/usr/share/fonts/truetype/noto/NotoSans-Bold.ttf"},
            {"noto sans", 400, false, "/usr/share/fonts/noto/NotoSans-Regular.ttf"},
            {"noto sans cjk", 400, false, "/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc"},
            {"noto sans cjk", 400, false, "/usr/share/fonts/noto-cjk/NotoSansCJK-Regular.ttc"},
        };
        std::vector<installed_font> v;
        std::error_code             ec;
        for (auto const& c : candidates)
            if (std::filesystem::exists(c.path, ec))
                v.push_back({c.family, c.weight, c.italic, {c.path, 0}});
        return v;
    }();
    return fonts;
}

#endif
} // namespace

bool
looks_like_path(std::string const& s)
{
    auto const lower = to_lower(s);
    return s.find('/') != std::string::npos || s.find('\\') != std::string::npos ||
           ends_with(lower, ".ttf") || ends_with(lower, ".otf") || ends_with(lower, ".ttc");
}

std::optional<font_file>
find_font(std::string const& family, int weight, bool italic)
{
    auto const            wanted     = to_lower(family);
    installed_font const* best       = nullptr;
    int                   best_score = INT_MAX;
    for (auto const& f : installed_fonts())
    {
        if (f.family != wanted) continue;
        int const score = std::abs(f.weight - weight) + (f.italic != italic ? 1000 : 0);
        if (score < best_score)
        {
            best       = &f;
            best_score = score;
        }
    }
    if (!best) return std::nullopt;
    return best->file;
}

std::vector<std::string> const&
default_families()
{
#if defined(_WIN32)
    static std::vector<std::string> const families = {
        "Segoe UI",        // UI font
        "Malgun Gothic",   // Korean
        "Yu Gothic",       // Japanese
        "Microsoft YaHei", // Chinese
        "Segoe UI Symbol", // symbols
    };
#else
    static std::vector<std::string> const families = {"Noto Sans", "DejaVu Sans", "Noto Sans CJK"};
#endif
    return families;
}
} // namespace pure::text
