#include "stdafx.h"
#include "../Include/r5_diag_gate.h"
#include "ImmersionReplay.h"
#include "../Include/immersion_replay_script.h"
#include "../Include/immersion_sim_clock.h"
#include "../Include/r4_stationary.h"

#include "Actor.h"
#include "Inventory.h"
#include "Level.h"
#include "torch.h"
#include "PHWorld.h"
#include "Weapon.h"
#include "xr_level_controller.h"
#include "GamePersistent.h"
#include "../xr_3da/Environment.h"
#include "../xr_3da/IGame_Persistent.h"
#include "../xr_3da/CameraBase.h"
#include "../xr_3da/XR_IOConsole.h"
#include "../xr_3da/xr_ioc_cmd.h"

#include <shellapi.h>
#include <atomic>
#include <cmath>
#include <chrono>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <locale>
#include <string>
#include <string_view>
#include <vector>

#pragma comment(lib, "shell32.lib")

// Fixed sound timeline publisher owned by xrSound (SoundRender_Core.cpp), same library-boundary
// pattern as SoundRenderGetOcculution: a free function at global scope (the definition lives at
// global scope too, so the declaration must as well) so xrSound gains no game dependency and the
// game side needs no xrSound header. Null-safe on the callee side (-nosound included).
extern void Sound_SetReferenceSoundTime(bool active, u32 valueMs);

