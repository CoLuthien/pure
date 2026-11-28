#pragma once

#include <pure/ui/app.hpp>

#include <pure/gfx/render_device.hpp>

#include <string>
#include <string_view>

namespace pure
{
struct app::impl
{
    explicit impl(std::string_view name_);

    std::string        name; // must outlive device (app_name points into it)
    gfx::render_device device;
};

// Lets pure-ui internals (window) reach the app's state.
struct app_access
{
    static app::impl& get(app& a) { return *a._impl; }
};
} // namespace pure
