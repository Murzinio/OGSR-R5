// Queues complete and live level views for the native DX12 backend, with an optional single-draw
// fault for diagnostics and receipts that report why a live view was rejected.
#pragma once

#include <cstdint>

#include "../../Include/level_checked.h"
#include "../../Include/level_view.h"

namespace r5
{

// Fault injection for one level draw: omit or shift a single draw for diagnostics.
enum class LevelDrawFaultKind : std::uint8_t
{
    None = 0,
    Omit,
    Shift,
};

// One injected fault and the draw ordinal it applies to.
struct LevelDrawFault
{
    LevelDrawFaultKind kind = LevelDrawFaultKind::None;
    std::uint32_t omitOrdinal = 0;
};

// Optional fault for one view submission.
struct LevelDrawOptions
{
    LevelDrawFault fault{};
};

// Copies a complete view into bounded backend-owned storage. Returns true only after the copy succeeds.
bool enqueueLevelView(const level_view::View& view, const LevelDrawOptions& options = {});

// Drops live views whose producer went away. An accepted sampled view has a non-empty directory; an empty directory records no image evidence.
void discardOrphanLiveViews();
// Highest per-frame upload arena use and its page count since start.
void levelArenaPeak(unsigned long long& bytes, unsigned& pages);
unsigned long long levelArenaLast(); // use of the last recorded frame
// Enqueues a live view for the current frame. Returns false when the backend is inactive.
bool enqueueLiveView(const level_checked::Sealed& sealed);

// After a failed enqueueLiveView, reports the first rejecting guard name, its draw ordinal (-1 when none), and the sticky backend error.
void liveRejectInfo(const char** guard, int* ordinal, long* hr);

// Receipt of the latest successful live present.
struct LevelLivePresent
{
    std::uint32_t deviceFrame = 0;
    std::uint32_t playFrame = 0;
    std::uint32_t mainDraws = 0;
    std::uint64_t mainDigest = 0;
    bool hasPip = false;
    std::uint32_t pipDraws = 0;
    std::uint64_t pipDigest = 0;
    // Latest folded per-frame exposure.
    bool exposureValid = false;
    std::uint32_t exposureFrame = 0;
    std::uint32_t exposureGeneration = 0;
    float exposureMeasured = 0.f;
    float exposureAdapted = 0.f;
    float exposureScale = 1.f;
};

// Consumes the receipt of the latest successful live Present. Returns false
// when the preceding present used the legacy compose/import path.
bool takeLivePresent(LevelLivePresent& out);
// QueryPerformanceCounter value taken when the last Present returned; 0 when none. Reading clears it.
long long takePresentTicks() noexcept;

} // namespace r5
