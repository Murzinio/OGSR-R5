#include "../../../ogsr_engine/Layers/xrRenderPC_R4/r4_casters.h"
#include <cassert>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>
// Collected Msg() output lines, asserted exactly by main().
std::vector<std::string> lines;
// Formats one caster message with vsnprintf and appends it to the collected lines.
void Msg(const char* fmt, ...) {
    char buf[512]; va_list args; va_start(args, fmt);
    std::vsnprintf(buf, sizeof(buf), fmt, args); va_end(args); lines.emplace_back(buf);
}
// Test double for the renderer's draw-id lookup: the leaf pointer (void*)1 maps to id 42, all else to 0.
namespace r4draw { unsigned objectId(const void* p) { return p == reinterpret_cast<void*>(1) ? 42 : 0; } }
// An opaque test pointer made from a small integer; the casters never dereference it.
const void* ptr(unsigned n) { return reinterpret_cast<void*>(static_cast<uintptr_t>(n)); }
// Issues one full caster sequence for a context: prepare, leaf, draws, seal, optional play, release.
void capture(unsigned ctx, bool pip, unsigned cascade, unsigned token, bool play = true) {
    using namespace r4casters;
    prepare(7, pip, cascade, ctx);
    leaf(ctx, ptr(1), ptr(2), 3, true);
    submitted(ctx); indexed(ctx, ptr(4), ptr(5), ptr(6), 32, 4, 0, 9, 12, false);
    endLeaf(ctx);
    accumulation(ctx); submitted(ctx); nonIndexed(ctx);
    seal(ctx, ptr(token)); if (play) executed(ctx, ptr(token)); release(ctx);
}
// Runs the caster sequence three times across two contexts (ctx alternates 0, 1, 0; cascades 0, 1, 2).
void three() { for (unsigned i = 0; i < 3; ++i) capture(i % 2, false, i, 100 + i); }
// Checks the happy path, then each error path (play count, seal state, overflow, frame, order) by exact
// collected lines, plus a silent shutdown.
int main() {
    using namespace r4casters;
    three(); endFrame();
    assert(lines.size() == 11 && lines.front() == "R4CAST begin 7 main" && lines.back() == "R4CAST end 7 6");
    assert(lines[1] == "R4CAST list main 0 1 2");
    assert(lines[2] == "R4CAST draw 42 1 1 1 1 32 4 0 9 12 3");
    assert(lines[3] == "R4CAST fallback accumulation");
    lines.clear(); capture(0, true, 0, 100, false); three(); endFrame();
    assert(lines.front() == "R4CAST begin 7 main" && lines.back() == "R4CAST end 7 6");
    lines.clear(); prepare(7, true, 0, 0); seal(0, ptr(100)); executed(0, ptr(100));
    executed(0, ptr(100)); release(0); endFrame();
    assert(lines.size() == 1 && lines[0] == "R4CAST error play_count");
    lines.clear(); prepare(7, true, 0, 0); submitted(0); seal(0, ptr(100)); release(0); endFrame();
    assert(lines.size() == 1 && lines[0] == "R4CAST error seal_state");
    lines.clear(); prepare(7, true, 0, 64); endFrame();
    assert(lines.size() == 1 && lines[0] == "R4CAST error context_overflow");
    lines.clear(); three(); prepare(8, true, 0, 0); endFrame();
    assert(lines.size() == 1 && lines[0] == "R4CAST error frame_mismatch");
    lines.clear(); capture(0, true, 0, 100); capture(1, false, 1, 101); capture(0, false, 2, 102); endFrame();
    assert(lines.size() == 1 && lines[0] == "R4CAST error play_order");
    lines.clear(); shutdown(); endFrame(); assert(lines.empty());
}
