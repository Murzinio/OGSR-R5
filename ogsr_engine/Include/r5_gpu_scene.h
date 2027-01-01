#pragma once
// N9: changes to the GPU work of the DX12 scene passes that leave the picture as it is. Each has an
// off switch, seen only with -r5_diag, that brings back the earlier commands. -r5_gpu_scene_cycle
// alternates them by frame number, so one start can time every change off, on, on, off.
//
// Author: Claude Sonnet 5.6 (claude-sonnet-5-6, Claude Code), 2 January 2027.

#include <cstdint>

namespace r5_gpu_scene
{
enum Item : unsigned
{
    kStencilClear = 1u << 0, // shadow maps: depth and stencil cleared together
    kForwardSwap = 1u << 1, // forward drawing: gamma conversions without the two full-screen copies
    kDistortionSwap = 1u << 2, // distortion: the combined image is not copied back into the scene
    kGbufferMotion = 1u << 3, // grass and moving trees write their motion in the G-buffer pass
};
inline constexpr unsigned kItemCount = 4;
inline constexpr unsigned kAll = (1u << kItemCount) - 1u;

// The off switch of each item, in bit order.
inline constexpr const char* kOffSwitches[kItemCount] = {"-r5_no_stencil_clear", "-r5_no_forward_swap",
    "-r5_no_distortion_swap", "-r5_no_gbuffer_motion"};
inline constexpr const char* kCycleSwitch = "-r5_gpu_scene_cycle";

// With kGbufferMotion, set in the G-buffer ID of every grass and moving tree pixel. The IDs with the
// top bit are other draws (rigid, skinned, hands, equipment), so under kMovedIdMask only these match.
// The HLSL of r5_native_motion_shader.h and of the camera velocity pass has the same two numbers.
inline constexpr std::uint32_t kMovedIdBit = 0x20000000u;
inline constexpr std::uint32_t kMovedIdMask = 0xA0000000u;
inline constexpr bool wroteItsMotion(std::uint32_t id) noexcept { return (id & kMovedIdMask) == kMovedIdBit; }

// Frames of one block of the cycle.
inline constexpr std::uint32_t kCycleFrames = 128;

// The items that are on in `frame`. In a cycle each item in turn has four blocks: off, on, on, off,
// with all others on. An item switched off on the line stays off.
inline constexpr unsigned items(unsigned offByLine, bool cycle, std::uint32_t frame) noexcept
{
    unsigned on = kAll & ~offByLine;
    if (cycle)
    {
        const std::uint32_t block = (frame / kCycleFrames) % (4u * kItemCount);
        const std::uint32_t step = block % 4u;
        if (step == 0u || step == 3u)
            on &= ~(1u << (block / 4u));
    }
    return on;
}
} // namespace r5_gpu_scene
