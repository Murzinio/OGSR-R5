#include "mini_test.h"
#include "test_env.h"
#include "../ogsr_engine/Include/level_model_surface.h"
#include "../ogsr_engine/Include/level_reticle.h"
#include "../ogsr_engine/Include/level_wind_motion.h"

#include <array>
#include <cstring>
#include <fstream>
#include <regex>
#include <string>

// Regression controls for the DX12 Opus scope-removal review. Each check
// fails on the pre-fix tree (1cc44130d) and passes after the fix. The grass
// check also simulates the history output: grass_shader_data_old is the
// previous-frame snapshot the benders_pos_old motion consumers read.
// Tests by Muse Wonder (muse-wonder-1.0, T3 Code) and GPT-6.2 Sol (Codex).

namespace {

std::string ReadRepoFile(const char* rel) {
    std::ifstream in(g_repoRoot + "/" + rel, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

} // namespace

TEST(R5ScopeRemoval, GrassHistorySnapshotRestoredAfterResetReturn) {
    const std::string src = ReadRepoFile("ogsr_engine/Layers/xrRenderPC_R4/r2_R_calculate.cpp");
    CHECK(!src.empty());
    const std::size_t reset = src.find("if (m_bFirstFrameAfterReset)");
    CHECK(reset != std::string::npos);
    if (reset == std::string::npos)
        return;
    const std::string after = src.substr(reset, 512);
    CHECK(after.find("level_wind_motion::snapshotBenders(grass_shader_data, grass_shader_data_old)") != std::string::npos);

    const std::string live = ReadRepoFile("ogsr_engine/Layers/xrRenderPC_R4/level_live_bridge.h");
    CHECK(live.find("std::memcpy(previous.benders, &grass_shader_data_old.pos") != std::string::npos);
    CHECK(live.find("std::memcpy(previous.benders + 16, &grass_shader_data_old.dir") != std::string::npos);

    struct Benders {
        std::array<float, 4> pos[16]{};
        std::array<float, 4> dir[16]{};
    };
    Benders current{}, old{};
    for (unsigned i = 0; i < 16; ++i) {
        for (unsigned j = 0; j < 4; ++j) {
            current.pos[i][j] = static_cast<float>(4 * i + j + 1);
            current.dir[i][j] = -current.pos[i][j];
        }
    }

    level_wind_motion::snapshotBenders(current, old);
    current = {};
    level_wind_motion::Previous previous{};
    std::memcpy(previous.benders, old.pos, sizeof(old.pos));
    std::memcpy(previous.benders + 16, old.dir, sizeof(old.dir));
    for (unsigned i = 0; i < 16; ++i) {
        for (unsigned j = 0; j < 4; ++j) {
            const float expected = static_cast<float>(4 * i + j + 1);
            CHECK_EQ(previous.benders[i][j], expected);
            CHECK_EQ(previous.benders[16 + i][j], -expected);
        }
    }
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
