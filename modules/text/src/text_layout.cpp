#include <pure/text/text_layout_impl.hpp>

#include <map>
#include <tuple>

namespace pure
{
pure::font const&
resolve_font(font_descr const& d)
{
    using key = std::tuple<std::string, float, int, int>;
    static std::map<key, pure::font> cache;

    key  k{d.family, d.size, d.weight, static_cast<int>(d.slant)};
    auto it = cache.find(k);
    if (it == cache.end()) it = cache.emplace(std::move(k), pure::font{d}).first;
    return it->second;
}

namespace
{
std::shared_ptr<text_layout::impl const> const&
empty_layout()
{
    static auto const e = [] {
        auto p  = std::make_shared<text_layout::impl>();
        p->font = resolve_font(p->descr);
        return std::shared_ptr<text_layout::impl const>{std::move(p)};
    }();
    return e;
}
} // namespace

text_layout::text_layout() : _impl{empty_layout()}
{
}

text_layout::text_layout(std::string_view utf8, font_descr const& font)
{
    auto p    = std::make_shared<impl>();
    p->text   = std::string{utf8};
    p->descr  = font;
    p->font   = resolve_font(font);
    p->shaped = shaped_text{p->font, p->text};
    _impl     = std::move(p);
}

std::string const&
text_layout::text() const
{
    return _impl->text;
}

font_descr const&
text_layout::font() const
{
    return _impl->descr;
}

text_metrics
text_layout::metrics() const
{
    return _impl->shaped.metrics();
}

float
text_layout::caret_x(std::size_t byte_offset) const
{
    return _impl->shaped.caret_x(byte_offset);
}

std::size_t
text_layout::hit(float x) const
{
    return _impl->shaped.hit(x);
}

text_layout::impl const&
text_layout::get_impl() const
{
    return *_impl;
}

text_metrics
measure_text(std::string_view utf8, font_descr const& font)
{
    return shaped_text{resolve_font(font), utf8}.metrics();
}

font_metrics
measure_font(font_descr const& font)
{
    return resolve_font(font).metrics();
}
} // namespace pure
