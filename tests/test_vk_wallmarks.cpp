// Needs R5 Vulkan headers or sources (side.h); empty on a tree without them. Gate by claude-sonnet-5-6.
#include "side.h"
#if R5T_VULKAN
// Offscreen wallmark fixture: legal frame data, an expected image covering every path, and every planted fault past the tolerance. No device.
#include "mini_test.h"
#include "test_env.h"

#include "../tools/renderer_research/nativevk/offscreen/passes/wallmark_fixture.h"

#include <cstdio>

using namespace wallmark_fixture;

// The fixture scene passes the module's own wallmark frame check; the failure token prints for diagnosis.
VK_TEST(VkWallmarks, FrameDataIsLegal)
{
    Scene scene;
    build(scene);
    const vk_frame::Frame frame{};
    const vk_frame::Resident resident{1, kImages, kWidth, kHeight, &scene.level};
    vk_frame::Result result{};
    vk_frame::detail::Checker checker{frame, resident, result};
    CHECK(checker.wallmarks(scene.marks));
    if (result.token[0])
        std::printf("    token %s\n", result.token);
}

// Over 2000 pixels changed within the unscored budget; the unplanted albedo differs by nothing and every control moves past its minimum.
VK_TEST(VkWallmarks, ExpectedAndPlantedFaults)
{
    Tolerance t;
    CHECK(load(g_repoRoot + "/tools/renderer_research/nativevk/offscreen/passes/wallmarks_tolerance.txt", t));
    Scene scene;
    build(scene);
    const Image want = expected(scene, t);
    std::printf("    changed=%zu unscored=%zu\n", want.changed, want.unscored);
    CHECK(want.changed > 2000);
    CHECK(want.unscored <= want.changed * t.maxUnscored);
    CHECK_EQ(differing(want, want.albedo, t), 0u);
    for (uint32_t c = 1; c < static_cast<uint32_t>(Control::Count); ++c)
    {
        const Control control = static_cast<Control>(c);
        Scene planted;
        build(planted, control);
        const uint32_t differ = differing(want, expected(planted, t, control).albedo, t);
        std::printf("    %s wrong=%u\n", name(control), differ);
        CHECK(differ >= t.minControlPixels);
    }
}
#endif
