// N9 T0: the guard every call outside present() asks first. The device bridge asserts on false.
// Author: claude-sonnet-5-6.
#include "mini_test.h"

#include "../ogsr_engine/Include/r5_device_idle.h"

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
