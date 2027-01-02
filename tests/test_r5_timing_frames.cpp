// N9 T2: which frame row the engine's timers write, with and without a render thread. This compiles
// xrCore/r5_timing.cpp itself, so the rows come from the real timing functions.
// Author: claude-sonnet-5-6.
#include "mini_test.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <cstdio>
#include <cstdlib>
#include <string>
#include <utility>
#include <vector>

// The two engine calls the timers make.
typedef char string_path[520];
void __cdecl Msg(const char*, ...) {}
namespace
{
struct TestFiles
{
    std::string last; // the CSV just named
    void update_path(string_path& path, const char*, const char* name)
    {
        char folder[MAX_PATH]{};
        GetTempPathA(MAX_PATH, folder);
        sprintf_s(path, "%s%s", folder, name);
        last = path;
    }
} FS;
} // namespace

#define R5_TIMING_STANDALONE
#pragma warning(push, 3)
#include "../ogsr_engine/xrCore/r5_timing.cpp"
#pragma warning(pop)

#include "../ogsr_engine/Include/r5_main_gate.h"
#include "../ogsr_engine/Include/r5_posted_frame.h"

#include <atomic>
#include <memory>

namespace
{
// The frame CSV on, as with -r5_diag -r5_gpu_timers, for one test.
struct CsvRun
{
    CsvRun()
    {
        r5_diag_gate::reparse(L"tests.exe -r5_diag -r5_gpu_timers");
        r5_timing::csvReread();
        FS.last.clear();
    }
    ~CsvRun()
    {
        if (!FS.last.empty())
            DeleteFileA(FS.last.c_str());
        r5_diag_gate::reparse(GetCommandLineW());
        r5_timing::csvReread();
    }
};

std::vector<std::string> split(const std::string& text, char at)
{
    std::vector<std::string> out(1);
    for (const char c : text)
        if (c == at)
            out.emplace_back();
        else
            out.back().push_back(c);
    return out;
}

// The written rows, read by column name.
struct Rows
{
    std::vector<std::vector<std::string>> lines;
    Rows()
    {
        r5_timing::csvLevelClosed();
        std::FILE* file = nullptr;
        if (fopen_s(&file, FS.last.c_str(), "rb") != 0 || !file)
            return;
        std::string text;
        char part[4096];
        while (const std::size_t got = std::fread(part, 1, sizeof part, file))
            text.append(part, got);
        std::fclose(file);
        for (const std::string& line : split(text, '\n'))
            if (!line.empty())
                lines.push_back(split(line, ','));
    }
    std::size_t size() const { return lines.empty() ? 0 : lines.size() - 1; }
    // The column is in the file, so a test can't pass on a missing one.
    bool has(const char* column) const
    {
        for (std::size_t i = 0; !lines.empty() && i < lines.front().size(); ++i)
            if (lines.front()[i] == column)
                return true;
        return false;
    }
    std::string at(std::size_t row, const char* column) const
    {
        for (std::size_t i = 0; row < size() && i < lines.front().size(); ++i)
            if (lines.front()[i] == column)
                return lines[row + 1][i];
        return "<none>";
    }
};

void timed(const char* phase)
{
    const r5_timing::CsvPhase span(phase);
    Sleep(2);
}

// One idle of the game at frame 100 that draws two loading pictures, as x_ray.cpp's LoadDraw does.
void twoLoadingDrawings()
{
    r5_timing::frame(100);
    timed("frame_move"); // before the drawings: the running frame, which is never presented
    for (unsigned device = 101; device <= 102; ++device)
    {
        const r5_render::DrawingScope drawing(device);
        timed("begin");
        timed("swapchain");
        r5_timing::csvCount(0, r5_csv::Count::draws, device);
        r5_timing::csvPresent(device, true, 0, r5_timing::ticks());
        timed("latency_wait_next"); // after Present, still this drawing's
    }
}

void joinNothing() {}
} // namespace

