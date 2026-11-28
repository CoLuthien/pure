#include <pure/text/font.hpp>

#include "face_impl.hpp"
#include "font_lookup.hpp"

#include <cstdio>
#include <map>
#include <tuple>

namespace pure
{
namespace
{
using face_list = std::vector<std::shared_ptr<text::face>>;

void
add_face(face_list& faces, std::shared_ptr<text::face> f)
{
    if (!f) return;
    for (auto const& existing : faces)
        if (existing == f) return;
    faces.push_back(std::move(f));
}

std::shared_ptr<text::face>
resolve(std::string const& family, int weight, bool italic)
{
    if (text::looks_like_path(family)) return text::load_face(family, 0);
    if (auto file = text::find_font(family, weight, italic))
        return text::load_face(file->path, file->index);
    return nullptr;
}

// Requested face + platform fallbacks (same weight/slant), cached per style.
face_list const&
faces_for(font_descr const& d)
{
    using key_type = std::tuple<std::string, int, font_slant>;
    static std::map<key_type, face_list> cache;

    key_type key{d.family, d.weight, d.slant};
    if (auto it = cache.find(key); it != cache.end()) return it->second;

    bool const italic = d.slant == font_slant::italic;
    face_list  faces;
    if (!d.family.empty())
    {
        add_face(faces, resolve(d.family, d.weight, italic));
        if (faces.empty())
            std::fprintf(
                stderr, "pure: font '%s' not found, using the default font\n", d.family.c_str());
    }
    for (auto const& family : text::default_families())
        add_face(faces, resolve(family, d.weight, italic));

    if (faces.empty()) std::fprintf(stderr, "pure: no usable font found; text will not render\n");
    return cache[key] = std::move(faces);
}
} // namespace

struct font::impl
{
    font_descr   descr;
    face_list    faces;
    font_metrics metrics;
};

font::font() : font(font_descr{})
{
}

font::font(font_descr const& descr)
{
    auto p   = std::make_shared<impl>();
    p->descr = descr;
    p->faces = faces_for(descr);
    if (!p->faces.empty())
    {
        auto const& fi    = p->faces.front()->get_impl();
        float const scale = descr.size / float(fi.upem);
        p->metrics        = {fi.ascent * scale, fi.descent * scale, fi.line_gap * scale};
    }
    _impl = std::move(p);
}

font_descr const&
font::descr() const
{
    return _impl->descr;
}

float
font::size() const
{
    return _impl->descr.size;
}

font_metrics
font::metrics() const
{
    return _impl->metrics;
}

float
font::line_height() const
{
    auto const& m = _impl->metrics;
    return m.ascent + m.descent + m.leading;
}

std::vector<std::shared_ptr<text::face>> const&
font::faces() const
{
    return _impl->faces;
}
} // namespace pure
