// Cases under R5T_DX12 / R5T_VULKAN (side.h) come from that side's copy. Combined by claude-sonnet-5-6.
#include "side.h"
// CPU tests for the R4 flare quad: vertex order and scale (blue channel already 1),
// negative and NaN channels quantize to zero.
#include "mini_test.h"

#include "../ogsr_engine/Include/level_flare.h"

#include <limits>

// Corners follow R4 vertex order at 2x scale; colour is gradient times blend, floored to a byte.
TEST(LevelFlare, QuadFollowsR4VertexOrderAndScale)
{
    level_flare::Quad quad;
    const float light[3] = {10.f, 20.f, 30.f}, axisX[3] = {1.f, 0.f, 0.f}, axisY[3] = {0.f, 1.f, 0.f};
    const float color[4] = {1.f, .5f, 2.f, 1.f};
    level_flare::build(quad, light, axisX, axisY, .5f, .5f, 8.f, color, 1.f);
    CHECK_NEAR(quad.corners[0][0], 12.f, 1e-6f);
    CHECK_NEAR(quad.corners[0][1], 18.f, 1e-6f);
    CHECK_NEAR(quad.corners[3][0], 8.f, 1e-6f);
    CHECK_NEAR(quad.corners[3][1], 22.f, 1e-6f);
    CHECK_EQ(quad.corners[2][3], 1.f);
    // gradient * blend, then floored to a byte and clamped like Fcolor::get().
    CHECK_EQ(quad.color[0], 127.f / 255.f);
    CHECK_EQ(quad.color[1], 63.f / 255.f);
    CHECK_EQ(quad.color[2], 1.f);
}

// Negative and NaN channels quantize to zero.
TEST(LevelFlare, NegativeAndNanChannelsAreZero)
{
    CHECK_EQ(level_flare::quantize(-1.f), 0.f);
    CHECK_EQ(level_flare::quantize(std::numeric_limits<float>::quiet_NaN()), 0.f);
}

#if R5T_VULKAN
// The disc: radius alone scales it, and only alpha carries the state blend.
// The sun disc keeps vertex order while radius scales it; only alpha carries the state blend, and the white override forces the colour to 1.
VK_TEST(LevelFlare, SunDiscQuad)
{
    level_flare::Quad quad;
    const float light[3] = {10.f, 20.f, 30.f}, axisX[3] = {1.f, 0.f, 0.f}, axisY[3] = {0.f, 1.f, 0.f};
    const float color[4] = {.5f, .25f, 2.f, 1.f};
    level_flare::buildSource(quad, light, axisX, axisY, .5f, 8.f, color, false, .5f);
    CHECK_NEAR(quad.corners[0][0], 14.f, 1e-6f);
    CHECK_NEAR(quad.corners[0][1], 16.f, 1e-6f);
    CHECK_NEAR(quad.corners[3][0], 6.f, 1e-6f);
    CHECK_NEAR(quad.corners[3][1], 24.f, 1e-6f);
    CHECK_EQ(quad.color[0], 127.f / 255.f);
    CHECK_EQ(quad.color[1], 63.f / 255.f);
    CHECK_EQ(quad.color[2], 1.f);
    CHECK_EQ(quad.color[3], 127.f / 255.f);
    level_flare::buildSource(quad, light, axisX, axisY, .5f, 8.f, color, true, .5f);
    CHECK_EQ(quad.color[0], 1.f);
    CHECK_EQ(quad.color[2], 1.f);
    CHECK_EQ(quad.color[3], 127.f / 255.f);
}
#endif
#if R5T_DX12
// A light ahead of the camera maps to the frame centre; a light behind returns R4's (-1, -1).
TEST(LevelFlare, SunUvIsTheAntiSolarPointBehindTheCamera)
{
    // Row-vector perspective looking down +Z: w = z.
    const float vp[16] = {1.f, 0.f, 0.f, 0.f, 0.f, 1.f, 0.f, 0.f, 0.f, 0.f, 1.f, 1.f, 0.f, 0.f, 0.f, 0.f};
    const float eye[3] = {0.f, 0.f, 0.f};
    float uv[2];
    // Light travels toward -Z, so the sun is ahead and the point is behind (w < 0).
    const float ahead[3] = {0.f, 0.f, -1.f};
    level_flare::sunUv(uv, eye, ahead, vp);
    CHECK_NEAR(uv[0], .5f, 1e-6f);
    CHECK_NEAR(uv[1], .5f, 1e-6f);
    // Sun behind: R4 returns (-1, -1).
    const float behind[3] = {0.f, 0.f, 1.f};
    level_flare::sunUv(uv, eye, behind, vp);
    CHECK_EQ(uv[0], -1.f);
    CHECK_EQ(uv[1], -1.f);
}
#endif

#if R5T_DX12
// An unlit lens colour or a zero blend keeps the base pass; a lit lens shows.
TEST(LevelFlare, BlackSunOrZeroBlendKeepsTheBasePass)
{
    level_flare::Lens lens;
    lens.blend = 1.f;
    CHECK(!level_flare::lensVisible(lens));
    lens.sunColor[2] = .1f;
    CHECK(level_flare::lensVisible(lens));
    lens.blend = 0.f;
    CHECK(!level_flare::lensVisible(lens));
}
#endif

#if R5T_DX12
// One decode per name, failures included, until the next level: 100 missing lookups decode once, a forget reloads once, and successes stay cached.
TEST(LevelFlareCache, FailureIsDecodedOnceAndForgottenAtLevelChange)
{
    level_flare::LoadCache<int> cache;
    int decodes = 0;
    bool present = false;
    const auto load = [&]() -> std::shared_ptr<const int> {
        ++decodes;
        return present ? std::make_shared<const int>(7) : nullptr;
    };
    for (int frame = 0; frame < 100; ++frame)
        CHECK(!cache.get("fx\\missing", load));
    CHECK_EQ(decodes, 1);
    present = true;
    cache.forgetFailures();
    CHECK(cache.get("fx\\missing", load) != nullptr); // a later hit
    cache.forgetFailures();                             // successes stay
    CHECK(cache.get("fx\\missing", load) != nullptr);
    CHECK_EQ(decodes, 2);
}
#endif
