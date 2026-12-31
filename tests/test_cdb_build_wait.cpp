// Cancelled load: teardown waits for a launched or running collision build only.

#include "mini_test.h"

#include "../ogsr_engine/xrCDB/cdb_build_wait.h"

#include <chrono>
#include <stdexcept>
#include <thread>

// Models without a pending build let teardown return immediately.
TEST(CdbBuildWait, IdleAndReadyModelsDoNotWait)
{
    for (std::uint32_t s : {CDB::kModelIdle, CDB::kModelReady})
    {
        std::atomic<std::uint32_t> status{s};
        CDB::waitForPendingBuild(status);
        CHECK_EQ(status.load(), s);
    }
}

// The request is observable before worker entry, so teardown still waits for completion.
TEST(CdbBuildWait, LaunchedBuildIsWaitedForBeforeItsThreadRuns)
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

// A thrown launch returns to idle, and the synchronous fallback can claim the build once.
TEST(CdbBuildWait, FailedLaunchLeavesNothingPendingAndOneBuilderClaims)
{
    std::atomic<std::uint32_t> status{CDB::kModelIdle};
    CHECK(!CDB::launchPendingBuild(status, [] { throw std::runtime_error("no thread"); }));
    CDB::waitForPendingBuild(status);
    CHECK(CDB::claimBuild(status));
    CHECK(!CDB::claimBuild(status));
}
