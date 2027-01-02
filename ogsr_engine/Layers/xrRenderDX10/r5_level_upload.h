// Registers one native level generation with the DX12 backend: uploads geometry buffers, seals the
// generation, waits before unloading, and reports resource counts and arena peaks for the load.
#pragma once

#include "../../Include/r5_device_idle.h"

#include <cstdint>

namespace r5
{
// Call before touching the device or the swap chain outside present() (N9 T0, Include/r5_device_idle.h).
// The entries below ask themselves; this is for a caller that gets there first.
void deviceIdle(r5_idle::Reason reason) noexcept;
// Starts a new native level generation and resets its arena high-water marks. A generation counter at its limit fails the load instead of wrapping.
bool levelBegin();
// Uploads a vertex or index buffer from the selected geometry set. Use the returned hash only if the upload succeeds.
bool levelBuffer(bool alternate, bool indices, std::uint32_t id,
    const void* src, std::uint32_t bytes, std::uint64_t& verifiedHash);
// Finishes registration. On reload it rejects a stale handle that still resolves, even if the new buffers loaded successfully.
bool levelEnd();
// Waits for the direct queue before releasing level resources. It saves a buffer handle so the next load can test for stale references.
bool levelUnload();
// Drops resident renderer caches after GPU idle. The catalog and textures survive.
bool releaseLiveCaches();
// -r5_gpu_timers: waits for the queue and hands over the timed frames still pending.
bool finishTimers();

// Reports current resource counts and arena peaks for this generation. The fence pair belongs to the last drain and survives the next load. A zero stale flag on the first load means there was no previous handle to check.
struct LevelLife
{
    unsigned long long gen{};
    unsigned long long buffers{};
    unsigned long long geoBytes{};
    unsigned long long textures{};
    unsigned long long texBytes{};
    unsigned long long heaps{};
    unsigned long long targets{};
    unsigned long long fence{};
    unsigned long long completed{};
    unsigned long long arenaBytes{};
    unsigned long long arenaDesc{};
    unsigned long long stale{};
};

// Samples live backend counters on demand.
LevelLife levelLife();
} // namespace r5
