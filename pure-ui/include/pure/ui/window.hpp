#pragma once

#include <pure/core/export.hpp>
#include <pure/core/point.hpp>
#include <pure/element/element.hpp>

#include <functional>
#include <memory>
#include <string_view>

namespace pure
{
class app;

// Top-level window: OS window (host) + Vulkan surface (gfx) + element tree.
// `size` and all element coordinates are logical units (1 = 1/96 inch).
class PURE_API window
{
public:
    window(app& a, std::string_view title, extent size = {800, 600});
    ~window();
    window(window const&)            = delete;
    window& operator=(window const&) = delete;

    void content(element_ptr e);

    template <concepts::Element E>
    void content(E&& e)
    {
        content(element_ptr(share(std::forward<E>(e))));
    }

    void on_close(std::function<void()> f); // default: app.stop()

    struct impl;

private:
    std::unique_ptr<impl> _impl;
};
} // namespace pure
