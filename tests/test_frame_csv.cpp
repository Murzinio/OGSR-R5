// The frame CSV (Include/r5_frame_csv.h): rows per frame and view, GPU values that arrive frames
// later, the full buffer and the text written.
// Author: Claude Sonnet 5.6 (claude-sonnet-5-6, Claude Code), 1 January 2027.
#include "mini_test.h"

#include "../ogsr_engine/Include/r5_frame_csv.h"

#include <string>
#include <vector>

using namespace r5_csv;

namespace
{
std::vector<std::string> split(const std::string& text, char at) // Fields or lines, empty ones kept.
{
    std::vector<std::string> out(1);
    for (const char c : text)
        if (c == at)
            out.emplace_back();
        else
            out.back().push_back(c);
    return out;
}

struct Csv // The written file, looked up by row and column name.
{
    std::vector<std::vector<std::string>> rows;
    explicit Csv(const Table& table)
    {
        std::string text;
        table.write([&](std::string_view part) { text += part; });
        for (const std::string& line : split(text, '\n'))
            if (!line.empty())
                rows.push_back(split(line, ','));
    }
    std::string at(std::size_t row, const std::string& column) const // row 0 is the first data row.
    {
        for (std::size_t i = 0; i < rows.front().size(); ++i)
            if (rows.front()[i] == column)
                return rows.at(row + 1).at(i);
        return "<no column>";
    }
    std::size_t size() const { return rows.size() - 1; }
};

r5_gpu::Result gpu(std::uint32_t frame, float sky) // A retired frame with one pass.
{
    r5_gpu::Result r;
    r.frame = frame;
    r.state = r5_gpu::State::ok;
    r.frameMs = sky;
    r.viewUsed[0] = true;
    r.ms[0][static_cast<std::size_t>(r5_gpu::Pass::sky)] = sky;
    return r;
}
} // namespace

TEST(FrameCsv, EveryRowHasTheColumnsOfTheHeader)
{
    Table table(8);
    table.phase(5, "r_commit", 1.5);
    table.cpu(5, 1, Cpu::submit, 2.0);
    table.count(5, 0, Count::draws, 12);
    table.present(5, 100.25, 900, true);
    const Csv csv(table);
    CHECK_EQ(csv.size(), 2u); // main and pip
    for (const auto& row : csv.rows)
        CHECK_EQ(row.size(), csv.rows.front().size());
    CHECK_EQ(csv.at(0, "view"), "main");
    CHECK_EQ(csv.at(0, "frame"), "5");
    CHECK_EQ(csv.at(0, "present_ms"), "100.250");
    CHECK_EQ(csv.at(0, "time_global_ms"), "900");
    CHECK_EQ(csv.at(0, "cpu_r_commit_ms"), "1.5000");
    CHECK_EQ(csv.at(0, "draws"), "12");
    CHECK_EQ(csv.at(0, "gpu_state"), "none");
    CHECK_EQ(csv.at(0, "gpu_frame_ms"), "");
    CHECK_EQ(csv.at(0, "gpu_sky_ms"), "");
    CHECK_EQ(csv.at(1, "view"), "pip");
    CHECK_EQ(csv.at(1, "cpu_submit_ms"), "2.0000");
    CHECK_EQ(csv.at(1, "cpu_r_commit_ms"), ""); // frame-wide columns on the main row only
    CHECK_EQ(csv.at(1, "present_ms"), "");
}

TEST(FrameCsv, LateGpuValuesFindTheirFrame)
{
    Table table(16);
    for (std::uint32_t frame = 10; frame < 16; ++frame)
    {
        table.phase(frame, "render", 1.0);
        table.present(frame, frame * 10.0, frame, true);
    }
    // Three frames late, out of order, while a newer frame is open.
    table.phase(16, "render", 2.0);
    CHECK(table.gpu(gpu(13, 3.0f)));
    CHECK(table.gpu(gpu(12, 2.0f)));
    CHECK(!table.gpu(gpu(99, 1.0f)));
    CHECK_EQ(table.unmatched(), 1u);
    table.present(16, 160.0, 16, true);
    const Csv csv(table);
    CHECK_EQ(csv.size(), 7u);
    CHECK_EQ(csv.at(2, "frame"), "12");
    CHECK_EQ(csv.at(2, "gpu_sky_ms"), "2.0000");
    CHECK_EQ(csv.at(3, "gpu_sky_ms"), "3.0000");
    CHECK_EQ(csv.at(3, "gpu_frame_ms"), "3.0000");
    CHECK_EQ(csv.at(4, "gpu_state"), "none");
    CHECK_EQ(csv.at(6, "cpu_render_ms"), "2.0000");
}

