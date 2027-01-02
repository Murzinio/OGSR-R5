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

TEST(FrameCsv, PresentRestIsPresentWithoutItsNamedParts)
{
    Table table(8);
    table.present(3, 10.0, 0, true);
    table.phase(3, "present_ui", 0.25); // spans of `present` end after the row is stamped
    table.phase(3, "swapchain", 0.5);
    table.phase(3, "render", 7.0);
    table.phase(3, "present", 2.0);
    table.present(4, 20.0, 0, true);
    const Csv csv(table);
    CHECK_EQ(csv.at(0, "cpu_present_rest_ms"), "1.2500");
    CHECK_EQ(csv.at(1, "cpu_present_rest_ms"), "0.0000");
}

TEST(FrameCsv, TheWaitsAroundPresentHaveColumns)
{
    Table table(2);
    table.phase(1, "latency_wait", 0.25);
    table.present(1, 1.0, 1, true);
    table.phase(1, "fps_lock", 0.5); // both run after the present
    table.phase(1, "latency_wait_next", 8.0);
    const Csv csv(table);
    CHECK_EQ(csv.at(0, "cpu_latency_wait_ms"), "0.2500");
    CHECK_EQ(csv.at(0, "cpu_fps_lock_ms"), "0.5000");
    CHECK_EQ(csv.at(0, "cpu_latency_wait_next_ms"), "8.0000");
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

// The render thread writes frame 30 while the main thread already writes 31, and 31 is seen first.
TEST(FrameCsv, TwoFramesOpenTakeSpansInMixedOrder)
{
    Table table(8);
    table.phase(29, "render", 1.0);
    table.present(29, 290.0, 29, true);
    table.phase(31, "frame_move", 4.0);   // main, next frame
    table.phase(30, "live_record", 2.0);  // render thread: older than an open row
    table.count(30, 0, Count::draws, 7);
    table.phase(31, "r_commit", 5.0);
    table.cpu(30, 1, Cpu::submit, 0.5);
    table.phase(30, "present_execute", 0.25);
    table.present(30, 300.0, 30, true);
    table.phase(30, "present", 3.0);      // the main thread's span of 30, after its present
    table.phase(31, "render", 6.0);
    table.present(31, 310.0, 31, true);
    const Csv csv(table);
    CHECK_EQ(csv.size(), 4u); // 29, 30 main and pip, 31
    CHECK_EQ(csv.at(1, "frame"), "30");
    CHECK_EQ(csv.at(1, "view"), "main");
    CHECK_EQ(csv.at(1, "cpu_live_record_ms"), "2.0000");
    CHECK_EQ(csv.at(1, "cpu_present_execute_ms"), "0.2500");
    CHECK_EQ(csv.at(1, "cpu_present_ms"), "3.0000");
    CHECK_EQ(csv.at(1, "cpu_present_rest_ms"), "0.7500");
    CHECK_EQ(csv.at(1, "draws"), "7");
    CHECK_EQ(csv.at(1, "cpu_frame_move_ms"), "0.0000");
    CHECK_EQ(csv.at(2, "view"), "pip");
    CHECK_EQ(csv.at(2, "cpu_submit_ms"), "0.5000");
    CHECK_EQ(csv.at(3, "frame"), "31");
    CHECK_EQ(csv.at(3, "cpu_frame_move_ms"), "4.0000");
    CHECK_EQ(csv.at(3, "cpu_r_commit_ms"), "5.0000");
    CHECK_EQ(csv.at(3, "cpu_render_ms"), "6.0000");
    CHECK_EQ(csv.at(3, "cpu_live_record_ms"), "0.0000");
}

TEST(FrameCsv, TheInputDelayRunsFromTheFirstReadToThePresent)
{
    Table table(4);
    table.input(5, 1000.0);
    table.input(5, 1001.0); // a second read of the same frame
    table.present(5, 1012.5, 5, true);
    table.present(6, 1020.0, 6, true); // a frame without input, as while loading
    const Csv csv(table);
    CHECK_EQ(csv.at(0, "input_to_present_ms"), "12.500");
    CHECK_EQ(csv.at(1, "input_to_present_ms"), "");
}

// A frame whose job ran beside the main thread: its `present` on that thread holds only the waits.
TEST(FrameCsv, AFrameRecordedBesideTheMainThreadTakesOnlyItsWaitsFromPresent)
{
    Table table(4);
    table.phase(1, "present", 10.0);
    table.phase(1, "render_wait", 3.0);
    table.phase(1, "latency_wait_next", 2.0);
    table.phase(1, "render_job", 8.0);
    table.phase(1, "live_record", 6.0); // on the render thread, not part of the 10 ms
    table.present(1, 10.0, 1, true);
    const Csv csv(table);
    CHECK_EQ(csv.at(0, "cpu_present_rest_ms"), "5.0000");
    CHECK_EQ(csv.at(0, "cpu_render_job_ms"), "8.0000");
}

// The values are the same in whatever order the spans of open frames arrive.
TEST(FrameCsv, AFrameDroppedWhileTheNextIsOpenLeavesItAlone)
{
    Table table(8);
    table.phase(5, "render", 1.0);
    table.phase(6, "frame_move", 2.0);
    table.present(5, 50.0, 5, false); // menu frame
    table.phase(5, "present", 9.0);   // a late span of the dropped frame
    table.phase(6, "render", 3.0);
    table.present(6, 60.0, 6, true);
    table.present(7, 70.0, 7, true);
    const Csv csv(table);
    CHECK_EQ(csv.size(), 2u);
    CHECK_EQ(csv.at(0, "frame"), "6");
    CHECK_EQ(csv.at(0, "cpu_frame_move_ms"), "2.0000");
    CHECK_EQ(csv.at(0, "cpu_render_ms"), "3.0000");
    CHECK_EQ(csv.at(1, "frame"), "7");
    CHECK_EQ(csv.at(1, "cpu_present_ms"), "0.0000");
}

// Three frames stay open; a fourth takes the oldest one's place.
TEST(FrameCsv, TheOldestOpenRowMakesRoom)
{
    Table table(8);
    for (std::uint32_t frame = 1; frame <= kOpenRows + 1; ++frame)
        table.count(frame, 0, Count::draws, frame);
    table.count(1, 0, Count::lamps, 5); // older than every open row: no place
    table.present(2, 20.0, 2, true);
    table.present(3, 30.0, 3, true);
    table.present(4, 40.0, 4, true);
    const Csv csv(table);
    CHECK_EQ(csv.size(), 3u);
    CHECK_EQ(csv.at(0, "frame"), "2");
    CHECK_EQ(csv.at(0, "draws"), "2");
    CHECK_EQ(csv.at(2, "draws"), "4");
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

TEST(FrameCsv, TheViewChecksColumnIsTheTimedPiecesAndNothingElse)
{
    Table table(2);
    table.cpu(1, 0, Cpu::submit, 5.0);
    table.cpu(1, 0, Cpu::submit_rigid_check, 1.0);
    table.cpu(1, 0, Cpu::submit_view_checks, 0.25);
    table.cpu(1, 0, Cpu::submit_view_checks, 0.5); // the next piece of the same submit
    table.present(1, 1.0, 1, true);
    CHECK_EQ(Csv(table).at(0, "cpu_submit_view_checks_ms"), "0.7500");
}

TEST(FrameCsv, AFailedPresentLeavesNoRow)
{
    Table table(8);
    table.phase(1, "render", 1.0);
    table.count(1, 0, Count::draws, 5);
    table.present(1, 1.0, 1, false); // Present failed
    table.phase(1, "present", 0.5);  // spans that close afterwards
    CHECK(!table.gpu(gpu(1, 2.0f))); // its lists did run
    table.phase(2, "render", 3.0);
    table.present(2, 2.0, 2, true);
    const Csv csv(table);
    CHECK_EQ(csv.size(), 1u);
    CHECK_EQ(csv.at(0, "frame"), "2");
    CHECK_EQ(csv.at(0, "draws"), "0");
    CHECK_EQ(csv.at(0, "cpu_present_ms"), "0.0000");
    CHECK_EQ(table.unmatched(), 1u);
}

TEST(FrameCsv, GpuValuesFindTheirRowAfterAGapOfMoreThanSixtyFourFrames)
{
    Table table(400);
    for (std::uint32_t frame = 1; frame <= 300; frame += 1)
        table.present(frame, frame, frame, true);
    CHECK(table.gpu(gpu(1, 1.0f)));
    CHECK(table.gpu(gpu(100, 2.0f)));
    CHECK(!table.gpu(gpu(301, 3.0f)));
    const Csv csv(table);
    CHECK_EQ(csv.at(0, "gpu_sky_ms"), "1.0000");
    CHECK_EQ(csv.at(99, "gpu_sky_ms"), "2.0000");
    CHECK_EQ(table.unmatched(), 1u);
}

TEST(FrameCsv, LampsCountSourceLampsAndFacesStayApart)
{
    // A shadowed point lamp (six faces of one source), a shadowed spot and an unshadowed point.
    const int point = 0, spot = 0, plain = 0;
    const void* rows[] = {&point, &point, &point, &point, &point, &point, &spot, &plain};
    const void* shadowed[] = {&point, &point, &point, &point, &point, &point, &spot};
    const std::size_t lamps = distinct(rows, 8), withShadow = distinct(shadowed, 7);
    CHECK_EQ(lamps, 3u);
    CHECK_EQ(withShadow, 2u);
    CHECK_EQ(distinct(rows, 0), 0u);
    Table table(2);
    table.count(1, 0, Count::lamps, lamps);
    table.count(1, 0, Count::shadowed_lamps, withShadow);
    table.count(1, 0, Count::shadow_faces, 7);
    table.count(1, 0, Count::shadow_batches, 1);
    table.present(1, 1.0, 1, true);
    const Csv csv(table);
    CHECK_EQ(csv.at(0, "lamps"), "3");
    CHECK_EQ(csv.at(0, "shadowed_lamps"), "2");
    CHECK_EQ(csv.at(0, "shadow_faces"), "7");
    CHECK_EQ(csv.at(0, "shadow_batches"), "1");
}

TEST(FrameCsv, RigidStatsCountDrawsDifferentMeshesAndBytes)
{
    struct Mesh
    {
        std::vector<double> vb;
        std::vector<std::uint16_t> ib;
    };
    struct Draw
    {
        std::uint64_t mesh;
        std::shared_ptr<const Mesh> geometry;
    };
    struct Stream
    {
        std::vector<Draw> draws;
    };
    const auto mesh = [](std::vector<double> vb, std::vector<std::uint16_t> ib) {
        return std::make_shared<const Mesh>(Mesh{std::move(vb), std::move(ib)});
    };
    const Stream stream{{{7, mesh({0, 1}, {0})}, {9, mesh({2}, {1, 2})}, {7, mesh({0, 1}, {0})}}};
    std::array<std::uint64_t, 4> scratch{};
    const RigidStats stats = rigidStats(stream, scratch);
    CHECK_EQ(stats.draws, 3u);
    CHECK_EQ(stats.meshes, 2u);
    CHECK_EQ(stats.bytes, 5 * sizeof(double) + 4 * sizeof(std::uint16_t));
    CHECK_EQ(rigidStats(Stream{}, scratch).meshes, 0u);
}

TEST(FrameCsv, LampBatchTimesHaveTheirOwnColumns)
{
    Table table(2);
    table.present(1, 1.0, 1, true);
    r5_gpu::Result result = gpu(1, 1.0f);
    result.lightsBatch[0][0] = 0.5f;
    result.lightsBatch[0][r5_gpu::kLightBatches] = 0.25f;
    CHECK(table.gpu(result));
    const Csv csv(table);
    CHECK_EQ(csv.at(0, "gpu_lights_batch0_ms"), "0.5000");
    CHECK_EQ(csv.at(0, "gpu_lights_batch3_ms"), "0.0000");
    CHECK_EQ(csv.at(0, "gpu_lights_batch_more_ms"), "0.2500");
    for (const auto& row : csv.rows)
        CHECK_EQ(row.size(), csv.rows.front().size());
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
