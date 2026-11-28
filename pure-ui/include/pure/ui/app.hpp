#pragma once

#include <pure/core/export.hpp>

#include <memory>
#include <string_view>

namespace pure
{
namespace gfx
{
class render_device;
}

class PURE_API app
{
public:
    app(int argc, char* argv[], std::string_view name);
    ~app();
    app(app const&)            = delete;
    app& operator=(app const&) = delete;

    int  run();
    void stop();

    gfx::render_device& device();

    struct impl;

private:
    std::unique_ptr<impl> _impl;
};
} // namespace pure
