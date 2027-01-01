// Author: claude-opus-5-6
// One executable, two R5 renderers: the choice at startup, what follows -load for each of them, and
// shared-header inputs that only one of them may accept.
#include "side.h"
#if R5T_DX12 && R5T_VULKAN
#include "mini_test.h"

#include "../ogsr_engine/Include/level_local.h"
#include "../ogsr_engine/Include/level_transparent.h"
#include "../ogsr_engine/Include/r5_diag_gate.h"
#include "../ogsr_engine/Include/vk_replay_next.h"
#include "../ogsr_engine/Include/vk_startup_options.h"

#include <algorithm>
#include <string>
#include <string_view>

using r5_diag_gate::LoadRule;
using vk_startup::Mode;

namespace
{
// The two parses of a command line, done as WinMain does them.
struct Start
{
    r5_diag_gate::Parsed line;
    renderer_selection::Selection selection;
    vk_startup::Options options;
};

Start start(const wchar_t* text)
{
    const std::wstring full = std::wstring(L"x.exe ") + text;
    Start s;
    s.line = r5_diag_gate::parse(full.c_str(), r5_diag_gate::loadRule(full.c_str()));
    const auto gated = r5_diag_gate::arguments(s.line.argv);
    const auto typed = r5_diag_gate::arguments(s.line.typed);
    s.selection = renderer_selection::parse(gated.data(), static_cast<int>(gated.size()));
    s.options = vk_startup::Join(s.selection, typed.data(), static_cast<int>(typed.size()));
    return s;
}

bool typed(const Start& s, std::wstring_view name)
{
    return std::find(s.line.typed.begin(), s.line.typed.end(), name) != s.line.typed.end();
}

// Selects a renderer's rules and restores the tree's own afterwards.
struct Rules
{
    explicit Rules(bool vulkan) { level_rules::select(vulkan); }
    ~Rules() { level_rules::select(before); }
    bool before = level_rules::vulkan();
};

constexpr const wchar_t* kCollect = L"-renderer_r5_vk -vk_live -vk_world -vk_collect ";
} // namespace

TEST(RendererStart, EachRendererIsChosen)
{
    for (const wchar_t* text : {L"", L"-r4", L"-renderer renderer_r4", L"-load test"})
    {
        const Start s = start(text);
        CHECK(s.options.mode == Mode::r4 && !s.options.error);
        CHECK_EQ(renderer_selection::renderer_number(s.selection), 4);
    }
    CHECK(start(L"-r5_native -load test").selection.native);
    CHECK(start(L"-renderer renderer_r5_native").selection.native);
    CHECK(start(L"-r5").selection.r5);
    CHECK(start(L"-r5_native -level_hands -level_ui").options.mode == Mode::r4); // DX12 takes nothing from Options
    CHECK(start(L"-renderer_r5_vk -load test").options.mode == Mode::game);
    CHECK(start(L"-vk_level_probe l01_escape").options.mode == Mode::probe);
}

TEST(RendererStart, TwoRenderersAreRefused)
{
    for (const wchar_t* text : {L"-r4 -r5", L"-r4 -r5_native", L"-r5 -r5_native", L"-renderer_r5_vk -r4",
             L"-renderer_r5_vk -r5", L"-r5_native -renderer_r5_vk", L"-renderer renderer_r5_native -renderer_r5_vk",
             L"-renderer_r5_vk -load test -r5_native", L"-renderer", L"-renderer renderer_r6",
             L"-renderer_r5_vk -renderer", L"-renderer_r5_vk -renderer renderer_r6", L"-r5_native -vk_level_probe l01"})
    {
        const Start s = start(text);
        CHECK(s.options.mode == Mode::invalid);
        CHECK(s.options.error != nullptr);
    }
    CHECK(renderer_selection::refusal(start(L"-r4 -r5").selection) != nullptr);
    CHECK(renderer_selection::refusal(start(L"-r4").selection) == nullptr);
}

TEST(RendererStart, OneRenderersOptionsAreRefusedForAnother)
{
    // The audit creates a D3D12 device, so no Vulkan mode may reach it.
    for (const wchar_t* audit : {L"-r5_diag -r5_audit", L"-r5_diag -r5_no_legacy", L"-r5_native_only"})
        for (const wchar_t* mode : {L"-renderer_r5_vk -vk_startup_only ", L"-renderer_r5_vk -r5_yard ",
                 L"-vk_level_probe l01 ", L"-renderer_r5_vk -load test "})
        {
            const std::wstring plain = mode;
            CHECK(start(plain.c_str()).options.mode != Mode::invalid);
            CHECK(start((plain + audit).c_str()).options.mode == Mode::invalid);
        }
    CHECK(start(L"-r5_native -r5_diag -r5_audit").options.mode == Mode::r4);
    CHECK(start(L"-r5_native -r4_reference_pose").options.mode == Mode::invalid);
}

