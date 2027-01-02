// N9: what the scene's GPU work shares with its shaders (Include/r5_gpu_scene.h).
// Author: Claude Sonnet 5.6 (claude-sonnet-5-6, Claude Code), 2 January 2027.
#include "mini_test.h"

#include "../ogsr_engine/Include/r5_gpu_scene.h"

using namespace r5_gpu_scene;

TEST(GpuScene, OnlyMovedGrassAndTreePixelsAreLeftToTheirOwnMotion)
{
    // Grass batches are 0x40000000 | batch and trees visual + 1 before the bit.
    CHECK(wroteItsMotion(0x40000000u | kMovedIdBit));
    CHECK(wroteItsMotion(0x40000000u | kMovedIdBit | 7u));
    CHECK(wroteItsMotion((0u + 1u) | kMovedIdBit));
    CHECK(wroteItsMotion(0x0fffffffu | kMovedIdBit));
    // Sky, static, still grass, the billboards, rigid, skinned, hands and equipment.
    for (std::uint32_t id : {0u, 1u, 0x1fffffffu, 0x40000000u, 0x50000000u, 0x80000000u, 0x8000ffffu,
             0xC0000000u, 0xE0000000u, 0xE000ffffu, 0xF0000000u, 0xF000ffffu})
        CHECK(!wroteItsMotion(id));
}
