// N9 T0: the frame packet and the two sides of the hand-over. Queuing (static, main thread) checks and
// keeps; the recorder takes the packet over. No device is needed for either.
// Needs R5 DX12 headers or sources (side.h); empty on a tree without them.
// Author: claude-sonnet-5-6.
#include "side.h"
#if R5T_DX12
#include "mini_test.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
// The renderer's headers are written for the engine's warning level, not for the tests' /W4.
#pragma warning(push)
#pragma warning(disable : 4244 4324 4389 4456)
#include "../ogsr_engine/Layers/xrRenderDX10/r5_native_live.h"
#pragma warning(pop)

#include <cstdlib>
#include <memory>
#include <new>
#include <utility>

// The recorder times its queue checks; the engine's timers (xrCore) aren't part of the tests, which run
// with the frame CSV off.
namespace r5_timing
{
Span::Span(const char*, const char*, Kind) noexcept {}
Span::~Span() {}
double Span::stop() noexcept { return 0.0; }
bool csvOn() noexcept { return false; }
void csvCpu(unsigned, r5_csv::Cpu, double) noexcept {}
} // namespace r5_timing

// Counts this thread's heap allocations while a pointer is set. A replaced operator new is the whole test
// program's; with no pointer set it only calls malloc.
namespace
{
thread_local std::size_t* gAllocations = nullptr;
}
void* operator new(std::size_t size)
{
    if (gAllocations)
        ++*gAllocations;
    if (void* memory = std::malloc(size ? size : 1))
        return memory;
    throw std::bad_alloc();
}
void operator delete(void* memory) noexcept { std::free(memory); }
void operator delete(void* memory, std::size_t) noexcept { std::free(memory); }

