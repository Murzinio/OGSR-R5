#pragma once

// N9 brief I: cheaper draw setup. Each path below is on by default and has an off switch behind
// -r5_diag; off records the frame as before. Std only (unit tested).
// Author: Claude Sonnet 5.6 (claude-sonnet-5-6).

namespace level_draw_setup
{
// The paths as bits of a mask.
inline constexpr unsigned kPrepared = 1u; // -r5_no_draw_prepare: material handles looked up once
inline constexpr unsigned kDelta = 2u;    // -r5_no_draw_delta: only what differs from the draw before
inline constexpr unsigned kCasters = 4u;  // -r5_no_shadow_constants: shadow matrix only when it changes, heap only for cut-outs
inline constexpr unsigned kPose = 8u;     // -r5_no_pose_share: one upload per bone pose for G-buffer, velocity and shadows
inline constexpr unsigned kOpaque = 16u;  // -r5_no_opaque_ps: G-buffer draws without an alpha test take a shader without one
inline constexpr unsigned kModeSamples = 32u; // -r5_no_mode_samples: t7..t10 are read only in the modes that use them
} // namespace level_draw_setup
