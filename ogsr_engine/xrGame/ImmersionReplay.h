#pragma once

class CLevel;

// Implemented on the game thread. A positive fixed_dt advances replay input by
// a fixed step per frame. By default the world and CSV timestamps use engine time
// and elapsed wall time respectively.
namespace ImmersionReplay
{
void RegisterCommands();
void OnFrame();
void OnLevelUnload(CLevel& level);
bool FlashFrame();
void OnPresentedFrame();

// Index of the frame being recorded in the CSV "frame" column, and its 0-based index among the
// non-flash frames (-1 for flash frames). Valid while Recording().
unsigned FrameIndex();
int PlayFrameIndex();

bool Recording();
} // namespace ImmersionReplay