TEST(RendererStart, AnOptionValueNeverSelectsARenderer)
{
    const Start native = start(L"-r5_native -ltx -renderer_r5_vk");
    CHECK(native.selection.native && native.options.mode == Mode::r4 && !native.options.error);
    CHECK(r5_diag_gate::value(native.line, "-ltx") == "-renderer_r5_vk"); // its owner gets the real name
    for (const wchar_t* text : {L"-ltx -renderer_r5_vk", L"-fsltx -renderer_r5_vk -load test", L"-ltx -r5_native",
             L"-ltx \"a -renderer_r5_vk\"", L"-load \"a -renderer_r5_vk\"",
             L"-start server(a -renderer_r5_vk b/single)", L"-immersion_replay -vk_level_probe"})
    {
        const Start s = start(text);
        CHECK(s.options.mode == Mode::r4 && !s.options.error);
        CHECK(!s.selection.native);
    }
    const Start vulkan = start(L"-ltx -r5_native -renderer_r5_vk -load test -fsltx -r4");
    CHECK(vulkan.options.mode == Mode::game && !vulkan.options.error);
    CHECK(r5_diag_gate::value(vulkan.line, "-fsltx") == "-r4");
}

TEST(RendererStart, VulkanReadsTheOptionsAfterTheSaveName)
{
    const std::wstring text = std::wstring(kCollect) +
        L"-load my save -bg_window -window_pos -10 20 -immersion_sim -immersion_reference -immersion_replay p.imr";
    const Start s = start(text.c_str());
    CHECK(s.options.mode == Mode::game && s.options.collect);
    for (const char* name : {"-bg_window", "-window_pos", "-immersion_sim", "-immersion_reference", "-immersion_replay"})
        CHECK(r5_diag_gate::has(s.line, name));
    const auto at = std::find(s.line.argv.begin(), s.line.argv.end(), L"-window_pos");
    CHECK(s.line.argv.end() - at > 2 && at[1] == L"-10" && at[2] == L"20");
    CHECK(r5_diag_gate::value(s.line, "-immersion_replay") == "p.imr");
    CHECK(typed(s, L"my") && typed(s, L"save"));
    // The renderer itself may follow the name when none was named before it.
    CHECK(start(L"-load test -renderer_r5_vk -bg_window").options.mode == Mode::game);
    // A switch right after -load is no save name: it stays a switch and the level is missing.
    CHECK(typed(start(L"-renderer_r5_vk -load -bg_window"), L"-bg_window"));
}

TEST(RendererStart, VulkanNeedsNoDiagnosticSwitchForItsCapture)
{
    const std::wstring capture = L"-level_live -level_live_dir out -level_live_frames 250,300 ";
    for (const std::wstring& text : {kCollect + capture + L"-load test", kCollect + (L"-load test " + capture)})
    {
        const Start s = start(text.c_str());
        CHECK(s.options.mode == Mode::game && !s.line.unlocked && s.line.ignored.empty());
        CHECK(r5_diag_gate::value(s.line, "-level_live_dir") == "out");
        CHECK(r5_diag_gate::value(s.line, "-level_live_frames") == "250,300");
    }
    const auto with = [](const wchar_t* renderer, std::string_view name) {
        return start((renderer + r5_diag_gate::widen(name) + L" -load test").c_str()).line;
    };
    for (const std::string_view name : r5_diag_gate::kAllowedVulkan)
    {
        CHECK(r5_diag_gate::has(with(kCollect, name), name));
        for (const wchar_t* renderer : {L"-r5_native ", L"-r5 ", L"-r4 ", L""})
            CHECK(!r5_diag_gate::has(with(renderer, name), name));
    }
    // DX12's own diagnostics stay closed on a Vulkan line.
    for (const char* name : {"-level_ssr_omit", "-s0omit", "-r5_crow", "-level_live_full_mesh_check"})
        CHECK(!r5_diag_gate::has(with(kCollect, name), name));
    const auto vulkan = with(kCollect, "-level_live"), native = with(L"-r5_native ", "-level_live");
    for (const char* name : {"OGSR_N8_STATIC_AREF", "OGSR_N8_EXPOSURE_START"})
        CHECK(!r5_diag_gate::hidden(vulkan, name) && r5_diag_gate::hidden(native, name));
    CHECK(r5_diag_gate::hidden(vulkan, "OGSR_N8_BGRA"));
    CHECK(!r5_diag_gate::hidden(vulkan, "R5_WINDOW_POS") && !r5_diag_gate::hidden(native, "R5_WINDOW_POS"));
}

