#pragma once

// Pure, dependency-free helpers shared by the engine and the unit tests (tests/).
// Standard library only: no xrCore, no D3D, no Windows headers. Keep it that way,
// the test runner compiles this file without the engine.

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

namespace pipdlssg
{
// The scope lens entries Vulkan leaves out until N8, by exact pixel shader name: the lens surface in the
// HUD lists and the reticle in the distortion list. R4's counts and the Vulkan collector both use this.
enum class ScopeLens { none, hud, distort };
// Classifies a pixel shader into a scope lens (or none).
inline ScopeLens scopeLens(const char* ps)
{
    if (!ps)
        return ScopeLens::none;
    const std::string name{ps};
    // OGSR 034e05a uses 3dss_base for this pass; 3dss_lplanes was fork-only.
    if (name == "3dss_base")
        return ScopeLens::hud;
    return name == "3dss_reticle" ? ScopeLens::distort : ScopeLens::none;
}

// Whether a HUD entry belongs in the hudparts list both renderers log: not an entry of the scope list
// (mapScopeHUD) and not a lens surface, which Vulkan leaves out. The lens counts still hold them.
inline bool hudPartListed(ScopeLens lens, bool scopeList) { return !scopeList && lens != ScopeLens::hud; }

// The hudparts field of both renderers' log line. Msg cuts a line at 4095 characters without a mark,
// so a list too long to be sure of is replaced by a value the scorer refuses.
inline const char* hudPartsField(const std::string& parts) { return parts.size() > 3500 ? "TOO_LONG" : parts.c_str(); }

// -immersion_reference seeds. The time input is the fixed-clock milliseconds,
// never the device frame: two renderers boot in different numbers of frames.
inline uint32_t ReferenceTick(uint32_t /*deviceFrame*/, uint32_t timeMs) { return timeMs; }

// The foot unstuck delay offset in [0, range): FNV-1a then splitmix64.
inline uint32_t ReferenceUnstuckOffset(uint32_t tick, uint32_t seed, uint32_t limb, const uint32_t (&goal)[3], uint32_t range)
{
    uint64_t h = 1469598103934665603ull;
    for (const uint64_t word : {uint64_t(tick), uint64_t(seed), uint64_t(limb), uint64_t(goal[0]), uint64_t(goal[1]), uint64_t(goal[2])})
    {
        h ^= word;
        h *= 1099511628211ull;
    }
    uint64_t z = h + 0x9e3779b97f4a7c15ull;
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
    z ^= z >> 31;
    return static_cast<uint32_t>(z % range);
}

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

// Reference mode: finds a skeleton recalculated in a frame that already drew it.
// The draw side marks before it reads the bones; the calc side asks after writing them.
struct LateBoneMark
{
    static constexpr uint32_t None = 0xffffffffu;
    std::atomic<uint32_t> frame{None};
    std::atomic<const char*> pass{""}; // string literals only

    // Marks a draw in drawFrame/drawPass.
    void Drawn(uint32_t drawFrame, const char* drawPass)
    {
        pass.store(drawPass);
        frame.store(drawFrame);
    }

    // The pass that drew this frame, or nullptr. A draw is reported once.
    const char* Recalculated(uint32_t calcFrame)
    {
        std::atomic_thread_fence(std::memory_order_seq_cst);
        uint32_t expected = calcFrame;
        return frame.compare_exchange_strong(expected, None) ? pass.load() : nullptr;
    }
};

// CSkeletonX_PM::Render's choice of slide window for a LOD (1 = window 0, the
// finest). -1: no window or a NaN LOD.
// Author: Claude Sonnet 5.6 (claude-sonnet-5-6, Claude Code).
inline int slideWindow(float lod, unsigned count)
{
    if (count == 0 || lod != lod)
        return -1;
    const float clamped = lod < 0.f ? 0.f : lod > 1.f ? 1.f : lod;
    return static_cast<int>((1.f - clamped) * static_cast<float>(count - 1) + 0.5f);
}
} // namespace pipdlssg
