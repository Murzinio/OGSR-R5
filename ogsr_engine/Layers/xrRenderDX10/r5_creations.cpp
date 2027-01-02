// r5_creations.cpp - which D3D12 objects play creates and destroys (r5_creations.h).
//
// The creation methods of the device's vtable are replaced, so that no call site is missed. An object
// learns of its destruction through a private-data interface, which D3D12 releases with it. Command
// lists are left out: r5_audit.cpp replaces that slot under -r5_audit, and play creates none.
// Author: Claude Sonnet 5.6 (claude-sonnet-5-6), 2 January 2027.

#ifndef NOMINMAX
#define NOMINMAX
#endif
#define CINTERFACE // vtable layouts as C structs: slot index = offsetof / 8

#include <windows.h>
#include <d3d12.h>

#include <atomic>
#include <cstddef>
#include <cstdio>
#include <mutex>
#include <string>
#include <unordered_set>

#include "../../Include/r5_creations.h"
#include "../../Include/r5_timing.h"
#include "../../xrCore/stacktrace_collector.h"

namespace r5_creations
{
namespace
{
thread_local Totals g_thread;

constexpr double kSlowMs = 2.0;
constexpr std::size_t kSiteLimit = 64; // different calls named once each

std::mutex g_siteLock;
std::unordered_set<ULONG> g_sites;

// One line for a slow call, and one the first time play reaches a creation from a new place. Only the
// first has the stack: naming it takes over 100 ms, which a later slow call must not pay.
void report(const char* method, double ms)
{
    ULONG site = 0;
    void* frames[16];
    CaptureStackBackTrace(1, 16, frames, &site);
    bool first = false;
    {
        std::scoped_lock guard(g_siteLock);
        first = g_sites.size() < kSiteLimit && g_sites.insert(site).second;
    }
    if (!first && ms <= kSlowMs)
        return;
    const auto state = r5_timing::state();
    char head[160];
    std::snprintf(head, sizeof(head), "R5CREATE %u %d %s %s ms=%.3f at=%08lx", state.frame, state.play,
        ms > kSlowMs ? "slow" : "site", method, ms, site);
    if (first)
        r5_timing::log(BuildStackTrace(head).c_str());
    else
        r5_timing::log(head);
}

// Lives as long as the object that holds it: its last release is the object's destruction.
struct Sentinel
{
    const IUnknownVtbl* lpVtbl;
    std::atomic<ULONG> refs;
};
HRESULT STDMETHODCALLTYPE sentinelQuery(IUnknown* self, REFIID riid, void** out)
{
    if (!out)
        return E_POINTER;
    if (riid != IID_IUnknown)
    {
        *out = nullptr;
        return E_NOINTERFACE;
    }
    self->lpVtbl->AddRef(self);
    *out = self;
    return S_OK;
}
ULONG STDMETHODCALLTYPE sentinelAddRef(IUnknown* self)
{
    return reinterpret_cast<Sentinel*>(self)->refs.fetch_add(1) + 1;
}
ULONG STDMETHODCALLTYPE sentinelRelease(IUnknown* self)
{
    Sentinel* const sentinel = reinterpret_cast<Sentinel*>(self);
    const ULONG left = sentinel->refs.fetch_sub(1) - 1;
    if (!left)
    {
        if (r5_timing::state().play)
        {
            ++g_thread.released;
            r5_timing::csvCount(0, r5_csv::Count::d3d12_releases, 1);
        }
        delete sentinel;
    }
    return left;
}
const IUnknownVtbl g_sentinelVtbl{sentinelQuery, sentinelAddRef, sentinelRelease};
constexpr GUID kSentinelKey{0x6e1f7a52, 0x2c39, 0x4f0b, {0x9a, 0x41, 0x5d, 0x0c, 0x77, 0x2e, 0x13, 0xb8}};

void watch(void* object)
{
    ID3D12Object* const held = static_cast<ID3D12Object*>(object);
    Sentinel* const sentinel = new Sentinel{&g_sentinelVtbl, 1};
    IUnknown* const unknown = reinterpret_cast<IUnknown*>(sentinel);
    held->lpVtbl->SetPrivateDataInterface(held, kSentinelKey, unknown);
    sentinelRelease(unknown);
}

template <class... A> void** lastArgument(A... args)
{
    void** out = nullptr;
    (
        [&out](auto arg) {
            if constexpr (std::is_same_v<decltype(arg), void**>)
                out = arg;
        }(args),
        ...);
    return out;
}

// One replaced method. Released: whether the object's destruction is counted too (a root signature
// can be handed out again for the same blob, which would count a release that never was).
template <unsigned Slot, bool Released, class Fn> struct Thunk;
template <unsigned Slot, bool Released, class Self, class... A>
struct Thunk<Slot, Released, HRESULT(STDMETHODCALLTYPE*)(Self*, A...)>
{
    static inline HRESULT(STDMETHODCALLTYPE* original)(Self*, A...) = nullptr;
    static inline const char* method = nullptr;

