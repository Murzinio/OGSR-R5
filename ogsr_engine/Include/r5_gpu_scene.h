#pragma once
// N9: changes to the GPU work of the DX12 scene passes that leave the picture as it is. They are off
// with the fix switch gpu_scene (Include/r5_fix_switches.h); the motion of grass and moving trees is
// also off alone with gpu_motion. This file holds what its shaders and the renderer share.
//
// Author: Claude Sonnet 5.6 (claude-sonnet-5-6, Claude Code), 2 January 2027.

#include <cstdint>

namespace r5_gpu_scene
{
// Set in the G-buffer ID of every grass and moving tree pixel that wrote its motion there. The IDs
// with the top bit are other draws (rigid, skinned, hands, equipment), so under kMovedIdMask only
// these match. The HLSL of r5_native_motion_shader.h and of the camera velocity pass has the same two
// numbers.
inline constexpr std::uint32_t kMovedIdBit = 0x20000000u;
inline constexpr std::uint32_t kMovedIdMask = 0xA0000000u;
inline constexpr bool wroteItsMotion(std::uint32_t id) noexcept { return (id & kMovedIdMask) == kMovedIdBit; }
} // namespace r5_gpu_scene
