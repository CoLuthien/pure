#pragma once

#include <pure/core/export.hpp>

namespace pure
{
struct version_info
{
    int major;
    int minor;
    int patch;
};

PURE_API version_info version() noexcept;
} // namespace pure
