// The GPU pass timers without a GPU (Include/r5_gpu_timer_slots.h): query blocks per frame slot,
// exclusive pass times, and what happens to aborted, overflowed and bad frames.
// Author: Claude Sonnet 5.6 (claude-sonnet-5-6, Claude Code), 1 January 2027.
#include "mini_test.h"

#include "../ogsr_engine/Include/r5_gpu_timer_slots.h"

#include <memory>
#include <string_view>
#include <vector>

using namespace r5_gpu;

namespace
{
constexpr std::uint64_t kHz = 1000000; // 1 tick = 1 us
float ms(const Result& r, Pass pass, unsigned view = 0) { return r.ms[view][static_cast<std::size_t>(pass)]; } // One cell of a result.
} // namespace

TEST(GpuTimers, EveryPassHasADifferentName)
{
    for (std::size_t i = 0; i < kPassCount; ++i)
        for (std::size_t j = i + 1; j < kPassCount; ++j)
            CHECK(std::string_view(kPassNames[i]) != kPassNames[j]);
    CHECK_EQ(std::string_view(name(Pass::rest)), std::string_view("rest"));
    CHECK_EQ(std::string_view(name(Pass::final_copy)), std::string_view("final_copy"));
}

TEST(GpuTimers, EachSlotHasItsOwnBlockOfQueries)
{
    auto slot = std::make_unique<Slot>();
    for (unsigned s = 0; s < kSlots; ++s)
    {
        slot->open(s);
        CHECK_EQ(slot->start(), static_cast<int>(s * kQueriesPerSlot));
        CHECK_EQ(slot->push(Pass::sky), static_cast<int>(s * kQueriesPerSlot + 1));
        CHECK_EQ(slot->pop(), static_cast<int>(s * kQueriesPerSlot + 2));
        CHECK_EQ(slot->finish(), static_cast<int>(s * kQueriesPerSlot + 3));
        CHECK_EQ(slot->base(), s * kQueriesPerSlot);
        CHECK_EQ(slot->used(), 4u);
    }
}

TEST(GpuTimers, NestedPassesTakeTheirTimeOutOfTheOuterOneAndTheRowsAddUpToTheFrame)
{
    auto slot = std::make_unique<Slot>();
    slot->open(0);
    slot->setFrame(41);
    slot->start();           // 0 rest
    slot->push(Pass::lights); // 1000
    slot->push(Pass::cones);  // 3000
    slot->pop();             // 3500 back to lights
    slot->pop();             // 5000 back to rest
    slot->setView(1);         // 5500
    slot->push(Pass::lights); // 6000, scope view
    slot->pop();             // 6400
    slot->setView(0);         // 6500
    slot->finish();          // 7000
    slot->publish();
    const std::uint64_t ticks[] = {0, 1000, 3000, 3500, 5000, 5500, 6000, 6400, 6500, 7000};
    CHECK_EQ(slot->used(), 10u);
    Result r;
    CHECK(slot->collect(ticks, kHz, r));
    CHECK(r.state == State::ok);
    CHECK_EQ(r.frame, 41u);
    CHECK_NEAR(r.frameMs, 7.0, 1e-4);
    CHECK_NEAR(ms(r, Pass::lights), 3.5, 1e-4);
    CHECK_NEAR(ms(r, Pass::cones), 0.5, 1e-4);
    CHECK_NEAR(ms(r, Pass::lights, 1), 0.4, 1e-4);
    CHECK_NEAR(ms(r, Pass::rest), 2.0, 1e-4); // the main view's gaps between passes
    double sum = 0;
    for (unsigned v = 0; v < kViews; ++v)
        for (std::size_t p = 0; p < kPassCount; ++p)
            sum += r.ms[v][p];
    CHECK_NEAR(sum, r.frameMs, 1e-4);
    CHECK_NEAR(ms(r, Pass::rest, 1), 0.6, 1e-4);
    CHECK(r.viewUsed[0] && r.viewUsed[1]);
    CHECK(!slot->collect(ticks, kHz, r)); // never read twice
}

TEST(GpuTimers, TheGapsAroundAScopeViewPassBelongToTheScopeView)
{
    auto slot = std::make_unique<Slot>();
    slot->open(0);
    slot->start();                          // 0, main
    CHECK_EQ(slot->setView(0), -1);         // no change, no timestamp
    CHECK(slot->setView(1) >= 0);           // 100: the scope view starts
    slot->push(Pass::sky);                  // 300, after 200 of uploads and barriers
    slot->pop();                            // 700
    CHECK(slot->setView(0) >= 0);           // 1000: back, after 300 of transitions
    slot->finish();                         // 1050
    slot->publish();
    const std::uint64_t ticks[] = {0, 100, 300, 700, 1000, 1050};
    Result r;
    CHECK(slot->collect(ticks, kHz, r));
    CHECK_NEAR(ms(r, Pass::rest, 1), 0.5, 1e-4);
    CHECK_NEAR(ms(r, Pass::sky, 1), 0.4, 1e-4);
    CHECK_NEAR(ms(r, Pass::rest), 0.15, 1e-4);
}

