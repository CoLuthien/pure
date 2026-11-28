#pragma once

#include <pure/ui/export.hpp>

#include <memory>
#include <string_view>

namespace pure
{
struct app_access; // internal

class PURE_API app
{
public:
    app(int argc, char* argv[], std::string_view name);
    ~app();
    app(app const&)            = delete;
    app& operator=(app const&) = delete;

    int  run();
    void stop();

    struct impl;

private:
    friend struct app_access;

    std::unique_ptr<impl> _impl;
};
} // namespace pure
