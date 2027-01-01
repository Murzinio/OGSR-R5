// Needs R5 Vulkan headers or sources (side.h); empty on a tree without them. Gate by claude-sonnet-5-6.
#include "side.h"
#if R5T_VULKAN
// Offscreen emissive fixture: legal frame data, an expected image covering every path, and every planted fault past the tolerance. No device.
#include "mini_test.h"
#include "test_env.h"

#include "../tools/renderer_research/nativevk/offscreen/passes/emissive_fixture.h"

#include <cstdio>

using namespace emissive_fixture;

// The fixture scene passes the module's own emissive frame checks.
VK_TEST(VkEmissive, FrameDataIsLegal)
{
    Scene scene;
    build(scene);
    vk_frame::Frame frame{};
    frame.meshes = scene.meshes;
    frame.meshCount = 2;
    frame.imageCount = kImages;
    const vk_frame::Resident resident{1, 0, kWidth, kHeight, nullptr};
    vk_frame::Result result{};
    vk_frame::detail::Checker checker{frame, resident, result};
    CHECK(checker.emissive(scene.emissive));
    if (result.token[0])
        std::printf("    token %s\n", result.token);
}

// Over 2000 pixels covered within the unscored budget; every control moves past minControlPixels.
VK_TEST(VkEmissive, ExpectedAndPlantedFaults)
{
    Tolerance t;
    CHECK(load(g_repoRoot + "/tools/renderer_research/nativevk/offscreen/passes/emissive_tolerance.txt", t));
    Scene scene;
    build(scene);
    const Image want = expected(scene, t);
    std::printf("    covered=%zu unscored=%zu\n", want.covered, want.unscored);
    CHECK(want.covered > 2000);
    CHECK(want.unscored <= want.covered * t.maxUnscored);
    CHECK_EQ(differing(want, want.accum, t), 0u);
    for (uint32_t c = 1; c < static_cast<uint32_t>(Control::Count); ++c)
    {
        const Control control = static_cast<Control>(c);
        Scene planted;
        build(planted, control);
        const uint32_t differ = differing(want, expected(planted, t, control).accum, t);
        std::printf("    %s wrong=%u\n", name(control), differ);
        CHECK(differ >= t.minControlPixels);
    }
}
#endif
