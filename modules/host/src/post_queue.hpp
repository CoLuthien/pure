#pragma once

#include <cstdio>
#include <deque>
#include <exception>
#include <functional>
#include <mutex>

namespace pure::host
{
// Thread-safe FIFO of functions to run on the UI thread. Platform code
// supplies the wake-up: push() returns true when the queue was empty, i.e.
// when the UI thread must be woken (one wake-up per batch, not per item).
class post_queue
{
public:
    bool push(std::function<void()> fn)
    {
        std::lock_guard lock{_mutex};
        bool const      was_empty = _queue.empty();
        _queue.push_back(std::move(fn));
        return was_empty;
    }

    // UI thread. Runs everything queued so far; functions posted while
    // running wait for the next wake-up.
    void run()
    {
        std::deque<std::function<void()>> batch;
        {
            std::lock_guard lock{_mutex};
            batch.swap(_queue);
        }
        for (auto& fn : batch)
        {
            // Exceptions must not unwind through the OS (e.g. a window procedure).
            try
            {
                fn();
            }
            catch (std::exception const& e)
            {
                std::fprintf(stderr, "pure: exception in a posted function: %s\n", e.what());
            }
            catch (...)
            {
                std::fprintf(stderr, "pure: unknown exception in a posted function\n");
            }
        }
    }

    void clear()
    {
        std::lock_guard lock{_mutex};
        _queue.clear();
    }

private:
    std::mutex                        _mutex;
    std::deque<std::function<void()>> _queue;
};
} // namespace pure::host
