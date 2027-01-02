// temporal_direct: a frame reads the history only when nothing of it reads the linear colour hub.
// Author: claude-sonnet-5-6
#include "side.h"
#if R5T_DX12
#include "mini_test.h"

#include "../ogsr_engine/Include/level_temporal_direct.h"

#include <cstring>
#include <iterator>

namespace
{
using level_temporal_direct::Frame;

constexpr Frame eligible()
{
    Frame frame{};
    frame.displayRoute = frame.history = frame.mainAces = frame.storedGrade = true;
    return frame;
}

TEST(LevelTemporalDirect, OffUnlessAsked)
{
    CHECK_EQ(level_temporal_direct::requested, 0);
}

TEST(LevelTemporalDirect, AnyReaderOfTheLinearHubKeepsTodaysPath)
{
    CHECK(level_temporal_direct::blocker(eligible()) == nullptr);
    CHECK(level_temporal_direct::blocker(Frame{}) != nullptr);
    // Each condition alone, with the reason the log shows.
    struct Case
    {
        bool Frame::*member;
        const char* reason;
    };
    const Case cases[]{{&Frame::displayRoute, "route"}, {&Frame::history, "no_history"}, {&Frame::dump, "dump"},
        {&Frame::mainAces, "no_aces"}, {&Frame::storedGrade, "grade"}, {&Frame::depthOfField, "depth_of_field"},
        {&Frame::blurChain, "blur_chain"}, {&Frame::bloomLinear, "bloom"}, {&Frame::manowarLinear, "manowar"}};
    static_assert(sizeof(Frame) == std::size(cases)); // a new condition needs a case
    for (const Case& c : cases)
    {
        Frame frame = eligible();
        frame.*c.member = !(frame.*c.member);
        const char* const why = level_temporal_direct::blocker(frame);
        CHECK(why != nullptr && std::strcmp(why, c.reason) == 0);
    }
}
} // namespace
#endif
