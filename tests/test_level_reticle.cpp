// Original 3DSS reticle pass contract (upstream 034e05a): 3dss.s binds every
// element with the two-argument shader:begin(vs, ps), so the geometry shader
// is a true null and ordinary geometry passes through with no expansion.
// Regression control: on 39f4f1a9d the collector demanded the removed fork GS
// names, so the null-GS checks below fail there and pass after the fix.
// Author: muse-wonder-1.0 (Muse Code).
#include "mini_test.h"
#include "test_env.h"

#include "level_reticle.h"

#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace {

using namespace level_reticle;

Vertex makeVertex(float x, float tcx, float tcy) {
    Vertex v{};
    v.hpos = Vec4{x, x + 1.f, 0.5f, 1.f};
    v.tc0 = Vec2{tcx, tcy};
    v.w_P = Vec3{x, 0.f, 0.f};
    v.w_T = Vec3{1.f, 0.f, 0.f};
    v.w_B = Vec3{0.f, 1.f, 0.f};
    v.w_N = Vec3{0.f, 0.f, 1.f};
    v.v_P = Vec3{x, 0.f, -1.f};
    v.v_T = Vec3{1.f, 0.f, 0.f};
    v.v_B = Vec3{0.f, 1.f, 0.f};
    v.v_N = Vec3{0.f, 0.f, 1.f};
    return v;
}

bool sameVertex(const Vertex& a, const Vertex& b) {
    return a.hpos.x == b.hpos.x && a.hpos.y == b.hpos.y && a.hpos.z == b.hpos.z &&
           a.hpos.w == b.hpos.w && a.tc0.x == b.tc0.x && a.tc0.y == b.tc0.y &&
           a.w_P.x == b.w_P.x && a.v_P.z == b.v_P.z;
}

std::string readFile(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    std::ostringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

} // namespace

TEST(LevelReticle, Shipped3dssBindsVsPsOnlyWithTrueNullGs) {
    const std::filesystem::path r3 =
        std::filesystem::path(g_repoRoot) / "Game" / "Resources_SoC_1.0006" /
        "gamedata" / "shaders" / "r3";
    const std::string s = readFile(r3 / "3dss.s");
    CHECK(!s.empty());
    // Two-argument begins: VS/PS only, no geometry shader is ever bound.
    CHECK(s.find("shader:begin(\"3dss_base\",\"3dss_base\")") != std::string::npos);
    CHECK(s.find("shader:begin(\"3dss_base\",\"3dss_zwrite\")") != std::string::npos);
    CHECK(s.find("shader:begin(\"3dss_reticle\", \"3dss_reticle\")") != std::string::npos);
    // No fork geometry/variant shader files exist in the original tree.
    CHECK(!std::filesystem::exists(r3 / "3dss_reticle.gs"));
    CHECK(!std::filesystem::exists(r3 / "3dss_reticle_susat.gs"));
    CHECK(!std::filesystem::exists(r3 / "3dss_reticle_susat.ps"));
    CHECK(!std::filesystem::exists(r3 / "3dss_reticle_pso.ps"));
    CHECK(std::filesystem::exists(r3 / "3dss_reticle.vs"));
    CHECK(std::filesystem::exists(r3 / "3dss_reticle.ps"));
}

TEST(LevelReticle, NullGsBaseAndZwritePassesAreKnown) {
    // Ordinary E[0]/E[1] passes as R4 builds them: empty gsName = true null GS.
    CHECK(isKnownBaseOrZwritePass("3dss_base", "", "3dss_base"));
    CHECK(isKnownBaseOrZwritePass("3dss_base_0", "", "3dss_zwrite"));
    CHECK(isKnownBaseOrZwritePass("3dss_base_4", "", "3dss_base"));
    // A named geometry shader is not the original pass.
    CHECK(!isKnownBaseOrZwritePass("3dss_base", "3dss_base", "3dss_base"));
    CHECK(!isKnownBaseOrZwritePass("3dss_reticle", "", "3dss_base"));
    CHECK(!isKnownBaseOrZwritePass("3dss_base", "", "3dss_reticle"));
}

