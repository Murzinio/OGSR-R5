#pragma once
// N9 temporal_direct (R5 DX12): the passes after the temporal pass read the resolved history itself,
// which already holds display values, instead of mapping it back to scene linear (PSCopy) and
// tonemapping it again. Bright areas differ by up to about two 8-bit codes from the old path and are
// closer to R4's order. On by default since 2 January 2027 (owner's decision). It is not one of the fix
// switches: console r5_temporal_direct 0, with -r5_diag, takes the old path for comparison. Frames in
// which anything reads the linear colour hub take the old path by themselves.
// Decisions only, std only (unit tested).
// Author: Claude Sonnet 5.6 (claude-sonnet-5-6), 2 January 2027.

namespace level_temporal_direct
{
// The console value. The main thread copies it into the view it finishes (level_view::View).
inline int requested = 1;

// What the renderer knows about the main view's frame when it records the temporal pass.
struct Frame
{
    bool displayRoute = false; // display resolve, native only with the grade, no legacy or synthetic post test
    bool history = false;      // the resolve blends a history: without one the old path maps the hub once, as the new one does
    bool dump = false;         // the frame reads its images back
    bool mainAces = false;     // the grade maps with R4's display transform
    bool storedGrade = false;  // the grade can read a stored display image
    bool depthOfField = false; // rewrites the hub
    bool blurChain = false;    // the linear blur chain is built from the hub
    bool bloomLinear = false;  // the bloom map would map the hub itself
    bool manowarLinear = false; // the ss_manowar mask would map the hub itself
};

// Why a frame takes the old path, or nullptr when it can read the history.
constexpr const char* blocker(const Frame& frame)
{
    if (!frame.displayRoute)
        return "route";
    if (!frame.history)
        return "no_history";
    if (frame.dump)
        return "dump";
    if (!frame.mainAces)
        return "no_aces";
    if (!frame.storedGrade)
        return "grade";
    if (frame.depthOfField)
        return "depth_of_field";
    if (frame.blurChain)
        return "blur_chain";
    if (frame.bloomLinear)
        return "bloom";
    if (frame.manowarLinear)
        return "manowar";
    return nullptr;
}
} // namespace level_temporal_direct