    static HRESULT STDMETHODCALLTYPE call(Self* self, A... args)
    {
        if (!r5_timing::state().play)
            return original(self, args...);
        const long long start = r5_timing::ticks();
        const HRESULT hr = original(self, args...);
        const double ms = r5_timing::elapsedMs(start);
        void** const out = lastArgument(args...);
        if (hr == S_OK && out && *out)
        {
            ++g_thread.created;
            g_thread.createMs += ms;
            r5_timing::csvCount(0, r5_csv::Count::d3d12_creations, 1);
            if constexpr (Released)
                watch(*out);
            report(method, ms);
        }
        return hr;
    }

    static void install(void** vtable, const char* name)
    {
        if (original)
            return;
        DWORD protect = 0;
        if (!VirtualProtect(&vtable[Slot], sizeof(void*), PAGE_EXECUTE_READWRITE, &protect))
            return;
        method = name;
        original = reinterpret_cast<decltype(original)>(vtable[Slot]);
        InterlockedExchangePointer(&vtable[Slot], reinterpret_cast<void*>(&call));
        VirtualProtect(&vtable[Slot], sizeof(void*), protect, &protect);
    }
};
} // namespace

#define R5_SLOT(Vtbl, Name) static_cast<unsigned>(offsetof(Vtbl, Name) / sizeof(void*))
#define R5_HOOK(Vtbl, Name, Released) \
    Thunk<R5_SLOT(Vtbl, Name), Released, decltype(Vtbl::Name)>::install(vtable, #Name)

void install(ID3D12Device* device)
{
    if (!device || !r5_timing::csvOn())
        return;
    void** vtable = *reinterpret_cast<void***>(device);
    R5_HOOK(ID3D12DeviceVtbl, CreateCommandAllocator, true);
    R5_HOOK(ID3D12DeviceVtbl, CreateGraphicsPipelineState, true);
    R5_HOOK(ID3D12DeviceVtbl, CreateComputePipelineState, true);
    R5_HOOK(ID3D12DeviceVtbl, CreateDescriptorHeap, true);
    R5_HOOK(ID3D12DeviceVtbl, CreateRootSignature, false);
    R5_HOOK(ID3D12DeviceVtbl, CreateCommittedResource, true);
    R5_HOOK(ID3D12DeviceVtbl, CreateHeap, true);
    R5_HOOK(ID3D12DeviceVtbl, CreatePlacedResource, true);
    R5_HOOK(ID3D12DeviceVtbl, CreateReservedResource, true);
    R5_HOOK(ID3D12DeviceVtbl, CreateFence, true);
    R5_HOOK(ID3D12DeviceVtbl, CreateQueryHeap, true);
    R5_HOOK(ID3D12DeviceVtbl, CreateCommandSignature, true);
    ID3D12Device2* newer = nullptr;
    if (SUCCEEDED(device->lpVtbl->QueryInterface(device, IID_ID3D12Device2, reinterpret_cast<void**>(&newer))))
    {
        vtable = *reinterpret_cast<void***>(newer);
        R5_HOOK(ID3D12Device2Vtbl, CreatePipelineState, true);
        newer->lpVtbl->Release(newer);
    }
}

#undef R5_HOOK
#undef R5_SLOT

Totals thread() noexcept { return g_thread; }
} // namespace r5_creations
