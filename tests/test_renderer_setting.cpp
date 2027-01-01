// Author: claude-sonnet-5-6
// The saved renderer setting: what one start does with user.ltx, the command line and the marker of the
// last start, and that a saved choice starts like its switches.
#include "side.h"
#if R5T_DX12 && R5T_VULKAN
#include "mini_test.h"

#include "../ogsr_engine/Include/renderer_setting.h"
#include "../ogsr_engine/Include/vk_startup_options.h"

#include <cstdio>
#include <string>

using namespace renderer_setting;

namespace
{
// A marker file in the temporary folder, removed with its test.
struct Marker
{
    std::string path;
    Marker()
    {
        char folder[MAX_PATH]{};
        GetTempPathA(MAX_PATH, folder);
        path = std::string(folder) + "r5_renderer_start_test_" + std::to_string(GetCurrentProcessId()) + ".txt";
        std::remove(path.c_str());
    }
    ~Marker() { std::remove(path.c_str()); }
    Plan start(const wchar_t* line, const char* config, bool module = true) const
    {
        return begin(line, config, module, path.c_str());
    }
    std::optional<Choice> left() const { return readMarker(path.c_str()); }
};

constexpr const wchar_t* kPlayer = L"x.exe";
constexpr const char* kSavedDx12 = "vid_mode 1920x1080\r\nrenderer renderer_r5_native\r\n";
constexpr const char* kSavedVulkan = "renderer renderer_r5_vk\r\n";

// The two parses of the started line, done as WinMain does them after the setting added its switches.
struct Started
{
    r5_diag_gate::Parsed line;
    renderer_selection::Selection selection;
    vk_startup::Options options;
};

Started started(const wchar_t* text, Choice choice)
{
    const std::wstring full = withSwitches(text, kSwitches[choice]);
    Started s;
    s.line = r5_diag_gate::parse(full.c_str(), r5_diag_gate::loadRule(full.c_str()));
    const auto gated = r5_diag_gate::arguments(s.line.argv);
    const auto typed = r5_diag_gate::arguments(s.line.typed);
    s.selection = renderer_selection::parse(gated.data(), static_cast<int>(gated.size()));
    s.options = vk_startup::Join(s.selection, typed.data(), static_cast<int>(typed.size()));
    return s;
}
} // namespace

TEST(RendererSetting, ReadsTheLastKnownNameOfTheConfig)
{
    CHECK_EQ(fromConfig(""), kR4);
    CHECK_EQ(fromConfig("vid_mode 1920x1080\r\n"), kR4);
    CHECK_EQ(fromConfig("renderer renderer_r4"), kR4);
    CHECK_EQ(fromConfig("renderer renderer_r5_native\n"), kDx12);
    CHECK_EQ(fromConfig("  renderer\tRenderer_R5_VK \r\n"), kVulkan);
    CHECK_EQ(fromConfig(kSavedDx12), kDx12);
    CHECK_EQ(fromConfig("renderer renderer_r5_vk\nrenderer renderer_r4\n"), kR4);
    // Old user.ltx files name the original game's renderers.
    for (const char* old : {"renderer renderer_r1", "renderer renderer_r2a", "renderer renderer_r2.5",
             "renderer renderer_r3", "renderer renderer_r5", "renderer", "renderer \r\n",
             "rendererx renderer_r5_vk", "_renderer renderer_r5_vk", "renderer renderer_r5_vk extra"})
        CHECK_EQ(fromConfig(old), kR4);
    // The console keeps its value on a name it doesn't know.
    CHECK_EQ(fromConfig("renderer renderer_r5_native\nrenderer renderer_r2\n"), kDx12);
    CHECK_EQ(fromConfig(std::string_view("\0\0\nrenderer renderer_r5_vk\n", 28)), kR4);
    // No choice in the file is not the same as R4 in it.
    CHECK(!inConfig("") && !inConfig("vid_mode 1920x1080\r\n") && !inConfig("renderer renderer_r2a"));
    CHECK(inConfig("renderer renderer_r4\r\n") == kR4);
}

TEST(RendererSetting, NoChoiceStartsR4AndLeavesNoMarker)
{
    const Marker marker;
    for (const char* config : {"", "renderer renderer_r4", "renderer renderer_r2a"})
    {
        const Plan plan = marker.start(kPlayer, config);
        CHECK(plan.start == kR4 && !plan.fallback);
        CHECK(!marker.left() && !unproven() && !fellBack);
    }
}

TEST(RendererSetting, EachChoiceStartsAndIsMarked)
{
    for (const auto& [config, choice] : {std::pair{kSavedDx12, kDx12}, std::pair{kSavedVulkan, kVulkan}})
    {
        const Marker marker;
        const Plan plan = marker.start(L"\"C:\\a game\\x.exe\" -ltx R5.ltx", config);
        CHECK(plan.start == choice && !plan.fallback);
        CHECK(marker.left() == choice && unproven());
        startedWell();
        CHECK(!marker.left() && !unproven());
        CHECK(marker.start(kPlayer, config).start == choice); // a good start changes nothing
    }
}

