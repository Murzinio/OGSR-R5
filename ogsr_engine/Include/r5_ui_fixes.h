#pragma once
// Off switches of the N9 repairs of the HUD's work per frame. Both repairs are on; each can be turned
// off for a run with its switch (needs -r5_diag), or while the game runs with its console command
// (registered with -r5_diag only). The values are read once per frame, on the main thread, and travel
// to the presenter in level_ui::Frame.
//
// Author: Claude Sonnet 5.6 (claude-sonnet-5-6, Claude Code), 2 January 2027.

#include "r5_diag_gate.h"

namespace r5_ui_fixes
{
inline int arenaSetting = 1; // r5_ui_arena

// The UI vertices go into the frame's upload arena, not into a new committed buffer every frame.
inline bool arena()
{
    static const bool off = r5_diag_gate::has("-r5_no_ui_arena");
    return !off && arenaSetting != 0;
}

inline int onceSetting = 1; // r5_ui_once

// A production frame is validated once, by the presenter, and no digest of it is made.
inline bool once()
{
    static const bool off = r5_diag_gate::has("-r5_no_ui_once");
    return !off && onceSetting != 0;
}
} // namespace r5_ui_fixes
