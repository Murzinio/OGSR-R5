// Needs R5 Vulkan headers or sources (side.h); empty on a tree without them. Gate by claude-sonnet-5-6.
#include "side.h"
#if R5T_VULKAN
// uploadLevel's device-free rules (vk_level.h): both sets lay out on 4-byte offsets, and plans and residents keep only counts and strides.
#include "mini_test.h"

#include "../ogsr_engine/Include/vk_level.h"

#include <cstring>
#include <string>

namespace
{
struct Sources
{
    uint8_t data[64]{};
    vk_game::VertexSource vertices[2][2]{};
    vk_game::IndexSource indices[2][1]{};
    vk_frame::LevelBuffers level{};

    Sources()
    {
        level.bytes = sizeof(level);
        level.worldGeneration = 4;
        for (uint32_t s = 0; s < 2; ++s)
        {
            vertices[s][0] = {data, 1, 32};
            vertices[s][1] = {data, 3, 2};
            indices[s][0] = {reinterpret_cast<const uint16_t*>(data), 3};
            level.sets[s] = {vertices[s], indices[s], 2, 1};
        }
    }
    std::string token()
    {
        vk_level::Plan plan;
        const char* result = vk_level::plan(&level, plan);
        return result ? result : "";
    }
};
} // namespace

// Two vertex sources and one index source per set lay out at 32/40 bytes with stride 2, 48 bytes per set.
VK_TEST(VkLevel, LaysOutBothSetsOnFourByteOffsets)
{
    Sources s;
    vk_level::Plan plan;
    CHECK(vk_level::plan(&s.level, plan) == nullptr);
    for (const vk_level::SetPlan& set : plan.sets)
    {
        CHECK_EQ(set.vertices.size(), size_t(2));
        CHECK_EQ(set.vertices[1].offset, 32u);
        CHECK_EQ(set.indices[0].offset, 40u); // 32 + 6 rounded up to 40
        CHECK_EQ(set.indices[0].stride, 2u);
        CHECK_EQ(set.bytes, 48u);
    }
}

// The alternate set may be empty only with both counts zero; a half-empty set names level_set1_sources.
VK_TEST(VkLevel, AlternateSetMayBeEmptyOnlyWithBothCountsZero)
{
    Sources s;
    s.level.sets[1] = {};
    CHECK_EQ(s.token(), std::string());
    s.level.sets[1] = {s.vertices[1], nullptr, 2, 0};
    CHECK_EQ(s.token(), std::string("level_set1_sources"));
    s.level.sets[1] = {nullptr, s.indices[1], 0, 1};
    CHECK_EQ(s.token(), std::string("level_set1_sources"));
}

// Every malformed field (bytes, generation, set sources, vertex data/count/stride incl. 2 GB+ overflow, index data, null level) fails with its exact token.
VK_TEST(VkLevel, RejectsBadRecords)
{
    const auto expect = [](const char* token, auto change) {
        Sources s;
        change(s);
        CHECK_EQ(s.token(), std::string(token));
    };
    expect("level_bytes", [](Sources& s) { s.level.bytes -= 1; });
    expect("level_generation", [](Sources& s) { s.level.worldGeneration = 0; });
    expect("level_set0_sources", [](Sources& s) { s.level.sets[0] = {}; });
    expect("level_set0_sources", [](Sources& s) { s.level.sets[0].vertices = nullptr; });
    expect("level_set0_vertices", [](Sources& s) { s.vertices[0][1].data = nullptr; });
    expect("level_set0_vertices", [](Sources& s) { s.vertices[0][0].count = 0; });
    expect("level_set0_vertices", [](Sources& s) { s.vertices[0][0].stride = 0; });
    expect("level_set1_vertices", [](Sources& s) { s.vertices[1][0] = {s.data, 0x40000000u, 4}; });
    expect("level_set1_vertices", [](Sources& s) {
        s.vertices[1][0] = {s.data, 0x80000000u, 1};
        s.vertices[1][1] = {s.data, 0x80000000u, 1};
    });
    expect("level_set1_indices", [](Sources& s) { s.indices[1][0].data = nullptr; });
    vk_level::Plan plan;
    CHECK_EQ(std::string(vk_level::plan(nullptr, plan)), std::string("level_null"));
}

// The resident keeps generation, counts and strides after the source is zeroed; data pointers stay null.
VK_TEST(VkLevel, ResidentKeepsCountsAndStridesWithoutData)
{
    Sources s;
    s.level.sets[1] = {};
    vk_level::Plan plan;
    CHECK(vk_level::plan(&s.level, plan) == nullptr);
    const vk_level::Resident resident(s.level.worldGeneration, plan);
    std::memset(&s.level, 0, sizeof(s.level));
    const vk_frame::LevelBuffers& view = resident.view();
    CHECK_EQ(view.worldGeneration, 4u);
    CHECK_EQ(view.sets[0].vbCount, 2u);
    CHECK_EQ(view.sets[0].ibCount, 1u);
    CHECK_EQ(view.sets[0].vertices[0].stride, 32u);
    CHECK_EQ(view.sets[0].vertices[1].count, 3u);
    CHECK_EQ(view.sets[0].indices[0].count, 3u);
    CHECK(view.sets[0].vertices[0].data == nullptr && view.sets[0].indices[0].data == nullptr);
    CHECK_EQ(view.sets[1].vbCount, 0u);
    CHECK_EQ(view.sets[1].ibCount, 0u);
}
#endif
