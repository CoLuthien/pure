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

app::impl::impl(std::string_view name_) : name{name_}, device{device_config(name)}
{
}

app::app(int /*argc*/, char* /*argv*/[], std::string_view name)
    : _impl{std::make_unique<impl>(name)}
{
}

app::~app() = default;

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
} // namespace pure
