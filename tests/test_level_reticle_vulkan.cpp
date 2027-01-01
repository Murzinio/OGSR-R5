// The two renderers' reticle tests share no base, so each side keeps its file. Split by claude-sonnet-5-6.
#include "side.h"
#if R5T_VULKAN
// Original 3DSS reticle pass contract (upstream 034e05a): 3dss.s binds every
// element with the two-argument shader:begin(vs, ps), so the geometry shader
// is a true null and ordinary geometry passes through with no expansion.
// Regression control: on 39f4f1a9d the collector demanded the removed fork GS
// names, so the null-GS checks below fail there and pass after the fix.
// Second regression control: on 08a6fd78f the collector accepted only an
// empty gsName, but upstream Blender_Recorder_R2.cpp creates _CreateGS("null")
// and ShaderResourceTraits.h stores cName="null", so the bridge passes the
// literal "null". The LiteralNull* tests below fail on 08a6fd78f and pass
// after the isNullStageName fix.
#include "test_env.h"

#include "level_reticle.h"

#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace {

using namespace level_reticle;

// Test vertex on the identity basis with the given UVs.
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

// Exact vertex equality across all fields.
bool sameVertex(const Vertex& a, const Vertex& b) {
    return a.hpos.x == b.hpos.x && a.hpos.y == b.hpos.y && a.hpos.z == b.hpos.z &&
           a.hpos.w == b.hpos.w && a.tc0.x == b.tc0.x && a.tc0.y == b.tc0.y &&
           a.w_P.x == b.w_P.x && a.v_P.z == b.v_P.z;
}

// Read a whole file as a string.
std::string readFile(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    std::ostringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

} // namespace

