#pragma once

class CLevel;
class CRandom;

// Implemented on the game thread. A positive fixed_dt advances replay input by
// a fixed step per frame. By default the world and CSV timestamps use engine time
// and elapsed wall time respectively.
//
// Opt-in fixed simulation mode: launch flag "-immersion_sim" (exact, case-sensitive) together with a
// replay whose script has fixed_dt > 0 (otherwise the replay is refused). From the first frame the
// level is playable until the replay ends, Device.dwTimeGlobal/fTimeGlobal/dwTimeDelta/fTimeDelta/
// dwTimeContinual and Device.TimerAsync() advance by exactly fixed_dt per frame; settle and the flash
// are counted in frames; the main-thread Random generator is reseeded. fTimeDeltaReal stays real so
// frame timing stays independent. The clock is paused with the game, never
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
// Generator for camera effects (zoom sway, shot kick, psy shake): the main-thread ::Random unless
// ReferenceActive(), then a dedicated fixed-seed stream that the rest of the game cannot disturb.
CRandom& CameraRandom();
// Changes at every reference clock start and recording start; reference rain resets itself when it does.
u32 ReferenceRainGeneration();
// Objects one ALife level-registry pass may update per call in reference mode (replaces its wall-time budget).
u32 ReferenceAlifeObjectBudget();
// Records one presented frame to the CSV and timing outputs.
void OnPresentedFrame();

// Index of the frame being recorded in the CSV "frame" column, and its 0-based index among the
// non-flash frames (-1 for flash frames). Valid while Recording().
unsigned FrameIndex();
// Index of the current frame among the non-flash frames (-1 for flash frames).
int PlayFrameIndex();

// True while a replay is recording frames to CSV.
bool Recording();
} // namespace ImmersionReplay
