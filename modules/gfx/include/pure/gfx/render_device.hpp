#pragma once

#include <pure/core/export.hpp>

#include <memory>

namespace pure::gfx
{
struct render_device_config
{
    char const* app_name          = "pure";
    bool        enable_validation = false;
};

// One per application: VkInstance, physical/logical device, queues, allocator.
class PURE_API render_device
{
public:
    explicit render_device(render_device_config const& config = {});
    ~render_device();
    render_device(render_device const&)            = delete;
    render_device& operator=(render_device const&) = delete;

    struct impl;
    impl& get_impl() { return *_impl; } // internal (render_surface)

private:
    std::unique_ptr<impl> _impl;
};
} // namespace pure::gfx