namespace ImmersionReplay
{
// -level_hands + reference gate for the torch observation rows, defined below; Torch.cpp declares it too.
bool LevelHandsActive();

// Tracks whether the fixed sound clock was ever published: deactivation must only fire after an
// activation, otherwise the offset would be computed from an empty mirror and shift the wall
// timeline of plain-sim and default runs.
bool g_soundReferenceActive = false;
void PublishReferenceSoundTime(u32 valueMs)
{
    Sound_SetReferenceSoundTime(true, valueMs);
    g_soundReferenceActive = true;
}
namespace
{
using namespace immersion_replay;
using Clock = std::chrono::steady_clock;
namespace fs = std::filesystem;

constexpr unsigned FlashFrames = 3;

// One recorded frame's accumulated mouse deltas and marker.
struct Frame
{
    std::int64_t dx{};
    std::int64_t dy{};
    std::string marker;
};

// One pressed action held across frames.
struct HeldAction
{
    EGameActions id;
    std::string name;
    bool stopSprintOnRelease{};
};

// Last published route sample, for change detection.
struct RouteState
{
    bool valid{};
    bool zoomed{};
    long long sector{-1};
    Fvector cam{};
    std::string weather;
};

// One armed or running replay: script, outputs, playback and clock state.
struct Replay
{
    fs::path scriptPath;
    fs::path outputPath;
    Script script;
    std::vector<EGameActions> actionIds;
    std::ofstream csv;
    std::ofstream route;      // <csv>.route.csv, only with immersion_route_capture 1
    std::ofstream timing;     // sibling <stem>.timing.csv, genuine measured frame times
    fs::path timingPath;
    size_t timingRows{};
    size_t timingPresentSamples{};
    u32 timingMaxFpsLock{};
    size_t timingVsyncFrames{};
    bool timingFailed{};
    LARGE_INTEGER timingFrameStart{}; // QPC at the start of the current replay frame
    // Pending timing row for the frame currently rendering.
    struct TimingPending
    {
        bool valid{};
        unsigned replayFrame{};
        int playFrame{-1};
        bool flash{};
        bool zoomed{};
        std::string segName;
        std::string marker;
    };
    TimingPending timingPending;
    std::string timingSeg;    // open segment name, empty outside a segment
    bool stationarySeen{};    // seg:still alignment was published for this run
    RouteState routePrev;
    std::vector<HeldAction> held;
    CLevel* level{};
    CActor* actor{};
    Clock::time_point readySince{};
    Clock::time_point firstPresent{};
    Frame frame;
    size_t frames{};
    size_t nextCommand{};
    double elapsedMs{};
    unsigned played{};   // non-flash frames started so far
    int playIndex{-1};   // index of the current frame among the non-flash frames, -1 for flash
    bool sim{};          // -immersion_sim: fixed simulation clock, frame-count settle and flash
    bool reference{};    // -immersion_reference: the clock runs from the first frame at a constant base
    unsigned flashFrames{}; // sim only
    unsigned settleFrames{}; // sim only
    std::uint64_t readyTick{}; // sim only: clock tick when the level became playable
    std::uint32_t firstSimMs{}; // sim only: clock value at the first presented frame
    bool pendingFrame{};
    bool finishAfterFrame{};
    bool quitAfterFrame{};
};

std::unique_ptr<Replay> replay;

// Opt-in route capture (https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/DX12_NATIVE_PLAN.md N0 milestone 2). Not saved to the config; 0 = off.
int g_route_capture = 0;

// Opt-in fixed simulation clock (launch flag -immersion_sim). Process-wide, not per replay, so the
// continuation after a replay ends stays monotonic for the rest of the process.
bool g_sim_requested = false;
std::atomic<bool> g_reference_refused{false}; // -immersion_reference was given but the launch is not valid
CRandom g_camera_random;                      // reference mode: camera effects draw from their own stream
bool g_camera_seeded = false;
std::atomic<u32> g_rain_generation{0};
immersion_sim::Clock g_clock;      // dwTimeGlobal / fTimeGlobal / TimerAsync timeline
immersion_sim::Clock g_continual;  // dwTimeContinual timeline
std::uint32_t g_rawGlobal{};       // latest raw (real) dwTimeGlobal / dwTimeContinual seen in OnFrame
std::uint32_t g_rawContinual{};
std::uint32_t g_lastGlobal{};      // values last written, to rebuild the deltas while continuing
std::uint32_t g_lastContinual{};

// Console toggle for the opt-in route capture.
class CCC_RouteCapture final : public CCC_Integer
{
public:
    explicit CCC_RouteCapture(LPCSTR name) : CCC_Integer(name, &g_route_capture, 0, 1) { SetCanSave(false); }
};

// Lossless UTF-8 text of a path, for log lines.
std::string Utf8(const fs::path& path)
{
    const auto value = path.u8string();
    return {value.begin(), value.end()};
}

// Builds a path from console UTF-8 input.
fs::path ConsolePath(std::string_view path)
{
    return fs::path(std::u8string(path.begin(), path.end()));
}

// Logs an immersion_replay error line.
void Error(const std::string& message)
{
    Log("immersion_replay: error " + message);
}

// Releases a held action on the actor, restoring a momentary sprint toggle.
void Release(CActor& actor, const HeldAction& action)
{
    actor.IR_OnKeyboardRelease(action.id);
    // The engine exposes sprint as a toggle. The script's "sprint" alias holds it
    // momentarily, without canceling sprint that was already toggled on by the player.
    if (action.stopSprintOnRelease && (actor.get_state_wishful() & mcSprint))
        actor.IR_OnKeyboardPress(kSPRINT_TOGGLE);
}

// What the command line asked for, parsed once (the script engine and the scheduler ask before any replay is armed).
const immersion_sim::Launch& LaunchFlags()
{
    static const immersion_sim::Launch launch = [] {
        immersion_sim::Launch result;
        int count{};
        if (auto argv = r5_diag_gate::argv(&count))
        {
            std::vector<std::string> storage;
            for (int i = 1; i < count; ++i)
            {
                std::string narrow;
                for (const wchar_t* c = argv[i]; *c; ++c)
                    narrow += *c < 128 ? static_cast<char>(*c) : '?'; // the flags are ASCII
                storage.push_back(std::move(narrow));
            }
            LocalFree(argv);
            const std::vector<std::string_view> views(storage.begin(), storage.end());
            result = immersion_sim::ParseLaunch(views);
        }
        return result;
    }();
    return launch;
}

// Opt-in torch observation rows (launch flag -level_hands, exact and case-sensitive like the engine
// flags), only on top of reference replay. Parsed once from the command line like LaunchFlags.
bool LevelHandsRequested()
{
    static const bool requested = [] {
        int count{};
        bool found = false;
        if (auto argv = r5_diag_gate::argv(&count))
        {
            for (int i = 1; i < count; ++i)
                if (std::wstring_view{argv[i]} == L"-level_hands")
                    found = true;
            LocalFree(argv);
        }
        return found;
    }();
    return requested;
}

// The torch the actor owns in its torch slot, by slot and owner, never by name or test actor.
CTorch* ActorTorch(CActor* actor)
{
    return actor ? smart_cast<CTorch*>(actor->inventory().ItemFromSlot(TORCH_SLOT)) : nullptr;
}

// Level-tap field formatters: plain number and 1/0 boolean.
std::string LevelNum(unsigned value) { return std::to_string(value); }
std::string LevelBool(bool value) { return std::to_string(value ? 1u : 0u); }

// LEVELTORCH error <dev> <play> <actorID> absent: an absent or invalid torch is never silently skipped.
void LogTorchError(unsigned dev, int play, u16 actorID)
{
    Log("LEVELTORCH error " + LevelNum(dev) + ' ' + LevelNum(static_cast<unsigned>(play)) + ' ' +
        LevelNum(actorID) + " absent");
}

// LEVELACTION <dev> <play> <down|up> <actorID> <torchID> <onBefore>, called from SetAction only on an
// actual delivered press/release (duplicates and no-op releases were already filtered out there).
void LogTorchAction(const Replay& run, bool down)
{
    if (!LevelHandsActive())
        return;
    const unsigned dev = Device.dwFrame;
    const unsigned play = static_cast<unsigned>(run.playIndex);
    const unsigned actorID = run.actor->ID();
    auto* torch = ActorTorch(run.actor);
    if (!torch)
    {
        LogTorchError(dev, run.playIndex, actorID);
        return;
    }
    Log("LEVELACTION " + LevelNum(dev) + ' ' + LevelNum(play) + ' ' + (down ? "down" : "up") + ' ' +
        LevelNum(actorID) + ' ' + LevelNum(torch->ID()) + ' ' + LevelBool(torch->torch_active()));
}

// LEVELTORCH <dev> <play> <actorID> <torchID> <on>, one row per route sample after live input.
void LogTorchSample(const Replay& run)
{
    if (!LevelHandsActive())
        return;
    const unsigned dev = Device.dwFrame;
    const unsigned play = static_cast<unsigned>(run.playIndex);
    const unsigned actorID = run.actor->ID();
    auto* torch = ActorTorch(run.actor);
    if (!torch)
    {
        LogTorchError(dev, run.playIndex, actorID);
        return;
    }
    Log("LEVELTORCH " + LevelNum(dev) + ' ' + LevelNum(play) + ' ' + LevelNum(actorID) + ' ' +
        LevelNum(torch->ID()) + ' ' + LevelBool(torch->torch_active()));
}

// Writes fixed global/continual clock samples into the device time.
void WriteDeviceClock(const immersion_sim::Sample& global, const immersion_sim::Sample& continual, float fTimeDelta)
{
    Device.dwTimeGlobal = global.valueMs;
    Device.dwTimeDelta = global.deltaMs;
    Device.fTimeGlobal = global.valueSec;
    Device.fTimeDelta = fTimeDelta;
    Device.dwTimeContinual = continual.valueMs;
    Device.dwTimeDeltaContinual = continual.deltaMs;
    g_lastGlobal = global.valueMs;
    g_lastContinual = continual.valueMs;
}

// Not fixed: after a finished fixed run the raw clock continues from where the fixed clock ended.
// FrameMove already replaced the device clock with the raw reading this frame, so the deltas are
// rebuilt from the values written last frame (FrameMove's own deltas would see the old offset).
void ApplyContinued()
{
    g_rawGlobal = Device.dwTimeGlobal;
    g_rawContinual = Device.dwTimeContinual;
    if (g_clock.mode() != immersion_sim::Clock::Mode::Continued)
        return;
    const u32 global = g_clock.Adjust(g_rawGlobal);
    const u32 continual = g_continual.Adjust(g_rawContinual);
    Device.dwTimeDelta = global - g_lastGlobal;
    Device.dwTimeDeltaContinual = continual - g_lastContinual;
    Device.dwTimeGlobal = global;
    Device.dwTimeContinual = continual;
    Device.fTimeGlobal = static_cast<float>(static_cast<double>(global) / 1000.0);
    Device.dwSimAsyncAdjust.store(g_clock.offsetMs(), std::memory_order_relaxed);
    g_lastGlobal = global;
    g_lastContinual = continual;
}

// Starts the fixed simulation clock for the run (reference: constant base from the first frame).
void StartSimClock(const Replay& run)
{
    if (run.reference)
    {
        // Reference: a constant base, so no wall time (not even the load time before the first frame) is in the timeline.
        g_clock.StartAt(immersion_sim::ReferenceBaseMs, run.script.fixedDt);
        g_continual.StartAt(immersion_sim::ReferenceBaseMs, run.script.fixedDt);
        g_lastGlobal = immersion_sim::ReferenceBaseMs;
        g_lastContinual = immersion_sim::ReferenceBaseMs;
        g_camera_random.seed(immersion_sim::ReferenceCameraSeed);
        g_camera_seeded = true;
        // Deterministic QuickStep SOR constraint order from the first fixed tick (the shuffle
        // otherwise draws from OS entropy per run and the actor drifts within ~750 steps).
        dQuickStepSetFixedShuffleSeed(immersion_sim::ReferenceQuickStepSeed);
        ++g_rain_generation;
    }
    else
    {
        // Continuity: the fixed timeline starts at the value the engine shows now.
        g_clock.Start(g_rawGlobal, run.script.fixedDt);
        g_continual.Start(g_rawContinual, run.script.fixedDt);
        g_lastGlobal = g_clock.Adjust(g_rawGlobal);
        g_lastContinual = g_continual.Adjust(g_rawContinual);
    }
    Random.seed(immersion_sim::Seed); // this thread's generator only
    Log("immersion_sim: clock start base_ms=" + std::to_string(g_lastGlobal) + " dt=" + std::to_string(run.script.fixedDt) +
        " settle_frames=" + std::to_string(run.settleFrames) + " flash_frames=" + std::to_string(run.flashFrames) +
        " seed=" + std::to_string(immersion_sim::Seed) + (run.reference ? " reference=1 dev_frame=" + std::to_string(Device.dwFrame) : ""));
}

// Reference mode, the first recorded frame: the same RNG streams and the same physics sub-step phase in every run,
// whatever the frames before it drew or stepped. The actor and the level are left alone.
void AlignReferenceStart()
{
    Random.seed(immersion_sim::Seed);
    g_camera_random.seed(immersion_sim::ReferenceCameraSeed);
    g_camera_seeded = true;
    ++g_rain_generation;
    const bool physics = ph_world && ph_world->Exist();
    if (physics)
    {
        ph_world->m_frame_time = 0.f;
        ph_world->m_previous_frame_time = 0.f;
    }
    Log(std::string{"immersion_sim: reference start tick="} + std::to_string(g_clock.ticks()) + " dev_frame=" + std::to_string(Device.dwFrame) +
        " ms=" + std::to_string(Device.dwTimeGlobal) + " rng_reseeded=1 physics_remainder_reset=" + (physics ? "1" : "0"));
}

// Stops the fixed clock, continuing the raw timeline from its last value.
void StopSimClock(const char* reason)
{
    if (!g_clock.Fixed())
        return;
    const auto ticks = g_clock.ticks();
    const u32 last = g_lastGlobal;
    g_clock.Stop(g_rawGlobal);
    g_continual.Stop(g_rawContinual);
    // Adjust first, then release the fixed flag, so a concurrent TimerAsync() never sees the raw clock without it.
    Device.dwSimAsyncAdjust.store(g_clock.offsetMs(), std::memory_order_relaxed);
    Device.bSimAsyncFixed.store(false, std::memory_order_release);
    dQuickStepSetFixedShuffleSeed(0); // back to the entropy shuffle for post-run gameplay
    if (g_soundReferenceActive)
    {
        // The sound timeline continues from its fixed value through a frozen offset, never backwards.
        Sound_SetReferenceSoundTime(false, 0);
        g_soundReferenceActive = false;
    }
    Log("immersion_sim: clock stop reason=" + std::string(reason) + " ticks=" + std::to_string(ticks) +
        " last_ms=" + std::to_string(last) + " continue_offset_ms=" + std::to_string(static_cast<s32>(g_clock.offsetMs())));
}

// Called every FrameMove (after the engine clock was computed) while a -immersion_sim replay is armed.
void DriveSimClock(const Replay& run, bool ready)
{
    g_rawGlobal = Device.dwTimeGlobal;
    g_rawContinual = Device.dwTimeContinual;
    // Reference: before a level exists the clock holds its value (a varying count of menu frames cannot move it).
    const bool hold = Device.Paused() || !Device.b_is_Active || (run.reference && !g_pGameLevel);
    // A fixed clock that outlived its level (unload, actor gone, loading) must not tick through the load:
    // stop it, the run restarts it when the level is playable again. The reference clock never stops before the
    // run ends: it has no real-time phase to fall back to.
    if (!run.reference && g_clock.Fixed() && !run.csv.is_open() && (!ready || Device.dwPrecacheFrame))
        StopSimClock("level_not_ready");
    if (!g_clock.Fixed())
    {
        if (run.reference)
        {
            if (g_clock.mode() == immersion_sim::Clock::Mode::Continued)
            {
                ApplyContinued(); // the reference run is over: never restart the constant base
                return;
            }
        }
        // Real clock until the level is playable: loading time never enters the fixed timeline.
        else if (!ready || hold || Device.dwPrecacheFrame)
        {
            ApplyContinued();
            return;
        }
        StartSimClock(run);
    }
    if (hold)
    {
        const auto held = g_clock.Hold();
        WriteDeviceClock(held, g_continual.Hold(), 0.f);
        Device.dwSimAsyncValue.store(g_lastGlobal, std::memory_order_relaxed);
        Device.bSimAsyncFixed.store(true, std::memory_order_release);
        // Reference only: the emitter FSM, start/stop and event pulse timing follow the same
        // frozen value, so pause/menu/loading freeze sound exactly like the device clock.
        if (run.reference)
            PublishReferenceSoundTime(held.valueMs);
        return;
    }
    const auto global = g_clock.Tick();
    const auto continual = g_continual.Tick();
    WriteDeviceClock(global, continual, global.deltaSec);
    Device.dwSimAsyncValue.store(global.valueMs, std::memory_order_relaxed);
    Device.bSimAsyncFixed.store(true, std::memory_order_release);
    // Reference only: plain -immersion_sim and default runs keep the wall sound clock.
    if (run.reference)
        PublishReferenceSoundTime(global.valueMs);
}

// Writes one CSV field, quoting when needed.
void WriteField(std::ostream& out, std::string_view text);

// -r4_stationary (exact token) gates the seg:still alignment publication, as in the removed bench.
bool StationaryEnabled()
{
    static const bool enabled = [] {
        int count{};
        bool found = false;
        if (auto argv = r5_diag_gate::argv(&count))
        {
            for (int i = 1; i < count; ++i)
                if (std::wstring_view{argv[i]} == L"-r4_stationary")
                    found = true;
            LocalFree(argv);
        }
        return found;
    }();
    return enabled;
}

// True for a well-formed timing segment name.
bool TimingSegValid(const std::string& name)
{
    if (name.empty() || name.size() > 32)
        return false;
    for (const char ch : name)
    {
        const bool ok = (ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z') ||
            (ch >= '0' && ch <= '9') || ch == '_' || ch == '-';
        if (!ok)
            return false;
    }
    return true;
}

// Segment state from a script marker, plus the seg:still alignment the R4 stationary
// consumers read from r4_stationary::startFrame (formerly published by pip_bench).
void TimingOnMarker(Replay& run, const std::string& label)
{
    if (StationaryEnabled() && label == "seg:still")
    {
        if (run.stationarySeen)
        {
            Msg("R4ALIGN error duplicate");
            return;
        }
        run.stationarySeen = true;
        r4_stationary::startFrame = Device.dwFrame;
        Msg("R4ALIGN start %u", r4_stationary::startFrame);
    }
    if (label == "seg_end")
        run.timingSeg.clear();
    else if (label.compare(0, 4, "seg:") == 0)
    {
        const std::string name = label.substr(4);
        if (TimingSegValid(name))
            run.timingSeg = name;
        else
            Log("immersion_timing: ignored marker " + label);
    }
}

// Appends one timing row for the pending frame sample.
void TimingWriteRow(Replay& run, u32 engineFrame, float dtS, bool lastSample)
{
    if (!run.timingPending.valid || !run.timing.is_open())
        return;
    const auto& p = run.timingPending;
    const bool dtValid = std::isfinite(dtS) && dtS > 0.f;
    const double frameMs = dtValid ? static_cast<double>(dtS) * 1000.0 : 0.0;
    run.timing << engineFrame << ',' << p.replayFrame << ',' << p.playFrame << ',' << frameMs << ',';
    WriteField(run.timing, p.segName);
    run.timing << ',';
    WriteField(run.timing, p.marker);
    run.timing << ',' << (p.flash ? 1 : 0) << ',' << (p.zoomed ? 1 : 0) << ',' << (lastSample ? 1 : 0) << '\n';
    run.timingPending.valid = false;
    if (!run.timing)
    {
        run.timingFailed = true;
        Error("immersion_timing: could not write " + Utf8(run.timingPath));
        return;
    }
    ++run.timingRows;
}

// seqFrame callback (after this frame's OnFrame): Device.fTimeDeltaReal describes the
// previous render, so its row is written now and the frame that renders next is captured.
// Genuine measured time only; the fixed simulation dt is never reported as frame_ms.
void TimingOnSeqFrame()
{
    if (!replay || !replay->timing.is_open())
        return;
    auto& run = *replay;
    const u32 measuredFrame = Device.dwFrame > 0 ? Device.dwFrame - 1 : 0;
    TimingWriteRow(run, measuredFrame, Device.fTimeDeltaReal, false);
    Replay::TimingPending next;
    next.valid = true;
    next.replayFrame = static_cast<unsigned>(run.frames);
    next.playFrame = run.playIndex;
    next.flash = !run.frame.marker.empty() && run.frame.marker == "flash";
    const auto* weapon = run.actor ? smart_cast<const CWeapon*>(run.actor->inventory().ActiveItem()) : nullptr;
    next.zoomed = weapon && weapon->IsZoomed();
    next.segName = (Recording() && !next.flash) ? run.timingSeg : std::string{};
    next.marker = run.frame.marker;
    run.timingPending = std::move(next);
}

// seqFrame hook writing one timing row per frame.
class TimingClient final : public pureFrame
{
public:
    // Forwards the seqFrame tick to the timing writer.
    void OnFrame() override { TimingOnSeqFrame(); }
};
TimingClient g_timingClient;
bool g_timingClientRegistered = false;

// Starts per-frame timing capture for the run.
void TimingRegister(Replay& run)
{
    QueryPerformanceCounter(&run.timingFrameStart);
    if (!g_timingClientRegistered)
    {
        Device.seqFrame.Add(&g_timingClient);
        g_timingClientRegistered = true;
    }
}

// Stops per-frame timing capture.
void TimingUnregister()
{
    if (g_timingClientRegistered)
    {
        Device.seqFrame.Remove(&g_timingClient);
        g_timingClientRegistered = false;
    }
}

// The final frame has no next callback: measure it from its frame-start QPC stamp
// through the end of its present, flagged last_sample.
void TimingOnLastFrame(Replay& run)
{
    if (!run.timing.is_open())
        return;
    LARGE_INTEGER now{}, freq{};
    QueryPerformanceCounter(&now);
    QueryPerformanceFrequency(&freq);
    const float dt = freq.QuadPart > 0
        ? static_cast<float>(static_cast<double>(now.QuadPart - run.timingFrameStart.QuadPart) /
              static_cast<double>(freq.QuadPart))
        : 0.f;
    TimingWriteRow(run, Device.dwFrame, dt, true);
}

// Explicit completion, independent of the simulation dt: the done line is logged only
// after a successful flush/close of the timing CSV, an explicit error otherwise.
void TimingClose(Replay& run)
{
    TimingUnregister();
    r4_stationary::startFrame = 0;
    run.stationarySeen = false;
    if (!run.timing.is_open())
        return;
    run.timing.flush();
    const bool flushed = static_cast<bool>(run.timing);
    run.timing.close();
    const bool closed = static_cast<bool>(run.timing);
    if (flushed && closed && !run.timingFailed)
    {
        Log("immersion_timing_pacing: present_samples=" + std::to_string(run.timingPresentSamples)
            + " max_fps_lock=" + std::to_string(run.timingMaxFpsLock)
            + " vsync_frames=" + std::to_string(run.timingVsyncFrames)
            + " vulkan_frames=0");
        Log("immersion_timing: done frames=" + std::to_string(run.timingRows) + " csv=" + Utf8(run.timingPath));
    }
    else
        Error("immersion_timing: could not write " + Utf8(run.timingPath));
}

// Releases held input, closes the outputs and logs the replay summary.
void Finish()
{
    StopSimClock("replay_finished");
    auto finished = std::move(replay);
    if (!finished || !finished->csv.is_open())
        return;

    if (finished->actor && Actor() == finished->actor)
    {
        for (const auto& action : finished->held)
            Release(*finished->actor, action);
    }

    TimingClose(*finished);
    if (finished->route.is_open())
    {
        finished->route.close();
        if (!finished->route)
            Error("could not write route CSV for " + Utf8(finished->outputPath));
    }
    finished->csv.close();
    if (!finished->csv)
        Error("could not write " + Utf8(finished->outputPath));
    Log("immersion_replay: done frames=" + std::to_string(finished->frames) + " csv=" + Utf8(finished->outputPath));
}

// Arms a replay from a script file; refuses reference runs not launched from the command line.
void Arm(fs::path scriptPath, fs::path outputPath = {}, bool fromCommandLine = false)
{
    if (replay)
    {
        Error("a replay is already armed or running");
        return;
    }
    if (ReferenceActive() && !fromCommandLine)
    {
        // The reference clock is one timeline from the first frame to the end of the launch replay.
        Error("-immersion_reference only runs the replay given by -immersion_replay on the command line");
        return;
    }

    string_path root;
    FS.update_path(root, "$app_data_root$", "");
    const fs::path appData{root};

    auto next = std::make_unique<Replay>();
    next->scriptPath = scriptPath.is_absolute() ? scriptPath : appData / scriptPath;
    if (!outputPath.empty())
        next->outputPath = outputPath.is_absolute() ? outputPath : appData / outputPath;

    std::ifstream input(next->scriptPath, std::ios::binary);
    if (!input)
    {
        Error("could not open " + Utf8(next->scriptPath));
        return;
    }
    std::string error;
    if (!ParseScript(input, next->script, error))
    {
        Error(Utf8(next->scriptPath) + ": " + error);
        return;
    }

    next->actionIds.resize(next->script.commands.size(), kNOTBINDED);
    for (size_t i = 0; i < next->script.commands.size(); ++i)
    {
        const auto& command = next->script.commands[i];
        if (command.op != Op::Down && command.op != Op::Up)
            continue;

        const bool sprint = _stricmp(command.text.c_str(), "sprint") == 0;
        const char* name = sprint ? "sprint_toggle" : command.text.c_str();
        // Search the bounded binding table. Actor input receives the action ID after
        // physical-key dispatch, so the script works even when the action is unbound.
        const auto action = std::find_if(actions.begin(), actions.end(),
            [name](const _action& binding) { return _stricmp(binding.action_name, name) == 0; });
        if (action == actions.end())
        {
            Error(Utf8(next->scriptPath) + ": line " + std::to_string(command.line) + ": unknown action " + command.text);
            return;
        }
        next->actionIds[i] = action->id;
    }
    if (g_sim_requested)
    {
        // Fail visibly: a replay that was asked to be simulated must not silently run on the real clock.
        if (!(next->script.fixedDt > 0))
        {
            Error(Utf8(next->scriptPath) + ": -immersion_sim needs a positive fixed_dt in the script");
            return;
        }
        if (ReferenceActive() && !immersion_sim::IsReferenceStep(next->script.fixedDt))
        {
            Error(Utf8(next->scriptPath) + ": -immersion_reference needs fixed_dt 0.01 in the script");
            g_reference_refused = true;
            return;
        }
        next->reference = ReferenceActive();
        next->sim = true;
        next->flashFrames = immersion_sim::FlashFramesFor(next->script.fixedDt);
        next->settleFrames = immersion_sim::SettleFrames(next->script.settleMs, next->script.fixedDt);
    }
    replay = std::move(next);
}

// Opens the CSV, route and timing outputs; false leaves the replay disarmed.
bool OpenCsv(Replay& run)
{
    std::error_code error;
    const bool defaultPath = run.outputPath.empty();
    if (defaultPath)
    {
        string_path root;
        FS.update_path(root, "$app_data_root$", "");
        const std::time_t now = std::time(nullptr);
        std::tm local{};
        localtime_s(&local, &now);
        char timestamp[32]{};
        std::strftime(timestamp, sizeof(timestamp), "%Y%m%d_%H%M%S", &local);
        auto fileName = run.scriptPath.stem();
        fileName += std::string{"_"} + timestamp + ".csv";
        run.outputPath = fs::path(root) / "immersion_replay" / fileName;
    }

    const auto absolute = fs::absolute(run.outputPath, error);
    if (error)
    {
        Error("could not resolve CSV path " + Utf8(run.outputPath) + ": " + error.message());
        return false;
    }
    run.outputPath = absolute.lexically_normal();
    if (fs::exists(run.outputPath, error) &&
        (defaultPath || fs::equivalent(run.scriptPath, run.outputPath, error)))
    {
        Error("CSV would replace an existing file: " + Utf8(run.outputPath));
        return false;
    }
    fs::create_directories(run.outputPath.parent_path(), error);
    if (error)
    {
        Error("could not create CSV directory: " + error.message());
        return false;
    }

    run.csv.open(run.outputPath, std::ios::binary | std::ios::trunc);
    if (!run.csv)
    {
        Error("could not open CSV " + Utf8(run.outputPath));
        return false;
    }

    run.csv.imbue(std::locale::classic());
    run.csv << std::setprecision(std::numeric_limits<float>::max_digits10);
    run.csv << "frame,t_ms,dt,zoom,in_dx,in_dy,cam_yaw,cam_pitch,actions,marker";
    run.csv << '\n';
    if (g_route_capture)
    {
        auto routePath = run.outputPath;
        routePath += ".route.csv";
        run.route.open(routePath, std::ios::binary | std::ios::trunc);
        if (!run.route)
        {
            Error("could not open route CSV " + Utf8(routePath));
            run.csv.close();
            return false;
        }
        run.route.imbue(std::locale::classic());
        run.route << std::setprecision(std::numeric_limits<float>::max_digits10);
        run.route << "route_idx,replay_frame,play_frame,flash,marker,events,script_t_ms,dev_frame,dev_time_global_s,dev_time_ms,"
                     "game_h,game_m,game_s,level,sector,weather,env,"
                     "pip,pip_cvar,zoomed,pip_fov,zoom_factor,state,"
                     "actor_x,actor_y,actor_z,actor_dir_x,actor_dir_y,actor_dir_z,cam_x,cam_y,cam_z,cam_jump,"
                     "ray_fwd,ray_right,ray_back,ray_left,ray_up,ray_down";
        for (const char* m : {"view", "proj"})
            for (int i = 0; i < 16; ++i)
                run.route << ',' << m << i;
        run.route << '\n';
        Log("immersion_replay: route capture csv=" + Utf8(routePath));
    }
    {
        auto timingPath = run.outputPath;
        timingPath.replace_extension("timing.csv");
        run.timingPath = timingPath;
        run.timing.open(timingPath, std::ios::binary | std::ios::trunc);
        if (!run.timing)
        {
            Error("immersion_timing: could not open " + Utf8(timingPath));
            if (run.route.is_open())
                run.route.close();
            run.csv.close();
            return false;
        }
        run.timing.imbue(std::locale::classic());
        run.timing << std::setprecision(std::numeric_limits<float>::max_digits10);
        run.timing << "engine_frame,replay_frame,play_frame,frame_ms,seg_name,marker,flash,zoomed,last_sample\n";
        if (!run.timing)
        {
            Error("immersion_timing: could not write " + Utf8(timingPath));
            run.timing.close();
            if (run.route.is_open())
                run.route.close();
            run.csv.close();
            return false;
        }
        r4_stationary::startFrame = 0;
        run.stationarySeen = false;
        TimingRegister(run);
    }
    Log("immersion_replay: start " + Utf8(run.scriptPath) + " csv=" + Utf8(run.outputPath));
    return true;
}

void WriteField(std::ostream& out, std::string_view text)
{
    if (text.find_first_of(",\"\r\n") == text.npos)
    {
        out << text;
        return;
    }
    out << '"';
    for (const auto ch : text)
    {
        if (ch == '"')
            out << '"';
        out << ch;
    }
    out << '"';
}

// Presses or releases a script action on the actor.
void SetAction(Replay& run, const Command& command, EGameActions id)
{
    auto found = std::find_if(run.held.begin(), run.held.end(),
        [id](const HeldAction& action) { return action.id == id; });
    if (command.op == Op::Up)
    {
        if (found != run.held.end())
        {
            if (id == kTORCH)
                LogTorchAction(run, false);
            Release(*run.actor, *found);
            run.held.erase(found);
        }
        return;
    }

    if (found != run.held.end())
        return;

    if (id == kTORCH)
        LogTorchAction(run, true);

    const bool sprint = _stricmp(command.text.c_str(), "sprint") == 0;
    const bool wasSprinting = (run.actor->get_state_wishful() & mcSprint) != 0;
    if (!sprint || !wasSprinting)
        run.actor->IR_OnKeyboardPress(id);
    run.held.push_back({id, command.text, sprint && !wasSprinting});
}

// Advances one mouse command to elapsedMs, moving the actor by the delta since the last call.
void Mouse(Replay& run, const Command& command, double elapsedMs)
{
    const bool smooth = command.op == Op::MouseSmooth;
    const int dx = MousePosition(command.dx, elapsedMs, command.ms, smooth) -
        (command.ms ? MousePosition(command.dx, run.elapsedMs, command.ms, smooth) : 0);
    const int dy = MousePosition(command.dy, elapsedMs, command.ms, smooth) -
        (command.ms ? MousePosition(command.dy, run.elapsedMs, command.ms, smooth) : 0);
    if (dx || dy)
        run.actor->IR_OnMouseMove(dx, dy);
    run.frame.dx += dx;
    run.frame.dy += dy;
}

// Runs one replay frame's script commands against the frame time budget.
void PlayFrame(Replay& run, bool firstPlayedFrame)
{
    // The first non-flash frame consumes no script time, whatever the flash length was (it lasts
    // at least FlashFrames frames and 100 ms, so a fast machine shows many more flash frames).
    double budgetMs = firstPlayedFrame ? 0.0 :
        1000.0 * (run.script.fixedDt > 0 ? run.script.fixedDt : Device.fTimeDeltaReal);
    while (run.nextCommand < run.script.commands.size())
    {
        const auto& command = run.script.commands[run.nextCommand];
        if (command.op == Op::Wait || command.op == Op::Mouse || command.op == Op::MouseSmooth)
        {
            const double advance = std::min(budgetMs, command.ms - run.elapsedMs);
            const double elapsed = run.elapsedMs + advance;
            if (command.op != Op::Wait)
                Mouse(run, command, elapsed);
            budgetMs -= advance;
            run.elapsedMs = elapsed;
            if (elapsed < command.ms)
                break;
            run.elapsedMs = 0;
            ++run.nextCommand;
            continue;
        }

        const size_t index = run.nextCommand++;
        switch (command.op)
        {
        case Op::Console: {
            // Console commands can stop this replay synchronously.
            const auto text = command.text;
            Console->Execute(text.c_str());
            if (replay.get() != &run || !replay->pendingFrame)
                return;
            break;
        }
        case Op::Marker:
            if (!run.frame.marker.empty())
                run.frame.marker += '+';
            run.frame.marker += command.text;
            TimingOnMarker(run, command.text);
            Log("immersion_replay: marker " + command.text + " frame=" + std::to_string(run.frames));
            break;
        case Op::Down:
        case Op::Up:
            SetAction(run, command, run.actionIds[index]);
            break;
        case Op::Quit:
            run.quitAfterFrame = true;
            run.nextCommand = run.script.commands.size();
            break;
        default:
            break;
        }
    }

    for (const auto& action : run.held)
        run.actor->IR_OnKeyboardHold(action.id);
    run.finishAfterFrame = run.nextCommand == run.script.commands.size();
}

// One row per presented frame (flash frames included, flagged). Static-geometry ray ranges give
// doorway/wall proximity evidence; they are computed only while route capture is on. Matrices are
// Device's, i.e. the main view used for the frame just presented.
void WriteRouteSample(Replay& run, const Frame& frame, bool zoomed, float zoomFactor)
{
    auto& out = run.route;
    auto& prev = run.routePrev;
    const bool flash = frame.marker == "flash";
    const Fvector pos = run.actor->Position();
    const Fvector dir = run.actor->XFORM().k;
    const Fvector right = run.actor->XFORM().i;
    const Fvector cam = Device.vCameraPosition;
    // Renderer main-camera sector (R4 last_sector_id), -1 = the renderer has none. Never the actor's spatial sector.
    const auto rawSector = Render ? Render->get_camera_sector_id() : IRender_Sector::INVALID_SECTOR_ID;
    const long long sector = rawSector == IRender_Sector::INVALID_SECTOR_ID ? -1LL : static_cast<long long>(rawSector);
    auto& env = g_pGamePersistent->Environment();
    const std::string weather = env.GetWeather().c_str() ? env.GetWeather().c_str() : "";
    const std::string envId = env.CurrentEnv ? std::string{env.CurrentEnv->m_identifier.c_str() ? env.CurrentEnv->m_identifier.c_str() : ""} : "";
    u32 gh{}, gm{}, gs{}, gms{};
    Level().GetGameTimeForShaders(gh, gm, gs, gms);

    const float jump = prev.valid ? cam.distance_to(prev.cam) : 0.f;
    std::string events;
    const auto add = [&events](const char* name) { if (!events.empty()) events += '+'; events += name; };
    if (prev.valid)
    {
        if (zoomed != prev.zoomed) add(zoomed ? "zoom_on" : "zoom_off");
        if (sector != prev.sector) add("sector");
        if (weather != prev.weather) add("weather");
        if (jump > 2.f) add("cut"); // > 2 m in one frame: teleport or camera cut, not walking
    }
    prev = {true, zoomed, sector, cam, weather};

    // Horizontal rays at 0.9 m above the actor origin plus up/down; empty field = no static hit within the cap.
    constexpr float cap = 3.f;
    Fvector origin, back, left, up, down;
    origin.set(pos.x, pos.y + 0.9f, pos.z);
    back.set(-dir.x, -dir.y, -dir.z);
    left.set(-right.x, -right.y, -right.z);
    up.set(0.f, 1.f, 0.f);
    down.set(0.f, -1.f, 0.f);
    float ranges[6];
    const Fvector* dirs[6]{&dir, &right, &back, &left, &up, &down};
    for (int i = 0; i < 6; ++i)
    {
        collide::rq_result hit;
        ranges[i] = Level().ObjectSpace.RayPick(origin, *dirs[i], cap, collide::rqtStatic, hit, run.actor) ? hit.range : -1.f;
    }

    out << run.frames << ',' << run.frames << ',' << (flash ? -1 : run.playIndex) << ',' << flash << ',';
    WriteField(out, frame.marker);
    out << ',' << events << ',' << (flash ? -1.0 : run.playIndex * run.script.fixedDt * 1000.0) << ','
        << Device.dwFrame << ',' << Device.fTimeGlobal << ',' << Device.dwTimeGlobal << ','
        << gh << ',' << gm << ',' << gs << ',';
    const char* levelName = Level().name().c_str();
    WriteField(out, levelName ? levelName : "");
    out << ',' << sector << ',';
    WriteField(out, weather);
    out << ',';
    WriteField(out, envId);
    // Preserve the route CSV schema used by renderer diagnostics. The legacy PiP fields are zero.
    out << ",0,0," << zoomed << ",0," << zoomFactor << ','
        << run.actor->get_state() << ',' << pos.x << ',' << pos.y << ',' << pos.z << ',' << dir.x << ',' << dir.y << ',' << dir.z
        << ',' << cam.x << ',' << cam.y << ',' << cam.z << ',' << jump;
    for (const float r : ranges)
    {
        out << ',';
        if (r >= 0.f)
            out << r;
    }
    for (const Fmatrix* m : {&Device.mView, &Device.mProject})
        for (int i = 0; i < 16; ++i)
            out << ',' << (&m->_11)[i];
    out << '\n';

    // After-dispatch sampling: the row reflects the live input of this frame, flash frames excluded.
    if (!flash)
        LogTorchSample(run);
}

// Console command arming a replay from a script file.
class CCC_Replay final : public IConsole_Command
{
public:
    explicit CCC_Replay(LPCSTR name) : IConsole_Command(name)
    {
        bLowerCaseArgs = FALSE;
        bEmptyArgsHandled = TRUE;
        SetCanSave(false);
    }

    // Parses "<file> [csv_out]" and arms the replay.
    void Execute(LPCSTR args) override
    {
        std::string_view rest{args};
        std::string_view scriptPath, outputPath;
        if (!TakeArgument(rest, scriptPath) || scriptPath.empty() ||
            (!rest.empty() && (!TakeArgument(rest, outputPath) || outputPath.empty())) || !rest.empty())
        {
            Error("usage: immersion_replay <file> [csv_out]");
            return;
        }
        Arm(ConsolePath(scriptPath), ConsolePath(outputPath));
        if (replay)
            Console->Hide();
    }
};

// Console command finishing the running replay.
class CCC_ReplayStop final : public IConsole_Command
{
public:
    explicit CCC_ReplayStop(LPCSTR name) : IConsole_Command(name)
    {
        bEmptyArgsHandled = TRUE;
        SetCanSave(false);
    }

    // Finishes the running replay.
    void Execute(LPCSTR args) override
    {
        if (*args)
            Error("usage: immersion_replay_stop");
        else
            Finish();
    }
};

// Arms the command-line replay and latches the sim/reference launch flags.
void ArmFromCommandLine()
{
    int count{};
    auto argv = r5_diag_gate::argv(&count);
    if (!argv)
        return;

    for (int i = 1; i < count; ++i)
    {
        if (std::wstring_view{argv[i]} == L"-immersion_sim")
            g_sim_requested = true;
    }
    for (int i = 1; i < count; ++i)
    {
        if (std::wstring_view{argv[i]} != L"-immersion_replay")
            continue;
        if (i + 1 == count || !*argv[i + 1] || *argv[i + 1] == L'-')
            Error("usage: -immersion_replay <file>");
        else
            Arm(fs::path(argv[i + 1]), {}, true);
        break;
    }
    LocalFree(argv);
    if (g_sim_requested)
        Log(std::string{"immersion_sim: requested (fixed simulation clock for replays with fixed_dt)"} +
            (replay ? "" : "; no replay armed from the command line"));
    if (LaunchFlags().reference)
    {
        if (const char* problem = LaunchFlags().referenceProblem())
        {
            Error(problem);
            g_reference_refused = true;
        }
        Log(std::string{"immersion_sim: reference "} + (ReferenceActive() && replay && replay->reference ? "armed" : "refused"));
    }
}
} // namespace

bool ReferenceActive() { return LaunchFlags().referenceReady() && !g_reference_refused.load(std::memory_order_relaxed); }

// Exact -level_hands plus reference replay only; no rows in any older mode.
bool LevelHandsActive() { return LevelHandsRequested() && ReferenceActive(); }

CRandom& CameraRandom()
{
    if (!ReferenceActive())
        return Random;
    if (!g_camera_seeded)
    {
        g_camera_random.seed(immersion_sim::ReferenceCameraSeed);
        g_camera_seeded = true;
    }
    return g_camera_random;
}

u32 ReferenceRainGeneration() { return g_rain_generation.load(std::memory_order_acquire); }

u32 ReferenceAlifeObjectBudget() { return immersion_sim::ReferenceAlifeObjectBudget; }

void RegisterCommands()
{
    CMD1(CCC_Replay, "immersion_replay");
    CMD1(CCC_ReplayStop, "immersion_replay_stop");
    CMD1(CCC_RouteCapture, "immersion_route_capture");
    ArmFromCommandLine();
}

void OnFrame()
{
    if (!replay)
    {
        ApplyContinued(); // no-op unless a finished -immersion_sim run left an offset
        return;
    }

    auto& run = *replay;
    auto* actor = Actor();
    const bool ready = g_pGameLevel && g_pGameLevel->bReady && actor && actor->g_Alive() &&
        Level().CurrentEntity() == actor;
    if (run.sim)
        DriveSimClock(run, ready);
    else
        ApplyContinued();

    if (!Device.b_is_Active)
        return;

    if (run.timing.is_open())
        QueryPerformanceCounter(&run.timingFrameStart);
    const auto now = Clock::now();

    if (!run.csv.is_open())
    {
        if (!ready || Device.Paused() || Device.dwPrecacheFrame)
        {
            run.level = nullptr;
            run.actor = nullptr;
            return;
        }
        if (run.level != &Level() || run.actor != actor)
        {
            run.level = &Level();
            run.actor = actor;
            run.readySince = now;
            run.readyTick = g_clock.ticks();
            while (run.nextCommand < run.script.commands.size() &&
                run.script.commands[run.nextCommand].op == Op::Console)
            {
                const auto text = run.script.commands[run.nextCommand++].text;
                Console->Execute(text.c_str());
                if (replay.get() != &run)
                    return;
            }
        }
        if (run.sim ? g_clock.ticks() - run.readyTick < run.settleFrames
                    : now - run.readySince < std::chrono::milliseconds(run.script.settleMs))
            return;
        if (!OpenCsv(run))
        {
            StopSimClock("replay_csv_failed");
            replay.reset();
            return;
        }
        if (run.reference)
            AlignReferenceStart();
    }
    else if (!ready || run.level != &Level() || run.actor != actor)
    {
        Error("replay actor or level changed");
        Finish();
        return;
    }

    if (Device.Paused())
        return;

    // A skipped Present does not consume any flash frames or replay commands.
    if (run.pendingFrame)
        return;
    run.frame = {};
    run.pendingFrame = true;
    run.playIndex = -1;
    // Simulated runs count flash frames, never wall time: max(3, ceil(100 ms / fixed_dt)).
    if (run.sim ? run.frames < run.flashFrames
                : (run.frames < FlashFrames || now - run.firstPresent < std::chrono::milliseconds(100)))
        run.frame.marker = "flash";
    else
    {
        const bool first = run.played == 0;
        run.playIndex = static_cast<int>(run.played++);
        PlayFrame(run, first);
        if (run.reference)
        {
            // A digest of the whole state: it takes nothing from the game's stream.
            Msg("immersion_sim: rng play=%d dev_frame=%u main=%08x", run.playIndex, Device.dwFrame, immersion_sim::StateDigest(Random));
        }
    }
}

void OnLevelUnload(CLevel& level)
{
    if (!replay || replay->level != &level)
        return;
    if (replay->csv.is_open())
        Finish();
    else
    {
        if (!replay->reference)
            StopSimClock("level_unload"); // the load time must never enter the fixed timeline
        replay->level = nullptr;
        replay->actor = nullptr;
    }
}

bool SimClockActive() { return g_clock.Fixed(); }

bool FlashFrame()
{
    return Recording() && replay->frame.marker == "flash";
}

void OnPresentedFrame()
{
    if (!Recording() || Device.Paused())
        return;

    auto& run = *replay;
    if (Actor() != run.actor)
    {
        Error("replay actor changed before present");
        Finish();
        return;
    }

    // Sample at the present callback so replay commands can change pacing on any frame.
    // CRender::End uses a 60 FPS menu override. Paused frames return above.
    if (run.timing.is_open())
    {
        ++run.timingPresentSamples;
        const u32 fpsLock = IsMainMenuActive() ? 60u : g_dwFPSlimit;
        run.timingMaxFpsLock = std::max(run.timingMaxFpsLock, fpsLock);
        if (psDeviceFlags.test(rsVSync))
            ++run.timingVsyncFrames;
    }

    const auto now = Clock::now();
    if (run.frames == 0)
    {
        run.firstPresent = now;
        run.firstSimMs = Device.dwTimeGlobal;
    }
    if (FlashFrame())
        Log("immersion_replay: flash frame=" + std::to_string(run.frames));

    const auto& frame = run.frame;
    const auto* camera = run.actor->cam_Active();
    const auto* weapon = smart_cast<const CWeapon*>(run.actor->inventory().ActiveItem());
    const float zoom = weapon ? weapon->GetZRotatingFactor() : 0.f;
    const float dt = run.script.fixedDt > 0 ? static_cast<float>(run.script.fixedDt) : Device.fTimeDeltaReal;
    run.csv << run.frames << ',' << (run.sim ? static_cast<double>(Device.dwTimeGlobal - run.firstSimMs)
                        : std::chrono::duration<double, std::milli>(now - run.firstPresent).count()) << ','
            << dt << ',' << zoom << ',' << frame.dx << ',' << frame.dy << ','
            << (camera ? camera->yaw : 0.f) << ',' << (camera ? camera->pitch : 0.f) << ',';

    std::string held;
    for (const auto& action : run.held)
    {
        if (!held.empty())
            held += '+';
        held += action.name;
    }
    WriteField(run.csv, held);
    run.csv << ',';
    WriteField(run.csv, frame.marker);
    if (run.route.is_open())
        WriteRouteSample(run, frame, weapon && weapon->IsZoomed(), zoom);
    run.csv << '\n';

    ++run.frames;
    run.pendingFrame = false;
    const bool quit = run.quitAfterFrame;
    if (run.finishAfterFrame || !run.csv || (run.route.is_open() && !run.route))
    {
        TimingOnLastFrame(run);
        Finish();
    }
    if (quit)
        Console->Execute("quit");
}

bool Recording()
{
    return replay && replay->pendingFrame;
}

unsigned FrameIndex()
{
    return replay ? static_cast<unsigned>(replay->frames) : 0u;
}

int PlayFrameIndex()
{
    return replay ? replay->playIndex : -1;
}

} // namespace ImmersionReplay
