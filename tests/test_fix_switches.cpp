// N9: the performance fixes' off switches. Std only. By claude-sonnet-5-6.
#include "mini_test.h"

#include "../ogsr_engine/Include/r5_fix_switches.h"

using r5_fix_switches::Fix;
using r5_fix_switches::Mask;

// Every branch counts on these places: a name keeps its bit.
static_assert(r5_fix_switches::bit(Fix::draw_prepare) == 1u);
static_assert(r5_fix_switches::bit(Fix::mode_samples) == 1u << 5);
static_assert(r5_fix_switches::bit(Fix::mesh_reuse) == 1u << 6);
static_assert(r5_fix_switches::bit(Fix::leftovers) == 1u << 11);
static_assert(r5_fix_switches::bit(Fix::gpu_scene) == 1u << 14);
static_assert(r5_fix_switches::bit(Fix::ui) == 1u << 16);
static_assert(r5_fix_switches::bit(Fix::gpu_motion) == 1u << 17);
static_assert(r5_fix_switches::kAll == (1u << static_cast<unsigned>(Fix::count)) - 1u);

TEST(FixSwitches, NamesMatchTheList)
{
    CHECK_EQ(r5_fix_switches::kNames[static_cast<unsigned>(Fix::opaque_ps)], "opaque_ps");
    CHECK_EQ(r5_fix_switches::kNames[static_cast<unsigned>(Fix::ui)], "ui");
}

TEST(FixSwitches, ListsAreReadWholeOrNotAtAll)
{
    using r5_fix_switches::parse;
    Mask mask = 99;
    CHECK(parse("opaque_ps,ui", mask));
    CHECK_EQ(mask, (1u << 4) | (1u << 16));
    CHECK(parse(" draw_delta  pose_share ,", mask));
    CHECK_EQ(mask, 2u | 8u);
    CHECK(!parse("ui,opaque", mask)); // one unknown name: nothing changes
    CHECK_EQ(mask, 2u | 8u);
    CHECK(parse("all", mask));
    CHECK_EQ(mask, r5_fix_switches::kAll);
    CHECK(parse("none", mask));
    CHECK_EQ(mask, 0u);
    mask = 7;
    CHECK(parse("", mask));
    CHECK_EQ(mask, 0u);
    CHECK_EQ(r5_fix_switches::format(0), "none");
    CHECK_EQ(r5_fix_switches::format((1u << 4) | (1u << 16)), "opaque_ps,ui");
    Mask again = 0;
    CHECK(parse(r5_fix_switches::format(r5_fix_switches::kAll), again));
    CHECK_EQ(again, r5_fix_switches::kAll);
}

// A request counts from the next frame; a recorded view keeps the mask it was collected with.
TEST(FixSwitches, FrameAndViewMasks)
{
    using r5_fix_switches::off;
    const Mask before = r5_fix_switches::requested();
    r5_fix_switches::request(0);
    r5_fix_switches::takeFrame();
    r5_fix_switches::request(r5_fix_switches::bit(Fix::ui));
    CHECK(!off(Fix::ui));
    r5_fix_switches::takeFrame();
    CHECK(off(Fix::ui));
    CHECK(!off(Fix::opaque_ps));
    {
        const r5_fix_switches::ViewScope view(r5_fix_switches::bit(Fix::opaque_ps));
        r5_fix_switches::request(0);
        r5_fix_switches::takeFrame(); // the next frame is already being collected
        CHECK(off(Fix::opaque_ps));
        CHECK(!off(Fix::ui));
        {
            const r5_fix_switches::ViewScope inner(0);
            CHECK(!off(Fix::opaque_ps));
        }
        CHECK(off(Fix::opaque_ps));
    }
    CHECK(!off(Fix::opaque_ps));
    r5_fix_switches::request(before);
    r5_fix_switches::takeFrame();
}