TEST(R5Timing, EachLoadingDrawingIsOneRowWithARenderThread)
{
    const CsvRun run;
    r5_render::mainJoin = &joinNothing;
    twoLoadingDrawings();
    r5_render::mainJoin = nullptr;
    const Rows rows;
    CHECK_EQ(rows.size(), 2u);
    CHECK_EQ(rows.at(0, "frame"), std::string("101"));
    CHECK_EQ(rows.at(1, "frame"), std::string("102"));
    CHECK_EQ(rows.at(0, "draws"), std::string("101"));
    CHECK_EQ(rows.at(1, "draws"), std::string("102"));
    for (std::size_t row = 0; row < rows.size(); ++row)
        for (const char* column : {"cpu_begin_ms", "cpu_swapchain_ms", "cpu_latency_wait_next_ms"})
        {
            CHECK(rows.has(column));
            CHECK(std::atof(rows.at(row, column).c_str()) > 0.0);
        }
    CHECK_EQ(rows.at(0, "cpu_frame_move_ms"), std::string("0.0000"));
}

TEST(R5Timing, TheInputReadIsStampedIntoTheRunningFrame)
{
    const CsvRun run;
    r5_timing::frame(200);
    r5_timing::csvInput();
    Sleep(2);
    r5_timing::csvPresent(200, true, 0, r5_timing::ticks());
    const Rows rows;
    CHECK_EQ(rows.size(), 1u);
    CHECK(rows.at(0, "input_to_present_ms") != std::string(""));
    CHECK(std::atof(rows.at(0, "input_to_present_ms").c_str()) >= 1.0);
}

// Without a render thread the rows are as they always were: the drawings' spans and counts stay with
// the running frame, which is not presented.
TEST(R5Timing, LoadingDrawingsAreUnchangedWithoutARenderThread)
{
    const CsvRun run;
    CHECK(!r5_render::threadExists());
    twoLoadingDrawings();
    const Rows rows;
    CHECK_EQ(rows.size(), 2u);
    CHECK_EQ(rows.at(0, "frame"), std::string("101"));
    CHECK_EQ(rows.at(1, "frame"), std::string("102"));
    for (std::size_t row = 0; row < rows.size(); ++row)
    {
        CHECK_EQ(rows.at(row, "draws"), std::string("0"));
        for (const char* column : {"cpu_begin_ms", "cpu_swapchain_ms", "cpu_latency_wait_next_ms"})
            CHECK_EQ(rows.at(row, column), std::string("0.0000"));
    }
}

// A handed-over frame as the device wires it (r5_device.cpp): one posted frame, whose completion takes
// the result once. The window gate (mainJoin) and every device entry go through the completion.
namespace
{
struct Packet
{
    unsigned frame = 0;
    bool fails = false;
    std::shared_ptr<int> pda; // what the UI cache can't drop while the packet holds it
};
struct Result
{
    unsigned frame = 0;
    HRESULT hr = S_OK;
    long long presentTicks = 0;
};

struct HandedOver
{
    static inline HandedOver* live = nullptr;
    r5_render::Thread thread;
    r5_render::PostedFrame<Packet, Result> posted;
    std::vector<HRESULT> consumed;
    bool failed = false; // the consumer's R_CHK has ended the game
    std::atomic<bool> inJobWhenAdopted{false};

    HandedOver()
    {
        thread.start();
        live = this;
        r5_render::mainJoin = [] { live->complete(); };
        r5_render::frameOut = [] { return !live->posted.empty(); };
    }
    ~HandedOver()
    {
        complete();
        thread.stop();
        r5_render::mainJoin = nullptr;
        r5_render::frameOut = nullptr;
        r5_render::frameCommits.clear();
        live = nullptr;
    }
    static void job(void* argument)
    {
        HandedOver& out = *static_cast<HandedOver*>(argument);
        out.posted.result.frame = out.posted.packet.frame;
        out.posted.result.hr = out.posted.packet.fails ? E_FAIL : S_OK;
        out.posted.result.presentTicks = r5_timing::ticks();
    }
    static void adopt(Packet&, const Result&) noexcept {}
    void handOver(unsigned frame, bool fails = false, std::shared_ptr<int> pda = {})
    {
        posted.packet = {frame, fails, std::move(pda)};
        posted.post(thread, &job, this);
    }
    void consume()
    {
        Result result;
        if (!posted.take(result))
            return;
        consumed.push_back(result.hr);
        r5_timing::csvPresent(result.frame, SUCCEEDED(result.hr), 0, result.presentTicks);
        if (SUCCEEDED(result.hr))
            r5_render::frameSucceeded();
        else
            failed = true;
    }
    bool complete()
    {
        return posted.complete(thread, &adopt, [this] { consume(); });
    }
    // Capture, quickload and the other device entries: complete, and go on only after a good frame.
    bool deviceEntry()
    {
        complete();
        return !failed;
    }
};
} // namespace

