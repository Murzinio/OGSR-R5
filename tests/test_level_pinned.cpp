// Needs R5 Vulkan headers or sources (side.h); empty on a tree without them. Gate by claude-sonnet-5-6.
#include "side.h"
#if R5T_VULKAN
// Pinned-setting notes: interactive play logs once per change, a replay never pins and PerSetting reports once per value.
#include "mini_test.h"

#include "level_pinned.h"

// A replay pins nothing and logs nothing.
VK_TEST(LevelPinned, ReplayNeverPinsNorLogs)
{
    level_pinned::Note note;
    int lines = 0;
    CHECK(!note.pin(false, true, 1, [&] { ++lines; }));
    CHECK_EQ(lines, 0);
}

// One log line per value change: repeats, undos and re-sets each log exactly once.
VK_TEST(LevelPinned, OneLinePerChange)
{
    level_pinned::Note note;
    int lines = 0;
    const auto log = [&] { ++lines; };
    CHECK(!note.pin(true, false, 0, log));
    CHECK(note.pin(true, true, 1, log));
    CHECK(note.pin(true, true, 1, log));
    CHECK_EQ(lines, 1);
    CHECK(note.pin(true, true, 2, log)); // another value
    CHECK_EQ(lines, 2);
    CHECK(!note.pin(true, false, 0, log)); // undone
    CHECK(note.pin(true, true, 2, log));   // and set again
    CHECK_EQ(lines, 3);
}

// One line per setting value, however many lights are clamped in however many views.
// Per-setting reports collapse any number of lights and views to one line per value.
VK_TEST(LevelPinned, PerSettingReportsOncePerValue)
{
    level_pinned::PerSetting note;
    int lines = 0;
    const uint64_t views[]{1, 1, 1, 2, 2, 1};
    for (const uint64_t setting : views)
    {
        note.observe(setting);
        for (int light = 0; light < 3; ++light)
            lines += note.report();
    }
    CHECK_EQ(lines, 3);
}

// The third cookie as the local harvest drives it: A+B+C, A+B, A+B+D names two.
// A third cookie re-logs after a clean view: A+B+C, A+B, A+B+D names two.
VK_TEST(LevelPinned, ThirdCookieIsNamedAgainAfterACleanView)
{
    level_pinned::Note note;
    int lines = 0;
    const auto log = [&] { ++lines; };
    for (const uint64_t third : {uint64_t(3), uint64_t(0), uint64_t(3)})
        note.pin(true, third != 0, third, log);
    CHECK_EQ(lines, 2);
}
#endif
