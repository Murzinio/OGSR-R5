#pragma once
// N9 T0: the main thread's count behind the frame latency wait. DXGI gives a present-queue slot back for a
// presented frame only, so the main thread takes one slot for each frame it hands over and no more: a frame
// that waited and never got to Present must not take a second one. Std only (unit tested).
// Author: Claude Sonnet 5.6 (claude-sonnet-5-6), 2 January 2027.

#include <cstdint>

namespace r5_wait
{
class FrameSlots
{
public:
    // True when the next frame has no slot yet: the caller waits for one now.
    bool take() noexcept
    {
        if (waitedFor_ == handed_ + 1)
            return false;
        waitedFor_ = handed_ + 1;
        return true;
    }
    // The wait for the slot ran out without taking it: the next call waits again.
    void missed() noexcept { waitedFor_ = handed_; }
    // The frame went to Present, or to whatever presents it. A failed Present counts too.
    void handedOver() noexcept { ++handed_; }
    // A new swap chain has a new wait object and no slot taken. A resize keeps both.
    void newSwapchain() noexcept { handed_ = waitedFor_ = 0; }

private:
    std::uint64_t handed_{};
    std::uint64_t waitedFor_{}; // the frame the newest slot was taken for, 1-based
};
} // namespace r5_wait
