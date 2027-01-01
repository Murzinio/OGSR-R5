#pragma once
// R5 native DX12: when a finished picture is copied aside for screenshots and save pictures (N9
// candidate 7a). A present keeps a copy only while somebody waits for one. A screenshot asked for
// without a fresh copy runs right after the next present. Main thread only; no engine or GPU code.
// -r5_present_copy_always (with -r5_diag) copies every present, as before.
// Author: Claude Sonnet 5.6 (claude-sonnet-5-6, Claude Code), 1 January 2027.

#include <functional>
#include <utility>
#include <vector>

namespace present_copy
{
// Presents copied after expect(). A save picture is taken two frames after it is asked for.
inline constexpr unsigned kExpectedPresents = 8;

struct State
{
    bool presented = false; // a present succeeded since the reset
    bool fresh = false;     // the kept copy is the newest present
    unsigned expected = 0;  // presents still to be copied
    std::vector<std::function<void()>> waiting;

    // A capture is coming: keep the next presents.
    void expect() noexcept { expected = kExpectedPresents; }
    bool wanted() const noexcept { return expected != 0 || !waiting.empty(); }
    // A capture asked for now has to wait for a present. False before the first present since a
    // reset: there the capture fails at once and the caller skips it.
    bool mustWait() const noexcept { return presented && !fresh; }
    void onPresent(bool copied) noexcept
    {
        presented = true;
        fresh = copied;
        if (expected)
            --expected;
    }
    // Resize and device reset: the kept copy is gone. Waiting captures stay for the next present.
    void reset() noexcept { presented = fresh = false; }
    // Runs the waiting captures once their copy is there.
    void run()
    {
        if (!fresh || waiting.empty())
            return;
        std::vector<std::function<void()>> now;
        now.swap(waiting);
        for (const auto& capture : now)
            capture();
    }
};

// A view's images that are read by copy after its passes. A sampled view is captured whole; without
// a grade pass the main view's colour is the picture that goes to the back buffer.
inline constexpr unsigned kId = 1, kColor = 2, kDepth = 4;
inline constexpr unsigned attachments(bool always, bool sampled, bool graded, bool pip) noexcept
{
    if (always || sampled)
        return kId | kColor | kDepth;
    return !graded && !pip ? kColor : 0u;
}

inline State& state()
{
    static State instance;
    return instance;
}
} // namespace present_copy
