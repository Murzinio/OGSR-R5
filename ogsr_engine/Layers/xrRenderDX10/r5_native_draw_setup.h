#pragma once

// The draw setup paths of the frame being recorded (N9 brief I, Include/level_draw_setup.h).
// Recording runs on one thread. Latched once per frame, so every pass of a frame takes the same paths.
// Author: Claude Sonnet 5.6 (claude-sonnet-5-6).

#include "../../Include/level_draw_setup.h"
#include "../../Include/r5_diag_gate.h"

#include <windows.h>

namespace r5::native
{
// The mask of level_draw_setup bits. All paths on until latchDrawSetup() says otherwise.
inline unsigned gDrawSetup = ~0u;

inline bool drawSetup(unsigned path) noexcept { return (gDrawSetup & path) != 0u; }

inline void latchDrawSetup() noexcept
{
    static const unsigned offByLine = (r5_diag_gate::has("-r5_no_draw_prepare") ? level_draw_setup::kPrepared : 0u);
    static const bool cycle = r5_diag_gate::has("-r5_draw_setup_cycle");
    unsigned mask = ~0u;
    if (cycle)
    {
        static const double msPerTick = [] {
            LARGE_INTEGER frequency{};
            QueryPerformanceFrequency(&frequency);
            return frequency.QuadPart > 0 ? 1000.0 / static_cast<double>(frequency.QuadPart) : 0.0;
        }();
        LARGE_INTEGER now{};
        QueryPerformanceCounter(&now);
        mask = level_draw_setup::kCycleMasks[level_draw_setup::segment(static_cast<double>(now.QuadPart) * msPerTick)];
    }
    gDrawSetup = mask & ~offByLine;
}
} // namespace r5::native
