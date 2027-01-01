#pragma once

// N9 W: off switches of the model mesh repairs. All are on; each can be turned off for a run with
// its switch (needs -r5_diag), or while the game runs with its console variable (registered with
// -r5_diag only). Read on the main thread once per frame; the recording side gets the copy.
//
// Author: Claude Sonnet 5.6 (claude-sonnet-5-6).

#include "r5_diag_gate.h"

namespace r5_model_fixes
{
// Console variables.
inline int rigidResident = 1; // r5_rigid_resident
inline int skinResident = 1;  // r5_skin_resident
inline int shadowResident = 1; // r5_shadow_resident
inline int grassResident = 1;  // r5_grass_resident
inline int indexWindows = 1;   // r5_index_window_cache

// The repairs of one frame.
struct Switches
{
    bool rigidResident = false;
    bool skinResident = false;
    bool shadowResident = false;
    bool grassResident = false;
};

inline Switches read()
{
    static const bool noRigid = r5_diag_gate::has("-r5_no_rigid_resident");
    static const bool noSkin = r5_diag_gate::has("-r5_no_skin_resident");
    static const bool noShadow = r5_diag_gate::has("-r5_no_shadow_resident");
    static const bool noGrass = r5_diag_gate::has("-r5_no_grass_resident");
    Switches out;
    out.rigidResident = !noRigid && rigidResident != 0;
    out.skinResident = !noSkin && skinResident != 0;
    out.shadowResident = !noShadow && shadowResident != 0;
    out.grassResident = !noGrass && grassResident != 0;
    return out;
}

// The shadow harvest's drawn index windows are remembered per mesh. Main thread.
inline bool indexWindowCache()
{
    static const bool off = r5_diag_gate::has("-r5_no_index_window_cache");
    return !off && indexWindows != 0;
}
} // namespace r5_model_fixes
