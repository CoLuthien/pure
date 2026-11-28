#include <pure/core/version.hpp>

namespace pure
{
version_info
version() noexcept
{
    return {PURE_VERSION_MAJOR, PURE_VERSION_MINOR, PURE_VERSION_PATCH};
}
} // namespace pure
