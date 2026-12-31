#pragma once

// Ordinary (non-PiP) 3dss zwrite depth vertices, restored after the scope
// removal deleted the PiP scaled variant. Upstream OGSR 034e05a 3dss.s
// element_1 (3dss_base/3dss_zwrite, zb(false,true)) writes the scope mesh
// depth at its real, unscaled clip position: there is no geometry stage in
// upstream 3dss.s, so no lens expansion and no depth halving ever applies
// on the main view. This builder therefore emits the harvested VS output
// verbatim; the PiP scaled glass expansion stays removed with the PiP
// scope depth pass.

#include "level_reticle.h"

#include <cstddef>
#include <vector>

namespace level_scope_depth
{

struct Vertex
{
    level_reticle::Vec4 clip;
    level_reticle::Vec2 uv;
};

inline bool isMarked(const level_reticle::Vertex* in)
{
    return in[0].tc0.x > level_reticle::kMarkedUvXThreshold ||
        in[1].tc0.x > level_reticle::kMarkedUvXThreshold ||
        in[2].tc0.x > level_reticle::kMarkedUvXThreshold;
}

// One unscaled triangle: clip and uv pass through exactly as the upstream
// VS produced them (no centre expansion, no z scaling).
inline std::array<Vertex, 3> unscaledTriangle(const level_reticle::Vertex* in)
{
    return std::array<Vertex, 3>{{
        {in[0].hpos, in[0].tc0},
        {in[1].hpos, in[1].tc0},
        {in[2].hpos, in[2].tc0}
    }};
}

// Builds the zwrite depth vertex list for a validated main-view stream.
// Every harvested triangle (glass and marked body alike) writes depth, as
// upstream element_1 draws the whole mesh. False on non-finite input.
inline bool buildVertices(const level_reticle::Stream& stream, std::vector<Vertex>& out)
{
    out.clear();
    for (const auto& draw : stream.draws)
    {
        const auto& input = draw.inputVertices.empty() ? draw.vertices : draw.inputVertices;
        if ((input.size() % 3u) != 0u)
        {
            out.clear();
            return false;
        }
        for (std::size_t i = 0; i < input.size(); i += 3)
        {
            const auto tri = unscaledTriangle(input.data() + i);
            for (const Vertex& v : tri)
            {
                if (!level_reticle::isFiniteVec4(v.clip) || !level_reticle::isFiniteVec2(v.uv))
                {
                    out.clear();
                    return false;
                }
            }
            out.insert(out.end(), tri.begin(), tri.end());
        }
    }
    return true;
}

} // namespace level_scope_depth