namespace
{
using r5::native::LevelLive;

// The smallest view the queue accepts: a legacy view with every stream inactive.
level_view::View smallView(std::uint32_t frame, bool pip)
{
    level_view::View view{};
    view.frame = frame;
    view.play = 7;
    view.pip = pip;
    view.width = 64;
    view.height = 32;
    view.viewProjection[0] = view.viewProjection[5] = view.viewProjection[10] = view.viewProjection[15] = 1.f;
    return view;
}

HRESULT queue(LevelLive::Intake& intake, const level_view::View& view)
{
    return LevelLive::enqueue(intake, level_checked::Proof::unproven(view));
}

// A queued view is the packet's own: what happens to the source afterwards does not reach it, and moving
// the packet on leaves the queue empty for the next frame.
TEST(R5FramePacket, KeepsItsContentAfterTheSourceChanges)
{
    LevelLive::Intake intake;
    level_view::View source = smallView(100, false);
    CHECK_EQ(queue(intake, source), S_OK);
    source.frame = 101;
    source.width = 128;
    intake.packet.textureTimeMs = 40;

    r5::FramePacket packet = std::exchange(intake.packet, {});
    CHECK_EQ(packet.views.size(), 1u);
    CHECK_EQ(packet.views.front().frame, 100u);
    CHECK_EQ(packet.views.front().width, 64u);
    CHECK_EQ(*packet.textureTimeMs, 40u);
    CHECK(intake.packet.views.empty() && !intake.packet.textureTimeMs);
    CHECK_EQ(queue(intake, source), S_OK);
    CHECK_EQ(packet.views.size(), 1u);
}

// The queue accepts a main view, or a scope view and then its main view.
TEST(R5FramePacket, TakesAScopeViewAndThenItsMainView)
{
    LevelLive::Intake intake;
    CHECK_EQ(queue(intake, smallView(5, true)), S_OK);
    CHECK(!intake.hasMain());
    CHECK_EQ(queue(intake, smallView(5, false)), S_OK);
    CHECK(intake.hasMain());
    CHECK_EQ(intake.packet.views.size(), 2u);
    CHECK_EQ(intake.packet.failed, 0);
}

// The same refusals as before the split; each stops the queue and travels to the recorder.
TEST(R5FramePacket, RefusesWhatTheQueueRefusedBefore)
{
    const auto refused = [](const char* guard, const level_view::View* first, const level_view::View& second) {
        LevelLive::Intake intake;
        if (first)
            CHECK_EQ(queue(intake, *first), S_OK);
        CHECK_EQ(queue(intake, second), E_INVALIDARG);
        CHECK(std::strcmp(intake.rejectGuard, guard) == 0);
        CHECK_EQ(intake.broken, E_INVALIDARG);
        CHECK_EQ(intake.packet.failed, static_cast<long>(E_INVALIDARG));
        // Latched: a good view afterwards is refused with the same result.
        CHECK_EQ(queue(intake, smallView(9, false)), E_INVALIDARG);
    };
    level_view::View empty = smallView(5, false);
    empty.width = 0;
    refused("validate_view", nullptr, empty);
    const level_view::View main = smallView(5, false);
    refused("pair_mismatch", &main, smallView(5, false));
    const level_view::View scope = smallView(5, true);
    refused("pair_mismatch", &scope, smallView(6, false));

    LevelLive::Intake full;
    CHECK_EQ(queue(full, smallView(5, true)), S_OK);
    CHECK_EQ(queue(full, smallView(5, false)), S_OK);
    CHECK_EQ(queue(full, smallView(5, false)), E_INVALIDARG);
    CHECK(std::strcmp(full.rejectGuard, "enqueue_state") == 0);

    // The recorder's own failure, as its last result reported it.
    LevelLive::Intake broken;
    broken.broken = E_ABORT;
    CHECK_EQ(queue(broken, smallView(5, false)), E_ABORT);
    CHECK(broken.packet.views.empty());
}

// A scope view whose main view never came is dropped; a complete frame is kept.
TEST(R5FramePacket, DropsAnOrphanScopeViewFromThePacket)
{
    LevelLive::Intake intake;
    CHECK_EQ(queue(intake, smallView(5, true)), S_OK);
    LevelLive::discardOrphanViews(intake);
    CHECK(intake.packet.views.empty());
    CHECK_EQ(queue(intake, smallView(6, false)), S_OK);
    LevelLive::discardOrphanViews(intake);
    CHECK_EQ(intake.packet.views.size(), 1u);
}

// The recorder takes the views and the refusal over; the packet is left empty.
TEST(R5FramePacket, TheRecorderTakesThePacketOver)
{
    LevelLive::Intake intake;
    CHECK_EQ(queue(intake, smallView(5, false)), S_OK);
    const auto recorder = std::make_unique<LevelLive>();
    CHECK(!recorder->hasMain());
    r5::FramePacket packet = std::exchange(intake.packet, {});
    recorder->adopt(packet);
    CHECK(packet.views.empty());
    CHECK(recorder->hasMain());
    CHECK_EQ(recorder->presentStatus(), S_OK);

    r5::FramePacket failed;
    failed.failed = E_INVALIDARG;
    recorder->adopt(failed);
    CHECK_EQ(recorder->presentStatus(), E_INVALIDARG);
    CHECK_EQ(recorder->brokenHr(), E_INVALIDARG);

    // A scope view alone still fails the present, as a queued one did.
    const auto alone = std::make_unique<LevelLive>();
    LevelLive::Intake scopeOnly;
    CHECK_EQ(queue(scopeOnly, smallView(5, true)), S_OK);
    alone->adopt(scopeOnly.packet);
    CHECK(FAILED(alone->presentStatus()));
}
// The queue storage goes round between the intake, the packet and the recorder's two queues, as in the
// device bridge: after warm-up a hand-over allocates nothing. The run without the return shows the count
// sees it.
TEST(R5FramePacket, AHandOverAllocatesNoQueueStorageAfterWarmUp)
{
    const level_checked::Sealed scope = level_checked::Proof{}.seal(std::make_shared<const level_view::View>(smallView(5, true)));
    const level_checked::Sealed main = level_checked::Proof{}.seal(std::make_shared<const level_view::View>(smallView(5, false)));
    for (const bool returned : {true, false})
    {
        level_checked::ViewQueue intake, pending, active;
        std::size_t allocations = 0;
        for (int frame = 0; frame < 72; ++frame)
        {
            if (frame == 8)
                gAllocations = &allocations;
            if (frame & 1)
                intake.push_back(scope);
            intake.push_back(main);
            level_checked::ViewQueue packet = std::exchange(intake, {});
            pending.take(packet);
            active.swap(pending);
            active.clear();
            if (returned)
                intake.recycle(packet);
        }
        gAllocations = nullptr;
        if (returned)
            CHECK_EQ(allocations, 0u);
        else
            CHECK(allocations >= 64u);
    }
}
} // namespace
#endif
