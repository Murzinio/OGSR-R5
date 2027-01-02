#pragma once
// N9 T0: the main thread's count behind the frame latency wait. DXGI gives a present-queue slot back for a
// presented frame only, so the main thread takes one slot for each frame it hands over and no more: a frame
// that waited and never got to Present must not take a second one. Std only (unit tested).
// Author: Claude Sonnet 5.6 (claude-sonnet-5-6), 2 January 2027.

#include <cstdint>

namespace r5_wait
{
// How one bounded wait for a slot ended.
enum class SlotWait { signalled, timeout, failed };

class FrameSlots
{
public:
    // True when the next frame has no slot yet: the caller waits for one now.
    bool take() noexcept
    {
        if (waitedFor_ == handed_ + 1)
            return false;
        waitedFor_ = handed_ + 1;
        confirmed_ = false;
        return true;
    }
    // The wait for the taken slot signalled: the slot is really held.
    void confirm() noexcept { confirmed_ = true; }
    // Threaded mode starts. The serial path goes on whatever its wait returned, so a hold that no wait
    // confirmed is dropped and the next frame waits for its slot.
    void dropUnconfirmed() noexcept
    {
        if (held() && !confirmed_)
            missed();
    }
    // The wait for the slot ran out without taking it: the next call waits again.
    void missed() noexcept { waitedFor_ = handed_; }
    // The next hand-over has its slot (a take() that was not followed by missed()).
    bool held() const noexcept { return waitedFor_ == handed_ + 1; }
    // The frame went to Present, or to whatever presents it. A failed Present counts too.
    void handedOver() noexcept { ++handed_; }
    // A new swap chain has a new wait object and no slot taken. A resize keeps both.
    void newSwapchain() noexcept { handed_ = waitedFor_ = 0; }

private:
    std::uint64_t handed_{};
    std::uint64_t waitedFor_{}; // the frame the newest slot was taken for, 1-based
    bool confirmed_{};          // its wait signalled
};

inline constexpr const char* kNoSlot = "no present-queue slot came free";
inline constexpr const char* kWaitFailed = "the frame latency wait failed";

// A hidden (minimised or occluded) window may stop giving slots back. That is no fault: when the waits
// run out there, the frame is not drawn.
inline bool skipsFrame(const char* why, bool hidden) noexcept { return hidden && why == kNoSlot; }

// With a render thread no frame is handed over without a slot (N9 T2). `wait` is one bounded wait that
// keeps handling sent messages; `check` runs after each one that ran out or failed and names a reason to
// give up (a removed device), or returns null. It completes a finished frame first, so that frame's own
// failure is reported before the wait's. Null: the slot is held. Otherwise why there is none.
template <class Wait, class Check>
const char* acquire(FrameSlots& slots, Wait&& wait, Check&& check, int attempts)
{
    if (slots.held())
        return nullptr;
    slots.take();
    for (int i = 0; i < attempts; ++i)
    {
        const SlotWait woke = wait();
        if (woke == SlotWait::signalled)
        {
            slots.confirm();
            return nullptr;
        }
        const char* why = check();
        if (!why && woke == SlotWait::failed)
            why = kWaitFailed;
        if (why)
        {
            slots.missed();
            return why;
        }
    }
    slots.missed();
    return kNoSlot;
}

// The hand-over itself: `post` runs only with the slot held.
template <class Wait, class Check, class Post>
const char* handOver(FrameSlots& slots, Wait&& wait, Check&& check, int attempts, Post&& post)
{
    if (const char* const why = acquire(slots, wait, check, attempts))
        return why;
    slots.handedOver();
    post();
    return nullptr;
}
} // namespace r5_wait
