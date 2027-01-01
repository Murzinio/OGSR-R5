// Needs R5 Vulkan headers or sources (side.h); empty on a tree without them. Gate by claude-sonnet-5-6.
#include "side.h"
#if R5T_VULKAN
#include "mini_test.h"
#include "../ogsr_engine/Include/level_logo_choice.h"
#include "../ogsr_engine/Include/immersion_sim_clock.h"

#include <set>
#include <string>

// Loading illustration choice: deterministic, case-insensitive, in-bounds reference index from seed and level name.
namespace
{
constexpr std::uint32_t kSeed = immersion_sim::Seed;
}

// Gate off passes the draw through unchanged for every drawn index.
VK_TEST(LevelLogo, GateOffPassesTheDrawThrough)
{
    for (int drawn = 0; drawn < 12; ++drawn)
        CHECK_EQ(level_logo::Choose(false, drawn, kSeed, "l01_escape", 12), drawn);
}

// With no variants the draw passes through, whatever it is.
VK_TEST(LevelLogo, NoVariantsPassesTheDrawThrough)
{
    CHECK_EQ(level_logo::Choose(true, 0, kSeed, "l01_escape", 0), 0);
    CHECK_EQ(level_logo::Choose(true, 7, kSeed, "l01_escape", 0), 7);
    CHECK_EQ(level_logo::Choose(true, 5, kSeed, "l01_escape", -1), 5);
    CHECK_EQ(level_logo::ReferenceIndex(kSeed, "l01_escape", 0), 0u);
}

// One variant is always index zero.
VK_TEST(LevelLogo, SingleVariantIsIndexZero)
{
    CHECK_EQ(level_logo::Choose(true, 0, kSeed, "l01_escape", 1), 0);
}

// The index stays in [0, count) for counts 1..40 and 50 seeds.
VK_TEST(LevelLogo, IndexStaysInBounds)
{
    for (int count = 1; count <= 40; ++count)
        for (std::uint32_t seed = 0; seed < 50; ++seed)
        {
            const int index = level_logo::Choose(true, 0, seed, "l01_escape", count);
            CHECK(index >= 0 && index < count);
        }
}

// Gate on ignores the draw: every drawn index maps to the same reference pick.
VK_TEST(LevelLogo, GateOnIgnoresTheDraw)
{
    const int expected = level_logo::Choose(true, 0, kSeed, "l01_escape", 10);
    for (int drawn = 0; drawn < 10; ++drawn)
        CHECK_EQ(level_logo::Choose(true, drawn, kSeed, "l01_escape", 10), expected);
}

// The reference index is deterministic and level-name case-insensitive.
VK_TEST(LevelLogo, DeterministicAndCaseInsensitiveName)
{
    CHECK_EQ(level_logo::ReferenceIndex(kSeed, "l01_escape", 10), level_logo::ReferenceIndex(kSeed, "l01_escape", 10));
    CHECK_EQ(level_logo::ReferenceIndex(kSeed, "L01_Escape", 10), level_logo::ReferenceIndex(kSeed, "l01_escape", 10));
}

// The index varies with both level name and seed (over 3 distinct values each across 40 samples).
VK_TEST(LevelLogo, VariesWithNameAndSeed)
{
    std::set<std::uint32_t> byName;
    for (int i = 0; i < 40; ++i)
        byName.insert(level_logo::ReferenceIndex(kSeed, "level_" + std::to_string(i), 10));
    CHECK(byName.size() > 3);

    std::set<std::uint32_t> bySeed;
    for (std::uint32_t seed = 0; seed < 40; ++seed)
        bySeed.insert(level_logo::ReferenceIndex(seed, "l01_escape", 10));
    CHECK(bySeed.size() > 3);
}
#endif
