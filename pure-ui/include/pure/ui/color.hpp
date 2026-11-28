#pragma once

#include <cstdint>

namespace pure
{
struct color
{
    float red   = 0.0f;
    float green = 0.0f;
    float blue  = 0.0f;
    float alpha = 1.0f;

    constexpr color opacity(float a) const { return {red, green, blue, a}; }

    friend constexpr bool operator==(color const&, color const&) = default;
};

constexpr color
rgba(std::uint8_t r, std::uint8_t g, std::uint8_t b, std::uint8_t a = 255)
{
    return {r / 255.0f, g / 255.0f, b / 255.0f, a / 255.0f};
}

namespace colors
{
inline constexpr color black       = {0.0f, 0.0f, 0.0f, 1.0f};
inline constexpr color white       = {1.0f, 1.0f, 1.0f, 1.0f};
inline constexpr color transparent = {0.0f, 0.0f, 0.0f, 0.0f};
} // namespace colors
} // namespace pure