TEST(LevelReticle, NullGsReticlePassIsAcceptedForkVariantsRejected) {
    Variant gs = Variant::Standard;
    PsVariant ps = PsVariant::Unknown;
    CHECK(isReticlePass("3dss_reticle", "", "3dss_reticle", gs, ps));
    CHECK(gs == Variant::Standard);
    CHECK(ps == PsVariant::Generic);
    CHECK(isReticlePass("3dss_reticle_0", "", "3dss_reticle", gs, ps));
    // Fork-only forms the removed GS mirror demanded.
    CHECK(!isReticlePass("3dss_reticle", "3dss_reticle", "3dss_reticle", gs, ps));
    CHECK(!isReticlePass("3dss_reticle", "3dss_reticle_susat", "3dss_reticle_susat", gs, ps));
    CHECK(!isReticlePass("3dss_reticle", "", "3dss_reticle_pso", gs, ps));
    CHECK(!isReticlePass("3dss_reticle_1", "", "3dss_reticle", gs, ps));
}

TEST(LevelReticle, OrdinaryGeometryPassesThroughUnchanged) {
    // tc0.x > 1.5 marked the fork GS discard; with no GS nothing is dropped,
    // even with the carried pip uniforms at their most aggressive values.
    const std::vector<Vertex> in = {
        makeVertex(0.f, 2.0f, 0.f),
        makeVertex(1.f, 0.f, 0.f),
        makeVertex(2.f, 0.f, 1.f),
    };
    Params params{};
    params.pipParams = Vec4{1.f, 1.f, 0.f, 2.f};
    std::vector<Vertex> out;
    BatchStats stats{};
    std::string err;
    CHECK(transformTriangles(in.data(), in.size(), params, out, stats, err));
    CHECK_EQ(out.size(), 3u);
    CHECK_EQ(stats.passed, 1u);
    CHECK_EQ(stats.discarded, 0u);
    CHECK_EQ(stats.expanded, 0u);
    for (std::size_t i = 0; i < in.size(); ++i) {
        CHECK(sameVertex(out[i], in[i]));
    }
}

TEST(LevelReticle, NoBezelExpansionAtLensScale) {
    const std::vector<Vertex> in = {
        makeVertex(0.f, 0.f, 0.f),
        makeVertex(3.f, 1.f, 0.f),
        makeVertex(6.f, 0.f, 1.f),
    };
    Params params{};
    params.pipParams = Vec4{0.f, 1.f, 0.f, 2.f};
    std::vector<Vertex> out;
    BatchStats stats{};
    std::string err;
    CHECK(transformTriangles(in.data(), in.size(), params, out, stats, err));
    CHECK_EQ(out.size(), 3u);
    CHECK_EQ(stats.expanded, 0u);
    for (std::size_t i = 0; i < in.size(); ++i) {
        CHECK(sameVertex(out[i], in[i]));
    }
}

TEST(LevelReticle, ValidateStreamAcceptsNullGsGenericDraw) {
    Stream s{};
    s.active = true;
    s.sourceMap = SourceMap::ScopeHudSorted;
    s.pipParams = Vec4{0.f, 0.f, 1.f, 1.f};
    Draw d{};
    d.ordinal = 0;
    d.vsName = "3dss_reticle_0";
    d.gsName = ""; // true null geometry shader
    d.psName = "3dss_reticle";
    d.gsVariant = Variant::Standard;
    d.psVariant = PsVariant::Generic;
    d.inputVertices = {makeVertex(0.f, 0.f, 0.f), makeVertex(1.f, 1.f, 0.f),
                       makeVertex(2.f, 0.f, 1.f)};
    d.vertices = d.inputVertices;
    d.stats.inputTriangles = 1;
    d.stats.passed = 1;
    d.stats.emittedVertices = 3;
    s.draws.push_back(d);
    s.counts.draws = 1;
    s.counts.inputTriangles = 1;
    s.counts.passedTriangles = 1;
    s.counts.emittedVertices = 3;
    std::string err;
    CHECK(validateStream(s, err));
    CHECK(err.empty());
}
