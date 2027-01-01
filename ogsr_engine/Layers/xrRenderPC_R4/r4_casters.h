#pragma once
// Opt-in: prepare only selected stationary captures, after allocating the context.
// One writer per context; prepare, execution, release, endFrame and shutdown run
// on the controlling thread with the renderer's existing joins. seal runs on the
// context writer after successful Finish. executed/release follow actual calls.
// endFrame must follow r4draw::endFrame so objectId has its frame-local IDs.
// A list must be released before its context is prepared again. Contexts outside
// [0, 64) and storage exhaustion invalidate the capture. No pointer is exported.
// With -r4_level_inventory a DYNINV block with per-submission identity for actual
// dynamic caster draws follows the R4CAST block; see r4_dynamic_inventory.h.
// Implementation: OpenAI gpt-6.1-terra (Codex); dynamic identity: Muse Spark 1.3.
#include "r4_level_inventory.h"
#include "r4_dynamic_inventory.h"
namespace r4casters {
// Opens one shadow-list capture on ctx for frame (pip view, cascade 0..2).
void prepare(unsigned frame, bool pip, unsigned cascade, unsigned ctx);
// Marks subsequent draws on ctx as accumulation-pass draws until the list seals.
void accumulation(unsigned ctx);
// Opens a visual/pass bracket on ctx; normal selects the eligible shadow path.
void leaf(unsigned ctx, const void* visual, const void* pass, unsigned passIndex, bool normal);
// Closes the open leaf bracket on ctx.
void endLeaf(unsigned ctx);
void dynamicLeaf(unsigned ctx, const r4dyninv::Begin& b); // narrow dynamic bracket; no-op unless capturing with -r4_level_inventory
// Closes the narrow dynamic bracket on ctx.
void endDynamicLeaf(unsigned ctx);
// Counts one issued draw on ctx; must match the recorded draw count at seal.
void submitted(unsigned ctx);
// Records one indexed draw on ctx; true when the draw was captured (not a fallback).
bool indexed(unsigned ctx, const void* vb, const void* ib, const void* layout, unsigned stride,
    unsigned topology, unsigned baseV, unsigned startI, unsigned indexCount, bool instanced);
// Binds a stationary snapshot handle to the last record on ctx for replay emission.
void attach(unsigned ctx, unsigned handle);
void levelSelect(unsigned ctx, const r4level::Selection& s); // -r4_level_inventory only
// Records one non-indexed draw on ctx as a fallback (never eligible).
void nonIndexed(unsigned ctx);
// Closes the record range on ctx into the shadow list token; submissions must balance.
void seal(unsigned ctx, const void* list);
// Queues the sealed list token for playback; play order is pip/main x cascade 0..2.
void executed(unsigned ctx, const void* list);
// Marks the sealed list token released; the context may be prepared again afterwards.
void release(unsigned ctx);
// Validates play order and emits the R4CAST block; mainOnly skips the three pip lists. False reports R4CAST error and resets.
bool endFrame();
bool endFrame(bool mainOnly);
// Drops all contexts and the dynamic pool; the capture must be idle.
void shutdown();
}
