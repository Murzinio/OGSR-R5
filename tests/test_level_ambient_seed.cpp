// Needs R5 DX12 headers or sources (side.h); empty on a tree without them. Gate by claude-sonnet-5-6.
#include "side.h"
#if R5T_DX12

#include "mini_test.h"
#include "../ogsr_engine/Include/level_ambient_seed.h"

// A bare seed selects the default and a decimal seed overrides it. Invalid values leave the last seed intact.
TEST(LevelAmbientSeed, OnlySeedValuesTurnItOn) {
    uint32_t seed = 7;
    CHECK(level_ambient::parseSwitch("seed", seed));
    CHECK_EQ(seed, level_ambient::kDefaultSeed);
    CHECK(level_ambient::parseSwitch("seed:42", seed));
    CHECK_EQ(seed, 42u);
    for (const char* bad : {"", "off", "seed:", "seed:x", "seed:4294967296", "seeded"})
        CHECK(!level_ambient::parseSwitch(bad, seed));
    CHECK_EQ(seed, 42u);
    CHECK(level_ambient::pickSeed(1, 0) != level_ambient::pickSeed(1, 1));
}
#endif
