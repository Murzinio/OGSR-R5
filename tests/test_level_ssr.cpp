// Needs R5 DX12 headers or sources (side.h); empty on a tree without them. Gate by claude-sonnet-5-6.
#include "side.h"
#if R5T_DX12

#include "mini_test.h"

#include "../ogsr_engine/Include/level_ssr.h"

// At each tested divisor, the trace scissor extends at least one bilinear tap beyond each scaled scope edge.
TEST(LevelSsr, TraceScissorCoversWhatTheCombineReads) {
    const level_ssr::Rect scope{801, 303, 1761, 1141};
    for (const float div : {1.f, 1.5f, 2.f}) {
        const auto r = level_ssr::traceScissor(scope, div, 2560, 1440);
        // The combine reads pixel / div with a bilinear tap: one texel more on each side.
        CHECK(static_cast<float>(r.left) <= static_cast<float>(scope.left) / div - 1.f);
        CHECK(static_cast<float>(r.top) <= static_cast<float>(scope.top) / div - 1.f);
        CHECK(static_cast<float>(r.right) >= static_cast<float>(scope.right) / div + 1.f);
        CHECK(static_cast<float>(r.bottom) >= static_cast<float>(scope.bottom) / div + 1.f);
    }
}

// Check exact expanded and clamped trace rectangles at the tested divisors.
TEST(LevelSsr, TraceScissorExactRectangles) {
    // Pair a source scope and divisor with the exact expected trace rectangle.
    struct Case { level_ssr::Rect in; float div; level_ssr::Rect out; };
    const level_ssr::Rect full{0, 0, 2560, 1440}, scope{801, 303, 1761, 1141};
    const Case cases[] = {
        {full, 0.f, {0, 0, 2560, 1440}},
        {full, 1.f, {0, 0, 2560, 1440}},
        {full, 2.f, {0, 0, 1284, 724}},
        {scope, 0.f, {797, 299, 1765, 1145}},
        {scope, 1.f, {797, 299, 1765, 1145}},
        {scope, 2.f, {396, 147, 885, 575}},
    };
    for (const Case& c : cases) {
        const auto r = level_ssr::traceScissor(c.in, c.div, 2560, 1440);
        CHECK_EQ(r.left, c.out.left);
        CHECK_EQ(r.top, c.out.top);
        CHECK_EQ(r.right, c.out.right);
        CHECK_EQ(r.bottom, c.out.bottom);
    }
}
#endif
