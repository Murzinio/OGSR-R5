#include "mini_test.h"

#include "../ogsr_engine/Include/level_post_store.h"

#include <cwchar>

namespace
{
using namespace level_post_store;

Frame liveFrame() // A dry native frame with R4's ACES and nothing else going on.
{
    Frame frame{};
    frame.displayRoute = true;
    frame.mainAces = true;
    return frame;
}

// The stored hub is drawn for the grade, not for a frame that has to take today's path.
TEST(LevelPostStore, GradeReadsTheHubOnlyOnTheLiveDisplayRoute)
{
    const Switches on{};
    const Frame live = liveFrame();
    CHECK(gradeReadsHub(on, live));
    CHECK(storeHub(on, live));

    Frame hybrid = live;
    hybrid.displayRoute = false;
    CHECK(!gradeReadsHub(on, hybrid));
    CHECK(!storeHub(on, hybrid));

    Frame reinhard = live;
    reinhard.mainAces = false;
    CHECK(!gradeReadsHub(on, reinhard));
    CHECK(!storeHub(on, reinhard));
}

// Depth of field rewrites the hub before the grade, so no stored image is drawn for the grade.
TEST(LevelPostStore, DepthOfFieldKeepsTodaysGrade)
{
    const Switches on{};
    Frame frame = liveFrame();
    frame.depthOfField = true;
    CHECK(!gradeReadsHub(on, frame));
    CHECK(!storeHub(on, frame));

    // The manowar mask runs before depth of field and still reads it.
    frame.manowar = true;
    CHECK(manowarReadsHub(on, frame));
    CHECK(storeHub(on, frame));
    CHECK(!gradeReadsHub(on, frame));
}

// Each off switch removes only its own reader, and the last reader removes the stored image.
TEST(LevelPostStore, OffSwitchesAreIndependent)
{
    Frame frame = liveFrame();
    frame.manowar = true;

    Switches on{};
    on.grade = false;
    CHECK(!gradeReadsHub(on, frame));
    CHECK(manowarReadsHub(on, frame));
    CHECK(storeHub(on, frame));

    on = Switches{};
    on.manowar = false;
    CHECK(gradeReadsHub(on, frame));
    CHECK(!manowarReadsHub(on, frame));
    CHECK(storeHub(on, frame));

    on.grade = false;
    CHECK(!storeHub(on, frame));

    on = Switches{};
    on.temporal = false;
    CHECK(!storeTemporal(on, true, true));
    CHECK(gradeReadsHub(on, frame));
}

// Without a history the resolve reads one tap, so the pre-pass would only add work.
TEST(LevelPostStore, TemporalPrePassNeedsHistory)
{
    const Switches on{};
    CHECK(storeTemporal(on, true, true));
    CHECK(!storeTemporal(on, true, false));
    CHECK(!storeTemporal(on, false, true));
}

// A consumer takes the stored image only when every constant of its own display map is the same.
TEST(LevelPostStore, LooksMatchOnlyWhenEveryConstantMatches)
{
    const Look stored{1.5f, 1.f, 0.9f, {0.5f, 0.4f, 0.3f}};
    CHECK(Look(stored) == stored);
    Look other = stored;
    other.exposureScale = 1.25f;
    CHECK(!(other == stored));
    other = stored;
    other.curveExposure = -1.f; // ssfx_use_aces off
    CHECK(!(other == stored));
    other = stored;
    other.saturation = 1.f;
    CHECK(!(other == stored));
    for (int channel = 0; channel < 3; ++channel)
    {
        other = stored;
        other.color[channel] += 0.01f;
        CHECK(!(other == stored));
    }
}

// The switches are diagnostic switches, so a run without -r5_diag cannot turn a repair off.
TEST(LevelPostStore, SwitchesAreInTheDiagnosticFamily)
{
    for (const wchar_t* name : {kTemporalOff, kGradeOff, kManowarOff})
        CHECK(std::wcsncmp(name, L"-r5_no_stored_", 14) == 0);
}
} // namespace
