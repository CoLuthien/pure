#include "face_impl.hpp"

#include <cmath>
#include <filesystem>
#include <fstream>
#include <map>

namespace pure::text
{
// One FreeType library per process, shared by every face (see face::impl::library):
// it is freed only after the last face, regardless of static destruction order.
std::shared_ptr<FT_LibraryRec_>
ft_library()
{
    static std::shared_ptr<FT_LibraryRec_> const instance = [] {
        FT_Library lib = nullptr;
        if (FT_Init_FreeType(&lib) != 0) lib = nullptr;
        return std::shared_ptr<FT_LibraryRec_>(lib, [](FT_Library l) {
            if (l) FT_Done_FreeType(l);
        });
    }();
    return instance;
}

namespace
{
std::map<std::string, std::shared_ptr<face>>&
face_cache()
{
    static std::map<std::string, std::shared_ptr<face>> cache;
    return cache;
}

bool
read_file(std::string const& utf8_path, std::vector<unsigned char>& out)
{
    // via char8_t so the path is UTF-8 on Windows too (not the ANSI code page)
    std::filesystem::path const path{std::u8string(utf8_path.begin(), utf8_path.end())};
    std::ifstream               file(path, std::ios::binary | std::ios::ate);
    if (!file) return false;
    auto const size = static_cast<std::size_t>(file.tellg());
    out.resize(size);
    file.seekg(0);
    return static_cast<bool>(file.read(reinterpret_cast<char*>(out.data()), std::streamsize(size)));
}
} // namespace

face::impl::~impl()
{
    if (hb_font) hb_font_destroy(hb_font);
    if (hb_face) hb_face_destroy(hb_face);
    if (hb_blob) hb_blob_destroy(hb_blob);
    if (ft) FT_Done_Face(ft);
}

std::shared_ptr<face>
load_face(std::string const& path, int index)
{
    auto&      cache = face_cache();
    auto const key   = path + '#' + std::to_string(index);
    if (auto it = cache.find(key); it != cache.end()) return it->second;

    auto p     = std::make_unique<face::impl>();
    p->library = ft_library();
    if (!p->library || !read_file(path, p->data)) return cache[key] = nullptr;

    if (FT_New_Memory_Face(
            p->library.get(), p->data.data(), FT_Long(p->data.size()), index, &p->ft) != 0)
    {
        p->ft             = nullptr;
        return cache[key] = nullptr;
    }

    p->family  = p->ft->family_name ? p->ft->family_name : "";
    p->hb_blob = hb_blob_create(reinterpret_cast<char const*>(p->data.data()),
                                static_cast<unsigned>(p->data.size()),
                                HB_MEMORY_MODE_READONLY,
                                nullptr,
                                nullptr);
    p->hb_face = hb_face_create(p->hb_blob, static_cast<unsigned>(index));
    p->hb_font = hb_font_create(p->hb_face); // OpenType font functions
    p->upem    = hb_face_get_upem(p->hb_face);
    hb_font_set_scale(p->hb_font, int(p->upem), int(p->upem));

    hb_font_extents_t extents{};
    hb_font_get_h_extents(p->hb_font, &extents);
    p->ascent   = float(extents.ascender);
    p->descent  = float(-extents.descender);
    p->line_gap = float(extents.line_gap);

    return cache[key] = std::make_shared<face>(std::move(p));
}

face::face(std::unique_ptr<impl> i) : _impl{std::move(i)}
{
}

face::~face() = default;

std::string const&
face::family() const
{
    return _impl->family;
}

bool
face::has_char(char32_t codepoint) const
{
    hb_codepoint_t glyph = 0;
    return hb_font_get_nominal_glyph(_impl->hb_font, codepoint, &glyph) && glyph != 0;
}

glyph_bitmap
face::rasterize(std::uint32_t glyph, float pixel_size) const
{
    FT_Face ft = _impl->ft;
    // 72 DPI: one point = one pixel, so the char size is the pixel size.
    if (FT_Set_Char_Size(ft, 0, FT_F26Dot6(std::lround(pixel_size * 64.0f)), 72, 72) != 0)
        return {};

    // Outlines only (embedded bitmaps look out of place when scaled), light
    // hinting (vertical only: keeps HarfBuzz's horizontal advances valid).
    FT_Int32 const flags = FT_LOAD_RENDER | FT_LOAD_TARGET_LIGHT;
    if (FT_Load_Glyph(ft, glyph, flags | FT_LOAD_NO_BITMAP) != 0 &&
        FT_Load_Glyph(ft, glyph, flags) != 0)
        return {};

    FT_Bitmap const& bm = ft->glyph->bitmap;
    glyph_bitmap     out;
    out.width  = int(bm.width);
    out.height = int(bm.rows);
    out.left   = ft->glyph->bitmap_left;
    out.top    = ft->glyph->bitmap_top;
    out.pixels.resize(std::size_t(out.width) * std::size_t(out.height));

    for (int y = 0; y < out.height; ++y)
    {
        unsigned char const* row = bm.buffer + std::ptrdiff_t(y) * bm.pitch;
        std::uint8_t*        dst = out.pixels.data() + std::size_t(y) * std::size_t(out.width);
        switch (bm.pixel_mode)
        {
        case FT_PIXEL_MODE_GRAY:
            for (int x = 0; x < out.width; ++x)
                dst[x] = row[x];
            break;
        case FT_PIXEL_MODE_MONO:
            for (int x = 0; x < out.width; ++x)
                dst[x] = (row[x >> 3] & (0x80 >> (x & 7))) ? 255 : 0;
            break;
        default: // e.g. color (BGRA) bitmaps: not supported yet
            return {};
        }
    }
    return out;
}
} // namespace pure::text
