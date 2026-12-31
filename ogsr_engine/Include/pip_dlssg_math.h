#pragma once

// Pure, dependency-free helpers shared by the engine and the unit tests (tests/).
// Standard library only: no xrCore, no D3D, no Windows headers. Keep it that way,
// the test runner compiles this file without the engine.

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

namespace pipdlssg
{
// True when the F12 capture should be skipped (no present yet since the reset).
// Native-only screenshots read the last presented image. Between a resize
// (vid_restart) and the next present there is none, and the capture returns
// E_UNEXPECTED. Skip F12 only for this known gap, not an E_UNEXPECTED
// returned by a real capture attempt.
inline bool SkipNormalScreenshot(bool normal, long captureResult, bool awaitingPresent)
{
    return normal && awaitingPresent && captureResult == static_cast<long>(0x8000FFFFu);
}

// Also skipped: a captured image with no world frame presented since the reset
// is a black thumbnail with the HUD on it (M3, Claude Sonnet 5.6). A world frame
// counts once it used a measured exposure (vid_restart, resize: three frames).
// Lead 44B/45E: after a device reset only an exposure measured from a later frame
// counts; a plain vid_restart keeps the level generation and its old folds.
inline bool ExposureAfterReset(bool applied, unsigned sourceFrame, unsigned firstFrameAfterReset)
{
    return applied && sourceFrame >= firstFrameAfterReset;
}

// True when the save thumbnail should be skipped (failed capture or no world frame since reset).
inline bool SkipSaveThumbnail(bool gameSave, long captureResult, bool worldSinceReset = true)
{
    return gameSave && (captureResult == static_cast<long>(0x8000FFFFu) || (captureResult >= 0 && !worldSinceReset));
}

// One PiP frustum observation plane (ABCD coefficients).
struct PipFrustumPlane
{
    float a = 0.f, b = 0.f, c = 0.f, d = 0.f;
};
// True when the console line carries token as a whole word.
inline bool PipHasCommandToken(const char* line, const char* token)
{
    if (!line || !token || !*token)
        return false;
    const auto blank = [](char c) { return c == '\0' || c == ' ' || c == '\t'; };
    for (const char* start = line; *start;)
    {
        const char* a = start;
        const char* b = token;
        while (*b && *a == *b)
            ++a, ++b;
        if (!*b && blank(*a))
            return true;
        while (!blank(*start))
            ++start;
        while (*start == ' ' || *start == '\t')
            ++start;
    }
    return false;
}
} // namespace pipdlssg
