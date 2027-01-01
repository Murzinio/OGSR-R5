// Needs R5 Vulkan headers or sources (side.h); empty on a tree without them. Gate by claude-sonnet-5-6.
#include "side.h"
#if R5T_VULKAN
// Named NOT DRAWN omission-review lines of the Vulkan route: later passes, forward trees, non-skeletal leaves, unshadowed spots, softness, texture staleness.
#include "mini_test.h"

#include "vk_not_drawn.h"

// Reports a pass above 0 that has items or trees; pass 0 and empty passes are not reported.
VK_TEST(VkNotDrawn, S08LaterPriority0Pass)
{
    CHECK(!vk_not_drawn::laterPass(0, 5, 5));
    CHECK(!vk_not_drawn::laterPass(1, 0, 0));
    CHECK(vk_not_drawn::laterPass(1, 1, 0));
    CHECK(vk_not_drawn::laterPass(2, 0, 1));
}

// Reports any forward trees.
VK_TEST(VkNotDrawn, S09ForwardTrees)
{
    CHECK(!vk_not_drawn::forwardTrees(0));
    CHECK(vk_not_drawn::forwardTrees(1));
}

// Reports a leaf that is not a skeleton part.
VK_TEST(VkNotDrawn, L02NonSkeletalLeaf)
{
    CHECK(!vk_not_drawn::nonSkeletalLeaf(true));
    CHECK(vk_not_drawn::nonSkeletalLeaf(false));
}

// Reports an unshadowed spot that adds light; point lights, shadowed spots and black spots are not reported.
VK_TEST(VkNotDrawn, S05UnshadowedSpot)
{
    CHECK(vk_not_drawn::unshadowedSpot(true, 0, 0.f, 0.1f, 0.f));
    CHECK(!vk_not_drawn::unshadowedSpot(false, 0, 1.f, 1.f, 1.f)); // point lights have no texture to miss
    CHECK(!vk_not_drawn::unshadowedSpot(true, 1, 1.f, 1.f, 1.f));
    CHECK(!vk_not_drawn::unshadowedSpot(true, 0, 0.f, 0.f, 0.f)); // adds no light in R4 either
}

// Reports a shadowed light when sun quality is above 0.
VK_TEST(VkNotDrawn, S22LocalShadowSoftness)
{
    CHECK(!vk_not_drawn::localSoftShadow(0, 1));
    CHECK(!vk_not_drawn::localSoftShadow(2, 0));
    CHECK(vk_not_drawn::localSoftShadow(1, 1));
}

// Reports a filter setting that differs from the loaded one after clamping; no textures or no change produces no report.
VK_TEST(VkNotDrawn, S21FilterChangedInPlay)
{
    CHECK(!vk_not_drawn::filterStale(0, 0.f, 4, -1.f)); // no textures yet
    CHECK(!vk_not_drawn::filterStale(16, -0.5f, 16, -0.5f));
    CHECK(!vk_not_drawn::filterStale(16, -0.5f, 99, -0.5f)); // clamped as the loader clamps
    CHECK(vk_not_drawn::filterStale(16, -0.5f, 4, -0.5f));
    CHECK(vk_not_drawn::filterStale(16, -0.5f, 16, -1.f));
}

// The scorer line carries cause and name (null-safe, overlong keys capped at 96 chars) and reports once.
VK_TEST(VkNotDrawn, LineIsRefusedByTheScorerAndReportedOnce)
{
    const std::string text = vk_not_drawn::line("forward_trees", "trees\\trees_new");
    CHECK(text == "R5VK collect NOT DRAWN forward_trees trees\\trees_new");
    CHECK(vk_not_drawn::line("x", nullptr) == "R5VK collect NOT DRAWN x");
    CHECK(vk_not_drawn::line("x", std::string(200, 'a').c_str()).size() == 23 + 1 + 1 + 96);
    CHECK(vk_not_drawn::firstTime(text));
    CHECK(!vk_not_drawn::firstTime(text));
}
#endif