TEST(GpuTimers, LampBatchesArePartsOfTheLightsPass)
{
    auto slot = std::make_unique<Slot>();
    slot->open(0);
    slot->start();                          // 0
    slot->push(Pass::lights, 0);            // 100: batch 0
    CHECK_EQ(slot->setBatch(0), -1);        // no change, no timestamp
    slot->push(Pass::cones);                // 400
    slot->pop();                            // 500: lights, batch 0 again
    for (unsigned k = 1; k < 7; ++k)        // 600 .. 900 below
        CHECK_EQ(slot->setBatch(k) >= 0, k <= kLightBatches); // batches past the last share one value
    slot->setBatch(kNoBatch);               // 1200
    slot->pop();                            // the end of lights
    slot->finish();
    slot->publish();
    // start, lights, cones, pop, batch1, batch2, batch3, more, none, pop, end
    const std::uint64_t ticks[] = {0, 100, 400, 500, 600, 700, 800, 900, 1200, 1300, 1400};
    CHECK_EQ(slot->used(), 11u);
    Result r;
    CHECK(slot->collect(ticks, kHz, r));
    CHECK_NEAR(r.lightsBatch[0][0], 0.4, 1e-4);
    CHECK_NEAR(r.lightsBatch[0][1], 0.1, 1e-4);
    CHECK_NEAR(r.lightsBatch[0][3], 0.1, 1e-4);
    CHECK_NEAR(r.lightsBatch[0][kLightBatches], 0.3, 1e-4);
    CHECK_NEAR(ms(r, Pass::lights), 1.1, 1e-4); // the sum keeps the barriers after the last batch too
    CHECK_NEAR(ms(r, Pass::cones), 0.1, 1e-4);
}

TEST(GpuTimers, LateValuesKeepTheirOwnFrameAcrossTheSlots)
{
    std::vector<Slot> slots(kSlots);
    for (unsigned i = 0; i < kSlots; ++i)
    {
        slots[i].open(i);
        slots[i].setFrame(100 + i);
        slots[i].start();
        slots[i].finish();
        slots[i].publish();
    }
    // Read back in another order; each result names the frame that recorded it.
    for (unsigned i : {1u, 0u, 2u})
    {
        const std::uint64_t ticks[] = {0, 1000ull * (i + 1)};
        Result r;
        CHECK(slots[i].collect(ticks, kHz, r));
        CHECK_EQ(r.frame, 100u + i);
        CHECK_NEAR(r.frameMs, 1.0 * (i + 1), 1e-4);
    }
}

TEST(GpuTimers, AbandonedAndUnfinishedFramesAreNeverRead)
{
    auto slot = std::make_unique<Slot>();
    const std::uint64_t ticks[] = {0, 1000};
    Result r;
    slot->open(0);
    slot->start();
    slot->finish();
    slot->abandon(); // the submission failed
    slot->publish();
    CHECK(!slot->collect(ticks, kHz, r));
    slot->open(0);
    slot->start(); // never finished: a skipped frame
    slot->publish();
    CHECK(!slot->collect(ticks, kHz, r));
    slot->open(0);
    slot->start();
    slot->finish();
    slot->publish();
    slot->open(0); // a new frame forgets what was not collected
    CHECK(!slot->collect(ticks, kHz, r));
    CHECK_EQ(slot->push(Pass::sky), -1); // not started
    CHECK_EQ(slot->pop(), -1);
}

TEST(GpuTimers, OverflowKeepsOnlyTheFrameTimeAndStaysInItsBlock)
{
    auto slot = std::make_unique<Slot>();
    slot->open(1);
    slot->start();
    int last = 0, refused = 0;
    for (unsigned i = 0; i < kQueriesPerSlot; ++i)
    {
        const int q = slot->push(Pass::lights);
        if (q < 0)
            ++refused;
        else
            last = q;
        slot->pop();
    }
    CHECK(slot->overflowed());
    CHECK(refused > 0);
    const int end = slot->finish();
    CHECK(last < static_cast<int>(2 * kQueriesPerSlot));
    CHECK_EQ(end, static_cast<int>(2 * kQueriesPerSlot - 1));
    CHECK_EQ(slot->used(), kQueriesPerSlot);
    slot->publish();
    std::vector<std::uint64_t> ticks(kQueriesPerSlot);
    for (unsigned i = 0; i < kQueriesPerSlot; ++i)
        ticks[i] = i * 10ull;
    Result r;
    CHECK(slot->collect(ticks.data(), kHz, r));
    CHECK(r.state == State::overflow);
    CHECK_NEAR(r.frameMs, (kQueriesPerSlot - 1) * 0.01, 1e-3);
    CHECK_EQ(ms(r, Pass::lights), 0.f);
}

