#pragma once

// N9 lamp shadow repairs of the R5 DX12 collection. Each can be switched for a run with its switch
// (needs -r5_diag) or while the game runs with its console variable (registered with -r5_diag only).
// Read on the main thread while the view is collected; recording uses what the view carries.
//
// Author: Claude Sonnet 5.6 (claude-sonnet-5-6, Claude Code), 2 January 2027.

#include "r5_diag_gate.h"

namespace r5_lamp_fixes
{
// Console variables.
inline int emptySkip = 1; // r5_lamp_empty_skip

struct Switches
{
    bool emptySkip{}; // a lamp face without a caster gets no shadow map drawn
};

inline Switches read()
{
    static const bool noEmptySkip = r5_diag_gate::has("-r5_no_lamp_empty_skip");
    Switches out;
    out.emptySkip = !noEmptySkip && emptySkip != 0;
    return out;
}
} // namespace r5_lamp_fixes
