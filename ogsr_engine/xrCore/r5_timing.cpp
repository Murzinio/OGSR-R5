// Implements the opt-in timings and present accounting declared in Include/r5_timing.h.
#include "stdafx.h" // empty in the unit tests, which compile this file (tests/test_r5_timing_frames.cpp)

#include "../Include/r5_timing.h"
#include "../Include/r5_diag_gate.h"

#include <psapi.h>

#include <atomic>
#include <memory>
#include <mutex>

namespace r5_timing
{
namespace
{
constexpr double kSlowMs = 100.0;
constexpr double kLineMs = 5.0;
constexpr unsigned kTotalEvery = 600; // presents between two total lines
constexpr double kStartMs = 5000.0; // Slow-present counting starts 5 seconds after the first in-play present.

// Accumulates span durations in milliseconds for a category and execution context.
struct Total
{
    const char* category;
    Kind kind;
    bool main;
    double ms;
    unsigned count;
};

std::mutex lock;
Total totals[96];
unsigned totalCount = 0;
double assignedMs = 0.0; // outermost cause scopes on the main thread
long long lastPresent = 0;
long long firstPlay = 0;
std::atomic<unsigned> currentFrame{0};
std::atomic<unsigned> mainThread{0};
std::atomic<int> playState{0};
[[maybe_unused]] std::atomic<bool> cpuZones{false};
std::atomic<int> csvSwitch{-1}; // -r5_gpu_timers: -1 not read yet
std::atomic<unsigned> shaderHits{0};
std::atomic<unsigned> shaderMisses{0};
std::atomic<unsigned> shaderMissesInPlay{0};
unsigned presents = 0;
unsigned slowPresents = 0;
thread_local int causeDepth = 0;
// The frame of this thread's spans and values while a FrameScope is open, else -1.
thread_local long long threadFrame = -1;

unsigned frameOfThread() noexcept
{
    return threadFrame < 0 ? currentFrame.load(std::memory_order_relaxed) : static_cast<unsigned>(threadFrame);
}
std::atomic<VideoMemory> videoMemory{nullptr};

// Snapshot of thread and process time, I/O and memory counters at a present.
struct Counters
{
    unsigned long long threadUser, threadKernel, process, idle, total; // 100 ns
    unsigned long long writes, writtenBytes;
    unsigned long faults;
};
Counters lastCounters{};

// The CSV rows have their own lock: it is never held while a line is logged.
// The table is made at the first use, so a run without the switch reserves nothing.
std::mutex csvLock;
std::unique_ptr<r5_csv::Table> csv;
bool csvAnnounced = false;
bool csvFullLogged = false;
unsigned csvFiles = 0;

// Call with csvLock held.
r5_csv::Table& csvTable()
{
    if (!csv)
        csv = std::make_unique<r5_csv::Table>();
    return *csv;
}

// Combines the two halves of a Windows time count in 100 ns units.
unsigned long long value(const FILETIME& time) noexcept
{
    return (static_cast<unsigned long long>(time.dwHighDateTime) << 32) | time.dwLowDateTime;
}

// Samples the OS counters used to explain slow gaps between presents.
Counters counters() noexcept
{
    Counters out{};
    FILETIME created, ended, kernel, user, idle;
    if (GetThreadTimes(GetCurrentThread(), &created, &ended, &kernel, &user))
    {
        out.threadUser = value(user);
        out.threadKernel = value(kernel);
    }
    if (GetProcessTimes(GetCurrentProcess(), &created, &ended, &kernel, &user))
        out.process = value(user) + value(kernel);
    if (GetSystemTimes(&idle, &kernel, &user)) // kernel includes idle
    {
        out.idle = value(idle);
        out.total = value(user) + value(kernel);
    }
    IO_COUNTERS io{};
    if (GetProcessIoCounters(GetCurrentProcess(), &io))
    {
        out.writes = io.WriteOperationCount;
        out.writtenBytes = io.WriteTransferCount;
    }
    PROCESS_MEMORY_COUNTERS memory{sizeof(memory)};
    if (K32GetProcessMemoryInfo(GetCurrentProcess(), &memory, sizeof(memory)))
        out.faults = memory.PageFaultCount;
    return out;
}

// Reads the performance-counter tick used by timing spans.
long long now() noexcept
{
    LARGE_INTEGER value;
    QueryPerformanceCounter(&value);
    return value.QuadPart;
}

// Converts a performance-counter interval to milliseconds.
double msSince(long long start, long long end) noexcept
{
    static const double scale = [] {
        LARGE_INTEGER frequency;
        QueryPerformanceFrequency(&frequency);
        return 1000.0 / static_cast<double>(frequency.QuadPart);
    }();
    return static_cast<double>(end - start) * scale;
}

// Adds one duration to its category total under the shared lock.
void add(const char* category, Kind kind, bool main, double ms) noexcept
{
    for (unsigned i = 0; i < totalCount; ++i)
    {
        Total& total = totals[i];
        if (total.kind == kind && total.main == main && std::strcmp(total.category, category) == 0)
        {
            total.ms += ms;
            ++total.count;
            return;
        }
    }
    if (totalCount < std::size(totals))
        totals[totalCount++] = {category, kind, main, ms, 1};
}
} // namespace

void frame(unsigned deviceFrame) noexcept
{
    currentFrame.store(deviceFrame, std::memory_order_relaxed);
    mainThread.store(GetCurrentThreadId(), std::memory_order_relaxed);
}

FrameScope::FrameScope(unsigned deviceFrame) noexcept : previous_(threadFrame) { threadFrame = deviceFrame; }

FrameScope::~FrameScope() { threadFrame = previous_; }

State state() noexcept
{
    const unsigned thread = GetCurrentThreadId();
    return {frameOfThread(), thread,
        thread == mainThread.load(std::memory_order_relaxed) ? 1 : 0, playState.load(std::memory_order_relaxed)};
}

void log(const char* text) noexcept { Msg("%s", text); }

void loadingScreenStopped(unsigned deviceFrame) noexcept { Msg("R5FRAME loading_screen=0 present=%u", deviceFrame); }

void setCpuZones(bool on) noexcept { cpuZones.store(on, std::memory_order_relaxed); }

void setVideoMemory(VideoMemory read) noexcept { videoMemory.store(read, std::memory_order_relaxed); }

long long ticks() noexcept { return now(); }

double elapsedMs(long long start) noexcept { return msSince(start, now()); }

bool csvOn() noexcept
{
    int on = csvSwitch.load(std::memory_order_relaxed);
    if (on < 0)
    {
        on = r5_diag_gate::has(r5_diag_gate::kGpuTimers) ? 1 : 0;
        csvSwitch.store(on, std::memory_order_relaxed);
    }
    return on != 0;
}

void csvReread() noexcept { csvSwitch.store(-1, std::memory_order_relaxed); }

void csvCount(unsigned view, r5_csv::Count item, unsigned long long value) noexcept
{
    if (!csvOn())
        return;
    std::scoped_lock guard(csvLock);
    csvTable().count(frameOfThread(), view, item, value);
}

unsigned csvFrame() noexcept { return frameOfThread(); }

void csvCountAt(unsigned frame, unsigned view, r5_csv::Count item, unsigned long long value) noexcept
{
    if (!csvOn())
        return;
    std::scoped_lock guard(csvLock);
    csvTable().count(frame, view, item, value);
}

void csvCpu(unsigned view, r5_csv::Cpu part, double ms) noexcept
{
    if (!csvOn())
        return;
    std::scoped_lock guard(csvLock);
    csvTable().cpu(frameOfThread(), view, part, ms);
}

void csvGpu(const r5_gpu::Result& result) noexcept
{
    if (!csvOn())
        return;
    std::scoped_lock guard(csvLock);
    csvTable().gpu(result);
}

void csvLevelClosed() noexcept
{
    if (!csvOn())
        return;
    SYSTEMTIME local;
    GetLocalTime(&local);
    string_path name, path;
    sprintf_s(name, "r5_frames_%04u%02u%02u_%02u%02u%02u_%lu_%u.csv", local.wYear, local.wMonth, local.wDay, local.wHour,
        local.wMinute, local.wSecond, GetCurrentProcessId(), ++csvFiles);
    FS.update_path(path, "$logs$", name);
    std::size_t rows = 0, dropped = 0, unmatched = 0;
    DWORD error = ERROR_SUCCESS;
    {
        std::scoped_lock guard(csvLock);
        if (!csv || !csv->size())
            return;
        rows = csv->size();
        dropped = csv->dropped();
        unmatched = csv->unmatched();
        // CREATE_NEW: an earlier file is never overwritten.
        const HANDLE file =
            CreateFileA(path, GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file == INVALID_HANDLE_VALUE)
            error = GetLastError();
        else
        {
            csv->write([&](std::string_view text) {
                DWORD written = 0;
                if (error == ERROR_SUCCESS &&
                    (!WriteFile(file, text.data(), static_cast<DWORD>(text.size()), &written, nullptr) ||
                        written != text.size()))
                    error = ERROR_WRITE_FAULT;
            });
            CloseHandle(file);
        }
        csv->clear();
        csvFullLogged = false;
    }
    if (error == ERROR_SUCCESS)
        Msg("R5CSV written rows=%zu dropped=%zu gpu_unmatched=%zu path=%s", rows, dropped, unmatched, path);
    else
        Msg("R5CSV write_failed error=%lu rows=%zu path=%s", error, rows, path);
}

void logWritten(long long start) noexcept
{
    const double ms = msSince(start, now());
    const bool main = GetCurrentThreadId() == mainThread.load(std::memory_order_relaxed);
    std::scoped_lock guard(lock);
    add("log_write", Kind::Cause, main, ms);
    if (main && causeDepth == 0)
        assignedMs += ms;
}

void countShader(bool found) noexcept
{
    ++(found ? shaderHits : shaderMisses);
    if (!found && playState.load(std::memory_order_relaxed) != 0)
        ++shaderMissesInPlay;
}

void csvInput() noexcept
{
    if (!csvOn())
        return;
    const double ms = msSince(0, now()); // the clock of present_ms
    std::scoped_lock guard(csvLock);
    csvTable().input(frameOfThread(), ms);
}

void csvPresent(unsigned deviceFrame, bool kept, unsigned timeGlobal, long long presented) noexcept
{
    if (!csvOn())
        return;
    // The clock of QueryPerformanceCounter, so a script can match its own marks to the rows.
    const double presentMs = msSince(0, presented ? presented : now());
    bool announce = false, full = false;
    {
        std::scoped_lock guard(csvLock);
        r5_csv::Table& table = csvTable();
        table.present(deviceFrame, presentMs, timeGlobal, kept);
        announce = kept && !std::exchange(csvAnnounced, true);
        full = table.dropped() && !std::exchange(csvFullLogged, true);
    }
    if (announce)
        Msg("R5CSV on rows_limit=%zu", r5_csv::kRowLimit);
    if (full)
        Msg("R5CSV full rows_limit=%zu later frames are not kept", r5_csv::kRowLimit);
}

void presented(unsigned deviceFrame, bool level, unsigned precache) noexcept
{
    const long long time = now();
    char causes[900]{};
    char phases[1200]{};
    double gap = 0.0;
    double assigned = 0.0;
    const int before = playState.load(std::memory_order_relaxed);
    int play = before;
    const Counters at = counters();
    const Counters from = std::exchange(lastCounters, at);
    {
        std::scoped_lock guard(lock);
        if (!level)
            play = 0;
        else if (play == 0 && precache == 0)
        {
            play = 1;
            firstPlay = time;
        }
        else if (play == 1 && msSince(firstPlay, time) >= kStartMs)
            play = 2;
        playState.store(play, std::memory_order_relaxed);
        gap = lastPresent == 0 ? 0.0 : msSince(lastPresent, time);
        lastPresent = time;
        assigned = assignedMs;
        if (gap > kSlowMs)
        {
            for (unsigned i = 0; i < totalCount; ++i)
            {
                const Total& total = totals[i];
                char* out = total.kind == Kind::Cause ? causes : phases;
                const std::size_t size = total.kind == Kind::Cause ? sizeof(causes) : sizeof(phases);
                const std::size_t used = std::strlen(out);
                _snprintf_s(out + used, size - used, _TRUNCATE, " %s%s=%.1f/%u", total.category,
                    total.main ? "" : "@other", total.ms, total.count);
            }
        }
        totalCount = 0;
        assignedMs = 0.0;
    }
    ++presents;
    // The gap belongs to the state it began in: the first present in play ends a loading gap.
    if (gap > kSlowMs)
    {
        ++slowPresents;
        Msg("R5FRAME slow present=%u play=%d precache=%u ms=%.1f assigned=%.1f unassigned=%.1f causes:%s phases:%s",
            deviceFrame, before, precache, gap, assigned, gap - assigned, causes, phases);
        unsigned long long used = 0, budget = 0;
        const VideoMemory read = videoMemory.load(std::memory_order_relaxed);
        const bool known = read && read(used, budget);
        const auto ms = [](unsigned long long a, unsigned long long b) { return static_cast<double>(b - a) / 10000.0; };
        const unsigned long long total = at.total - from.total;
        // The thread and process times advance in steps of about 16 ms.
        Msg("R5FRAME slow_state present=%u main_user_ms=%.1f main_kernel_ms=%.1f process_cpu_ms=%.1f pc_busy=%.0f%% "
            "page_faults=%lu writes=%llu written_kb=%llu vram_mb=%lld vram_budget_mb=%lld",
            deviceFrame, ms(from.threadUser, at.threadUser), ms(from.threadKernel, at.threadKernel),
            ms(from.process, at.process),
            total ? 100.0 * (1.0 - static_cast<double>(at.idle - from.idle) / static_cast<double>(total)) : 0.0,
            at.faults - from.faults, at.writes - from.writes, (at.writtenBytes - from.writtenBytes) >> 10,
            known ? static_cast<long long>(used >> 20) : -1, known ? static_cast<long long>(budget >> 20) : -1);
    }
    if (play != before)
        Msg("R5FRAME play=%d present=%u", play, deviceFrame);
    if (play != before || presents % kTotalEvery == 0)
        Msg("R5FRAME total present=%u presents=%u slow=%u shader_hits=%u shader_misses=%u misses_in_play=%u", deviceFrame,
            presents, slowPresents, shaderHits.load(), shaderMisses.load(), shaderMissesInPlay.load());
}

Span::Span(const char* category, const char* detail, Kind kind) noexcept
    : category_(category), start_(now()), kind_(kind), open_(true)
{
    detail_[0] = '\0';
    if (detail)
        strncpy_s(detail_, detail, _TRUNCATE);
    if (kind_ == Kind::Cause)
        ++causeDepth;
#ifdef TRACY_ENABLE
    if (cpuZones.load(std::memory_order_relaxed) && TracyCIsConnected)
    {
        const auto source = ___tracy_alloc_srcloc_name(
            0, __FILE__, sizeof(__FILE__) - 1, "Span", 4, category_, std::strlen(category_), 0);
        zone_ = ___tracy_emit_zone_begin_alloc(source, 1);
        if (detail_[0])
            ___tracy_emit_zone_text(zone_, detail_, std::strlen(detail_));
    }
#endif
}

double Span::stop() noexcept
{
    if (!open_)
        return 0.0;
    open_ = false;
    const double ms = msSince(start_, now());
#ifdef TRACY_ENABLE
    ___tracy_emit_zone_end(zone_); // nothing when the zone never began
#endif
    const State at = state();
    bool outermost = false;
    if (kind_ == Kind::Cause)
        outermost = --causeDepth == 0;
    {
        std::scoped_lock guard(lock);
        add(category_, kind_, at.main != 0, ms);
        if (outermost && at.main)
            assignedMs += ms;
    }
    if (kind_ == Kind::Phase && csvOn())
    {
        std::scoped_lock guard(csvLock);
        csvTable().phase(at.frame, category_, ms);
    }
    if (kind_ == Kind::Cause && ms >= kLineMs)
        Msg("R5TIME span cat=%s ms=%.2f frame=%u thread=%u main=%d play=%d nested=%d detail=%s", category_, ms,
            at.frame, at.thread, at.main, at.play, outermost ? 0 : 1, detail_[0] ? detail_ : "-");
    return ms;
}

Span::~Span() { stop(); }
} // namespace r5_timing