TEST(RendererStart, ASwitchAfterRendererIsNotItsName)
{
    const Start s = start(L"-renderer -bg_window");
    CHECK(s.selection.missing_value && !s.selection.invalid);
    CHECK(s.options.mode == Mode::invalid);
    CHECK(r5_diag_gate::has(s.line, "-bg_window")); // the refusal opens no dialog in a background run
    CHECK(start(L"-renderer -r5_native").selection.missing_value);
    CHECK(start(L"-renderer -renderer_r5_vk").options.mode == Mode::invalid);
    CHECK(start(L"-renderer renderer_r4 -bg_window").options.mode == Mode::r4);
    CHECK(start(L"-renderer renderer_r6 -bg_window").selection.invalid);
}

TEST(RendererStart, Dx12AndR4TakeTheWholeRestAsTheSaveName)
{
    for (const wchar_t* renderer : {L"-r5_native ", L"-r5 ", L"-r4 ", L""})
    {
        const Start s = start((std::wstring(renderer) +
            L"-load test -bg_window -window_pos 1 2 -immersion_sim -r5_diag -r4_reference_pose -immersion_replay p.imr").c_str());
        CHECK(s.options.mode == Mode::r4 && !s.options.error);
        for (const char* name : {"-bg_window", "-window_pos", "-immersion_sim"})
            CHECK(!r5_diag_gate::has(s.line, name));
        CHECK(!typed(s, L"-bg_window") && !s.line.unlocked);
        CHECK(r5_diag_gate::value(s.line, "-immersion_replay") == "p.imr");
    }
    // Behind a named renderer, text that looks like Vulkan's switch is part of the name.
    const Start named = start(L"-r5_native -load test -renderer_r5_vk");
    CHECK(named.selection.native && named.options.mode == Mode::r4 && !named.options.error);
}

TEST(RendererStart, TheReloadVariableIsVulkansOnly)
{
    CHECK_EQ(vk_replay_next::ReloadPlay(true, "0"), 0);
    CHECK_EQ(vk_replay_next::ReloadPlay(true, "400"), 400);
    CHECK_EQ(vk_replay_next::ReloadPlay(true, ""), -1);
    CHECK_EQ(vk_replay_next::ReloadPlay(true, nullptr), -1);
    CHECK_EQ(vk_replay_next::ReloadPlay(false, "0"), -1);
    CHECK_EQ(vk_replay_next::ReloadPlay(false, "400"), -1);
}

TEST(RendererRules, VulkansLocalTileLimitIsTheArray)
{
    level_local::Sizes s{};
    s.minimum = 128;
    s.array = 2048; // maximum keeps its first value, 1536
    {
        const Rules rules(true);
        CHECK(s.valid());
        CHECK(s.accepts(128) && s.accepts(1800) && s.accepts(2048));
        CHECK(!s.accepts(127) && !s.accepts(2049));
        level_local::Sizes other{};
        other.maximum = 1;
        CHECK(other.isDefault());
        CHECK(!s.isDefault());
    }
    const Rules rules(false);
    CHECK(!s.accepts(1800));
    s.maximum = 1800;
    CHECK(s.valid() && s.accepts(1800) && !s.accepts(1801));
}

TEST(RendererRules, VulkanRefusesTheListsItNeverDraws)
{
    const float identity[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    const level_catalog::Catalog catalog{};
    const level_texture::Catalog textures{};
    const Rules rules(true);
    for (const bool active : {false, true})
    {
        level_transparent::Stream s{};
        s.active = active;
        s.generation = active ? 1u : 0u;
        CHECK(level_transparent::validate(s, identity, catalog, textures, true, identity));
        s.hud.resize(1);
        CHECK(!level_transparent::validate(s, identity, catalog, textures, true, identity));
        s.hud.clear();
        s.priority.resize(1);
        CHECK(!level_transparent::validate(s, identity, catalog, textures, true, identity));
    }
}
#endif
