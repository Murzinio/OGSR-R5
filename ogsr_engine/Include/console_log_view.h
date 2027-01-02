#pragma once
// The log lines the console scrolls and draws (xrCore's LogFile). The console command `clear` empties
// them at any time, so neither the writer nor the console may assume a line is there. The caller holds
// LogFileLock(). Std only (unit tested).
// Author: Claude Sonnet 5.6 (claude-sonnet-5-6), 2 January 2027.

#include <cstddef>
#include <string>

namespace console_log
{
// Appends `line`, or folds it into the newest one with a count when it repeats the last one logged.
// After a clear there is nothing to fold into.
template <class Lines> void append(Lines& lines, std::string& last, int& repeats, const std::string& line)
{
    if (last == line && !lines.empty())
    {
        repeats = repeats == 0 ? 2 : repeats + 1;
        lines.back() = line + " [" + std::to_string(repeats) + "]";
    }
    else
    {
        lines.push_back(line);
        last = line;
        repeats = 0;
    }
}

// The scroll position, counted back from the newest line, kept within `size` lines: 0 with none.
inline int clampScroll(int scroll, std::size_t size) noexcept
{
    if (scroll <= 0 || size == 0)
        return 0;
    const int oldest = static_cast<int>(size) - 1;
    return scroll < oldest ? scroll : oldest;
}

// Index of the newest line to draw at that position, -1 with no line.
inline int newestShown(std::size_t size, int scroll) noexcept
{
    return static_cast<int>(size) - 1 - clampScroll(scroll, size);
}
} // namespace console_log
