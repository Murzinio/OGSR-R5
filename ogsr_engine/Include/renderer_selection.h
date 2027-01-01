#pragma once
// renderer_selection.h — startup renderer selection for the R5 native hybrid (N1).
//
// Self-contained (standard headers only): CEngineAPI::Initialize and the CPU
// unit tests share this parsing, so no engine, D3D/DXGI or Win32 types here.
// The native hybrid (renderer_r5_native, -r5_native) keeps g_current_renderer
// at 5 so the existing renderer console service keeps working; a dedicated
// g_r5_native flag selects the native device path. Conflicting or invalid
// selections are reported (invalid/missing_value/is_conflict) so the caller
// can fail closed; there is no silent fallback to another renderer.

#include <cstddef>

namespace renderer_selection {

// Canonical native renderer name used on the command line and in R5NATIVE log lines.
inline constexpr wchar_t kNativeName[] = L"renderer_r5_native";

// Carries the requested renderer and parse errors so the caller can reject conflicting startup options.
struct Selection
{
    bool r4 = false;            // -r4 or -renderer renderer_r4
    bool r5 = false;            // -r5 or -renderer renderer_r5
    bool native = false;        // -r5_native or -renderer renderer_r5_native
    bool yard = false;          // any -r5_yard* switch (rail yard test/bench modes)
    bool timeline = false;      // -r5_timeline switch
    bool invalid = false;       // unknown -renderer value
    bool missing_value = false; // -renderer without a following name (the end or a switch)
};

// Folds the ASCII case used by renderer names without locale-dependent conversion.
inline wchar_t fold(wchar_t c) { return (c >= L'a' && c <= L'z') ? static_cast<wchar_t>(c - 32) : c; }

// Compares complete renderer switch strings using that ASCII fold.
inline bool iequal(const wchar_t* a, const wchar_t* b)
{
    // ASCII-only fold: every recognised switch and value is plain ASCII.
    if (!a || !b)
        return false;
    for (; *a && *b; ++a, ++b)
        if (fold(*a) != fold(*b))
            return false;
    return *a == *b;
}

// Tests a renderer-selection prefix without consuming unrelated arguments.
inline bool istarts(const wchar_t* a, const wchar_t* prefix)
{
    if (!a || !prefix)
        return false;
    for (; *prefix; ++a, ++prefix)
        if (!*a || fold(*a) != fold(*prefix))
            return false;
    return true;
}

// Parses count words starting at argv. The caller skips argv[0] (program name)
// exactly like CEngineAPI::Initialize does with CommandLineToArgvW.
inline Selection parse(const wchar_t* const* argv, int count)
{
    Selection sel;
    for (int i = 0; i < count; ++i)
    {
        const wchar_t* arg = argv[i];
        if (!arg)
            continue;
        if (iequal(arg, L"-r5_native"))
            sel.native = true;
        else if (iequal(arg, L"-r5"))
            sel.r5 = true;
        else if (iequal(arg, L"-r4"))
            sel.r4 = true;
        else if (iequal(arg, L"-r5_timeline"))
            sel.timeline = true;
        else if (istarts(arg, L"-r5_yard"))
            sel.yard = true;
        else if (iequal(arg, L"-renderer"))
        {
            // A switch is no name: it is left for the next round.
            if (i + 1 >= count || !argv[i + 1] || argv[i + 1][0] == L'-')
            {
                sel.missing_value = true;
                continue;
            }
            ++i;
            if (iequal(argv[i], kNativeName))
                sel.native = true;
            else if (iequal(argv[i], L"renderer_r5"))
                sel.r5 = true;
            else if (iequal(argv[i], L"renderer_r4"))
                sel.r4 = true;
            else
                sel.invalid = true;
        }
    }
    return sel;
}

// Fail-closed conflicts: the legacy r4+r5 clash plus any native mix with
// another renderer, the rail yard or the timeline diagnostic. Invalid or
// missing -renderer values also conflict so the caller aborts before use.
inline bool is_conflict(const Selection& sel)
{
    if (sel.invalid || sel.missing_value)
        return true;
    if (sel.r4 && (sel.r5 || sel.native))
        return true;
    if (sel.r5 && sel.native)
        return true;
    if (sel.native && (sel.yard || sel.timeline))
        return true;
    return false;
}

// g_current_renderer value for a validated selection: native shares 5 with
// compat so the existing console services keep working.
inline int renderer_number(const Selection& sel) { return (sel.r5 || sel.native) ? 5 : 4; }

// Why a selection is refused, for the log and the player; nullptr for a usable one.
inline const char* refusal(const Selection& sel)
{
    if (sel.missing_value)
        return "-renderer needs renderer_r4, renderer_r5 or renderer_r5_native";
    if (sel.invalid)
        return "unknown renderer name after -renderer";
    return is_conflict(sel) ? "conflicting renderer selections" : nullptr;
}

// True when the arguments ask for the Vulkan renderer or its level probe (exact spelling).
inline bool asks_vulkan(const wchar_t* const* argv, int count)
{
    const auto equal = [](const wchar_t* a, const wchar_t* b) {
        for (; *a && *a == *b; ++a, ++b)
            ;
        return *a == *b;
    };
    for (int i = 0; i < count; ++i)
        if (argv[i] && (equal(argv[i], L"-renderer_r5_vk") || equal(argv[i], L"-vk_level_probe") ||
                equal(argv[i], L"-vk_level_probe_dump")))
            return true;
    return false;
}

// Narrow requested name for the startup marker (Msg %s).
inline const char* requested_name(const Selection& sel)
{
    if (sel.native)
        return "renderer_r5_native";
    return sel.r5 ? "renderer_r5" : "renderer_r4";
}

} // namespace renderer_selection
