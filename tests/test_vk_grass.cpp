// Needs R5 Vulkan headers or sources (side.h); empty on a tree without them. Gate by claude-sonnet-5-6.
#include "side.h"
#if R5T_VULKAN
// Offscreen grass fixture: legal frame data, an expected image covering every path, and every planted fault past the tolerance. No device.
#include "mini_test.h"
#include "test_env.h"

#include "../tools/renderer_research/nativevk/offscreen/passes/grass_fixture.h"

#include <cstdio>

namespace
{
using namespace grass_fixture;

Tolerance tolerance()
{
    Tolerance t;
    CHECK(load(g_repoRoot + "/tools/renderer_research/nativevk/offscreen/passes/grass_tolerance.txt", t));
    return t;
}
}

// The fixture meadow and wind pass the module's own meadow and wind frame checks.
VK_TEST(VkGrass, FrameDataIsLegal)
{
    Scene scene;
    build(scene);
    vk_frame::Frame frame{};
    frame.meshes = scene.meshes;
    frame.meshCount = kBatches;
    frame.imageCount = kBatches;
    const vk_frame::Resident resident{1, 1, kWidth, kHeight, nullptr};
    vk_frame::Result result{};
    vk_frame::detail::Checker checker{frame, resident, result};
    CHECK(checker.meadow(scene.meadow));
    CHECK(checker.wind(scene.wind));
    if (result.token[0])
        std::printf("    token %s\n", result.token);
}

// Over 2000 pixels covered within the unscored budget; the unculled wound decal and the 0.75/0.15 slope surface each exceed the control minimum.
VK_TEST(VkGrass, ExpectedImage)
{
    const Tolerance t = tolerance();
    Scene scene;
    build(scene);
    const Image want = expected(scene, t, false);
    std::printf("    covered=%zu unscored=%zu\n", want.covered, want.unscored);
    CHECK(want.covered > 2000);
    CHECK(want.unscored <= want.covered * t.maxUnscored);
    CHECK_EQ(differing(want, planesOf(want), t), 0u);
    size_t wrongWound = 0, slope = 0;
    for (size_t at = 0; at < kPixels; ++at)
    {
        wrongWound += want.scored[at] && want.id[at] == 0x40000001u;
        slope += want.scored[at] && want.surface[at] == surfaceHalf(0.75f, 0.15f);
    }
    std::printf("    wrong_wound=%zu slope=%zu\n", wrongWound, slope);
    CHECK(wrongWound >= t.minControlPixels); // drawn with no culling
    CHECK(slope >= t.minControlPixels);
}

// Every control moves past minControlPixels; BackCull is scored against the back-culled expectation.
VK_TEST(VkGrass, PlantedFaultsAreDetectable)
{
    const Tolerance t = tolerance();
    Scene scene;
    build(scene);
    const Image want = expected(scene, t, false);
    for (uint32_t c = 1; c < static_cast<uint32_t>(Control::Count); ++c)
    {
        const Control control = static_cast<Control>(c);
        Scene planted;
        build(planted, control);
        const uint32_t differ = differing(want, planesOf(expected(planted, t, control == Control::BackCull)), t);
        std::printf("    %s wrong=%u\n", name(control), differ);
        CHECK(differ >= t.minControlPixels);
    }
}
#endif
