#pragma once
// Tracks refusal severity and retry state for the native interactive renderer.
// Pure logic (std only).

#include <algorithm>
#include <cstdint>
#include <string_view>

namespace level_recover
{
// Content: a draw or stream native cannot build. View: any other failed
// check before submission, the default. fatal: device or backend loss, submission, resources,
// unexpected exceptions, command line; only explicit calls pass it.
enum class Cause
{
    content,
    view,
    fatal
};

// Retains the fatal stop and bounds recoverable view failures per level.
struct Latch
{
    static constexpr std::uint32_t maxViews = 5; // view failures retried per level
    bool terminal{}; // fatal: never retried or cleared
    std::uint32_t views{};

    // Latches a terminal native failure that persists across level reloads.
    void fatal() noexcept { terminal = true; }
    // True when the view may be tried again.
    bool lose(Cause cause) noexcept
    {
        if (cause == Cause::fatal)
            fatal();
        if (cause == Cause::view && views <= maxViews)
            ++views;
        return !terminal && views <= maxViews;
    }
    // Clears the per-level view failure count while preserving any terminal failure.
    void levelLoaded() noexcept { views = 0; }
};

// Returns the shared loss state used by collectors and the live bridge.
inline Latch& latch() noexcept
{
    static Latch value;
    return value;
}

// Tracks nested option parsing so refusals there are handled as terminal.
inline int& parseDepth() noexcept
{
    static int depth = 0;
    return depth;
}

// Held across a once-only command line parse: whatever it refuses can never be built again.
template <class Flag>
struct ParseGuard
{
    const Flag& failed;
    // Tracks a parse scope so a failed parse marks the native view terminal when control leaves it.
    explicit ParseGuard(const Flag& flag) noexcept : failed(flag) { ++parseDepth(); }
    ParseGuard(const ParseGuard&) = delete;
    ~ParseGuard()
    {
        --parseDepth();
        if (failed)
            latch().fatal();
    }
};

// The engine's draw drop, installed by level_recover_bridge.h. Null (tests, no engine) keeps
// every refusal strict, so headers that the tests include need only this file.
using DropHook = bool (*)(const char* family, const char* reason);
inline DropHook& dropHook() noexcept
{
    static DropHook hook = nullptr;
    return hook;
}

// Offers a rejected draw to the configured omission policy.
inline bool drop(const char* family, const char* reason)
{
    return dropHook() && dropHook()(family, reason);
}

// A lost view is tried again after a pause that doubles up to a cap; a level load starts over.
struct Retry
{
    static constexpr std::uint32_t firstMs = 1000u, maxMs = 30000u;
    bool waiting{};
    std::uint32_t delayMs{firstMs};
    std::uint32_t lostAtMs{};
    std::uint32_t waitMs{};
    std::uint32_t losses{};

    // Schedules a retry from the loss time in milliseconds and increases the delay for subsequent losses.
    void lose(std::uint32_t nowMs) noexcept
    {
        waiting = true;
        lostAtMs = nowMs;
        waitMs = delayMs;
        delayMs = std::min(delayMs * 2u, maxMs);
        ++losses;
    }
    // True once, when the pause is over.
    bool due(std::uint32_t nowMs) noexcept
    {
        if (!waiting || nowMs - lostAtMs < waitMs)
            return false;
        waiting = false;
        return true;
    }
    // Resets retry scheduling to its initial delay after recovery.
    void clear() noexcept
    {
        waiting = false;
        delayMs = firstMs;
    }
};

// Diagnostic switch -n8_inject=<step>[,<step>...]: each named step refuses once per process.
enum class Step : unsigned
{
    draw,
    stream,
    view,
    terminal
};

// Stores the private test faults armed for the current launch and consumes each at most once.
struct Injection
{
    unsigned armed{};

    // Parses the opt-in fault list from command-line text.
    static Injection parse(std::string_view commandLine) noexcept
    {
        Injection result;
        constexpr std::string_view flag = "-n8_inject=";
        const auto at = commandLine.find(flag);
        if (at == std::string_view::npos)
            return result;
        std::string_view list = commandLine.substr(at + flag.size());
        list = list.substr(0, list.find(' '));
        constexpr std::string_view names[] = {"draw", "stream", "view", "terminal"};
        while (!list.empty())
        {
            const auto comma = list.find(',');
            const auto name = list.substr(0, comma);
            for (unsigned i = 0; i < 4; ++i)
                if (name == names[i])
                    result.armed |= 1u << i;
            list = comma == std::string_view::npos ? std::string_view{} : list.substr(comma + 1);
        }
        return result;
    }

    // Returns and clears the requested step's armed bit.
    bool take(Step step) noexcept
    {
        const unsigned bit = 1u << static_cast<unsigned>(step);
        if (!(armed & bit))
            return false;
        armed &= ~bit;
        return true;
    }
};
} // namespace level_recover