// The shipped 3dss.s binds every element with two-argument begin calls and no geometry shader.
VK_TEST(LevelReticle, Shipped3dssBindsVsPsOnlyWithTrueNullGs) {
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

// Base and zwrite passes are known with an empty GS; fork names and mismatches are rejected.
VK_TEST(LevelReticle, NullGsBaseAndZwritePassesAreKnown) {
    // Ordinary E[0]/E[1] passes as R4 builds them: empty gsName = true null GS.
    CHECK(isKnownBaseOrZwritePass("3dss_base", "", "3dss_base"));
    CHECK(isKnownBaseOrZwritePass("3dss_base_0", "", "3dss_zwrite"));
    CHECK(isKnownBaseOrZwritePass("3dss_base_4", "", "3dss_base"));
    // A named geometry shader is not the original pass.
    CHECK(!isKnownBaseOrZwritePass("3dss_base", "3dss_base", "3dss_base"));
    CHECK(!isKnownBaseOrZwritePass("3dss_reticle", "", "3dss_base"));
    CHECK(!isKnownBaseOrZwritePass("3dss_base", "", "3dss_reticle"));
}

// The reticle pass is accepted with an empty GS; fork variants are rejected.
VK_TEST(LevelReticle, NullGsReticlePassIsAcceptedForkVariantsRejected) {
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

// Ordinary geometry passes through unchanged, even under aggressive PiP uniforms.
VK_TEST(LevelReticle, OrdinaryGeometryPassesThroughUnchanged) {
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

// No bezel expansion happens at lens scale.
VK_TEST(LevelReticle, NoBezelExpansionAtLensScale) {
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

// A null-GS generic draw validates with matching counts.
VK_TEST(LevelReticle, ValidateStreamAcceptsNullGsGenericDraw) {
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

// Regression tests for the literal "null" GS name. Upstream
// Blender_Recorder_R2.cpp r_Pass calls _CreateGS("null"), and
// ShaderResourceTraits.h CreateShader stores cName="null" with sh=NULL for
// that literal. The bridge reads pass->gs->cName.c_str(), so the collector
// receives the string "null", not an empty string. On 08a6fd78f the
// collector accepted only empty gsName, so every real upstream pass was
// rejected. These tests fail on 08a6fd78f and pass after the fix.

// Empty and literal null in any case are null stages; real names are not.
VK_TEST(LevelReticle, IsNullStageNameAcceptsEmptyAndLiteralNull) {
    CHECK(isNullStageName(""));
    CHECK(isNullStageName("null"));
    CHECK(isNullStageName("NULL"));
    CHECK(isNullStageName("Null"));
    CHECK(isNullStageName("nUlL"));
    // Real shader names are not null stages.
    CHECK(!isNullStageName("3dss_reticle"));
    CHECK(!isNullStageName("3dss_base"));
    CHECK(!isNullStageName("3dss_reticle_susat"));
    CHECK(!isNullStageName("null gs"));
    CHECK(!isNullStageName("nulls"));
}

// Base and zwrite passes are known with the literal null GS, case-insensitively; fork names stay rejected.
VK_TEST(LevelReticle, LiteralNullGsBaseAndZwritePassesAreKnown) {
    // E[0] base pass with literal "null" GS name (as the bridge reads from
    // pass->gs->cName after _CreateGS("null")).
    CHECK(isKnownBaseOrZwritePass("3dss_base", "null", "3dss_base"));
    CHECK(isKnownBaseOrZwritePass("3dss_base_0", "null", "3dss_base"));
    CHECK(isKnownBaseOrZwritePass("3dss_base_4", "null", "3dss_base"));
    // E[1] zwrite pass with literal "null" GS name.
    CHECK(isKnownBaseOrZwritePass("3dss_base", "null", "3dss_zwrite"));
    CHECK(isKnownBaseOrZwritePass("3dss_base_0", "null", "3dss_zwrite"));
    CHECK(isKnownBaseOrZwritePass("3dss_base_4", "null", "3dss_zwrite"));
    // Case-insensitive "null" also accepted (ShaderResourceTraits uses
    // _stricmp for the null check).
    CHECK(isKnownBaseOrZwritePass("3dss_base", "NULL", "3dss_base"));
    CHECK(isKnownBaseOrZwritePass("3dss_base", "Null", "3dss_zwrite"));
    // Real GS fork names are still rejected even with the fix.
    CHECK(!isKnownBaseOrZwritePass("3dss_base", "3dss_base", "3dss_base"));
    CHECK(!isKnownBaseOrZwritePass("3dss_base", "3dss_reticle", "3dss_base"));
    CHECK(!isKnownBaseOrZwritePass("3dss_base", "3dss_reticle_susat", "3dss_base"));
    // Wrong VS/PS combinations are still rejected.
    CHECK(!isKnownBaseOrZwritePass("3dss_reticle", "null", "3dss_base"));
    CHECK(!isKnownBaseOrZwritePass("3dss_base", "null", "3dss_reticle"));
}

// The reticle pass is accepted with the literal null GS; fork names are rejected.
VK_TEST(LevelReticle, LiteralNullGsReticlePassIsAcceptedForkNamesRejected) {
    Variant gs = Variant::Standard;
    PsVariant ps = PsVariant::Unknown;
    // E[2]/E[4] reticle pass with literal "null" GS name.
    CHECK(isReticlePass("3dss_reticle", "null", "3dss_reticle", gs, ps));
    CHECK(gs == Variant::Standard);
    CHECK(ps == PsVariant::Generic);
    CHECK(isReticlePass("3dss_reticle_0", "null", "3dss_reticle", gs, ps));
    CHECK(gs == Variant::Standard);
    CHECK(ps == PsVariant::Generic);
    // Case-insensitive "null" also accepted.
    CHECK(isReticlePass("3dss_reticle", "NULL", "3dss_reticle", gs, ps));
    CHECK(isReticlePass("3dss_reticle", "Null", "3dss_reticle", gs, ps));
    // Real GS fork names are still rejected even with the fix.
    CHECK(!isReticlePass("3dss_reticle", "3dss_reticle", "3dss_reticle", gs, ps));
    CHECK(!isReticlePass("3dss_reticle", "3dss_reticle_susat", "3dss_reticle_susat", gs, ps));
    CHECK(!isReticlePass("3dss_reticle", "3dss_base", "3dss_reticle", gs, ps));
    // Fork-only PS names and skinned VS suffixes are still rejected.
    CHECK(!isReticlePass("3dss_reticle", "null", "3dss_reticle_pso", gs, ps));
    CHECK(!isReticlePass("3dss_reticle", "null", "3dss_reticle_susat", gs, ps));
    CHECK(!isReticlePass("3dss_reticle_1", "null", "3dss_reticle", gs, ps));
    CHECK(!isReticlePass("3dss_reticle_4", "null", "3dss_reticle", gs, ps));
}

// A literal-null-GS draw validates.
VK_TEST(LevelReticle, ValidateStreamAcceptsLiteralNullGsDraw) {
    // Stream validation must accept a Draw whose gsName is the literal
    // "null" (as harvested from pass->gs->cName after _CreateGS("null")).
    Stream s{};
    s.active = true;
    s.sourceMap = SourceMap::ScopeHudSorted2;
    s.pipParams = Vec4{0.f, 0.f, 1.f, 1.f};
    Draw d{};
    d.ordinal = 0;
    d.vsName = "3dss_reticle_0";
    d.gsName = "null"; // literal null GS name from cName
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

// A real fork GS name draw is rejected.
VK_TEST(LevelReticle, ValidateStreamRejectsRealGsForkNameDraw) {
    // A Draw with a real (non-null) GS name must still be rejected by
    // stream validation even after the literal "null" fix.
    Stream s{};
    s.active = true;
    s.sourceMap = SourceMap::ScopeHudSorted2;
    s.pipParams = Vec4{0.f, 0.f, 1.f, 1.f};
    Draw d{};
    d.ordinal = 0;
    d.vsName = "3dss_reticle_0";
    d.gsName = "3dss_reticle_susat"; // real fork GS name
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
    CHECK(!validateStream(s, err));
    CHECK(!err.empty());
}
#endif
