// Cases under R5T_DX12 / R5T_VULKAN (side.h) come from that side's copy. Combined by claude-sonnet-5-6.
#include "side.h"
#include "mini_test.h"

#include "../ogsr_engine/xrCDB/cdb_build_wait.h"

#include <chrono>
#include <stdexcept>
#if R5T_VULKAN
#include <thread>
#endif

#if R5T_VULKAN
// Models without a pending build let teardown return immediately.
VK_TEST(CdbBuildWait, IdleAndReadyModelsDoNotWait)
{
    for (std::uint32_t s : {CDB::kModelIdle, CDB::kModelReady})
    {
        std::atomic<std::uint32_t> status{s};
        CDB::waitForPendingBuild(status);
        CHECK_EQ(status.load(), s);
    }
}
#endif
// Teardown returns for idle and ready models and waits only for a launched or running collision build.

#if R5T_VULKAN
// The request is observable before worker entry, so teardown still waits for completion.
VK_TEST(CdbBuildWait, LaunchedBuildIsWaitedForBeforeItsThreadRuns)
{
    std::atomic<std::uint32_t> status{CDB::kModelIdle};
    std::atomic<bool> built{false};
    std::thread builder;
    CHECK(CDB::launchPendingBuild(status, [&] {
        builder = std::thread{[&] {
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
            CHECK(CDB::claimBuild(status));
            built = true;
            status = CDB::kModelReady;
        }};
    }));
    CDB::waitForPendingBuild(status);
    CHECK(built.load());
    builder.join();
}
#endif
#if R5T_DX12
TEST(CdbBuildWait, UnstartedAndFinishedModelsReturn) {
    // Without the guard an idle model spins here forever.
    const std::atomic<std::uint32_t> idle{CDB::kModelIdle};
    CDB::waitForPendingBuild(idle);
    const std::atomic<std::uint32_t> ready{CDB::kModelReady};
    CDB::waitForPendingBuild(ready);
    CHECK(idle.load() == CDB::kModelIdle);
}
#endif

#if R5T_VULKAN
// A thrown launch returns to idle, and the synchronous fallback can claim the build once.
VK_TEST(CdbBuildWait, FailedLaunchLeavesNothingPendingAndOneBuilderClaims)
{
    std::atomic<std::uint32_t> status{CDB::kModelIdle};
    CHECK(!CDB::launchPendingBuild(status, [] { throw std::runtime_error("no thread"); }));
    CDB::waitForPendingBuild(status);
    CHECK(CDB::claimBuild(status));
    CHECK(!CDB::claimBuild(status));
}
#endif
#if R5T_DX12
// A model already building keeps teardown blocked until its ready state is published.
TEST(CdbBuildWait, PendingBuildIsWaitedFor) {
    std::atomic<std::uint32_t> status{CDB::kModelBuilding};
    std::atomic<bool> built{false};
    std::thread builder([&] {
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
        built = true;
        status = CDB::kModelReady;
    });
    CDB::waitForPendingBuild(status);
    CHECK(built.load());
    builder.join();
}
#endif

#if R5T_DX12
// A thrown launch restores idle and allows a synchronous fallback to take ownership.
TEST(CdbBuildWait, FailedLaunchLeavesNothingToWaitFor) {
    std::atomic<std::uint32_t> status{CDB::kModelIdle};
    CHECK(!CDB::launchPendingBuild(status, [] { throw std::runtime_error("no thread"); }));
    CHECK(status.load() == CDB::kModelIdle);
    CDB::waitForPendingBuild(status);
    CHECK(CDB::claimBuild(status)); // the synchronous fallback may still build
}
#endif

#if R5T_DX12
// A published request keeps teardown waiting until the delayed worker finishes.
TEST(CdbBuildWait, LaunchedBuildIsWaitedForBeforeItStarts) {
    std::atomic<std::uint32_t> status{CDB::kModelIdle};
    std::atomic<bool> built{false};
    std::thread builder;
    CHECK(CDB::launchPendingBuild(status, [&] {
        builder = std::thread([&] {
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
            CHECK(CDB::claimBuild(status));
            built = true;
            status = CDB::kModelReady;
        });
    }));
    CDB::waitForPendingBuild(status);
    CHECK(built.load());
    builder.join();
}
#endif

#if R5T_DX12
// An existing builder prevents a second claim on the same status.
TEST(CdbBuildWait, SecondBuildIsRejected) {
    std::atomic<std::uint32_t> status{CDB::kModelIdle};
    CHECK(CDB::claimBuild(status));
    CHECK(!CDB::claimBuild(status));
    status = CDB::kModelReady;
    CHECK(!CDB::claimBuild(status));
}
#endif
