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
    slot->setView(1);
    slot->push(Pass::lights); // 6000, scope view
    slot->pop();             // 6400
    slot->finish();          // 7000
    slot->publish();
    const std::uint64_t ticks[] = {0, 1000, 3000, 3500, 5000, 6000, 6400, 7000};
    CHECK_EQ(slot->used(), 8u);
    Result r;
    CHECK(slot->collect(ticks, kHz, r));
    CHECK(r.state == State::ok);
    CHECK_EQ(r.frame, 41u);
    CHECK_NEAR(r.frameMs, 7.0, 1e-4);
    CHECK_NEAR(ms(r, Pass::lights), 3.5, 1e-4);
    CHECK_NEAR(ms(r, Pass::cones), 0.5, 1e-4);
    CHECK_NEAR(ms(r, Pass::lights, 1), 0.4, 1e-4);
    CHECK_NEAR(ms(r, Pass::rest), 2.6, 1e-4); // the gaps between passes, always on the main view
    double sum = 0;
    for (unsigned v = 0; v < kViews; ++v)
        for (std::size_t p = 0; p < kPassCount; ++p)
            sum += r.ms[v][p];
    CHECK_NEAR(sum, r.frameMs, 1e-4);
    CHECK_EQ(ms(r, Pass::rest, 1), 0.f);
    CHECK(r.viewUsed[0] && r.viewUsed[1]);
    CHECK(!slot->collect(ticks, kHz, r)); // never read twice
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