TEST(GpuTimers, TimesOutOfOrderOrWithoutAFrequencyAreBad)
{
    auto slot = std::make_unique<Slot>();
    Result r;
    for (const std::uint64_t frequency : {kHz, std::uint64_t{0}})
    {
        slot->open(2);
        slot->start();
        slot->finish();
        slot->publish();
        const std::uint64_t ticks[] = {frequency ? 5000ull : 0ull, 1000ull};
        CHECK(slot->collect(ticks, frequency, r));
        CHECK(r.state == State::bad);
        CHECK_EQ(r.frameMs, 0.f);
    }
}

TEST(GpuTimers, RunsCutNestedPassesAndKeepViewsAndBatchesApart)
{
    auto slot = std::make_unique<Slot>();
    slot->open(0);
    slot->start(); // 0: rest
    slot->setView(1); // 1: rest of the scope view
    slot->push(Pass::lights, 0); // 2
    slot->push(Pass::cones); // 3
    slot->pop(); // 4: lights, batch 0 again
    slot->setBatch(1); // 5
    slot->pop(); // 6: rest
    slot->setView(0); // 7: rest of the main view
    slot->finish(); // 8
    struct Run
    {
        Pass pass;
        unsigned view, batch, first, end;
    };
    std::vector<Run> runs;
    slot->forEachRun([&](Pass pass, unsigned view, unsigned batch, unsigned first, unsigned end) {
        runs.push_back({pass, view, batch, first, end});
    });
    const Run expected[] = {{Pass::rest, 0, kNoBatch, 0, 1}, {Pass::rest, 1, kNoBatch, 1, 2}, {Pass::lights, 1, 0, 2, 3},
        {Pass::cones, 1, kNoBatch, 3, 4}, {Pass::lights, 1, 0, 4, 5}, {Pass::lights, 1, 1, 5, 6},
        {Pass::rest, 1, kNoBatch, 6, 7}, {Pass::rest, 0, kNoBatch, 7, 8}};
    CHECK_EQ(runs.size(), std::size(expected));
    for (std::size_t i = 0; i < std::min(runs.size(), std::size(expected)); ++i)
    {
        CHECK(runs[i].pass == expected[i].pass);
        CHECK_EQ(runs[i].view, expected[i].view);
        CHECK_EQ(runs[i].batch, expected[i].batch);
        CHECK_EQ(runs[i].first, expected[i].first);
        CHECK_EQ(runs[i].end, expected[i].end);
    }
}

TEST(GpuTimers, ASlotReusedWithoutALiveViewIsReadInOrder)
{
    auto slots = std::make_unique<Slot[]>(kSlots);
    auto& array = *reinterpret_cast<Slot(*)[kSlots]>(slots.get());
    std::vector<std::uint32_t> read;
    const auto retire = [&](unsigned index) {
        Result result;
        const std::uint64_t ticks[2] = {1000, 2000};
        if (array[index].collect(ticks, kHz, result))
            read.push_back(result.frame);
    };
    // One native frame per serial, as the ring hands out its slots.
    const auto frame = [&](std::uint32_t serial, bool live) {
        Slot* slot = acquire(array, serial % kSlots, live, serial, retire);
        CHECK_EQ(slot != nullptr, live);
        if (!slot)
            return;
        slot->start();
        slot->finish();
        slot->publish();
    };
    frame(0, true);
    frame(1, true);
    frame(2, true);
    frame(3, false); // frame 0's slot, no live view
    CHECK_EQ(read.size(), std::size_t{1});
    CHECK(!array[0].pending());
    frame(4, true);
    frame(5, false);
    frame(6, true);
    const std::vector<std::uint32_t> expected{0, 1, 2};
    CHECK_EQ(read.size(), std::size_t{3});
    for (std::size_t i = 0; i < std::min(read.size(), expected.size()); ++i)
        CHECK_EQ(read[i], expected[i]);
    frame(7, true); // frame 4 is read when its slot comes round again
    CHECK_EQ(read.size(), std::size_t{4});
    CHECK_EQ(read.back(), 4u);
}

TEST(GpuTimers, OnlyFramesOfTheLiveCaptureGoToAProfiler)
{
    auto slot = std::make_unique<Slot>();
    const auto ran = [&](bool connected, std::uint64_t connection) {
        slot->open(0);
        slot->start();
        slot->executing({123, connection, connected});
        slot->finish();
        slot->publish();
    };
    // Submitted before anybody connected, read after: not this capture's.
    ran(false, 0);
    CHECK(!slot->sameCapture(true, 1));
    // Submitted and read within one connection.
    ran(true, 1);
    CHECK(slot->sameCapture(true, 1));
    CHECK_EQ(slot->submitted().cpuTime, 123);
    CHECK(!slot->sameCapture(false, 1)); // disconnected by now
    CHECK(!slot->sameCapture(true, 2)); // a second connection
    // A new recording forgets the old stamp.
    slot->open(0);
    CHECK(!slot->sameCapture(true, 1));
}
