#include "app_impl.hpp"

#include <pure/host/native_window.hpp>

namespace pure
{
namespace
{
gfx::render_device_config
device_config(std::string const& name)
{
    gfx::render_device_config config;
    config.app_name = name.c_str();
#if !defined(NDEBUG)
    config.enable_validation = true;
#endif
    return config;
}
} // namespace

gfx::render_device&
app::impl::device()
{
    if (!render_device) render_device.emplace(device_config(name));
    return *render_device;
}

app::app(int /*argc*/, char* /*argv*/[], std::string_view name)
    : _impl{std::make_unique<impl>(name)}
{
    host::init_event_loop(); // this thread becomes the UI thread
}

app::~app()
{
    host::shutdown_event_loop();
}

int
app::run()
{
    return host::run_event_loop();
}

void
app::stop()
{
    host::stop_event_loop();
}

void
app::post(std::function<void()> f)
{
    host::post(std::move(f));
}
} // namespace pure
