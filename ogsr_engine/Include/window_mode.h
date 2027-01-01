#pragma once
#include "r5_diag_gate.h"

// Opt-in background test-window mode. Default is off and preserves the
// engine's normal foreground/input behavior. Exact, case-sensitive tokens:
// -bg_window and optional -window_pos <x> <y>. The launcher can instead set
// R5_WINDOW_POS=x,y. Position is ignored unless background mode is enabled.
// Why: automated tests and benches must run on a shared PC without stealing
// focus or input from the desktop.
// The gate parses the line by the selected renderer's rule, so a Vulkan run also sees
// both switches after -load, and the first reader (the splash) may ask at any time.
// Author — Mistral 5 Flash (OpenCode), 23 December 2026.

#include <windows.h>
#include <shellapi.h>
#include <cerrno>
#include <climits>
#include <cstdlib>
#include <cwchar>

namespace window_mode
{
// True when the -bg_window token is present on the command line.
inline bool background()
{
    static const bool enabled = [] {
        int argc = 0;
        LPWSTR* const argv = r5_diag_gate::argv(&argc);
        if (!argv)
            return false;
        bool found = false;
        for (int i = 1; i < argc; ++i)
            if (std::wcscmp(argv[i], L"-bg_window") == 0)
                found = true;
        LocalFree(argv);
        return found;
    }();
    return enabled;
}

// Parsed placement: requested once -window_pos or R5_WINDOW_POS is seen, valid only when it parsed.
struct Position
{
    bool requested = false;
    bool valid = false;
    int x = 0;
    int y = 0;
};

// Wide-string command-line and environment parsing helpers.
namespace detail
{
// Parses one base-10 integer, advancing end past the parsed digits.
inline bool integer(const wchar_t* text, const wchar_t** end, int& value)
{
    if (!text || !end)
        return false;
    wchar_t* parsedEnd = nullptr;
    errno = 0;
    const long parsed = std::wcstol(text, &parsedEnd, 10);
    if (parsedEnd == text || errno == ERANGE || parsed < INT_MIN || parsed > INT_MAX)
        return false;
    value = static_cast<int>(parsed);
    *end = parsedEnd;
    return true;
}

// True when the whole text is a single integer.
inline bool whole_integer(const wchar_t* text, int& value)
{
    const wchar_t* end = nullptr;
    return integer(text, &end, value) && end && *end == 0;
}

// Parses an x,y pair such as R5_WINDOW_POS=10,20.
inline bool pair(const wchar_t* text, int& x, int& y)
{
    if (!text)
        return false;
    const wchar_t* end = nullptr;
    if (!integer(text, &end, x) || !end || *end != L',')
        return false;
    return whole_integer(end + 1, y);
}
} // namespace detail

// Lazily parsed placement; unrequested (hence invalid) unless background mode is on.
inline const Position& position()
{
    static const Position parsed = [] {
        Position out;
        if (!background())
            return out;
        int argc = 0;
        LPWSTR* const argv = r5_diag_gate::argv(&argc);
        if (argv)
        {
            for (int i = 1; i < argc; ++i)
            {
                if (std::wcscmp(argv[i], L"-window_pos") != 0)
                    continue;
                out.requested = true;
                if (i + 2 < argc && detail::whole_integer(argv[i + 1], out.x) &&
                    detail::whole_integer(argv[i + 2], out.y))
                    out.valid = true;
                break;
            }
            LocalFree(argv);
        }
        if (out.requested)
            return out;

        wchar_t text[64]{};
        const DWORD length = r5_diag_gate::envW(L"R5_WINDOW_POS", text, _countof(text));
        if (length > 0)
        {
            out.requested = true;
            out.valid = length < _countof(text) && detail::pair(text, out.x, out.y);
        }
        return out;
    }();
    return parsed;
}
} // namespace window_mode
