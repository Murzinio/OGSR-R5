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


namespace {

// Read repository text for source order and shader script assertions.
std::string ReadRepoFile(const char* rel) {
    std::ifstream in(g_repoRoot + "/" + rel, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

} // namespace

// Check source order so an early reset return precedes history capture and reload clears old grass history.
TEST(R5ScopeRemoval, GrassHistorySnapshotRestoredAfterResetReturn) {
    const std::string src = ReadRepoFile("ogsr_engine/Layers/xrRenderPC_R4/r2_R_calculate.cpp");
    const auto reset = src.find("if (m_bFirstFrameAfterReset)");
    const auto earlyReturn = src.find("return;", reset);
    const auto save = src.find("level_grass_bridge::snapshotBenders()", earlyReturn);
    const auto refresh = src.find("g_pGamePersistent->GrassBendersFrame()", reset);
    CHECK(reset < earlyReturn && earlyReturn < save && save < refresh);
    CHECK(refresh != std::string::npos);

    const std::string grass = ReadRepoFile("ogsr_engine/Layers/xrRenderPC_R4/level_grass_bridge.h");
    const auto clearHistory = grass.find("inline void clearBenderHistory()");
    const auto zeroHistory = grass.find("std::fill_n(row, std::size(row), 0.f)", clearHistory);
    const auto invalidateHistory = grass.find("hasBenderHistory = false;", clearHistory);
    const auto snapshot = grass.find("inline void snapshotBenders()");
    const auto validHistory = grass.find("if (hasBenderHistory)", snapshot);
    const auto copyPack = grass.find("level_meadow::packBenders(grass_benders_gpu, previousBenders)", snapshot);
    const auto enableHistory = grass.find("hasBenderHistory = true;", snapshot);
    CHECK(clearHistory < zeroHistory && zeroHistory < invalidateHistory && invalidateHistory < snapshot);
    CHECK(snapshot < validHistory && validHistory < copyPack && copyPack < enableHistory);
    const auto clearCache = grass.find("inline void clear() noexcept");
    const auto clearCacheHistory = grass.find("clearBenderHistory();", clearCache);
    CHECK(clearCache < clearCacheHistory && clearCacheHistory != std::string::npos);

    const std::string r4 = ReadRepoFile("ogsr_engine/Layers/xrRenderPC_R4/r4.cpp");
    const auto nativeReset = r4.find("void CRender::reset_native()");
    const auto invalidateOnReset = r4.find("level_grass_bridge::clearBenderHistory();", nativeReset);
    const auto resetExit = r4.find("m_bFirstFrameAfterReset = true;", nativeReset);
    CHECK(nativeReset < invalidateOnReset && invalidateOnReset < resetExit);

    const auto packCurrent = grass.find("level_meadow::packBenders(grass_benders_gpu, benders)");
    const auto publishCurrent = grass.find("std::memcpy(stream.benders, benders, sizeof(stream.benders))");
    CHECK(packCurrent < publishCurrent && publishCurrent != std::string::npos);

    const std::string live = ReadRepoFile("ogsr_engine/Layers/xrRenderPC_R4/level_live_bridge.h");
    const auto unload = live.find("inline void onLevelUnload()");
    const auto unloadClear = live.find("level_grass_bridge::clear();", unload);
    CHECK(unload < unloadClear && unloadClear != std::string::npos);

    const auto readHistory = live.find("const auto& benders = level_grass_bridge::previousBenders");
    const auto copyHistory = live.find("std::memcpy(previous.benders, benders, sizeof(previous.benders))", readHistory);
    const auto publishHistory = live.find("view.windMotion = previous", copyHistory);
    CHECK(readHistory < copyHistory && copyHistory < publishHistory && publishHistory != std::string::npos);

    // Model the four components copied from a grass bender position or direction.
    struct Vector { float x, y, z, w; };
    // Provide the fixture layout used to call the meadow bender snapshot helper.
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

// Check source order for joining queued work before list reuse and skipping the LOD job for native meadow.
TEST(R5ScopeRemoval, LodTaskIsJoinedBeforeReuseAndSkippedForNativeMeadow) {
    const std::string src = ReadRepoFile("ogsr_engine/Layers/xrRenderPC_R4/r2_R_calculate.cpp");
    const auto start = src.find("void render_main::calculate_static()");
    const auto joinStatic = src.find("wait_static();", start);
    const auto joinLods = src.find("wait_lods();", start);
    const auto submitStatic = src.find("static_waiter = TTAPI->submit(", start);
    const auto clearList = src.find("dsgraph_main.lstLODs.clear()", submitStatic);
    const auto mode = src.find("const bool prepareR4Lods = !level_backend::collecting();", start);
    const auto gate = src.find("if (prepareR4Lods)", clearList);
    const auto submitLods = src.find("lods_task = TTAPI->submit(", clearList);
    const auto next = src.find("void render_main::ensure_calculate_static()");
    CHECK(start < joinStatic && joinStatic < joinLods && joinLods < submitStatic);
    CHECK(mode < submitStatic && submitStatic < clearList && clearList < gate && gate < submitLods && submitLods < next);
    CHECK(src.find("wait_lods();", submitStatic) > next);

    const auto sync = src.find("void render_main::sync() const");
    const auto syncStatic = src.find("wait_static();", sync);
    const auto syncLods = src.find("wait_lods();", sync);
    const auto syncDynamic = src.find("wait_dynamic();", sync);
    CHECK(sync < syncStatic && syncStatic < syncLods && syncLods < syncDynamic && syncDynamic != std::string::npos);

    const std::string render = ReadRepoFile("ogsr_engine/Layers/xrRenderPC_R4/r4_R_render.cpp");
    const auto live = render.find("if (liveStatic)");
    const auto wait = render.find("r_main.wait_static();", live);
    const auto harvest = render.find("level_meadow_bridge::harvest(", live);
    const auto r4Wait = render.find("r_main.wait_lods();", harvest);
    const auto r4Draw = render.find("dsgraph.r_dsgraph_render_lods();", harvest);
    CHECK(live < wait && wait < harvest && harvest < r4Wait && r4Wait < r4Draw && r4Draw != std::string::npos);

    const std::string r4 = ReadRepoFile("ogsr_engine/Layers/xrRenderPC_R4/r4.cpp");
    const auto destroy = r4.find("void CRender::destroy()");
    const auto destroySync = r4.find("r_main.sync();", destroy);
    CHECK(destroy < destroySync && destroySync < r4.find("release_live_caches();", destroy));

    const std::string loader = ReadRepoFile("ogsr_engine/Layers/xrRenderPC_R4/r4_loader.cpp");
    const auto unload = loader.find("void CRender::level_Unload()");
    const auto unloadSync = loader.find("r_main.sync();", unload);
    CHECK(unload < unloadSync && unloadSync < loader.find("cleanup_contexts();", unload));
}

// Match the stock shader-script passes and verify the corresponding base or depth-write classification.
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

// Check source order for the pre-HUD depth snapshot and restoration before deferred consumers read depth.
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

// Check that native-only reticle color takes the explicit depth-test omission path.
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
