#pragma once
// N9 T2: how many pipelines of one pass were built and the mip bias of the newest. The recorder writes
// (on the render thread with -r5_render_thread=on), the main thread reads while a frame is out. One atomic
// word, so a reader never gets the count of one build with the bias of another. Std only (unit tested).
// Author: Claude Sonnet 5.6 (claude-sonnet-5-6), 2 January 2027.

#include <atomic>
#include <cstdint>
#include <cstring>

namespace r5_sampler
{
struct Build
{
    unsigned count = 0;
    float bias = 0.f;
};

class Built
{
public:
    // One writer at a time: the recorder.
    void note(float bias) noexcept
    {
        note(bias, []() noexcept {});
    }
    // `publishing` runs with the new pair made and not yet published: the unit test pauses there.
    template <class Publishing> void note(float bias, Publishing&& publishing) noexcept
    {
        std::uint32_t bits;
        std::memcpy(&bits, &bias, sizeof bits);
        const std::uint64_t count = (word_.load(std::memory_order_relaxed) >> 32) + 1;
        publishing();
        word_.store(count << 32 | bits, std::memory_order_release);
    }
    Build read() const noexcept
    {
        const std::uint64_t word = word_.load(std::memory_order_acquire);
        const auto bits = static_cast<std::uint32_t>(word);
        Build build{static_cast<unsigned>(word >> 32), 0.f};
        std::memcpy(&build.bias, &bits, sizeof bits);
        return build;
    }

private:
    std::atomic<std::uint64_t> word_{0};
};
} // namespace r5_sampler
