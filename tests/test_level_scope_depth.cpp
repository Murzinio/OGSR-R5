#include "mini_test.h"

#include "../ogsr_engine/Include/level_scope_depth.h"

#include <cmath>

// Ordinary (non-PiP) zwrite depth must be unscaled: upstream 3dss.s has no
// GS stage, so the builder emits the VS clip positions verbatim even when
// the draw still carries a PiP-era scale word. Tests by Muse Wonder
// (muse-wonder-1.0, T3 Code).

namespace {

level_reticle::Vertex MakeVertex(float x, float y, float z, float w, float u, float v) {
    level_reticle::Vertex out{};
    out.hpos = {x, y, z, w};
    out.tc0 = {u, v};
    out.w_P = {x, y, z};
    out.v_P = {x, y, z};
    return out;
}

} // namespace

TEST(LevelScopeDepth, UnscaledVerbatimEvenWithScaleWord) {
    level_reticle::Stream stream{};
    level_reticle::Draw draw{};
    draw.params.pipParams = {0.f, 1.f, 1.f, 2.0f}; // PiP-era scale word present
    draw.inputVertices = {
        MakeVertex(-0.5f, -0.5f, 0.25f, 1.f, 0.f, 0.f),
        MakeVertex( 0.5f, -0.5f, 0.50f, 1.f, 1.f, 0.f),
        MakeVertex( 0.0f,  0.5f, 0.75f, 1.f, 2.0f, 1.f), // marked body vertex
    };
    stream.draws.push_back(draw);

    std::vector<level_scope_depth::Vertex> out;
    CHECK(level_scope_depth::buildVertices(stream, out));
    CHECK_EQ(out.size(), std::size_t{3});
    for (std::size_t i = 0; i < 3; ++i) {
        CHECK(out[i].clip.x == draw.inputVertices[i].hpos.x);
        CHECK(out[i].clip.y == draw.inputVertices[i].hpos.y);
        // No expansion and no z halving: depth is the real VS depth.
        CHECK(out[i].clip.z == draw.inputVertices[i].hpos.z);
        CHECK(out[i].clip.w == draw.inputVertices[i].hpos.w);
        CHECK(out[i].uv.x == draw.inputVertices[i].tc0.x);
    }
    CHECK(level_scope_depth::isMarked(draw.inputVertices.data()));
}

TEST(LevelScopeDepth, NonFiniteFailsClosed) {
    level_reticle::Stream stream{};
    level_reticle::Draw draw{};
    auto bad = MakeVertex(0.f, 0.f, 0.f, 1.f, 0.f, 0.f);
    bad.hpos.z = std::nanf("");
    draw.inputVertices = {bad, bad, bad};
    stream.draws.push_back(draw);
    std::vector<level_scope_depth::Vertex> out;
    CHECK(!level_scope_depth::buildVertices(stream, out));
    CHECK(out.empty());
}
