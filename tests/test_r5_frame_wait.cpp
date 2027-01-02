// N9 T0: one frame latency wait per handed-over frame (HW::WaitOnSwapChain).
// Author: claude-sonnet-5-6.
#include "mini_test.h"

#include "../ogsr_engine/Include/r5_frame_wait.h"

TEST(R5FrameWait, OneWaitForEachFrameHandedOver)
{
    r5_wait::FrameSlots slots;
    for (int frame = 0; frame < 3; ++frame)
    {
        CHECK(slots.take());
        CHECK(!slots.take());
        slots.handedOver();
    }
}

TEST(R5FrameWait, AFrameThatNeverPresentedKeepsItsSlot)
{
    r5_wait::FrameSlots slots;
    CHECK(slots.take());
    // An inactive window: the frame waited and was not handed over. A resize changes nothing either.
    CHECK(!slots.take());
    slots.handedOver();
    CHECK(slots.take());
}

TEST(R5FrameWait, AWaitThatRanOutIsRepeated)
{
    r5_wait::FrameSlots slots;
    CHECK(slots.take());
    slots.missed();
    CHECK(slots.take()); // the same frame waits again
    CHECK(!slots.take());
    slots.handedOver();
    CHECK(slots.take());
}

TEST(R5FrameWait, AFailedPresentStillCounts)
{
    r5_wait::FrameSlots slots;
    CHECK(slots.take());
    slots.handedOver(); // handed over before Present could fail
    CHECK(slots.take());
    CHECK(!slots.take());
}

TEST(R5FrameWait, AFrameHandedOverWithoutAWaitTakesNoExtraOne)
{
    r5_wait::FrameSlots slots;
    slots.handedOver(); // presented with no wait, as while there is no wait object
    CHECK(slots.take());
    CHECK(!slots.take());
}

TEST(R5FrameWait, ANewSwapchainStartsWithNoSlot)
{
    r5_wait::FrameSlots slots;
    CHECK(slots.take());
    slots.newSwapchain();
    CHECK(slots.take());
    CHECK(!slots.take());
}
