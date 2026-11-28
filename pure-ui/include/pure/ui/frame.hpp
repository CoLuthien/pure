#pragma once

#include <pure/ui/export.hpp>

#include <cstdint>

namespace pure
{
// The display frame being produced. Frames follow the display's refresh
// (vsync) while something animates, and stop entirely when nothing does.
struct frame_info
{
    double        time  = 0.0; // seconds, monotonic (same clock for every window)
    double        delta = 0.0; // seconds since the window's previous frame (0 on the first)
    std::uint64_t index = 0;   // frames drawn by this window so far
};

// The frame being drawn right now (UI thread): use it in element::draw()
// and window::on_frame() to advance animations by time, not by frame count.
PURE_API frame_info const& current_frame();
} // namespace pure