// Sequence 1: a screenshot after a frame that failed in Present, with no present in between.
TEST(R5Completion, ACaptureAfterAFailedFrameSeesTheFailureFirst)
{
    const CsvRun run;
    HandedOver out;
    r5_timing::frame(300);
    out.handOver(300, true);
    CHECK(!out.deviceEntry()); // the capture does no device work
    CHECK_EQ(out.consumed.size(), 1u);
    CHECK(out.deviceEntry() == false);
    CHECK_EQ(out.consumed.size(), 1u); // taken once
}

// Sequence 2: deactivation with always-active off. The replayed message completes the frame, so the
// frames that only move the game afterwards can't push its row out.
TEST(R5Completion, AFrameIsPublishedBeforeADeactivationStopsPresents)
{
    const CsvRun run;
    HandedOver out;
    r5_render::DeferredActivations kept;
    r5_timing::frame(400);
    timed("frame_move");
    out.handOver(400);
    CHECK(kept.keep(WA_INACTIVE, 0));
    kept.replay([](WPARAM, LPARAM) {});
    CHECK_EQ(out.consumed.size(), 1u);
    for (unsigned frame = 401; frame <= 404; ++frame)
    {
        r5_timing::frame(frame); // inactive: the game moves, nothing is presented
        timed("frame_move");
    }
    const Rows rows;
    CHECK_EQ(rows.size(), 1u);
    CHECK_EQ(rows.at(0, "frame"), std::string("400"));
}

// Sequence 3: a level is left before the next present. The unload joins, then closes the file.
TEST(R5Completion, TheLastFrameIsInTheLevelsFileWhenItCloses)
{
    const CsvRun run;
    HandedOver out;
    r5_timing::frame(500);
    timed("frame_move");
    out.handOver(500);
    r5_render::joinIfThreaded(); // level_Unload, before it retires timers and closes the file
    const Rows rows;
    CHECK_EQ(rows.size(), 1u);
    CHECK_EQ(rows.at(0, "frame"), std::string("500"));
}

TEST(R5Completion, TheSpentPacketIsReleasedWhenTheJobHasEnded)
{
    HandedOver out;
    const auto pda = std::make_shared<int>(1);
    out.handOver(600, false, pda);
    CHECK(out.posted.join(out.thread, &HandedOver::adopt));
    CHECK_EQ(pda.use_count(), 1); // held by nothing else, also after a switch to `off`
    CHECK(out.consumed.empty());  // the join alone consumes nothing
    CHECK(out.complete());
    CHECK_EQ(out.consumed.size(), 1u);
}

// A join from the job itself passes: the frame is still the job's own.
TEST(R5Completion, AJoinFromTheJobLeavesTheFrameRunning)
{
    HandedOver out;
    std::atomic<bool> joined{false};
    static std::atomic<bool>* seen;
    seen = &joined;
    out.posted.packet = {700, false, {}};
    out.posted.post(out.thread, [](void* argument) {
        HandedOver& self = *static_cast<HandedOver*>(argument);
        *seen = self.posted.join(self.thread, &HandedOver::adopt) && self.posted.packet.frame == 700;
    }, &out);
    CHECK(out.thread.wait());
    CHECK(joined.load());
    CHECK(out.complete());
}

// A replay's counts wait for the frame's real result, and what ends a replay completes the frame first.
TEST(R5Completion, CommitsWaitForTheFramesResult)
{
    HandedOver out;
    int committed = 0;
    r5_render::commitWithFrame([&] { ++committed; }); // nothing out: at once
    CHECK_EQ(committed, 1);
    out.handOver(800);
    r5_render::commitWithFrame([&] { ++committed; });
    CHECK_EQ(committed, 1);
    r5_render::joinIfThreaded(); // the last frame, before "done" is reported
    CHECK_EQ(committed, 2);
    CHECK(!out.failed);
}

TEST(R5Completion, AFailedFrameCommitsNothing)
{
    HandedOver out;
    int committed = 0;
    out.handOver(900, true);
    r5_render::commitWithFrame([&] { ++committed; });
    r5_render::joinIfThreaded();
    CHECK(out.failed); // the caller would report nothing: the game has ended
    CHECK_EQ(committed, 0);
}
