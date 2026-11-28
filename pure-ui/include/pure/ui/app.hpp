#pragma once

#include <pure/ui/export.hpp>

#include <functional>
#include <memory>
#include <string_view>

namespace pure
{
struct app_access; // internal

// The application and its event loop. The thread that creates the app is the
// UI thread: windows, elements and everything else in pure are used from it
// only (nothing is locked). Other threads hand work over with post().
class PURE_API app
{
public:
    app(int argc, char* argv[], std::string_view name);
    ~app();
    app(app const&)            = delete;
    app& operator=(app const&) = delete;

    int  run();  // runs the event loop until stop()
    void stop(); // UI thread

    // Thread-safe. Queues `f` to run on the UI thread inside run(), in posting
    // order. Use it to apply results from worker threads to the UI. Functions
    // still queued when the app is destroyed are dropped.
    void post(std::function<void()> f);

    struct impl;

private:
    friend struct app_access;

    std::unique_ptr<impl> _impl;
};
} // namespace pure
