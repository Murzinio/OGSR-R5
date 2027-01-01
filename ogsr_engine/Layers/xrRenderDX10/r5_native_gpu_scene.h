#pragma once
// The switches of Include/r5_gpu_scene.h for the native renderer. Render thread.
//
// Author: Claude Sonnet 5.6 (claude-sonnet-5-6, Claude Code), 2 January 2027.

#include "../../Include/r5_diag_gate.h"
#include "../../Include/r5_gpu_scene.h"
#include "../../Include/r5_timing.h"

#include <cstdio>

namespace r5::native::gpu_scene
{
inline unsigned offByLine()
{
    static const unsigned off = [] {
        unsigned bits = 0;
        for (unsigned i = 0; i < r5_gpu_scene::kItemCount; ++i)
            if (r5_diag_gate::has(r5_gpu_scene::kOffSwitches[i]))
                bits |= 1u << i;
        return bits;
    }();
    return off;
}

inline bool cycle()
{
    static const bool on = r5_diag_gate::has(r5_gpu_scene::kCycleSwitch);
    return on;
}

// For what is decided when a resource is made: false only with the off switch.
inline bool allowed(r5_gpu_scene::Item item) { return (offByLine() & item) == 0u; }

inline unsigned frameItems = r5_gpu_scene::kAll;

// Fixes the items of the frame about to be recorded.
inline void latch(std::uint32_t frame)
{
    static const bool told = [] {
        if (offByLine() != 0u || cycle())
        {
            char line[96];
            std::snprintf(line, sizeof(line), "R5GPUSCENE off=%x cycle=%d block=%u", offByLine(), cycle() ? 1 : 0,
                r5_gpu_scene::kCycleFrames);
            r5_timing::log(line);
        }
        return true;
    }();
    (void)told;
    frameItems = r5_gpu_scene::items(offByLine(), cycle(), frame);
}

// Whether the item is on in the frame being recorded.
inline bool on(r5_gpu_scene::Item item) { return (frameItems & item) != 0u && allowed(item); }
} // namespace r5::native::gpu_scene
