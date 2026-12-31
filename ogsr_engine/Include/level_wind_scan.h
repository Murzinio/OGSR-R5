#pragma once
// The sun wind scan's decision over one level's branch wind shaders (M4 A2),
// std only. A level load starts a new Scan: none of the previous level's
// names or state reach it.

#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>

namespace level_wind_scan
{

// Grass samples its own waves image, the one the detail blender binds
// (details_blend.s). Those shaders load after the texture catalog, so a level
// with grass and no branch wind shader names it here.
inline constexpr char kGrassWaves[] = "fx\\wind_wave";

// Shared by grass and branch shadow shaders. Only reflected entries are
// expected: shadow branches use the current pair, and disabled bending uses none.
struct BendMap {
    const char* resource;
    const char* texture;
};
inline constexpr BendMap kBendMaps[] = {
    {"s_benders", "$user$benders"},
    {"s_benders_aux", "$user$benders_aux"},
    {"s_benders_old", "$user$benders_old"},
    {"s_benders_aux_old", "$user$benders_aux_old"},
};

// Pairs a reflected register with the exact texture name bound to it.
struct TextureBinding {
    std::uint32_t stage;
    std::string_view name;
};

// Verify the entire set, including permutations, without accepting duplicate stages.
inline bool matchesBindings(std::span<const TextureBinding> expected, std::span<const TextureBinding> actual)
{
    if (expected.size() != actual.size())
        return false;
    for (const auto& wanted : expected)
    {
        unsigned hits = 0;
        for (const auto& bound : actual)
        {
            if (bound.stage != wanted.stage)
                continue;
            if (bound.name != wanted.name)
                return false;
            ++hits;
        }
        if (hits != 1)
            return false;
    }
    for (const auto& bound : actual)
    {
        unsigned hits = 0;
        for (const auto& wanted : expected)
            hits += wanted.stage == bound.stage;
        if (hits != 1)
            return false;
    }
    return true;
}

// Collects the single normalized wave image shared by the level's branch and meadow draws.
struct Scan
{
    std::string name{};
    bool saw = false;

    // One branch shader's waves image. False: a second, different image.
    bool add(const std::string& waves)
    {
        if (!saw)
        {
            name = waves;
            saw = true;
            return true;
        }
        return name == waves;
    }
    // After the branch shaders: grass needs the image when none of them did.
    void addGrass(bool details)
    {
        if (!saw && details)
            add(kGrassWaves);
    }
    // Neither branch wind shader nor grass: the level needs no waves image.
    bool none() const noexcept { return !saw; }
};

} // namespace level_wind_scan
