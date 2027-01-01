#pragma once

// Default off; -r4_draw_capture is an exact, whitespace-delimited switch and
// conflicts with -r4_capture. Captures the main view on its 60th invocation,
// or with -r4_stationary at seg:still plus -r4_draw_offset N (default 64;
// decimal 64..319, exactly one occurrence). Invalid offsets report draw_offset.
// All calls except shutdown are on the immediate-context thread.
// begin/finish bracket each view; graph/endGraph bracket each graph; leaf and
// endLeaf bracket a visual/pass. Each actual draw calls submitted once and also
// indexed or nonIndexed once inside its graph (either order). Draws without a
// leaf are recorded as fallback. endFrame closes the frame and exports its main scopes;
// cancel, an incomplete frame, invalid nesting, count mismatch or capacity
// overflow invalidates it. shutdown resets the one-shot capture and counter.
// Only static normal leaves with non-instanced indexed draws and complete data
// are eligible. Supported topologies are D3D primitive values 1 through 5.
// With exact -r4_bounds (only with -r4_draw_capture -r4_stationary -r4_snapshot),
// each eligible record also carries the immediate static normal leaf's world-space
// visibility AABB, emitted as R4BOX immediately before its R4DRAW draw. Invalid
// or missing bounds fail closed to fallback. When -r4_bounds is absent there is
// no behavior change beyond one boolean check per static item/leaf/record.
// Pointers are opaque identity tokens, never dereferenced or exported. They must
// remain unique for their logical identity within the captured frame; no pointer
// stability or ID correspondence across frames is assumed. IDs are local to the
// capture. Pipeline identity is conservative (pass, pass index, topology, layout).
// With exact -r4_level_inventory (requires capture, stationary, snapshot) a separate
// LEVELINV block follows the R4DRAW block; see r4_level_inventory.h. A DYNINV block
// with per-submission identity for actual dynamic draws follows that; see
// r4_dynamic_inventory.h. Not otherwise active.
// Implementation: OpenAI gpt-6.1-terra (Codex); inventory: Claude Sonnet 5.5;
// dynamic identity: Muse Spark 1.3.
#include "r4_level_inventory.h"
#include "r4_dynamic_inventory.h"
namespace r4draw {
// True while frame is inside the selected capture window (60th main view or seg:still).
bool selected(unsigned frame);
// True while the stationary snapshot prerequisite for capture holds.
bool snapshotEnabled();
bool levelInventory(); // exact -r4_level_inventory with capture, stationary and snapshot
void levelSelect(const r4level::Selection& s); // immediate context only
// Frame-local id for a visual pointer, allocated on first use; 0 for null or when the table is unavailable or full.
unsigned objectId(const void* visual);
// Opens a frame capture on the main view.
void begin(unsigned frame);
// Opens a static (dynamic=false) or dynamic graph inside the open view.
void graph(bool dynamic);
// Closes the open graph.
void endGraph();
// Opens a visual/pass bracket; normal selects the eligible static path.
void leaf(const void* visual, const void* pass, unsigned passIndex, bool normal);
// Attaches the current static leaf's world-space visibility AABB (emitted as R4BOX with -r4_bounds).
void leafBounds(float minX, float minY, float minZ, float maxX, float maxY, float maxZ);
// True while -r4_bounds evidence is being collected for the open view.
bool boundsEnabled();
// Closes the open leaf bracket.
void endLeaf();
void dynamicLeaf(const r4dyninv::Begin& b); // narrow dynamic bracket; no-op unless capturing with -r4_level_inventory
// Closes the narrow dynamic bracket.
void endDynamicLeaf();
// Confirms one draw issued inside the open graph.
void submitted();
// Records one indexed draw; true when captured (non-instanced only on this branch).
bool indexed(const void* vb, const void* ib, const void* layout, unsigned stride, unsigned topology,
    unsigned baseV, unsigned startI, unsigned indexCount, bool instanced);
// Binds a stationary snapshot handle to the open draw for replay emission.
void attach(unsigned handle);
// Exposes the next freezable draw (frame, ordinal, snapshot eligibility); false outside the freeze window.
bool freezeCandidate(unsigned& frame, unsigned& ordinal, bool& eligible);
// Arms the lighting-draw capture; immediate=false (or a repeat arm) fails the capture via rejectLight.
void armLight(bool immediate);
// Matches the armed lighting draw (triangle list, 3 non-indexed verts); false fails the capture via rejectLight.
bool lightCandidate(unsigned& frame, unsigned topology, unsigned count, unsigned start, unsigned base, unsigned instances);
// Drops a still-armed lighting draw and fails the capture via rejectLight.
void disarmLight();
// Records one non-indexed draw (always a fallback, never eligible).
void nonIndexed();
// Closes the open view; the frame must hold exactly two closed graphs.
void finish();
// Abandons the active capture and reports R4DRAW error cancelled.
void cancel();
// Closes the frame and emits the R4DRAW block; motion mode additionally arms endFrameComplete for the second frame.
void endFrame(unsigned frame);
// Completes the two-frame motion capture once the caster lists validate; false castersOk fails with motion_casters.
void endFrameComplete(bool castersOk);
// Drops the one-shot capture and resets counters; the next -r4_draw_capture switch re-arms.
void shutdown();
}
