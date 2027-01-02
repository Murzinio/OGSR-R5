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
            CHECK(rows.at(row, column) != std::string("0.0000"));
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
