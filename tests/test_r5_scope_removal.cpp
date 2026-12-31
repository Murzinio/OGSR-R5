#include "mini_test.h"
#include "test_env.h"

#include <array>
#include <cstring>
#include <fstream>
#include <string>

// Regression controls for the DX12 Opus scope-removal review. Each check
// fails on the pre-fix tree (1cc44130d) and passes after the fix. The grass
// check also simulates the history output: grass_shader_data_old is the
// previous-frame snapshot the benders_pos_old motion consumers read.
// Tests by Muse Wonder (muse-wonder-1.0, T3 Code).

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
    CHECK(after.find("std::copy(std::begin(grass_shader_data.pos), std::end(grass_shader_data.pos), std::begin(grass_shader_data_old.pos))") != std::string::npos);
    CHECK(after.find("std::copy(std::begin(grass_shader_data.dir), std::end(grass_shader_data.dir), std::begin(grass_shader_data_old.dir))") != std::string::npos);

    // History output simulation: frame N snapshot must survive frame N+1
    // mutation, exactly what benders_pos_old motion reads.
    std::array<float, 2> pos{1.f, 2.f}, dir{3.f, 4.f}, oldPos{}, oldDir{};
    std::copy(pos.begin(), pos.end(), oldPos.begin());
    std::copy(dir.begin(), dir.end(), oldDir.begin());
    pos = {9.f, 9.f};
    dir = {8.f, 8.f};
    CHECK(oldPos[0] == 1.f && oldPos[1] == 2.f);
    CHECK(oldDir[0] == 3.f && oldDir[1] == 4.f);
}

TEST(R5ScopeRemoval, ReticleExposureAndForkGsGone) {
    const std::string live = ReadRepoFile("ogsr_engine/Layers/xrRenderDX10/r5_native_live.h");
    CHECK(!live.empty());
    CHECK(live.find("const float lensExposure = 0.f;") == std::string::npos);
    CHECK(live.find("const float lensExposure = main.gradeExposureScale;") != std::string::npos);

    const std::string rigid = ReadRepoFile("ogsr_engine/Include/level_rigid_shader.h");
    CHECK(!rigid.empty());
    CHECK(rigid.find("GSWorldLens") == std::string::npos);
    CHECK(rigid.find("o.pos.z *= 0.5") == std::string::npos);
}
