#include <pure/text/shaped_text.hpp>

#include <algorithm>
#include <cmath>

#include "face_impl.hpp"

namespace pure
{
namespace
{
struct codepoint
{
    char32_t      value;
    std::uint32_t offset; // byte offset in the UTF-8 string
};

// Lenient UTF-8 decoding: malformed bytes become U+FFFD.
std::vector<codepoint>
decode_utf8(std::string_view s)
{
    std::vector<codepoint> out;
    out.reserve(s.size());
    std::size_t i = 0;
    while (i < s.size())
    {
        auto const    start = i;
        unsigned char c     = static_cast<unsigned char>(s[i++]);
        char32_t      cp    = 0xFFFD;
        int           extra = 0;
        if (c < 0x80)
            cp = c;
        else if ((c >> 5) == 0x6)
            cp = c & 0x1F, extra = 1;
        else if ((c >> 4) == 0xE)
            cp = c & 0x0F, extra = 2;
        else if ((c >> 3) == 0x1E)
            cp = c & 0x07, extra = 3;

        for (int k = 0; k < extra; ++k)
        {
            if (i >= s.size() || (static_cast<unsigned char>(s[i]) >> 6) != 0x2)
            {
                cp = 0xFFFD;
                break;
            }
            cp = (cp << 6) | (static_cast<unsigned char>(s[i++]) & 0x3F);
        }
        out.push_back({cp, static_cast<std::uint32_t>(start)});
    }
    return out;
}

// Characters that should stay in the current run instead of picking a face:
// spaces, combining marks, joiners and variation selectors.
bool
is_neutral(char32_t cp)
{
    if (cp == ' ' || cp == '\t' || cp == 0x00A0 || cp == 0x200D || cp == 0x200C) return true;
    if (cp >= 0xFE00 && cp <= 0xFE0F) return true;
    auto const cat = hb_unicode_general_category(hb_unicode_funcs_get_default(), cp);
    return cat == HB_UNICODE_GENERAL_CATEGORY_NON_SPACING_MARK ||
           cat == HB_UNICODE_GENERAL_CATEGORY_SPACING_MARK ||
           cat == HB_UNICODE_GENERAL_CATEGORY_ENCLOSING_MARK;
}
} // namespace

struct shaped_text::data
{
    pure::font             font;
    float                  width = 0.0f;
    std::vector<glyph_run> runs;

    // caret stops: cluster start (byte offset) -> pen x, sorted by offset,
    // ending with {text size, width}
    struct stop
    {
        std::size_t offset;
        float       x;
    };
    std::vector<stop> stops;
};

shaped_text::shaped_text() : _data{std::make_shared<data>()}
{
}

shaped_text::shaped_text(pure::font const& f, std::string_view utf8)
{
    auto d  = std::make_shared<data>();
    d->font = f;

    auto const& faces = f.faces();
    auto const  cps   = decode_utf8(utf8);
    if (faces.empty() || cps.empty())
    {
        _data = std::move(d);
        return;
    }

    // 1. pick a face per codepoint: the first one that has it
    std::vector<std::size_t> face_of(cps.size(), 0);
    std::size_t              current = 0;
    for (std::size_t i = 0; i < cps.size(); ++i)
    {
        if (!is_neutral(cps[i].value))
        {
            current = 0; // primary face unless it lacks the character
            for (std::size_t k = 0; k < faces.size(); ++k)
            {
                if (faces[k]->has_char(cps[i].value))
                {
                    current = k;
                    break;
                }
            }
        }
        face_of[i] = current;
    }

    // 2. shape each same-face run, with the whole string as context
    hb_buffer_t* buf = hb_buffer_create();
    float        pen = 0.0f;
    std::size_t  i   = 0;
    while (i < cps.size())
    {
        std::size_t j = i;
        while (j < cps.size() && face_of[j] == face_of[i])
            ++j;

        auto const& face  = faces[face_of[i]];
        auto const& fi    = face->get_impl();
        auto const  begin = cps[i].offset;
        auto const  end   = j < cps.size() ? cps[j].offset : std::uint32_t(utf8.size());
        float const scale = f.size() / float(fi.upem);

        hb_buffer_clear_contents(buf);
        hb_buffer_add_utf8(buf, utf8.data(), int(utf8.size()), begin, int(end - begin));
        hb_buffer_guess_segment_properties(buf);
        hb_shape(fi.hb_font, buf, nullptr, 0);

        unsigned                   count = 0;
        hb_glyph_info_t const*     info  = hb_buffer_get_glyph_infos(buf, &count);
        hb_glyph_position_t const* pos   = hb_buffer_get_glyph_positions(buf, &count);

        glyph_run run{face, {}};
        run.glyphs.reserve(count);
        for (unsigned g = 0; g < count; ++g)
        {
            if (d->stops.empty() || d->stops.back().offset != info[g].cluster)
                d->stops.push_back({info[g].cluster, pen});
            run.glyphs.push_back({info[g].codepoint,                    // glyph index after shaping
                                  pen + float(pos[g].x_offset) * scale, //
                                  -float(pos[g].y_offset) * scale});    // HarfBuzz y is up
            pen += float(pos[g].x_advance) * scale;
        }
        d->runs.push_back(std::move(run));
        i = j;
    }
    hb_buffer_destroy(buf);

    d->width = pen;
    std::sort(d->stops.begin(), d->stops.end(), [](auto const& a, auto const& b) {
        return a.offset < b.offset;
    });
    d->stops.push_back({utf8.size(), pen});
    _data = std::move(d);
}

pure::font const&
shaped_text::get_font() const
{
    return _data->font;
}

float
shaped_text::width() const
{
    return _data->width;
}

text_metrics
shaped_text::metrics() const
{
    auto const   m = _data->font.metrics();
    text_metrics t;
    static_cast<font_metrics&>(t) = m;
    t.width                       = _data->width;
    return t;
}

std::vector<glyph_run> const&
shaped_text::runs() const
{
    return _data->runs;
}

bool
shaped_text::empty() const
{
    return _data->runs.empty();
}
} // namespace pure

namespace pure
{
float
shaped_text::caret_x(std::size_t byte_offset) const
{
    auto const& stops = _data->stops;
    if (stops.empty()) return 0.0f;
    // the last stop at or before the offset
    auto it =
        std::upper_bound(stops.begin(), stops.end(), byte_offset, [](std::size_t o, auto const& s) {
            return o < s.offset;
        });
    return it == stops.begin() ? stops.front().x : std::prev(it)->x;
}

std::size_t
shaped_text::hit(float x) const
{
    auto const& stops = _data->stops;
    if (stops.empty()) return 0;
    std::size_t best      = stops.front().offset;
    float       best_dist = std::abs(stops.front().x - x);
    for (auto const& s : stops)
    {
        float const d = std::abs(s.x - x);
        if (d < best_dist)
        {
            best      = s.offset;
            best_dist = d;
        }
    }
    return best;
}
} // namespace pure