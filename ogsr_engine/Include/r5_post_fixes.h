#pragma once

// N9 K: off switches of the post pass repairs. All are on; each can be turned off for a run with
// its switch (needs -r5_diag), or while the game runs with its console variable (registered with
// -r5_diag only). Read on the main thread when a view is handed over; the recording side gets the copy.
//
// Author: Claude Sonnet 5.6 (claude-sonnet-5-6).

#include "level_exposure.h"
#include "level_post_blur.h"
#include "level_post_shafts.h"
#include "level_post_store.h"
#include "r5_diag_gate.h"

namespace r5_post_fixes
{
// Console variables.
inline int storedTemporal = 1;  // r5_stored_temporal
inline int storedGrade = 1;     // r5_stored_grade
inline int storedManowar = 1;   // r5_stored_manowar
inline int lazyBlur = 1;        // r5_lazy_blur
inline int shaftsUnorm = 1;     // r5_shafts_unorm
inline int twoDrawExposure = 1; // r5_two_draw_exposure

// The repairs of one frame.
struct Switches
{
    level_post_store::Switches store{false, false, false};
    bool lazyBlur = false;
    bool shaftsUnorm = false;
    bool twoDrawExposure = false;
};

inline Switches read()
{
    const auto off = [](const wchar_t* token) { return r5_diag_gate::has(r5_diag_gate::narrow(token).c_str()); };
    static const bool noTemporal = off(level_post_store::kTemporalOff);
    static const bool noGrade = off(level_post_store::kGradeOff);
    static const bool noManowar = off(level_post_store::kManowarOff);
    static const bool noLazyBlur = off(level_post_blur::kLazyOff);
    static const bool noUnorm = off(level_post_shafts::kUnormOff);
    static const bool noTwoDraws = off(level_exposure::kTwoDrawOff);
    Switches out;
    out.store.temporal = !noTemporal && storedTemporal != 0;
    out.store.grade = !noGrade && storedGrade != 0;
    out.store.manowar = !noManowar && storedManowar != 0;
    out.lazyBlur = !noLazyBlur && lazyBlur != 0;
    out.shaftsUnorm = !noUnorm && shaftsUnorm != 0;
    out.twoDrawExposure = !noTwoDraws && twoDrawExposure != 0;
    return out;
}
} // namespace r5_post_fixes