TEST(RendererSetting, ASavedChoiceStartsLikeItsSwitches)
{
    for (const wchar_t* line : {L"x.exe", L"\"C:\\a game\\x.exe\"", L"x.exe -ltx R5.ltx -bg_window",
             L"x.exe -start server(all/single/alife/new) client(localhost)", L"x.exe -load my save"})
    {
        const Started dx12 = started(line, kDx12);
        CHECK(dx12.selection.native && !dx12.selection.r5 && dx12.options.mode == vk_startup::Mode::r4);
        CHECK(!dx12.options.error);
        for (const char* name : {"-r5_native_only", "-level_live", "-level_ui", "-n7_interactive"})
            CHECK(r5_diag_gate::has(dx12.line, name)); // also without -r5_diag, and before -load
        const auto args = r5_diag_gate::arguments(dx12.line.argv);
        CHECK(level_interactive_args::refusal(std::vector<std::wstring_view>(args.begin(), args.end())).empty());

        const Started vulkan = started(line, kVulkan);
        CHECK(vulkan.options.mode == vk_startup::Mode::game && !vulkan.options.error);
        CHECK(vulkan.options.interactive && vulkan.options.collect && vulkan.options.flat);
    }
    const Started r4 = started(L"x.exe", kR4);
    CHECK(r4.options.mode == vk_startup::Mode::r4 && !r4.selection.native && !r4.selection.r5);
    // Vulkan's rule for -load: the switches after the save name are still switches.
    CHECK(r5_diag_gate::has(started(L"x.exe -load my save -bg_window", kVulkan).line, "-bg_window"));
    CHECK(!r5_diag_gate::has(started(L"x.exe -load my save -bg_window", kDx12).line, "-bg_window"));
}

TEST(RendererSetting, TheCommandLineWins)
{
    const Marker marker;
    CHECK(writeMarker(marker.path.c_str(), kDx12));
    for (const wchar_t* line : {L"-r4", L"-r5", L"-r5_native", L"-renderer renderer_r4", L"-renderer",
             L"-renderer=renderer_r4", L"-r2", L"-renderer_r5_vk -load a", L"-load a -renderer_r5_vk", L"-r5_yard",
             L"-r5_yard_bench", L"-vk_level_probe l01_escape", L"-vk_level_probe_dump l01_escape", L"-r5_diag",
             L"-r5_timeline", L"-r5_audit", L"-r4_reference_pose", L"-level_live", L"-n7_interactive",
             L"-immersion_replay a.imr", L"-immersion_sim", L"-vk_collect", L"-vk_startup_only"})
        for (const char* config : {kSavedDx12, kSavedVulkan})
        {
            const Plan plan = marker.start((std::wstring(L"x.exe ") + line).c_str(), config);
            CHECK(plan.start == kR4 && !plan.fallback);
            CHECK(!unproven() && !fellBack);
            CHECK(marker.left() == kDx12); // none of this applies to a renderer from the command line
        }
    // A Vulkan line reads the switches after the save name, so a saved Vulkan gives way to them too.
    CHECK(marker.start(L"x.exe -load a -r5_native", kSavedVulkan).start == kR4);
}

TEST(RendererSetting, PlayerSwitchesDoNotOverrideTheChoice)
{
    for (const wchar_t* line : {L"x.exe -ltx -r4", L"x.exe -fsltx -renderer_r5_vk", L"x.exe -load -r5_native",
             L"x.exe -start server(a/single) client(localhost)", L"x.exe -nointro -bg_window -window_pos 0 0",
             L"x.exe -r5_frame_log -nosound"})
    {
        const Marker marker;
        CHECK(marker.start(line, kSavedDx12).start == kDx12);
    }
}

TEST(RendererSetting, AMissingVulkanModuleFallsBack)
{
    const Marker marker;
    const Plan plan = marker.start(kPlayer, kSavedVulkan, false);
    CHECK(plan.start == kR4 && plan.fallback);
    CHECK(fellBack && !unproven() && !marker.left());
    CHECK(marker.start(kPlayer, kSavedDx12, false).start == kDx12); // DX12 needs no module
    CHECK(!marker.start(L"x.exe -r4", kSavedVulkan, false).fallback);
}

TEST(RendererSetting, AFailedStartFallsBackUntilR4IsSaved)
{
    for (const auto& [config, choice] : {std::pair{kSavedDx12, kDx12}, std::pair{kSavedVulkan, kVulkan}})
    {
        const Marker marker;
        CHECK(marker.start(kPlayer, config).start == choice); // and it crashes before the menu
        for (int again = 0; again < 2; ++again) // the fallback run may end before it saves
        {
            const Plan plan = marker.start(kPlayer, config);
            CHECK(plan.start == kR4 && plan.fallback);
            CHECK(fellBack && marker.left() == choice);
            startedWell(); // R4's menu does not clear the marker
            CHECK(marker.left() == choice);
        }
        // cfg_save failed: the file is gone, unreadable, without a renderer line or unchanged.
        for (const char* readBack : {"", "vid_mode 1920x1080\r\n", "renderer renderer_r2a\r\n", config})
        {
            CHECK(!fallbackSaved(readBack));
            CHECK(fellBack && marker.left() == choice);
        }
        CHECK(marker.start(kPlayer, config).fallback); // so the next start falls back again
        CHECK(fallbackSaved("vid_mode 1920x1080\r\nrenderer renderer_r4\r\n"));
        CHECK(!marker.left() && !fellBack);
        CHECK(marker.start(kPlayer, "renderer renderer_r4").start == kR4);
        CHECK(marker.start(kPlayer, config).start == choice); // chosen again: one more try
    }
}

TEST(RendererSetting, AnotherChoiceForgetsTheFailedOne)
{
    const Marker marker;
    CHECK(marker.start(kPlayer, kSavedDx12).start == kDx12);
    const Plan other = marker.start(kPlayer, kSavedVulkan);
    CHECK(other.start == kVulkan && !other.fallback && marker.left() == kVulkan);
    CHECK(!marker.start(kPlayer, "").fallback);
    CHECK(!marker.left());
}

TEST(RendererSetting, NoMarkerNoSavedRenderer)
{
    const Plan plan = begin(kPlayer, kSavedDx12, true, "Z:\\no\\such\\folder\\renderer_start.txt");
    CHECK(plan.start == kR4 && !plan.fallback && !unproven() && !fellBack);
}
#endif
