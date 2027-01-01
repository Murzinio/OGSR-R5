#pragma once
// renderer_setting.h: the saved renderer choice (console command "renderer"), applied at the next start.
// Author: claude-sonnet-5-6, 1 January 2027.
//
// WinMain fixes the renderer long before the console reads user.ltx. So startup reads that one line from
// the config file itself and adds the chosen renderer's switches to the command line. Every later reader
// then sees an ordinary start by switches.
//
// A start by the setting leaves a marker file in the save folder until the main menu or a level is on
// screen. A marker found at the next start means it never got there: that start uses R4.

#include "r5_diag_gate.h"

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace renderer_setting
{
enum Choice : unsigned { kR4, kDx12, kVulkan, kCount };

// The console values, also the ids of the menu texts.
inline constexpr const char* kNames[kCount] = {"renderer_r4", "renderer_r5_native", "renderer_r5_vk"};

// What each choice adds: the play line, not the bare renderer switch. -r5_native or -renderer_r5_vk alone
// is a test start that doesn't draw the level. R4 adds nothing.
inline constexpr const wchar_t* kSwitches[kCount] = {L"",
    L"-r5_native_only -r5_native -level_live -level_live_no_import -level_grade_present -level_materials "
    L"-level_surface -level_foliage -level_atmosphere -level_rigid -level_skin -level_light_inputs -level_hands "
    L"-level_deferred -level_sun -level_fx -level_ui -n7_interactive",
    L"-renderer_r5_vk -vk_live -vk_world -vk_collect -n7_interactive -level_live -level_live_no_import "
    L"-level_grade_present -level_materials -level_surface -level_foliage -level_atmosphere -level_rigid "
    L"-level_skin -level_light_inputs -level_hands -level_deferred -level_sun -level_fx -level_ui"};

inline std::optional<Choice> named(std::string_view name)
{
    const std::string folded = r5_diag_gate::lower(name);
    for (unsigned i = 0; i < kCount; ++i)
        if (folded == kNames[i])
            return static_cast<Choice>(i);
    return std::nullopt;
}

// The choice a config file names: its last "renderer" line with a known name, if there is one. The console
// keeps its value on a name it doesn't know (old user.ltx files name the original game's renderers), so this
// does too.
inline std::optional<Choice> inConfig(std::string_view text)
{
    std::optional<Choice> choice;
    if (!text.empty() && !text.front()) // cfg_load throws away a zero-filled user.ltx
        return choice;
    constexpr std::string_view command = "renderer", blank = " \t\r";
    while (!text.empty())
    {
        const auto end = text.find('\n');
        std::string_view line = text.substr(0, end);
        text.remove_prefix(end == std::string_view::npos ? text.size() : end + 1);
        const auto from = line.find_first_not_of(blank);
        if (from == std::string_view::npos)
            continue;
        line = line.substr(from, line.find_last_not_of(blank) + 1 - from);
        if (!line.starts_with(command) || line.size() == command.size() || blank.find(line[command.size()]) == blank.npos)
            continue;
        line.remove_prefix(line.find_first_not_of(blank, command.size()));
        if (const auto known = named(line))
            choice = *known;
    }
    return choice;
}

// What a config file makes the game start: without a choice, R4.
inline Choice fromConfig(std::string_view text) { return inConfig(text).value_or(kR4); }

// True when the command line names a renderer itself or asks for a probe, a yard, a replay or a diagnostic
// mode: the saved choice is then ignored, so it can never conflict. typed is r5_diag_gate's list, where
// option values can't pass for switches.
inline bool lineDecides(const std::vector<std::wstring>& typed)
{
    if (typed.empty())
        return true; // an unreadable line is left to startup's own error
    for (std::size_t i = 1; i < typed.size(); ++i)
    {
        const std::string arg = r5_diag_gate::lower(r5_diag_gate::narrow(typed[i]));
        if (arg == "-r5_frame_log") // only adds log rows; a player may want them with the saved renderer
            continue;
        if (r5_diag_gate::diagnosticSwitch(arg))
            return true;
        for (const char* exact : {"-r1", "-r2", "-r3", "-r4", "-r5", "-skin_actor_route"})
            if (arg == exact)
                return true;
        for (const char* prefix : {"-renderer", "-vk_", "-immersion_", "-world_"})
            if (arg.starts_with(prefix))
                return true;
    }
    return false;
}

// The line with the switches right after the program name: before -load, whose whole rest is the save name
// for R4 and DX12, and where Vulkan's rule for what follows -load applies as with the switch typed there.
inline std::wstring withSwitches(std::wstring_view line, std::wstring_view switches)
{
    std::size_t end = line.starts_with(L'"') ? line.find(L'"', 1) : line.find_first_of(L" \t");
    if (end == std::wstring_view::npos)
        end = line.size();
    else if (line.starts_with(L'"'))
        ++end;
    return std::wstring(line.substr(0, end)) + L' ' + std::wstring(switches) + std::wstring(line.substr(end));
}

// What one start does with the saved choice.
struct Plan
{
    Choice start = kR4; // whose switches to add
    const char* fallback = nullptr; // why the saved renderer is given up: R4 starts and the setting goes back to R4
    bool forget = false; // an old marker means nothing any more
};

// unfinished: the renderer in the marker, if the last start by the setting left one.
inline Plan plan(bool commandLine, Choice saved, bool vulkanModule, std::optional<Choice> unfinished)
{
    if (commandLine)
        return {}; // the marker stays: it belongs to the setting
    if (saved == kR4)
        return {.forget = true};
    if (saved == kVulkan && !vulkanModule)
        return {.fallback = "renderer_r5_vk.dll is missing"};
    if (unfinished == saved)
        return {.fallback = "its last start did not reach the main menu or a level"};
    return {.start = saved};
}

// The process's setting state.
inline unsigned consoleChoice = kR4; // the console command's value
inline std::string pendingMarker; // path of a marker this run still has to remove
inline bool fellBack = false; // this run replaces the saved renderer by R4

inline std::optional<Choice> readMarker(const char* path)
{
    const HANDLE file = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        return std::nullopt;
    char text[64]{};
    DWORD read = 0;
    if (!ReadFile(file, text, sizeof(text), &read, nullptr))
        read = 0;
    CloseHandle(file);
    return named(std::string_view(text, read));
}

inline bool writeMarker(const char* path, Choice started)
{
    const HANDLE file = CreateFileA(path, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        return false;
    const std::string_view name = kNames[started];
    DWORD written = 0;
    const bool ok = WriteFile(file, name.data(), static_cast<DWORD>(name.size()), &written, nullptr) &&
        written == name.size();
    CloseHandle(file);
    return ok;
}

// The decision of one start: reads the marker and writes or removes it. config is the text of user.ltx.
inline Plan begin(const wchar_t* line, std::string_view config, bool vulkanModule, const char* markerPath)
{
    const Choice saved = fromConfig(config);
    // A Vulkan line shows its switches after -load too, so a saved Vulkan must be judged by that rule.
    const auto rule = saved == kVulkan ? r5_diag_gate::LoadRule::nextSwitch : r5_diag_gate::loadRule(line);
    const bool commandLine = lineDecides(r5_diag_gate::parse(line, rule).typed);
    Plan result = plan(commandLine, saved, vulkanModule, readMarker(markerPath));
    consoleChoice = kR4;
    pendingMarker.clear();
    fellBack = result.fallback != nullptr;
    // With no marker a crash could lock the player out, so such a start stays on R4.
    if (result.start != kR4 && !writeMarker(markerPath, result.start))
        result.start = kR4;
    if (result.forget)
        DeleteFileA(markerPath);
    if (result.start != kR4 || fellBack)
        pendingMarker = markerPath;
    return result;
}

// True while this run started by the setting and has not shown the menu or a level yet.
inline bool unproven() { return !fellBack && !pendingMarker.empty(); }

// The menu or a level is on screen: the start counts as good.
inline void startedWell()
{
    if (!unproven())
        return;
    DeleteFileA(pendingMarker.c_str());
    pendingMarker.clear();
}

// After a fallback, with user.ltx as read back once R4 was saved to it. Only a file that names R4 removes the
// marker. Else it stays, as after a run that ends before saving, and the next start falls back again instead
// of retrying the broken renderer.
inline bool fallbackSaved(std::string_view config)
{
    if (inConfig(config) != kR4)
        return false;
    DeleteFileA(pendingMarker.c_str());
    pendingMarker.clear();
    fellBack = false;
    return true;
}

// R5 Vulkan is offered only with its module beside the executable.
inline bool vulkanModulePresent()
{
    wchar_t path[32768];
    const DWORD length = GetModuleFileNameW(nullptr, path, 32768);
    if (!length || length >= 32768)
        return false;
    std::wstring dll(path, length);
    dll.erase(dll.find_last_of(L"\\/") + 1);
    dll += L"renderer_r5_vk.dll";
    return GetFileAttributesW(dll.c_str()) != INVALID_FILE_ATTRIBUTES;
}
} // namespace renderer_setting
