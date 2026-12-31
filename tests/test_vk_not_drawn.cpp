// Named NOT DRAWN omission-review lines of the Vulkan route: later passes, forward trees, non-skeletal leaves, unshadowed spots, softness, texture staleness.
#include "mini_test.h"

#include "vk_not_drawn.h"

// Pass 1 draws when it has anything the earlier pass lacked; passes 0/2 with nothing new stay omitted.
TEST(VkNotDrawn, S08LaterPriority0Pass)
{
    CHECK(!vk_not_drawn::laterPass(0, 5, 5));
    CHECK(!vk_not_drawn::laterPass(1, 0, 0));
    CHECK(vk_not_drawn::laterPass(1, 1, 0));
    CHECK(vk_not_drawn::laterPass(2, 0, 1));
}

// Zero forward trees omit; one or more draw.
TEST(VkNotDrawn, S09ForwardTrees)
{
    CHECK(!vk_not_drawn::forwardTrees(0));
    CHECK(vk_not_drawn::forwardTrees(1));
}

// A skeletal leaf omits, a non-skeletal leaf draws.
TEST(VkNotDrawn, L02NonSkeletalLeaf)
{
    CHECK(!vk_not_drawn::nonSkeletalLeaf(true));
    CHECK(vk_not_drawn::nonSkeletalLeaf(false));
}

// A shadowed spot with range draws; anything untextured, unlit or light-adding is omitted (point lights have no texture to miss).
TEST(VkNotDrawn, S05UnshadowedSpot)
{
    CHECK(vk_not_drawn::unshadowedSpot(true, 0, 0.f, 0.1f, 0.f));
    CHECK(!vk_not_drawn::unshadowedSpot(false, 0, 1.f, 1.f, 1.f)); // point lights have no texture to miss
    CHECK(!vk_not_drawn::unshadowedSpot(true, 1, 1.f, 1.f, 1.f));
    CHECK(!vk_not_drawn::unshadowedSpot(true, 0, 0.f, 0.f, 0.f)); // adds no light in R4 either
}

// Only the 1x1 local soft shadow draws; larger or absent ones omit.
TEST(VkNotDrawn, S22LocalShadowSoftness)
{
    CHECK(!vk_not_drawn::localSoftShadow(0, 1));
    CHECK(!vk_not_drawn::localSoftShadow(2, 0));
    CHECK(vk_not_drawn::localSoftShadow(1, 1));
}

// A stale texture or loader-clamped index draws; clean or missing textures omit.
TEST(VkNotDrawn, S21FilterChangedInPlay)
{
    CHECK(!vk_not_drawn::filterStale(0, 0.f, 4, -1.f)); // no textures yet
    CHECK(!vk_not_drawn::filterStale(16, -0.5f, 16, -0.5f));
    CHECK(!vk_not_drawn::filterStale(16, -0.5f, 99, -0.5f)); // clamped as the loader clamps
    CHECK(vk_not_drawn::filterStale(16, -0.5f, 4, -0.5f));
    CHECK(vk_not_drawn::filterStale(16, -0.5f, 16, -1.f));
}

// The scorer line carries cause and name (null-safe, overlong keys capped at 96 chars) and reports once.
TEST(VkNotDrawn, LineIsRefusedByTheScorerAndReportedOnce)
{
    const std::string text = vk_not_drawn::line("forward_trees", "trees\\trees_new");
    CHECK(text == "R5VK collect NOT DRAWN forward_trees trees\\trees_new");
    CHECK(vk_not_drawn::line("x", nullptr) == "R5VK collect NOT DRAWN x");
    CHECK(vk_not_drawn::line("x", std::string(200, 'a').c_str()).size() == 23 + 1 + 1 + 96);
    CHECK(vk_not_drawn::firstTime(text));
    CHECK(!vk_not_drawn::firstTime(text));
}
