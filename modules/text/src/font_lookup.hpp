#pragma once

#include <optional>
#include <string>
#include <vector>

namespace pure::text
{
struct font_file
{
    std::string path; // UTF-8
    int         index = 0;
};

// Finds the installed font file closest to (family, weight, italic).
// Family matching is case-insensitive and exact.
std::optional<font_file> find_font(std::string const& family, int weight, bool italic);

// Platform UI font first, then fallbacks for other scripts.
std::vector<std::string> const& default_families();

// "C:/x/y.ttf", "fonts/a.otf", ... rather than a family name.
bool looks_like_path(std::string const& s);
} // namespace pure::text