TEST(FrameCsv, ValuesAfterThePresentStayWithTheFrameAndOldFramesDoNotReplaceTheOpenOne)
{
    Table table(8);
    table.phase(20, "render", 1.0);
    table.present(20, 1.0, 1, true);
    table.phase(20, "messages", 0.5); // ends after the present
    table.phase(21, "render", 4.0);
    table.phase(20, "wait_tasks", 0.25); // late span of the kept frame
    table.phase(19, "render", 9.0);      // never kept: ignored
    table.present(21, 2.0, 2, true);
    table.present(21, 3.0, 3, true); // a second present of the same frame
    const Csv csv(table);
    CHECK_EQ(csv.size(), 2u);
    CHECK_EQ(csv.at(0, "cpu_messages_ms"), "0.5000");
    CHECK_EQ(csv.at(0, "cpu_wait_tasks_ms"), "0.2500");
    CHECK_EQ(csv.at(1, "cpu_render_ms"), "4.0000");
    CHECK_EQ(csv.at(1, "present_ms"), "2.000");
}

TEST(FrameCsv, FramesWithoutALevelAreNotKept)
{
    Table table(8);
    table.phase(1, "render", 1.0);
    table.present(1, 1.0, 1, false); // menu
    table.phase(1, "messages", 1.0);
    table.present(2, 2.0, 2, true);
    const Csv csv(table);
    CHECK_EQ(csv.size(), 1u);
    CHECK_EQ(csv.at(0, "frame"), "2");
    CHECK_EQ(csv.at(0, "cpu_render_ms"), "0.0000");
}

TEST(FrameCsv, AFullTableCountsWhatItDrops)
{
    Table table(3);
    for (std::uint32_t frame = 1; frame <= 5; ++frame)
        table.present(frame, frame, frame, true);
    CHECK_EQ(table.size(), 3u);
    CHECK_EQ(table.dropped(), 2u);
    CHECK_EQ(Csv(table).size(), 3u);
    table.clear();
    CHECK_EQ(table.size(), 0u);
    CHECK_EQ(table.dropped(), 0u);
    table.present(6, 6.0, 6, true);
    CHECK_EQ(table.size(), 1u);
}

TEST(FrameCsv, TheViewChecksColumnIsWhatSubmitLeavesOver)
{
    Table table(2);
    table.cpu(1, 0, Cpu::submit, 5.0);
    table.cpu(1, 0, Cpu::submit_rigid_check, 1.0);
    table.cpu(1, 0, Cpu::submit_model_scan, 0.5);
    table.cpu(1, 0, Cpu::submit_copy, 1.5);
    table.present(1, 1.0, 1, true);
    CHECK_EQ(Csv(table).at(0, "cpu_submit_view_checks_ms"), "2.0000");
}

TEST(FrameCsv, CountsSaturate)
{
    Table table(2);
    table.count(1, 0, Count::upload_bytes, 0xFFFFFFF0ull);
    table.count(1, 0, Count::upload_bytes, 100);
    table.present(1, 1.0, 1, true);
    CHECK_EQ(Csv(table).at(0, "upload_bytes"), "4294967295");
}

TEST(FrameCsv, LongOutputComesInChunksWithWholeContent)
{
    Table table(2000);
    for (std::uint32_t frame = 1; frame <= 2000; ++frame)
        table.present(frame, frame, frame, true);
    unsigned chunks = 0;
    std::size_t lines = 0;
    table.write([&](std::string_view part) {
        ++chunks;
        for (const char c : part)
            lines += c == '\n';
    });
    CHECK(chunks > 1);
    CHECK_EQ(lines, 2001u);
}
