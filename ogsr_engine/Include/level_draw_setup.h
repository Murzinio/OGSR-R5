#pragma once

// N9 brief I: cheaper draw setup. Each path below is on by default and has an off switch behind
// -r5_diag; off records the frame as before. Std only (unit tested).
// Author: Claude Sonnet 5.6 (claude-sonnet-5-6).

#include <cstdint>

namespace level_draw_setup
{
// The paths as bits of a mask.
inline constexpr unsigned kPrepared = 1u; // -r5_no_draw_prepare: material handles looked up once
inline constexpr unsigned kDelta = 2u;    // -r5_no_draw_delta: only what differs from the draw before
inline constexpr unsigned kCasters = 4u;  // -r5_no_shadow_constants: shadow matrix only when it changes, heap only for cut-outs
inline constexpr unsigned kPose = 8u;     // -r5_no_pose_share: one upload per bone pose for G-buffer, velocity and shadows

// -r5_draw_setup_cycle measures the paths in one run: the mask follows the clock of the frame rows,
// ten segments of kSegmentMs, mirrored so that a slow drift cancels out.
inline constexpr double kSegmentMs = 4000.0;
inline constexpr unsigned kCycleMasks[] = {0u, 1u, 3u, 7u, 15u, 15u, 7u, 3u, 1u, 0u};
inline constexpr unsigned kCycleSegments = sizeof kCycleMasks / sizeof kCycleMasks[0];

// The segment of a QueryPerformanceCounter time in ms.
inline unsigned segment(double ms) noexcept
{
    return ms > 0.0 ? static_cast<unsigned>(static_cast<std::uint64_t>(ms / kSegmentMs) % kCycleSegments) : 0u;
}
} // namespace level_draw_setup
