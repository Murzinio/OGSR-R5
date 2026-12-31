#pragma once

class CLevel;
class CRandom;

// Implemented on the game thread. fixed_dt fixes the replay clock. Game physics, AI, animation, input settings
// and camera scheduling still follow the engine clock, so runs are repeatable inputs, not
// bit-identical simulations. CSV time is elapsed wall time at present.
//
// fixed_dt makes the injected input identical frame for frame
// across runs (every frame consumes exactly fixed_dt of script time, including the first frame
// after a flash of any length), but it does not make the world identical: physics, animation
// (zoom transitions), AI, particles and sound follow the real frame time. A run that renders
// faster therefore plays fewer world seconds for the same script. Compare per-frame statistics
// (and choose fixed_dt close to the expected frame time), not wall-clock events.
//
// Opt-in fixed simulation mode: launch flag "-immersion_sim" (exact, case-sensitive) together with a
// replay whose script has fixed_dt > 0 (otherwise the replay is refused). From the first frame the
// level is playable until the replay ends, Device.dwTimeGlobal/fTimeGlobal/dwTimeDelta/fTimeDelta/
// dwTimeContinual and Device.TimerAsync() advance by exactly fixed_dt per frame; settle and the flash
// are counted in frames; the main-thread Random generator is reseeded. fTimeDeltaReal stays real so
// frame timing keeps measuring real frame time. The clock is paused with the game, never
// runs during loading, and continues monotonically from its last value after the run. Details and
// residual nondeterminism: immersion_sim_clock.h and the launch contract in the commit message.
// Reference mode: launch flag "-immersion_reference" on top of -immersion_sim and -immersion_replay, with a
// script whose fixed_dt is 0.01 (anything else refuses the launch, visibly). It is what an A/A reference pair
// needs beyond -immersion_sim: the fixed clock runs from the first frame (not from the first playable frame)
// at a constant base, so the pre-roll frames, game time, weather and the net-event latency no longer follow
// wall time; the ALife level update and the scheduler stop slicing by wall time; the game script VM, os.time
// and the camera effects draw from fixed seeds; the physics sub-step remainder and the RNG streams are aligned
// at the first recorded frame. The replay must be the one named by -immersion_replay.
// Without the flags nothing changes.
namespace ImmersionReplay
{
// Registers the immersion_replay console commands and arms the command-line replay.
void RegisterCommands();
// Advances the armed replay and drives the fixed clock; call once per frame on the game thread.
void OnFrame();
// Drops level-bound replay state at unload.
void OnLevelUnload(CLevel& level);
// True while the current frame is a pre-roll flash frame (not a recorded play frame).
bool FlashFrame();
// True while the -immersion_sim fixed clock drives the device time.
bool SimClockActive();
// True when the launch asked for -immersion_reference and it was not refused. Valid from the first
// call, before any replay is armed, and callable from any thread.
bool ReferenceActive();
// Reference mode: once per clock tick, computes every object's skeleton and then places the held items, on the
// main thread before any render work, so no render worker decides when a pose is sampled. A no-op otherwise.
void StepReferenceSkeletons();
// Reference mode: object updates do not depend on the crow list or on what was rendered.
bool ReferenceUpdatesAll();
// Reference mode: steps every live particle system, whatever its visibility. A no-op otherwise.
void StepReferenceParticles();
// Test only: true once the OGSR_VK_RELOAD_AT load was issued.
bool ReloadIssued();
// The time input of every reference-mode seed. Device.dwTimeGlobal, not
// Device.dwFrame: under the fixed clock it matches between two runs, while the
// frame number depends on how long each renderer's boot took.
unsigned int ReferenceTick();
// How many reference starts happened; a consumer resets its own reference stream when it changes.
unsigned int ReferenceStartCount();
// Generator for camera effects (zoom sway, shot kick, psy shake): the main-thread ::Random unless
// ReferenceActive(), then a dedicated fixed-seed stream that the rest of the game cannot disturb.
CRandom& CameraRandom();
// Objects one ALife level-registry pass may update per call in reference mode (replaces its wall-time budget).
u32 ReferenceAlifeObjectBudget();
// Records one presented frame to the CSV and timing outputs.
void OnPresentedFrame();

// True while the leading cmd lines of a script run (before the first recorded frame).
bool InLeadingCommands();
// Index of the frame being recorded in the CSV "frame" column, and its 0-based index among the
// non-flash frames (-1 for flash frames). Valid while Recording().
unsigned FrameIndex();
int PlayFrameIndex();

// Timing producer: every recording also writes <stem>.timing.csv beside the replay CSV
// (and .route.csv), header engine_frame,replay_frame,play_frame,frame_ms,seg_name,marker,
// flash,zoomed,last_sample. frame_ms is the genuine measured frame time (previous frame's
// fTimeDeltaReal; the final row's QPC span through present, last_sample=1), never the
// fixed-step simulation dt. Finish closes it and logs "immersion_timing: done frames=N
// csv=<path>" only after a successful flush/close, an explicit error otherwise.

// True while a replay is recording frames to CSV.
bool Recording();
// Active replay's fixed_dt step in seconds, 0 when no replay is recording.
float FixedDt();
} // namespace ImmersionReplay
