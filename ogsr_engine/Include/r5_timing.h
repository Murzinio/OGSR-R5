#pragma once
// Records first-use work and reports gaps over 0.1 seconds between presents.
// With -r5_gpu_timers it also keeps one CSV row per frame (docs/dx12/GPU_TIMERS.md).
// It measures only; no caller's behaviour depends on it.

#include "r5_frame_csv.h"

#include <optional>

#ifdef TRACY_ENABLE
#include <tracy/TracyC.h>
#endif

namespace r5_timing
{
// Main thread, start of each engine frame.
void frame(unsigned deviceFrame) noexcept;

// Every span and CSV value of this thread belongs to `deviceFrame` for the scope: what records and
// presents a handed-over frame, which may run while the main thread is on a later one (N9 T1).
class FrameScope
{
public:
    explicit FrameScope(unsigned deviceFrame) noexcept;
    ~FrameScope();
    FrameScope(const FrameScope&) = delete;
    FrameScope& operator=(const FrameScope&) = delete;

private:
    long long previous_;
};
// Main thread, after each swapchain present. level: a level is loaded; precache: its warm-up frames
// left. Play starts at the first present with a level and no warm-up, and ends with the level.
void presented(unsigned deviceFrame, bool level, unsigned precache) noexcept;
// Marks the frame that dismissed the loading screen. The freeze limits count from the
// present that ends it.
void loadingScreenStopped(unsigned deviceFrame) noexcept;
// Read on slow frames only: video memory in use and its budget, in bytes.
using VideoMemory = bool (*)(unsigned long long& used, unsigned long long& budget);
// Installs the callback used to sample adapter usage and budget on slow frames.
void setVideoMemory(VideoMemory read) noexcept;
// log.cpp: ticks() before taking the log lock, logWritten() after the flush. Writes no log line.
long long ticks() noexcept;
// Accumulates the time from the supplied pre-lock tick to the completed log flush.
void logWritten(long long start) noexcept;

enum class Kind
{
    Cause, // work that can be named as the cause of a slow frame
    Phase  // where in the frame the time went; never a cause by itself
};

// Inclusive time of one scope. Scopes of 5 ms or more are logged on their own line.
// In the Tracy build, with native R5 DX12 selected, a connected profiler also gets each span as a CPU
// zone of the same name, so spans of one thread have to end in the reverse order of their start.
class Span
{
public:
    // Starts an inclusive timer and captures the category and detail for its eventual receipt.
    Span(const char* category, const char* detail = nullptr, Kind kind = Kind::Cause) noexcept;
    // Finishes a still-open span once when its scope exits.
    ~Span();
    Span(const Span&) = delete;
    Span& operator=(const Span&) = delete;
    double stop() noexcept; // ms; later calls and the destructor do nothing
private:
    const char* category_;
    char detail_[160];
    long long start_;
    Kind kind_;
    bool open_;
#ifdef TRACY_ENABLE
    TracyCZoneCtx zone_{};
#endif
};

// Consecutive phases of one function: next() ends the running one and starts the named one.
class Steps
{
public:
    // Starts the first named timing interval for a sequence of engine operations.
    explicit Steps(const char* first) noexcept { next(first); }
    // Ends the previous interval before opening the next one.
    void next(const char* category) noexcept
    {
        span_.reset();
        span_.emplace(category, nullptr, Kind::Phase);
    }

private:
    std::optional<Span> span_;
};

// State of the run for the compile and pipeline lines.
struct State
{
    unsigned frame;
    unsigned thread;
    int main;  // 1 on the thread that calls frame()
    int play;  // 0 not in play, 1 first 5 s of play, 2 later
};
// Samples the current frame, thread and play markers for a diagnostic row.
State state() noexcept;
// One shader request: found in the built-in file, or compiled.
void countShader(bool found) noexcept;
// One engine log line, written as it is.
void log(const char* text) noexcept;
// QueryPerformanceCounter ms from a ticks() value to now.
double elapsedMs(long long start) noexcept;

// -r5_gpu_timers (with -r5_diag): the frame CSV. Off, the calls below do nothing.
bool csvOn() noexcept;
// Unit tests only: csvOn() reads the switch again.
void csvReread() noexcept;
// Adds to a count or a CPU part of the calling thread's frame (FrameScope, else the running one).
// view: 0 main, 1 scope.
void csvCount(unsigned view, r5_csv::Count item, unsigned long long value) noexcept;
void csvCpu(unsigned view, r5_csv::Cpu part, double ms) noexcept;
// The calling thread's frame number, and a count for a kept frame of that number: for values that arrive
// frames later.
unsigned csvFrame() noexcept;
void csvCountAt(unsigned frame, unsigned view, r5_csv::Count item, unsigned long long value) noexcept;
// The main thread has just read the input of the running frame (input_to_present_ms).
void csvInput() noexcept;
// After a present. kept: a level is loaded and the present succeeded; otherwise the frame's values
// are dropped. timeGlobal: the engine clock of the frame in ms. presented: ticks() taken right after
// Present returned, which stamps the row; 0 takes the time of this call.
void csvPresent(unsigned deviceFrame, bool kept, unsigned timeGlobal, long long presented) noexcept;
// The Tracy build turns spans into CPU zones only while native R5 DX12 is selected, so R4's and
// Vulkan's captures stay as they were.
void setCpuZones(bool on) noexcept;
// GPU values of an earlier frame.
void csvGpu(const r5_gpu::Result& result) noexcept;
// After a level is unloaded and the GPU is idle: writes the rows to $logs$ and forgets them.
void csvLevelClosed() noexcept;

// A phase span that runs only with the CSV, so a run without it reads no clock.
class CsvPhase
{
public:
    explicit CsvPhase(const char* category) noexcept
    {
        if (csvOn())
            span_.emplace(category, nullptr, Kind::Phase);
    }

private:
    std::optional<Span> span_;
};

// One part of a frame, timed only with the CSV: a Phase span of its name, added to its column.
class Part
{
public:
    Part(r5_csv::Cpu part, unsigned view) noexcept : part_(part), view_(view)
    {
        if (csvOn())
            span_.emplace(r5_csv::name(part), nullptr, Kind::Phase);
    }
    ~Part() { stop(); }
    Part(const Part&) = delete;
    Part& operator=(const Part&) = delete;
    // Starts timing again after stop(); the pieces add up in the column.
    void resume() noexcept
    {
        if (!span_ && csvOn())
            span_.emplace(r5_csv::name(part_), nullptr, Kind::Phase);
    }
    // Ends the part before the scope does.
    void stop() noexcept
    {
        if (!span_)
            return;
        csvCpu(view_, part_, span_->stop());
        span_.reset();
    }

private:
    std::optional<Span> span_;
    r5_csv::Cpu part_;
    unsigned view_;
};
} // namespace r5_timing
