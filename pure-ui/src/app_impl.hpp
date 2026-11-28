#pragma once

#include <pure/ui/app.hpp>

#include <pure/gfx/render_device.hpp>

#include <optional>
#include <string>
#include <string_view>

namespace pure
{
struct app::impl
{
    explicit impl(std::string_view name_) : name{name_} {}

    // Created with the first window, so an app without windows (e.g. a test,
    // or a tool that only posts work) needs no GPU.
    gfx::render_device& device();

    std::string                       name; // must outlive device (app_name points into it)
    std::optional<gfx::render_device> render_device;
};

// Lets pure-ui internals (window) reach the app's state.
struct app_access
{
    static app::impl& get(app& a) { return *a._impl; }
};
} // namespace pure
