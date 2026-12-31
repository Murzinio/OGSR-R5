#pragma once

// Stock 3dss_zwrite uses the VS clip position for coverage and loads the
// saved world depth at that raster pixel. 3dss_base.vs and 3dss_reticle.vs
// both use the same skinned position and unjittered m_WVP.

#include "level_reticle.h"

#include <cstddef>
#include <vector>

namespace level_scope_depth
{

// Packs the homogeneous clip position produced for each vertex of the scope depth stream.
struct Vertex
{
    level_reticle::Vec4 clip;
};

// The caller checks the stock E[0]/E[1] pair before publishing a draw.
// Use the original VS vertices even if a colour path changes its geometry.
inline bool buildVertices(const level_reticle::Stream& stream, std::vector<Vertex>& out)
{
    out.clear();
    for (const auto& draw : stream.draws)
    {
        const auto& input = draw.inputVertices;
        if ((input.size() % 3u) != 0u)
        {
            out.clear();
            return false;
        }
        for (const auto& v : input)
        {
            if (!level_reticle::isFiniteVec4(v.hpos))
            {
                out.clear();
                return false;
            }
            out.push_back({v.hpos});
        }
    }
    return true;
}

} // namespace level_scope_depth

namespace level_scope_depth_shader
{
inline constexpr char source[] = R"hlsl(
Texture2D<float> worldDepth : register(t0);

float4 VSMain(float4 clip : POSITION) : SV_Position
{
    return clip;
}

float PSMain(float4 pixel : SV_Position) : SV_Depth
{
    return worldDepth.Load(int3(int2(pixel.xy), 0));
}
)hlsl";
} // namespace level_scope_depth_shader
