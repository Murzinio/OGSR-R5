#pragma once
// N9 T0: who may use the R5 device outside present(). Every call from the main thread that reads or
// changes the recorder, its resources or the queue asks idle() first, with its reason. Today there is
// one thread, so no present is ever running there: the call only counts. With a render thread it becomes
// the join. Calls that only fill the frame packet or read the last present's result don't ask. The one
// reason asked every frame is hand_over: one present at a time. Std only (unit tested).
// Author: Claude Sonnet 5.6 (claude-sonnet-5-6), 2 January 2027.

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <string>

// The reasons. A name here is also its name in the report row.
#define R5_IDLE_REASONS(X) \
    X(level_load) \
    X(pipelines) \
    X(sight_shader) \
    X(level_unload) \
    X(quickload) \
    X(capture) \
    X(drain) \
    X(device_reset) \
    X(shutdown) \
    X(timers) \
    X(surface) \
    X(diagnostic_view) \
    X(counters) \
    X(hand_over)

namespace r5_idle
{
#define R5_IDLE_ID(id) id,
#define R5_IDLE_NAME(id) #id,
enum class Reason : unsigned { R5_IDLE_REASONS(R5_IDLE_ID) count };
inline constexpr const char* kNames[] = {R5_IDLE_REASONS(R5_IDLE_NAME)};
#undef R5_IDLE_ID
#undef R5_IDLE_NAME

class Owner
{
public:
    // Marks a present as running for the scope: the device is the recorder's until it ends.
    class Present
    {
    public:
        explicit Present(Owner& owner) noexcept : owner_(owner) { owner_.running_.fetch_add(1); }
        ~Present() { owner_.running_.fetch_sub(1); }
        Present(const Present&) = delete;
        Present& operator=(const Present&) = delete;

    private:
        Owner& owner_;
    };

    // Counts the call. False when a present is running, which no caller may see.
    bool idle(Reason reason) noexcept
    {
        calls_[static_cast<unsigned>(reason)].fetch_add(1, std::memory_order_relaxed);
        if (running_.load() == 0)
            return true;
        busy_.fetch_add(1, std::memory_order_relaxed);
        return false;
    }

    std::uint64_t calls(Reason reason) const noexcept
    {
        return calls_[static_cast<unsigned>(reason)].load(std::memory_order_relaxed);
    }
    // Calls that came while a present was running.
    std::uint64_t busy() const noexcept { return busy_.load(std::memory_order_relaxed); }

    // One row: "busy=0 level_load=12 ..." with every reason.
    std::string report() const
    {
        std::string row = "busy=" + std::to_string(busy());
        for (std::size_t i = 0; i < static_cast<std::size_t>(Reason::count); ++i)
            row += std::string(" ") + kNames[i] + "=" + std::to_string(calls(static_cast<Reason>(i)));
        return row;
    }

private:
    std::atomic<int> running_{0};
    std::atomic<std::uint64_t> busy_{0};
    std::atomic<std::uint64_t> calls_[static_cast<std::size_t>(Reason::count)]{};
};
} // namespace r5_idle
