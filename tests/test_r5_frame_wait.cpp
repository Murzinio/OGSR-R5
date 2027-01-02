// N9 T0: one frame latency wait per handed-over frame (HW::WaitOnSwapChain).
// Author: claude-sonnet-5-6.
#include "mini_test.h"

#include <string>
#include <vector>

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

namespace
{
// The hand-over as CHW::PresentSwapChain runs it, with scripted waits.
struct HandOver
{
    r5_wait::FrameSlots slots;
    std::vector<r5_wait::SlotWait> waits;
    const char* removed = nullptr;
    int waited = 0, checked = 0, posted = 0;

    const char* run(int attempts)
    {
        return r5_wait::handOver(
            slots,
            [&] {
                const auto woke = waited < static_cast<int>(waits.size()) ? waits[waited] : r5_wait::SlotWait::timeout;
                ++waited;
                return woke;
            },
            [&] {
                ++checked;
                return removed;
            },
            attempts, [&] { ++posted; });
    }
};
} // namespace

TEST(R5FrameWait, TwoMissedWaitsAreRepeatedBeforeTheHandOver)
{
    using r5_wait::SlotWait;
    HandOver out;
    out.waits = {SlotWait::timeout, SlotWait::timeout, SlotWait::signalled};
    CHECK(out.run(10) == nullptr);
    CHECK_EQ(out.waited, 3);
    CHECK_EQ(out.checked, 2);
    CHECK_EQ(out.posted, 1);
    CHECK(out.slots.take()); // the next frame has its own
}

TEST(R5FrameWait, NoFrameGoesOutWithoutASlot)
{
    HandOver never;
    CHECK(never.run(3) != nullptr);
    CHECK_EQ(never.waited, 3);
    CHECK_EQ(never.posted, 0);
    CHECK(!never.slots.held());
    HandOver broken;
    broken.waits = {r5_wait::SlotWait::failed};
    CHECK(std::string(broken.run(10)) == "the frame latency wait failed");
    CHECK_EQ(broken.waited, 1);
    CHECK_EQ(broken.posted, 0);
    HandOver gone;
    gone.removed = "the device was removed";
    CHECK(std::string(gone.run(10)) == "the device was removed");
    CHECK_EQ(gone.waited, 1);
    CHECK_EQ(gone.posted, 0);
    // A wait that failed on a removed device reports the device, not the wait.
    HandOver both;
    both.waits = {r5_wait::SlotWait::failed};
    both.removed = "the device was removed";
    CHECK(std::string(both.run(10)) == "the device was removed");
    CHECK_EQ(both.checked, 1);
}

// The switch back to the thread after a serial wait that was interrupted or ran out: the serial path
// counts the slot as taken, and threaded mode must wait for it.
TEST(R5FrameWait, ThreadedModeDropsASlotNoWaitConfirmed)
{
    HandOver out;
    CHECK(out.slots.take()); // the serial wait, not signalled: nothing confirms it
    out.slots.dropUnconfirmed();
    out.waits = {r5_wait::SlotWait::signalled};
    CHECK(out.run(10) == nullptr);
    CHECK_EQ(out.waited, 1);
    CHECK_EQ(out.posted, 1);
    HandOver kept;
    CHECK(kept.slots.take());
    kept.slots.confirm(); // the serial wait signalled: the slot is held
    kept.slots.dropUnconfirmed();
    CHECK(kept.run(10) == nullptr);
    CHECK_EQ(kept.waited, 0);
    CHECK_EQ(kept.posted, 1);
}

TEST(R5FrameWait, OnlyAHiddenWindowsSpentWaitsSkipTheFrame)
{
    HandOver never;
    const char* const spent = never.run(3);
    CHECK(r5_wait::skipsFrame(spent, true));
    CHECK(!r5_wait::skipsFrame(spent, false));
    HandOver broken;
    broken.waits = {r5_wait::SlotWait::failed};
    CHECK(!r5_wait::skipsFrame(broken.run(3), true));
    HandOver gone;
    gone.removed = "the device was removed";
    CHECK(!r5_wait::skipsFrame(gone.run(3), true));
}

// A slot taken after the frame before is used, without another wait.
TEST(R5FrameWait, AHeldSlotIsNotWaitedForAgain)
{
    HandOver out;
    CHECK(out.slots.take());
    CHECK(out.slots.held());
    CHECK(out.run(10) == nullptr);
    CHECK_EQ(out.waited, 0);
    CHECK_EQ(out.posted, 1);
}
