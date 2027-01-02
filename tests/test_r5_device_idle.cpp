// N9 T0: the guard every call outside present() asks first. The device bridge asserts on false.
// Author: claude-sonnet-5-6.
#include "mini_test.h"

#include "../ogsr_engine/Include/r5_device_idle.h"

#include <thread>

using r5_idle::Owner;
using r5_idle::Reason;

TEST(R5DeviceIdle, CountsByReasonAndPassesWithNoPresent)
{
    Owner owner;
    CHECK(owner.idle(Reason::level_load));
    CHECK(owner.idle(Reason::level_load));
    CHECK(owner.idle(Reason::drain));
    CHECK_EQ(owner.calls(Reason::level_load), 2u);
    CHECK_EQ(owner.calls(Reason::drain), 1u);
    CHECK_EQ(owner.calls(Reason::capture), 0u);
    CHECK_EQ(owner.busy(), 0u);
}

TEST(R5DeviceIdle, DuringARunningPresentFails)
{
    Owner owner;
    {
        const Owner::Present running(owner);
        CHECK(!owner.idle(Reason::level_unload));
    }
    CHECK(owner.idle(Reason::level_unload));
    CHECK_EQ(owner.busy(), 1u);
    CHECK_EQ(owner.calls(Reason::level_unload), 2u);
}

// The hand-over of the next packet asks too, so a second present can't start while one is running.
TEST(R5DeviceIdle, ASecondHandOverDuringAPresentIsBusy)
{
    Owner owner;
    CHECK(owner.idle(Reason::hand_over));
    const Owner::Present running(owner);
    CHECK(!owner.idle(Reason::hand_over));
    CHECK_EQ(owner.busy(), 1u);
    CHECK_EQ(owner.calls(Reason::hand_over), 2u);
}

// N9 T1: recording and presenting belong to one thread, and a present on another is counted.
TEST(R5DeviceIdle, APresentOnAnotherThreadIsCounted)
{
    Owner owner;
    { const Owner::Present anywhere(owner); } // before a thread is named
    CHECK_EQ(owner.wrongThread(), 0u);
    owner.recordHere();
    { const Owner::Present here(owner); }
    CHECK_EQ(owner.wrongThread(), 0u);
    std::thread([&] { const Owner::Present there(owner); }).join();
    CHECK_EQ(owner.wrongThread(), 1u);
    std::thread([&] {
        owner.recordHere(); // the render thread takes over
        const Owner::Present there(owner);
    }).join();
    CHECK_EQ(owner.wrongThread(), 1u);
    { const Owner::Present back(owner); }
    CHECK_EQ(owner.wrongThread(), 2u);
    CHECK(owner.report().find(" wrong_thread=2 ") != std::string::npos);
}

TEST(R5DeviceIdle, TheReportNamesEveryReason)
{
    Owner owner;
    owner.idle(Reason::capture);
    const std::string row = owner.report();
    CHECK_EQ(row.find("busy=0"), 0u);
    for (const char* name : r5_idle::kNames)
        CHECK(row.find(std::string(" ") + name + "=") != std::string::npos);
    CHECK(row.find(" capture=1") != std::string::npos);
}
