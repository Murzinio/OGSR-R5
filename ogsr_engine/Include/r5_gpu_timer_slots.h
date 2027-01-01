#pragma once
// The part of the GPU pass timers that needs no GPU: which query each timestamp goes to, which frame
// a slot's values belong to, and how the ticks become milliseconds per pass and view.
//
// A frame is one ordered row of timestamps. The interval from one timestamp to the next belongs to
// the pass that was named at the first of them, so the passes of a frame (with `rest`) add up to the
// frame time, and passes that overlap on the GPU are not counted twice. A nested scope takes its time
// out of the enclosing one.
//
// Author: Claude Sonnet 5.6 (claude-sonnet-5-6, Claude Code), 1 January 2027.

#include "r5_gpu_passes.h"

#include <array>
#include <cstdint>

namespace r5_gpu
{
// One block per native frame slot.
inline constexpr unsigned kSlots = 3;
// Timestamps per frame; the last one is kept for the end of the frame.
inline constexpr unsigned kQueriesPerSlot = 512;
inline constexpr unsigned kQueryCount = kSlots * kQueriesPerSlot;

enum class State : std::uint8_t
{
    none, // no GPU values for this frame
    ok,
    overflow, // more timestamps than the slot holds: only the frame time is given
    bad // timestamps out of order or no frequency
};

inline constexpr const char* name(State state)
{
    return state == State::ok ? "ok" : state == State::overflow ? "overflow" : state == State::bad ? "bad" : "none";
}

// Milliseconds per view and pass of one frame.
struct Result
{
    std::uint32_t frame{};
    State state{State::none};
    float frameMs{};
    float ms[kViews][kPassCount]{};
    bool viewUsed[kViews]{};
};

// Records the order of one frame's timestamps. Queries are numbered within the whole heap.
class Slot
{
public:
    // Starts a new recording. Anything not published is forgotten.
    void open(unsigned index) noexcept
    {
        base_ = index * kQueriesPerSlot;
        used_ = 0;
        depth_ = 0;
        pending_ = false;
        open_ = true;
        overflowed_ = false;
        view_ = 0;
        frame_ = 0;
        current_ = {Pass::rest, 0};
    }
    void setFrame(std::uint32_t frame) noexcept { frame_ = frame; }
    void setView(unsigned view) noexcept { view_ = view < kViews ? view : 0; }

    // The first timestamp of the frame. Returns the query, or -1.
    int start() noexcept { return open_ && used_ == 0 ? write({Pass::rest, 0}) : -1; }
    // Enters a pass inside the current one. Returns the query to write, or -1 when there is none.
    int push(Pass pass) noexcept
    {
        if (!open_ || used_ == 0 || depth_ >= kDepth)
            return -1;
        stack_[depth_++] = current_;
        return write({pass, view_});
    }
    // Leaves the current pass.
    int pop() noexcept
    {
        if (!open_ || used_ == 0 || depth_ == 0)
            return -1;
        return write(stack_[--depth_]);
    }
    // The last timestamp of the frame.
    int finish() noexcept
    {
        if (!open_ || used_ == 0)
            return -1;
        open_ = false;
        marks_[used_] = {Pass::rest, 0};
        return static_cast<int>(base_ + used_++);
    }

    // The frame was submitted and its values may be read after its fence.
    void publish() noexcept { pending_ = !open_ && used_ >= 2; }
    // The frame never ran.
    void abandon() noexcept
    {
        open_ = false;
        pending_ = false;
        used_ = 0;
    }

    bool pending() const noexcept { return pending_; }
    bool recording() const noexcept { return open_; }
    bool overflowed() const noexcept { return overflowed_; }
    std::uint32_t frame() const noexcept { return frame_; }
    unsigned base() const noexcept { return base_; }
    unsigned used() const noexcept { return used_; }

    // Turns the retired values into a result; `ticks` is the slot's block of `used()` values.
    // The slot is then empty, so the same values are never read twice.
    bool collect(const std::uint64_t* ticks, std::uint64_t frequency, Result& out) noexcept
    {
        if (!pending_)
            return false;
        pending_ = false;
        out = {};
        out.frame = frame_;
        bool ordered = frequency != 0;
        for (unsigned i = 1; i < used_ && ordered; ++i)
            ordered = ticks[i] >= ticks[i - 1];
        if (!ordered)
        {
            out.state = State::bad;
            return true;
        }
        const double scale = 1000.0 / static_cast<double>(frequency);
        out.frameMs = static_cast<float>(static_cast<double>(ticks[used_ - 1] - ticks[0]) * scale);
        if (overflowed_)
        {
            out.state = State::overflow;
            return true;
        }
        double sum[kViews][kPassCount]{};
        for (unsigned i = 0; i + 1 < used_; ++i)
        {
            const Mark mark = marks_[i];
            sum[mark.view][static_cast<std::size_t>(mark.pass)] +=
                static_cast<double>(ticks[i + 1] - ticks[i]) * scale;
            out.viewUsed[mark.view] = true;
        }
        for (unsigned v = 0; v < kViews; ++v)
            for (std::size_t p = 0; p < kPassCount; ++p)
                out.ms[v][p] = static_cast<float>(sum[v][p]);
        out.state = State::ok;
        return true;
    }

private:
    struct Mark
    {
        Pass pass;
        unsigned view;
    };
    static constexpr unsigned kDepth = 16;

    // A full slot keeps one query free for finish().
    int write(Mark next) noexcept
    {
        current_ = next;
        if (used_ + 1 >= kQueriesPerSlot)
        {
            overflowed_ = true;
            return -1;
        }
        marks_[used_] = next;
        return static_cast<int>(base_ + used_++);
    }

    std::array<Mark, kQueriesPerSlot> marks_{};
    std::array<Mark, kDepth> stack_{};
    Mark current_{Pass::rest, 0};
    unsigned base_ = 0, used_ = 0, depth_ = 0, view_ = 0;
    std::uint32_t frame_ = 0;
    bool open_ = false, pending_ = false, overflowed_ = false;
};
} // namespace r5_gpu
