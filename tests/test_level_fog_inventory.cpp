// Needs R5 DX12 headers or sources (side.h); empty on a tree without them. Gate by claude-sonnet-5-6.
#include "side.h"
#if R5T_DX12
#include "mini_test.h"
#include "../ogsr_engine/Include/level_fog_inventory.h"
#include <string>
#include <vector>

namespace
{
// Append raw fixture bytes without interpreting them.
void put(std::string& s, const void* p, std::size_t n) { s.append(static_cast<const char*>(p), n); }
// Append an inventory count in the loader's 32-bit format.
void putU32(std::string& s, std::uint32_t v) { put(s, &v, sizeof(v)); }
// Append a profile, transform and obstacle payload in inventory order.
void putVolume(std::string& s, const char* profile, float x, std::uint32_t obstacles)
{
    s += profile;
    s += "\r\n";
    float m[16]{};
    m[0] = m[5] = m[10] = m[15] = 1.0f;
    m[12] = x;
    put(s, m, sizeof(m));
    putU32(s, obstacles);
    const float filler[16]{};
    for (std::uint32_t i = 0; i < obstacles; ++i)
        put(s, filler, sizeof(filler));
}
} // namespace

// Skip each volume's obstacle records so the next profile and transform stay aligned.
TEST(LevelFogInventory, StepsOverObstaclesToTheNextVolume)
{
    std::string s;
    putU32(s, 3);
    putVolume(s, "fog\\a.ltx", 1.0f, 2);
    putVolume(s, "fog\\b.ltx", 2.0f, 0);
    putVolume(s, "fog\\c.ltx", 3.0f, 5);
    std::vector<level_fog_inventory::Volume> out;
    CHECK(level_fog_inventory::parse(s.data(), s.size(), out));
    CHECK_EQ(out.size(), std::size_t(3));
    CHECK(out[1].profile == "fog\\b.ltx");
    CHECK(out[2].profile == "fog\\c.ltx");
    CHECK_EQ(out[2].transform[12], 3.0f);
}

// A truncated inventory fails parsing but retains every complete volume before the cut.
TEST(LevelFogInventory, CutFilesKeepOnlyCompleteVolumes)
{
    std::string s;
    putU32(s, 2);
    putVolume(s, "a", 1.0f, 1);
    const std::size_t first = s.size();
    putVolume(s, "b", 2.0f, 1);
    std::vector<level_fog_inventory::Volume> out;
    for (std::size_t n = 0; n < s.size(); ++n)
    {
        CHECK(!level_fog_inventory::parse(s.data(), n, out));
        CHECK_EQ(out.size(), std::size_t(n >= first ? 1 : 0));
    }
}

// Reject an obstacle count larger than the available record data without emitting the partial volume.
TEST(LevelFogInventory, HugeObstacleCountIsRejected)
{
    std::string s;
    putU32(s, 1);
    putVolume(s, "a", 1.0f, 0);
    const std::uint32_t huge = 0xFFFFFFFFu;
    s.replace(s.size() - sizeof(huge), sizeof(huge), reinterpret_cast<const char*>(&huge), sizeof(huge));
    std::vector<level_fog_inventory::Volume> out;
    CHECK(!level_fog_inventory::parse(s.data(), s.size(), out));
    CHECK(out.empty());
}
#endif
