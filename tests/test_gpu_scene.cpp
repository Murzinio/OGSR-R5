// N9: the switches of the scene's GPU work (Include/r5_gpu_scene.h).
// Author: Claude Sonnet 5.6 (claude-sonnet-5-6, Claude Code), 2 January 2027.
#include "mini_test.h"

#include "../ogsr_engine/Include/r5_gpu_scene.h"

using namespace r5_gpu_scene;

TEST(GpuScene, EverythingIsOnWithoutSwitches)
{
    for (std::uint32_t frame : {0u, 1u, 127u, 128u, 100000u})
        CHECK_EQ(items(0u, false, frame), kAll);
}

TEST(GpuScene, AnOffSwitchStaysOffAlsoInACycle)
{
    for (unsigned i = 0; i < kItemCount; ++i)
        for (std::uint32_t frame = 0; frame < 8u * kItemCount * kCycleFrames; frame += kCycleFrames / 2u)
        {
            CHECK((items(1u << i, false, frame) & (1u << i)) == 0u);
            CHECK((items(1u << i, true, frame) & (1u << i)) == 0u);
        }
}

TEST(GpuScene, TheCycleGivesEachItemOffOnOnOffAlone)
{
    for (unsigned i = 0; i < kItemCount; ++i)
        for (unsigned step = 0; step < 4u; ++step)
        {
            const std::uint32_t frame = (4u * i + step) * kCycleFrames;
            const unsigned expected = step == 0u || step == 3u ? kAll & ~(1u << i) : kAll;
            CHECK_EQ(items(0u, true, frame), expected);
            CHECK_EQ(items(0u, true, frame + kCycleFrames - 1u), expected);
        }
    CHECK_EQ(items(0u, true, 4u * kItemCount * kCycleFrames), items(0u, true, 0u));
}
