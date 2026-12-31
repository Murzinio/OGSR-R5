#include "mini_test.h"
#include "test_env.h"
#include "../ogsr_engine/Include/level_meadow.h"
#include "../ogsr_engine/Include/level_model_surface.h"
#include "../ogsr_engine/Include/level_reticle.h"

#include <fstream>
#include <regex>
#include <string>

// Regression controls for the DX12 Opus scope-removal review. Each check
// fails on the pre-fix tree (1cc44130d) and passes after the fix. The grass
// check covers the bridge's packing and the capture order around the R4 update.
// Tests by Muse Wonder (muse-wonder-1.0, T3 Code) and GPT-6.2 Sol (Codex).

namespace {

std::string ReadRepoFile(const char* rel) {
    std::ifstream in(g_repoRoot + "/" + rel, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

} // namespace

TEST(R5ScopeRemoval, GrassHistorySnapshotRestoredAfterResetReturn) {
    const std::string src = ReadRepoFile("ogsr_engine/Layers/xrRenderPC_R4/r2_R_calculate.cpp");
    const auto reset = src.find("if (m_bFirstFrameAfterReset)");
    const auto earlyReturn = src.find("return;", reset);
    const auto save = src.find("level_meadow::packBenders(grass_benders_gpu, level_grass_bridge::previousBenders)", earlyReturn);
    const auto refresh = src.find("g_pGamePersistent->GrassBendersFrame()", reset);
    CHECK(reset < earlyReturn && earlyReturn < save && save < refresh);
    CHECK(refresh != std::string::npos);

    const std::string grass = ReadRepoFile("ogsr_engine/Layers/xrRenderPC_R4/level_grass_bridge.h");
    const auto packCurrent = grass.find("level_meadow::packBenders(grass_benders_gpu, benders)");
    const auto publishCurrent = grass.find("std::memcpy(stream.benders, benders, sizeof(stream.benders))");
    CHECK(packCurrent < publishCurrent && publishCurrent != std::string::npos);

    const std::string live = ReadRepoFile("ogsr_engine/Layers/xrRenderPC_R4/level_live_bridge.h");
    const auto readHistory = live.find("const auto& benders = level_grass_bridge::previousBenders");
    const auto copyHistory = live.find("std::memcpy(previous.benders, benders, sizeof(previous.benders))", readHistory);
    const auto publishHistory = live.find("view.windMotion = previous", copyHistory);
    CHECK(readHistory < copyHistory && copyHistory < publishHistory && publishHistory != std::string::npos);

    struct Vector { float x, y, z, w; };
    struct Benders {
        std::uint32_t count;
        Vector pos[64];
        Vector dir[64];
    };
    Benders upstream{};
    upstream.count = 64;
    for (unsigned i = 0; i < upstream.count; ++i) {
        const float v = static_cast<float>(4 * i + 1);
        upstream.pos[i] = {v, v + 1, v + 2, v + 3};
        upstream.dir[i] = {-v, -v - 1, -v - 2, -v - 3};
    }

    level_meadow::NativeBenders history{};
    level_meadow::packBenders(upstream, history);

    // Reuse a populated destination and leave the inactive upstream rows dirty.
    // The short current frame must clear both halves without touching history.
    level_meadow::Stream stream{};
    level_meadow::packBenders(upstream, stream.benders);
    upstream.count = 1;
    upstream.pos[0] = {101, 102, 103, 104};
    upstream.dir[0] = {-101, -102, -103, -104};
    level_meadow::packBenders(upstream, stream.benders);
    for (unsigned i = 0; i < 16; ++i) {
        for (unsigned j = 0; j < 4; ++j) {
            const float previous = static_cast<float>(4 * i + j + 1);
            const float current = i == 0 ? static_cast<float>(101 + j) : 0.f;
            CHECK_EQ(history[i][j], previous);
            CHECK_EQ(history[16 + i][j], -previous);
            CHECK_EQ(stream.benders[i][j], current);
            CHECK_EQ(stream.benders[16 + i][j], -current);
        }
    }

    upstream.count = 0;
    level_meadow::packBenders(upstream, stream.benders);
    for (const auto& row : stream.benders)
        for (const float value : row)
            CHECK_EQ(value, 0.f);
}

TEST(R5ScopeRemoval, StockShaderScriptCollector) {
    // The checked-in 034e05a script runs through the two-stage Blender_Compile::r_Pass.
    const std::string script = ReadRepoFile("Game/Resources_SoC_1.0006/gamedata/shaders/r3/3dss.s");
    const std::string recorder = ReadRepoFile("ogsr_engine/Layers/xrRender/Blender_Recorder_R2.cpp");
    CHECK(recorder.find(R"(_CreateGS("null"))") != std::string::npos);
    const std::string_view nullGs = "null";

    const std::regex shaderPair(R"pair(shader:begin\("([^"]+)",\s*"([^"]+)"\))pair");
    const std::sregex_iterator end;
    auto pass = std::sregex_iterator(script.begin(), script.end(), shaderPair);
    CHECK(pass != end);
    if (pass == end)
        return;
    const auto base = *pass++;
    CHECK(pass != end);
    if (pass == end)
        return;
    const auto zwrite = *pass++;
    CHECK(pass != end);
    if (pass == end)
        return;
    const auto reticle = *pass;

    CHECK(level_reticle::isKnownBaseOrZwritePass(base[1].str() + "_0", nullGs, base[2].str()));
    CHECK(level_reticle::isKnownBaseOrZwritePass(zwrite[1].str() + "_0", nullGs, zwrite[2].str()));
    CHECK(level_model_surface::worldLensDepth(base[1].str() + "_0", nullGs, base[2].str(), false));
    CHECK(!level_model_surface::worldLensDepth(zwrite[1].str() + "_0", nullGs, zwrite[2].str(), false));
    level_reticle::Variant gs{};
    level_reticle::PsVariant ps{};
    CHECK(level_reticle::isReticlePass(reticle[1].str() + "_0", nullGs, reticle[2].str(), gs, ps));
    CHECK(gs == level_reticle::Variant::Standard);
    CHECK(ps == level_reticle::PsVariant::Generic);

    const std::string bridge =
        ReadRepoFile("ogsr_engine/Layers/xrRenderPC_R4/level_reticle_bridge.h");
    CHECK(bridge.find("isReticlePass(vsName, gsName, psName") != std::string::npos);
    CHECK(bridge.find("isKnownBaseOrZwritePass(vs, gs ? gs") != std::string::npos);
    CHECK(bridge.find("!pass || !pass->vs._get() || !pass->gs._get()") == std::string::npos);
    const std::string world =
        ReadRepoFile("ogsr_engine/Layers/xrRenderPC_R4/level_model_harvest.h");
    CHECK(world.find("level_model_surface::worldLensDepth(vs, gs ? gs") != std::string::npos);
}

TEST(R5ScopeRemoval, DepthRestoreUsesPreHudSnapshotBeforeDeferredConsumers) {
    const std::string live = ReadRepoFile("ogsr_engine/Layers/xrRenderDX10/r5_native_live.h");
    const auto snapshot = live.find("ScopeDepthPass::snapshot(");
    const auto hands = live.find("gbufferSkin_.recordHands(", snapshot);
    const auto dof = live.find("snapshotPostDofDepth(", hands);
    const auto restore = live.find("scopeDepth_.record(", dof);
    const auto wallmarks = live.find("recordDynamicWallmarks(", restore);
    CHECK(snapshot < hands && hands < dof && dof < restore && restore < wallmarks);
    CHECK(wallmarks != std::string::npos);
    CHECK(live.find("device, list, target.depth.Get(), target.scopeWorldDepth") != std::string::npos);
    CHECK(live.find("target.scopeWorldDepth.Get(), dsv, viewport, scissor, scopeDepthVertices") != std::string::npos);
    const std::string pipeline = ReadRepoFile("ogsr_engine/Layers/xrRenderDX10/r5_native_scope_depth.h");
    CHECK(pipeline.find("desc.PS =") != std::string::npos);
    CHECK(pipeline.find("list->CopyResource(worldDepth.Get(), liveDepth)") != std::string::npos);
    const std::string pack = ReadRepoFile("tools/r5_shaders/r5_shaders.cpp");
    CHECK(pack.find("ScopeDepthPass{}.ensurePipeline(device)") != std::string::npos);
}

TEST(R5ScopeRemoval, NativeColourOmissionIsExplicit) {
    const std::string live = ReadRepoFile("ogsr_engine/Layers/xrRenderDX10/r5_native_live.h");
    CHECK(!live.empty());
    CHECK(live.find("if (r5_audit::nativeOnlyRequested())", live.find("HRESULT recordReticle(")) <
          live.find("reticle_.record("));
    const std::string bridge = ReadRepoFile("ogsr_engine/Layers/xrRenderPC_R4/level_reticle_bridge.h");
    CHECK(bridge.find("NOT DRAWN native_3dss_colour_requires_depth_test") != std::string::npos);
    CHECK(live.find("const float lensExposure = main.gradeExposureScale;") != std::string::npos);

    const std::string rigid = ReadRepoFile("ogsr_engine/Include/level_rigid_shader.h");
    CHECK(!rigid.empty());
    CHECK(rigid.find("GSWorldLens") == std::string::npos);
    CHECK(rigid.find("o.pos.z *= 0.5") == std::string::npos);
}
