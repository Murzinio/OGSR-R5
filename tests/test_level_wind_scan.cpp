// Needs R5 DX12 headers or sources (side.h); empty on a tree without them. Gate by claude-sonnet-5-6.
#include "side.h"
#if R5T_DX12
#include "mini_test.h"

#include "../ogsr_engine/Include/level_wind_scan.h"

// An empty scan requires no wind texture.
TEST(LevelWindScan, NoBranchShaderNeedsNoWind)
{
    const level_wind_scan::Scan scan;
    CHECK(scan.none());
}

// Repeated uses of the same wind image preserve a single unambiguous binding.
TEST(LevelWindScan, OneImageRepeatedIsAccepted)
{
    level_wind_scan::Scan scan;
    CHECK(scan.add("wind\\wind_wave"));
    CHECK(scan.add("wind\\wind_wave"));
    CHECK(!scan.none());
    CHECK(scan.name == "wind\\wind_wave");
}

// A different second wind image is rejected without replacing the first.
TEST(LevelWindScan, SecondImageIsAmbiguous)
{
    level_wind_scan::Scan scan;
    CHECK(scan.add("wind\\wind_wave"));
    CHECK(!scan.add("wind\\other"));
    CHECK(scan.name == "wind\\wind_wave");
}

// Wind level, level without, wind level: each load has its own scan.
// A fresh scan after reload starts empty and can select a different image.
TEST(LevelWindScan, ReloadCarriesNothingOver)
{
    level_wind_scan::Scan first;
    CHECK(first.add("wind\\wind_wave"));
    level_wind_scan::Scan second;
    CHECK(second.none());
    CHECK(second.name.empty());
    level_wind_scan::Scan third;
    CHECK(third.add("wind\\other"));
    CHECK(!third.none());
}

// Grass alone selects the stock grass wind image.
TEST(LevelWindScan, GrassWithoutBranchShaderNamesTheGrassImage)
{
    level_wind_scan::Scan scan;
    scan.addGrass(true);
    CHECK(!scan.none());
    CHECK(scan.name == "fx\\wind_wave");
}

// With neither grass nor a branch shader, no wind image is selected.
TEST(LevelWindScan, NeitherGrassNorBranchNeedsNoWind)
{
    level_wind_scan::Scan scan;
    scan.addGrass(false);
    CHECK(scan.none());
}

// When both sources are present, the reflected branch binding takes precedence.
TEST(LevelWindScan, BranchImageWinsOverGrass)
{
    level_wind_scan::Scan scan;
    CHECK(scan.add("wind\\other"));
    scan.addGrass(true);
    CHECK(scan.name == "wind\\other");
}

// Require the exact reflected texture roles and reject duplicates, extras and missing bindings.
TEST(LevelWindScan, ReflectedBendMapsRequireExactTextureBindings)
{
    using namespace level_wind_scan;
    // Both details_blend variants declare these VS resources. The reflection
    // slots are deliberately permuted so the matcher cannot assume Lua order.
    const std::array expected{
        TextureBinding{257, kGrassWaves},
        TextureBinding{261, kBendMaps[0].texture},
        TextureBinding{258, kBendMaps[1].texture},
        TextureBinding{260, kBendMaps[2].texture},
        TextureBinding{259, kBendMaps[3].texture},
    };
    const std::array stock{
        TextureBinding{258, "$user$benders_aux"},
        TextureBinding{259, "$user$benders_aux_old"},
        TextureBinding{260, "$user$benders_old"},
        TextureBinding{261, "$user$benders"},
        TextureBinding{257, "fx\\wind_wave"},
    };
    CHECK(matchesBindings(expected, stock));

    auto wrongRole = stock;
    wrongRole[0].name = "$user$benders";
    CHECK(!matchesBindings(expected, wrongRole));
    auto duplicate = stock;
    duplicate[1] = duplicate[0];
    CHECK(!matchesBindings(expected, duplicate));
    auto unrelated = stock;
    unrelated[0].stage = 262;
    unrelated[0].name = "$user$unrelated";
    CHECK(!matchesBindings(expected, unrelated));
    CHECK(!matchesBindings(expected, std::span(stock).first(4)));

    // A branch shadow uses the current pair only. A no-bend permutation
    // has just the wave; a map not reflected by either must be rejected.
    const std::array shadow{stock[4], stock[3], stock[0]};
    const std::array shadowExpected{expected[0], expected[1], expected[2]};
    CHECK(matchesBindings(shadowExpected, shadow));
    CHECK(!matchesBindings(shadowExpected, stock));
    CHECK(matchesBindings(std::span(expected).first(1), std::span(shadow).first(1)));
}
#endif
