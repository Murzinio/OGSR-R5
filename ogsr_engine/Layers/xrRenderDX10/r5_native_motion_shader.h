#pragma once

// G-buffer shaders of grass and moving trees that also write the motion (N9), so that
// their triangles are not drawn a second time for it. They are the G-buffer entries and
// the previous-frame vertex entries of WindMotion's texts, put together. Native DX12
// only, so they are here and not in the shared shader headers.
//
// The ID gets r5_gpu_scene::kMovedIdBit (0x20000000): the camera velocity pass leaves
// those pixels alone.
//
// Author: Claude Sonnet 5.6 (claude-sonnet-5-6, Claude Code), 2 January 2027.

#include "../../Include/level_wind_motion_shader.h"

#include <string>

namespace r5::native::motion_shader
{

// Entries VSGrassMotion and PSGrassMotion. b0, b1, t0..t2 as the G-buffer grass; b2 the
// previous wind (level_wind_motion::Constants).
inline std::string grass()
{
    std::string text = level_wind_motion::grassSource();
    text.append(R"(
#undef VSOutput
#undef PSMain

struct GrassMotionVertex
{
    GrassStage surface;
    float4 curClip : TEXCOORD5;
    float4 prevClip : TEXCOORD6;
};

GrassMotionVertex VSGrassMotion(GrassVertex input)
{
    GrassMotionVertex output;
    output.surface = VSGrass(input);
    output.curClip = output.surface.hpos;
    output.prevClip = VSGrassOld(input).hpos;
    return output;
}

struct GrassMotionPixel
{
    GrassPixel surface;
    float4 curClip : TEXCOORD5;
    float4 prevClip : TEXCOORD6;
};

struct GrassMotionOutput
{
    MeadowGbuffer surface;
    float2 velocity : SV_Target3;
};

GrassMotionOutput PSGrassMotion(GrassMotionPixel input)
{
    GrassMotionOutput output;
    output.surface = PSGrass(input.surface);
    output.surface.id |= 0x20000000u;
    MotionStage motion;
    motion.position = input.surface.hpos;
    motion.curClip = input.curClip;
    motion.prevClip = input.prevClip;
    output.velocity = PSMotion(motion);
    return output;
}
)");
    return text;
}

// Entries VSTreeMotion and PSTreeMotion, compiled with LEVEL_SURFACE_DEFERRED and one
// LEVEL_SURFACE_PIP_WIND_ variant, as the moving trees of the G-buffer pass; b2 the
// previous wind.
inline std::string tree()
{
    std::string text = level_wind_motion::treeSource();
    text.append(R"(
#undef VSOutput
#undef PSMain

struct TreeMotionVertex
{
    VSOutput surface;
    float4 curClip : TEXCOORD9;
    float4 prevClip : TEXCOORD10;
};

TreeMotionVertex VSTreeMotion(VSTreeInput input)
{
    TreeMotionVertex output;
    output.surface = VSTree(input);
    output.curClip = output.surface.position;
    output.prevClip = VSTreeOld(input).position;
    return output;
}

struct TreeMotionOutput
{
    PSOutput surface;
    float2 velocity : SV_Target3;
};

TreeMotionOutput PSTreeMotion(TreeMotionVertex input)
{
    TreeMotionOutput output;
    output.surface = PSMain(input.surface);
    output.surface.id |= 0x20000000u;
    MotionStage motion;
    motion.position = input.surface.position;
    motion.curClip = input.curClip;
    motion.prevClip = input.prevClip;
    output.velocity = PSMotion(motion);
    return output;
}
)");
    return text;
}

} // namespace r5::native::motion_shader
