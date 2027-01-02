#pragma once
// N9 T0, preparation for a render thread (no thread yet): what the main thread hands to r5::present()
// for one frame and what comes back of it. A packet is filled by the calls that queue a view and its
// world UI, completed at the hand-over and moved into present(); nothing changes it after that. No
// engine, D3D or Windows includes.
// Author: Claude Sonnet 5.6 (claude-sonnet-5-6), 2 January 2027.

#include <array>
#include <cstdint>
#include <optional>
#include <string>

#include "level_checked.h"
#include "level_dynamic_wallmark.h"
#include "level_ui.h"
#include "level_world_ui.h"
#include "r5_fix_switches.h"

namespace r5
{

// Receipt of a live frame that was recorded and submitted.
struct LevelLivePresent
{
    std::uint32_t deviceFrame = 0;
    std::uint32_t playFrame = 0;
    std::uint32_t mainDraws = 0;
    std::uint64_t mainDigest = 0;
    bool hasPip = false;
    std::uint32_t pipDraws = 0;
    std::uint64_t pipDigest = 0;
    // Latest folded per-frame exposure.
    bool exposureValid = false;
    std::uint32_t exposureFrame = 0;
    std::uint32_t exposureGeneration = 0;
    float exposureMeasured = 0.f;
    float exposureAdapted = 0.f;
    float exposureScale = 1.f;
};

// One finished frame. A packet that was handed over is never dropped: the main thread has already armed
// the temporal history for its views.
struct FramePacket
{
    // Filled by the queue calls.
    level_checked::ViewQueue views; // a scope view, then the main view
    std::optional<level_world_ui::Stream> worldUi;
    std::array<std::optional<level_dynamic_wallmark::Stream>, 2> dynamicWallmarks; // main, PiP
    std::optional<std::uint32_t> textureTimeMs; // the animation frame of the level textures
    long failed = 0; // an HRESULT: queuing failed in a way that stops the recorder

    // Taken on the main thread at the hand-over.
    std::uint32_t frame = 0; // the device frame
    std::uint32_t timeGlobal = 0; // the engine clock of the frame in ms
    bool levelReady = false;      // a level is loaded
    std::uint32_t precache = 0;   // its warm-up frames left
    std::uint32_t syncInterval = 0;
    std::uint32_t presentFlags = 0;
    r5_fix_switches::Mask fixOff = 0;
    bool textOverlay = false;       // engine text is on screen, no preview label
    bool uiLoading = false;         // the captured UI is a load screen
    std::optional<level_ui::Frame> ui;  // flat HUD and menu
    std::optional<level_ui::Frame> pda; // 3D PDA screen
};

// What present() did with one packet. The main thread reads it; in today's serial path that is at once.
struct FrameResult
{
    std::uint32_t frame = 0;
    // The packet's values for the timers, which may be read after the main thread has moved on.
    std::uint32_t timeGlobal = 0;
    bool levelReady = false;
    std::uint32_t precache = 0;
    long hr = 0;            // HRESULT of the present
    const char* step = "";  // the last step entered
    std::string failedCall; // of a failed present: the recorder's call and the source line
    long recorderFailed = 0; // HRESULT that stops the recorder, 0 when it is healthy

    // The packet's UI frame handed back, with what was issued of it.
    std::optional<level_ui::Frame> ui;
    level_ui::Result uiResult;
    bool uiLoading = false;

    std::optional<LevelLivePresent> live; // receipt of a recorded live frame
    std::uint32_t outputFormat = 0;       // DXGI_FORMAT of a presented live frame, else 0
    bool worldPresented = false;          // a native world frame was presented
    unsigned long long arenaPeakBytes = 0;
    unsigned long long arenaLastBytes = 0;
    unsigned arenaPeakPages = 0;
    long long presentTicks = 0; // when Present returned, for the frame CSV
};

} // namespace r5
