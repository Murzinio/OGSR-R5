// Non-owning wrapper/hardware shader selections for opt-in Vulkan proof capture.
#pragma once

#include <array>
#include <cstdlib>
#include <mutex>

namespace vkproof
{
// Non-owning pair linking a wrapper shader object to the hardware shader used for proof verification.
struct Bound { const void* wrapper; const void* hardware; };

// Returns true only when OGSR_VK_PROOF is exactly 1, cached on first use.
inline bool active()
{
    // Reads the opt-in environment variable once for the cached activation flag.
    static const bool enabled = [] {
        const char* value = std::getenv("OGSR_VK_PROOF");
        return value && value[0] == '1' && value[1] == '\0';
    }();
    return enabled;
}

// Only the immediate context on the calling thread is represented.
inline thread_local Bound selected_vs{};
inline thread_local Bound selected_ps{};
inline thread_local Bound selected_gs{};

// Deferred (worker) contexts: one slot per context id, guarded by a mutex because the capture
// thread may read a slot while a worker writes it. Only touched when active(). The immediate
// context keeps using the thread_local selection above.
inline constexpr unsigned max_contexts = 64;
// Holds the VS/PS/GS selections for one deferred context slot.
struct ContextSelection { Bound vs, ps, gs; };
inline std::mutex context_guard;
inline std::array<ContextSelection, max_contexts> context_selected{};

// Returns the calling thread’s immediate-context selection for v/p/g, or an empty pair for another stage.
inline Bound bound(char stage)
{
    switch (stage)
    {
    case 'v': return selected_vs;
    case 'p': return selected_ps;
    case 'g': return selected_gs;
    default: return {};
    }
}

// Records an immediate-context wrapper/hardware pair when proof capture is active; other stages are ignored.
inline void select(char stage, const void* wrapper, const void* hardware)
{
    if (!active()) return;
    switch (stage)
    {
    case 'v': selected_vs = {wrapper, hardware}; break;
    case 'p': selected_ps = {wrapper, hardware}; break;
    case 'g': selected_gs = {wrapper, hardware}; break;
    }
}

// Clears all immediate-context stage selections on the calling thread when capture is active.
inline void invalidate()
{
    if (!active()) return;
    selected_vs = {};
    selected_ps = {};
    selected_gs = {};
}

// Returns a deferred context’s stage selection under the mutex, or empty for an invalid id/stage.
inline Bound bound(unsigned contextId, char stage)
{
    if (contextId >= max_contexts) return {};
    std::lock_guard lock(context_guard);
    const auto& slot = context_selected[contextId];
    switch (stage)
    {
    case 'v': return slot.vs;
    case 'p': return slot.ps;
    case 'g': return slot.gs;
    default: return {};
    }
}

// Records a deferred context’s wrapper/hardware pair under the mutex when active and the id is below 64.
inline void select(unsigned contextId, char stage, const void* wrapper, const void* hardware)
{
    if (!active() || contextId >= max_contexts) return;
    std::lock_guard lock(context_guard);
    auto& slot = context_selected[contextId];
    switch (stage)
    {
    case 'v': slot.vs = {wrapper, hardware}; break;
    case 'p': slot.ps = {wrapper, hardware}; break;
    case 'g': slot.gs = {wrapper, hardware}; break;
    }
}

// Clears one deferred context’s VS/PS/GS slot under the mutex when active and the id is valid.
inline void invalidate(unsigned contextId)
{
    if (!active() || contextId >= max_contexts) return;
    std::lock_guard lock(context_guard);
    context_selected[contextId] = {};
}
}
