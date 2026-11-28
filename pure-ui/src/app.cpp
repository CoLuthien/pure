#include <pure/ui/app.hpp>

#include <pure/gfx/render_device.hpp>
#include <pure/host/native_window.hpp>

#include <string>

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

struct app::impl
{
    explicit impl(std::string_view name_) : name{name_}, device{device_config(name)} {}

    std::string        name; // must outlive device (app_name points into it)
    gfx::render_device device;
};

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

gfx::render_device&
app::device()
{
    return _impl->device;
}
} // namespace pure
