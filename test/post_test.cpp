#include "test.hpp"

#include <pure/ui.hpp>

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <thread>
#include <vector>

// app.post() from several worker threads: every function runs, on the UI
// thread, and per-thread posting order is kept. Headless: no window, no GPU.
void
post_tests()
{
    constexpr int threads    = 4;
    constexpr int per_thread = 2000;
    constexpr int total      = threads * per_thread;

    pure::app  a{0, nullptr, "post_test"};
    auto const ui_thread = std::this_thread::get_id();

    int  count    = 0; // touched only on the UI thread
    bool on_ui    = true;
    bool in_order = true;
    int  last_seen[threads];
    for (auto& v : last_seen)
        v = -1;

    // If post() were broken, run() would never return: fail instead of hanging.
    std::atomic<bool> done{false};
    std::thread       watchdog([&] {
        for (int i = 0; i < 100 && !done; ++i)
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        if (!done)
        {
            std::fprintf(stderr, "post_tests: timed out (%d of %d ran)\n", count, total);
            std::_Exit(3);
        }
    });

    std::vector<std::thread> workers;
    for (int t = 0; t < threads; ++t)
    {
        workers.emplace_back([&, t] {
            for (int i = 0; i < per_thread; ++i)
            {
                a.post([&, t, i] {
                    on_ui &= std::this_thread::get_id() == ui_thread;
                    in_order &= i == last_seen[t] + 1;
                    last_seen[t] = i;
                    if (++count == total) a.stop();
                });
            }
        });
    }

    a.run();
    done = true;
    for (auto& w : workers)
        w.join();
    watchdog.join();

    PURE_CHECK(count == total);
    PURE_CHECK(on_ui);
    PURE_CHECK(in_order);
}
