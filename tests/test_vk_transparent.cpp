// Needs R5 Vulkan headers or sources (side.h); empty on a tree without them. Gate by claude-sonnet-5-6.
#include "side.h"
#if R5T_VULKAN
// Transparent pass frame reading and the interleave fixture, without a GPU.
#include "mini_test.h"

#include "../tools/renderer_research/nativevk/game/transparent_constants.h"
#include "../tools/renderer_research/nativevk/offscreen/passes/interleave_fixture.h"

#include <string>

namespace gt = gamevk::transparent;
namespace ix = interleave_fixture;

// eyeFromView inverts the rotation and translation for a camera at (2, 3, 5).
VK_TEST(VkTransparent, EyeComesFromTheViewMatrix)
{
    // Rotation a quarter turn about y, camera at (2, 3, 5).
    float view[16]{0, 0, 1, 0, 0, 1, 0, 0, -1, 0, 0, 0, 0, 0, 0, 1};
    const float eye[3]{2, 3, 5};
    for (int c = 0; c < 3; ++c)
        view[12 + c] = -(eye[0] * view[c] + eye[1] * view[4 + c] + eye[2] * view[8 + c]);
    float got[3];
    gt::eyeFromView(view, got);
    for (int c = 0; c < 3; ++c)
        CHECK_NEAR(got[c], eye[c], 1e-6);
}

// A missing wallmarks section is legal; the eye-time z word carries -view[14].
VK_TEST(VkTransparent, AFrameWithoutWallmarksGivesConstants)
{
    glass_fixture::Scene scene;
    scene.deferred.view[14] = 4.f;
    CHECK(scene.view.wallmarks == nullptr);
    CHECK(gt::missingSection(scene.view) == nullptr);
    const auto c = gt::constants(scene.view, scene.draws[0], false);
    CHECK_EQ(c.eyeTime[2], -4.f);
}

// missingSection names the first absent pass section, here "forward".
VK_TEST(VkTransparent, AMissingSectionIsNamed)
{
    glass_fixture::Scene scene;
    scene.view.forward = nullptr;
    CHECK_EQ(std::string(gt::missingSection(scene.view)), std::string("forward"));
}

// Reversed draw lists move both the scene and mask tiles past 4x tolerance, never onto it.
VK_TEST(VkInterleave, ReversedListsChangeBothTilesPastTheTolerance)
{
    const auto want = ix::expected(), bad = ix::expected(true);
    CHECK_EQ(glass_fixture::differingTiles(want, bad), (1u << ix::kSceneTile) | (1u << ix::kMaskTile));
    for (size_t i = 0; i < want.size(); ++i)
    {
        float scene = 0;
        int mask = 0;
        for (int c = 0; c < 4; ++c)
        {
            scene = std::max(scene, std::abs(want[i].scene[c] - bad[i].scene[c]));
            mask = std::max(mask, std::abs(want[i].mask[c] - bad[i].mask[c]));
        }
        CHECK(scene == 0 || scene > 4 * glass_fixture::kColourTolerance);
        CHECK(mask == 0 || mask > 4 * glass_fixture::kMaskTolerance);
    }
}

// The interleave scene holds exactly the diffuse draw (family 3) and the glass draw (family 6).
VK_TEST(VkInterleave, TheTwoDrawsAreTheDiffuseAndTheGlass)
{
    const ix::Scene scene;
    CHECK_EQ(scene.draws[0].family, 3u);
    CHECK_EQ(scene.draws[1].family, 6u);
}
#endif
