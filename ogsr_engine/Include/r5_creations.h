#pragma once
// Counts the D3D12 objects created in play, and names the callers of slow creations. Only with
// -r5_gpu_timers; docs/dx12/GPU_TIMERS.md. Implementation: Layers/xrRenderDX10/r5_creations.cpp.
// Author: Claude Sonnet 5.6 (claude-sonnet-5-6), 2 January 2027.

struct ID3D12Device;

namespace r5_creations
{
// Once, for the engine's device, before it creates anything of a level.
void install(ID3D12Device* device);

// What the calling thread has created in play so far. createMs: time inside the
// creation calls.
struct Totals
{
    unsigned long long created = 0;
    double createMs = 0.0;
};
Totals thread() noexcept;
} // namespace r5_creations
