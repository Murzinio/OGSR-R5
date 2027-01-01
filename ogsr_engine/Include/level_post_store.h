#pragma once

// R4's display map of the linear colour hub, calculated once and stored for the passes that
// calculated it again at every pixel and tap (N9, docs/R5_PERFORMANCE_PLAN.md, candidate 22).
// The same maths on the same inputs; only the FP16 rounding of the stored value differs.
// Decisions only, no GPU types. The shaders are level_temporal_shader.h and the variants named
// R5_TAA_STORED and R5_SCENE_DISPLAY.
//
// Author: Claude Sonnet 5.6 (claude-sonnet-5-6, Claude Code), 1 January 2027.

namespace level_post_store
{
// The off switch of each repair. Diagnostic: seen with -r5_diag only.
inline constexpr const wchar_t* kTemporalOff = L"-r5_no_stored_temporal";
inline constexpr const wchar_t* kGradeOff = L"-r5_no_stored_grade";
inline constexpr const wchar_t* kManowarOff = L"-r5_no_stored_manowar";

// Which repairs are on.
struct Switches
{
    bool temporal = true; // the temporal resolve reads its 3x3 from a stored image of the scene
    bool grade = true;    // the grade and the bloom map read a stored image of the resolved hub
    bool manowar = true;  // the ss_manowar mask reads that stored image
};

// The constants of one display map of the scene. Equal values give an equal image.
struct Look
{
    float exposureScale = 1.f;
    float curveExposure = 0.f; // negative: R4 without ACES
    float saturation = 0.f;
    float color[3]{};
    bool operator==(const Look&) const = default;
};

// What the renderer knows about the main view's frame.
struct Frame
{
    bool displayRoute = false; // native only with the grade, no legacy or synthetic post test
    bool mainAces = false;     // the grade maps with R4's display transform
    bool depthOfField = false; // depth of field rewrites the hub before the grade
    bool manowar = false;      // the ss_manowar mask runs this frame
};

// The temporal pre-pass pays only where the resolve reads its nine taps: with a history.
constexpr bool storeTemporal(const Switches& on, bool displayRoute, bool history)
{
    return on.temporal && displayRoute && history;
}

// The grade and the bloom map may read the stored hub. Depth of field changes the hub after it was
// stored, so those frames take today's path.
constexpr bool gradeReadsHub(const Switches& on, const Frame& frame)
{
    return on.grade && frame.displayRoute && frame.mainAces && !frame.depthOfField;
}

// The mask runs before depth of field, so a depth of field frame does not change this one.
constexpr bool manowarReadsHub(const Switches& on, const Frame& frame)
{
    return on.manowar && frame.displayRoute && frame.mainAces && frame.manowar;
}

// The stored hub is drawn only when somebody reads it.
constexpr bool storeHub(const Switches& on, const Frame& frame)
{
    return gradeReadsHub(on, frame) || manowarReadsHub(on, frame);
}
} // namespace level_post_store
