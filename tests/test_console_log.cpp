// The console's log lines around `clear` (Include/console_log_view.h): scrolling an empty log, drawing it,
// and a line that repeats the one logged before the clear.
// Author: claude-sonnet-5-6.
#include "mini_test.h"

#include "../ogsr_engine/Include/console_log_view.h"

#include <atomic>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace
{
struct Log
{
    std::vector<std::string> lines;
    std::string last;
    int repeats = 0;
    void add(const std::string& line) { console_log::append(lines, last, repeats, line); }
};
} // namespace

TEST(ConsoleLog, ARepeatedLineIsCounted)
{
    Log log;
    log.add("x");
    log.add("x");
    log.add("x");
    log.add("y");
    CHECK_EQ(log.lines.size(), 2u);
    CHECK_EQ(log.lines[0], std::string("x [3]"));
    CHECK_EQ(log.lines[1], std::string("y"));
}

// Logged, cleared, logged again: before, the folding erased the last element of an empty list.
TEST(ConsoleLog, ARepeatAfterAClearIsANewLine)
{
    Log log;
    log.add("x");
    log.add("x");
    log.lines.clear();
    log.add("x");
    CHECK_EQ(log.lines.size(), 1u);
    CHECK_EQ(log.lines[0], std::string("x"));
    log.add("x");
    CHECK_EQ(log.lines[0], std::string("x [2]"));
}

// Page Up (one line back) and Ctrl+Page Up (the oldest) after a clear, and what is drawn then.
TEST(ConsoleLog, ScrollingAnEmptyLogStaysAtTheStart)
{
    CHECK_EQ(console_log::clampScroll(0 + 1, 0), 0);
    CHECK_EQ(console_log::clampScroll(1 << 30, 0), 0);
    CHECK_EQ(console_log::newestShown(0, 0), -1);
    CHECK_EQ(console_log::newestShown(0, -1), -1);
    // A line added after a clear while the console was scrolled back: never past the end.
    CHECK_EQ(console_log::newestShown(1, -1), 0);
    CHECK_EQ(console_log::newestShown(1, 50), 0);
    CHECK_EQ(console_log::clampScroll(1 << 30, 5), 4);
    CHECK_EQ(console_log::newestShown(5, 4), 0);
    CHECK_EQ(console_log::newestShown(5, 1), 3);
}

// The console reads and clears while another thread logs, both under the lock.
TEST(ConsoleLog, ClearingAndScrollingBesideAWriter)
{
    Log log;
    std::mutex lock;
    std::atomic<bool> done{false};
    std::thread writer([&] {
        for (int i = 0; i < 20000; ++i)
        {
            const std::scoped_lock held(lock);
            log.add(i % 3 ? "same" : "other");
        }
        done = true;
    });
    bool inside = true;
    for (int round = 0; !done.load(); ++round)
    {
        const std::scoped_lock held(lock);
        if (round % 5 == 0)
            log.lines.clear();
        const int newest = console_log::newestShown(log.lines.size(), round % 7 - 1);
        inside = inside && newest < static_cast<int>(log.lines.size()) && (newest >= 0) == !log.lines.empty();
    }
    writer.join();
    CHECK(inside);
}
