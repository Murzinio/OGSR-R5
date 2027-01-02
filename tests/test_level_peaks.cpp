// Needs R5 DX12 headers or sources (side.h); empty on a tree without them. Gate by claude-sonnet-5-6.
#include "side.h"
#if R5T_DX12
#include "mini_test.h"

#include "../ogsr_engine/Include/level_peaks.h"
#include "../ogsr_engine/Include/level_setting_rows.h"

#include <cstring>
#include <string>
#include <vector>

// N8 M4 A11 and A12.

namespace {
std::vector<level_peaks::Row> g_rows;
bool g_pip = false;
// Capture emitted peak rows for assertions on demand and view.
void Collect(const level_peaks::Row& r) { g_rows.push_back(r); }
// Expose the fixture's renderer PiP flag to the demand collector.
bool Pip() { return g_pip; }
// Reset peak state and install the fixture callbacks so each case starts independently.
void Fresh() {
    level_peaks::configure(&Collect, &Pip);
    level_peaks::flush(true);
    g_rows.clear();
    g_pip = false;
}
using level_peaks::List;

// Demand at the cap is ordinary; the first value over it produces one immediate over-cap row.
TEST(LevelPeaks, CapIsNotARefusalAndOneMoreIsLoggedAtOnceOnce) {
    Fresh();
    level_peaks::note(List::rigid, 2048, 4096);
    CHECK_EQ(g_rows.size(), 0u);
    level_peaks::note(List::rigid, 4096, 4096); // over the watch mark, not over the cap
    CHECK_EQ(g_rows.size(), 1u);
    CHECK(!g_rows[0].over);
    level_peaks::note(List::rigid, 4097, 4096); // boundary: the refused push
    CHECK_EQ(g_rows.size(), 2u);
    CHECK(g_rows[1].over);
    CHECK_EQ(g_rows[1].demand, 4097u);
    level_peaks::note(List::rigid, 4097, 4096);
    CHECK_EQ(g_rows.size(), 2u);
}

// Final flush emits independent main and PiP peaks and clears them for the next flush.
TEST(LevelPeaks, ViewsAreApartAndFinalFlushListsAllThenClears) {
    Fresh();
    level_peaks::note(List::skin, 10, 4096);
    g_pip = true;
    level_peaks::note(List::skin, 7, 4096);
    level_peaks::note(List::skin, 3, 4096); // not a new peak
    level_peaks::flush(true);
    CHECK_EQ(g_rows.size(), 2u);
    CHECK(!g_rows[0].pip && g_rows[0].demand == 10u && g_rows[0].final);
    CHECK(g_rows[1].pip && g_rows[1].demand == 7u);
    CHECK_EQ(std::strcmp(g_rows[0].list, "skin"), 0);
    g_rows.clear();
    level_peaks::flush(true);
    CHECK_EQ(g_rows.size(), 0u);
}

// A frame flush emits a new peak only after demand grows by at least a quarter.
TEST(LevelPeaks, FrameFlushOnlyWhenGrownByAQuarter) {
    Fresh();
    level_peaks::note(List::ui, 100, 4096);
    level_peaks::flush(false);
    level_peaks::note(List::ui, 120, 4096);
    level_peaks::flush(false);
    CHECK_EQ(g_rows.size(), 1u);
    level_peaks::note(List::ui, 126, 4096);
    level_peaks::flush(false);
    CHECK_EQ(g_rows.size(), 2u);
}

// A recorder's scope names the view's frame and PiP flag without asking the renderer; an inner scope
// without a frame keeps it, and outside a scope the row carries no frame. Gate by claude-sonnet-5-6.
TEST(LevelPeaks, TheSameLevelNameIsNotWrittenAgain) {
    Fresh();
    const char* name = "a_level_name_longer_than_the_small_string";
    CHECK(level_peaks::setLevel(name));
    const char* kept = level_peaks::state().level.c_str();
    CHECK(!level_peaks::setLevel(name));
    CHECK(level_peaks::state().level.c_str() == kept);
    CHECK(level_peaks::setLevel(nullptr));
    CHECK(!level_peaks::setLevel(""));
}

TEST(LevelPeaks, ARecordedViewNamesItsOwnFrameAndView) {
    Fresh();
    g_pip = true; // what the renderer would say, on a later frame
    {
        const level_peaks::ViewScope recording(false, 1234u);
        const level_peaks::ViewScope inner(false);
        level_peaks::note(List::rigid, 3000, 4096);
    }
    CHECK_EQ(g_rows.size(), 1u);
    CHECK(!g_rows[0].pip && g_rows[0].frame == 1234u);
    level_peaks::note(List::skin, 3000, 4096);
    CHECK_EQ(g_rows.size(), 2u);
    CHECK(g_rows[1].pip && g_rows[1].frame == 0u);
    level_peaks::flush(true);
}

// Collect setting rows due under the supplied values and retained seen state.
std::vector<std::string> Due(level_setting_rows::Seen& seen, const level_setting_rows::Silent& s) {
    std::vector<std::string> out;
    level_setting_rows::silent(s, [&](const char* name, bool active, const std::string& value) {
        if (seen.due(name, active, value))
            out.push_back(std::string(name) + "=" + value);
    });
    return out;
}

// With compiled defaults, the only setting row is the DLSS quality difference.
TEST(LevelSettingRows, CompiledDefaultsGiveOnlyDlssQuality) {
    level_setting_rows::Seen seen;
    level_setting_rows::Silent s; // compiled defaults plus a non-native DLSS quality
    s.dlssSelected = true;
    s.dlssQualityNative = false;
    const auto rows = Due(seen, s);
    CHECK_EQ(rows.size(), 1u);
    CHECK(rows[0] == "r_aa_dlss_quality=0");
}

// When settings match the release values, no difference rows are due.
TEST(LevelSettingRows, ReleaseValuesGiveNone) {
    level_setting_rows::Seen seen;
    level_setting_rows::Silent s; // n8.ltx: TAA, DLSS-G off
    CHECK_EQ(Due(seen, s).size(), 0u);
}

// Distinct settings use distinct rows, and changing one setting only reports that setting again.
TEST(LevelSettingRows, EveryCommandHasItsOwnRow) {
    level_setting_rows::Seen seen;
    level_setting_rows::Silent s;
    s.sunDetails = s.smapLowLod = s.wireframe = s.tessellation = true;
    s.fsr3Selected = true;
    s.fsr3QualityNative = false;
    s.grassShadows[0] = 2;
    s.bloomThreshold = 1;
    s.bloomSpeed = 50;
    s.parallaxRange = 90;
    s.anisoSmap = 4;
    s.dlssSelected = true;
    s.dlssQualityNative = s.dlssPresetDefault = false;
    s.scale3dss = 2;
    s.hudDrops1[0] = 5;
    s.hudDrops2[0] = 5;
    CHECK_EQ(Due(seen, s).size(), 15u);
    s.fsr3Quality = 1;
    const auto more = Due(seen, s);
    CHECK_EQ(more.size(), 1u);
    CHECK(more[0].rfind("r_aa_fsr3_quality=", 0) == 0);
}

// A changed value, re-enable or reload makes the setting due again without repeating stable values.
TEST(LevelSettingRows, ChangedValueOffOnAndReloadAreDueAgain) {
    level_setting_rows::Seen seen;
    level_setting_rows::Silent s;
    s.parallaxRange = 90;
    CHECK_EQ(Due(seen, s).size(), 1u);
    CHECK_EQ(Due(seen, s).size(), 0u);
    s.parallaxRange = 100;
    CHECK_EQ(Due(seen, s).size(), 1u);
    s.parallaxRange = 60;
    CHECK_EQ(Due(seen, s).size(), 0u);
    s.parallaxRange = 100;
    CHECK_EQ(Due(seen, s).size(), 1u);
    seen.reset();
    CHECK_EQ(Due(seen, s).size(), 1u);
}

// A HUD-drop difference is suppressed when the raindrop setting is disabled.
TEST(LevelSettingRows, HudDropsNeedTheRaindropSetting) {
    level_setting_rows::Seen seen;
    level_setting_rows::Silent s;
    s.hudDrops1[0] = 5;
    s.hudRaindrops = false;
    CHECK_EQ(Due(seen, s).size(), 0u);
}
// Unload reports the level name saved before teardown, then clears it.
TEST(LevelPeaks, UnloadRowsCarryTheNameTakenWhileTheLevelLived) {
    Fresh();
    char name[] = "l01_escape";
    level_peaks::setLevel(name);
    level_peaks::note(List::rigid, 3, 4096);
    name[0] = 'x'; // the level and its name are gone by the unload flush
    level_peaks::flush(true);
    CHECK_EQ(g_rows.size(), 1u);
    CHECK_EQ(std::strcmp(g_rows[0].level, "l01_escape"), 0);
    level_peaks::setLevel(nullptr);
    g_rows.clear();
    level_peaks::note(List::rigid, 3, 4096);
    level_peaks::flush(true);
    CHECK_EQ(std::strcmp(g_rows[0].level, "none"), 0);
}

// With no sink installed, demand updates emit no rows.
TEST(LevelPeaks, NoSinkCollectsNothing) {
    Fresh();
    level_peaks::configure(nullptr, &Pip);
    level_peaks::note(List::rigid, 5000, 4096);
    level_peaks::configure(&Collect, &Pip);
    level_peaks::flush(true);
    CHECK_EQ(g_rows.size(), 0u);
}
// Each change to the nondefault bloom speed emits its own row; stable values stay quiet.
TEST(LevelSettingRows, BloomSpeedChangesGiveARowAgain) {
    level_setting_rows::Seen seen;
    level_setting_rows::Silent s;
    s.bloomSpeed = 50;
    CHECK_EQ(Due(seen, s).size(), 1u);
    s.bloomSpeed = 75;
    CHECK(Due(seen, s) == std::vector<std::string>{"r2_ls_bloom_speed=75"});
    s.bloomSpeed = 25;
    CHECK(Due(seen, s) == std::vector<std::string>{"r2_ls_bloom_speed=25"});
    s.bloomSpeed = 100; // the compiled default: the row goes inactive
    CHECK_EQ(Due(seen, s).size(), 0u);
    s.bloomSpeed = 50;
    CHECK_EQ(Due(seen, s).size(), 1u);
    seen.reset(); // a reload
    CHECK_EQ(Due(seen, s).size(), 1u);
}

// Main and PiP demand follow the packet view even when the renderer flag disagrees.
TEST(LevelPeaks, PacketViewBeatsTheRendererFlag) {
    Fresh();
    g_pip = false;
    {
        const level_peaks::ViewScope view(true);
        level_peaks::note(List::transparent_sum, 9, 8192);
    }
    level_peaks::note(List::transparent_sum, 4, 8192); // main, after the PiP peak
    level_peaks::flush(true);
    CHECK_EQ(g_rows.size(), 2u);
    CHECK(!g_rows[0].pip && g_rows[0].demand == 4u);
    CHECK(g_rows[1].pip && g_rows[1].demand == 9u);
}
} // namespace

// The static-view list accepts exactly its capacity and rejects one additional draw.
TEST(LevelPeaks, StaticViewAcceptsUpToItsCap)
{
    static_assert(level_peaks::kMaxStaticViewDraws == 8192);
    volatile std::size_t draws = 4097; // run time, not folded
    CHECK(level_peaks::staticViewFits(draws));
    draws = 8192;
    CHECK(level_peaks::staticViewFits(draws));
    draws = 8193;
    CHECK(!level_peaks::staticViewFits(draws));
}
#endif
