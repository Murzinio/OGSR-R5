// When R5 keeps a copy of a finished picture (present_copy.h). Claude Sonnet 5.6 (claude-sonnet-5-6).
#include "mini_test.h"

#include "../ogsr_engine/Include/present_copy.h"

TEST(PresentCopy, AttachmentsOnlyForWhoCopiesThem)
{
    using namespace present_copy;
    const unsigned all = kId | kColor | kDepth;
    CHECK(attachments(false, true, true, false) == all);
    CHECK(attachments(true, false, true, true) == all);
    CHECK(attachments(false, false, true, false) == 0u);
    CHECK(attachments(false, false, false, false) == kColor);
    CHECK(attachments(false, false, false, true) == 0u);
}

TEST(PresentCopy, NoCopyUntilAsked)
{
    present_copy::State s;
    CHECK(!s.wanted());
    CHECK(!s.mustWait()); // nothing presented yet: the capture fails at once, as before
    s.onPresent(false);
    CHECK(s.mustWait());
}

TEST(PresentCopy, WaitingCaptureRunsAfterTheNextCopy)
{
    present_copy::State s;
    s.onPresent(false);
    int runs = 0;
    s.waiting.push_back([&] { ++runs; });
    CHECK(s.wanted());
    s.run();
    CHECK(runs == 0);
    s.onPresent(true);
    CHECK(!s.mustWait());
    s.run();
    s.run();
    CHECK(runs == 1);
    CHECK(!s.wanted());
}

TEST(PresentCopy, ExpectedCopiesRunOut)
{
    present_copy::State s;
    s.expect();
    for (unsigned i = 0; i < present_copy::kExpectedPresents; ++i)
    {
        CHECK(s.wanted());
        s.onPresent(true);
    }
    CHECK(!s.wanted());
    CHECK(!s.mustWait());
    s.onPresent(false);
    CHECK(s.mustWait()); // a long time later: the old copy is not used
}

TEST(PresentCopy, ResetDropsTheCopyAndKeepsWaitingCaptures)
{
    present_copy::State s;
    s.onPresent(false);
    int runs = 0;
    s.waiting.push_back([&] { ++runs; });
    s.reset();
    CHECK(!s.mustWait());
    CHECK(s.wanted());
    s.run();
    CHECK(runs == 0);
    s.onPresent(true);
    s.run();
    CHECK(runs == 1);
}
