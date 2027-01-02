// r5_creations.cpp - which D3D12 objects play creates (r5_creations.h).
//
// The creation methods of the device's vtable are replaced, so that no call site is missed. Command
// lists are left out: r5_audit.cpp replaces that slot under -r5_audit, and play creates none.
// Author: Claude Sonnet 5.6 (claude-sonnet-5-6), 2 January 2027.

#ifndef NOMINMAX
#define NOMINMAX
#endif
#define CINTERFACE // vtable layouts as C structs: slot index = offsetof / 8

#include <windows.h>
#include <d3d12.h>
#include <intrin.h>

#include <cstddef>
#include <cstdio>
#include <cstring>

#include "../../Include/r5_creations.h"
#include "../../Include/r5_diag_gate.h"
#include "../../Include/r5_timing.h"
#include "../../xrCore/stacktrace_collector.h"

namespace r5_creations
{
namespace
{
thread_local Totals g_thread;
bool g_stacks = false; // -r5_creation_stacks

constexpr double kSlowMs = 2.0;

// One line for a creation call over 2 ms: the caller as module and offset, to be named offline with
// the PDB. With -r5_creation_stacks the whole stack follows; naming it takes over 100 ms and changes
// the working directory meanwhile, so such a run is no measurement.
void report(const char* method, double ms, const void* caller) noexcept
{
    char path[MAX_PATH] = "?";
    HMODULE module = nullptr;
    unsigned long long offset = reinterpret_cast<unsigned long long>(caller);
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
            static_cast<LPCSTR>(caller), &module) &&
        GetModuleFileNameA(module, path, MAX_PATH))
        offset -= reinterpret_cast<unsigned long long>(module);
    const char* const slash = std::strrchr(path, '\\');
    const auto state = r5_timing::state();
    char line[200];
    std::snprintf(line, sizeof(line), "R5CREATE %u %d %s ms=%.3f at=%.64s+0x%llx", state.frame, state.play, method, ms,
        slash ? slash + 1 : path, offset);
    r5_timing::log(line);
    if (!g_stacks)
        return;
    try
    {
        r5_timing::log(BuildStackTrace(line).c_str());
    }
    catch (...)
    {
    }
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

// One replaced method.
template <unsigned Slot, class Fn> struct Thunk;
template <unsigned Slot, class Self, class... A> struct Thunk<Slot, HRESULT(STDMETHODCALLTYPE*)(Self*, A...)>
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
        }
        if (ms > kSlowMs)
            report(method, ms, _ReturnAddress());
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
#define R5_HOOK(Vtbl, Name) Thunk<R5_SLOT(Vtbl, Name), decltype(Vtbl::Name)>::install(vtable, #Name)

void install(ID3D12Device* device)
{
    if (!device || !r5_timing::csvOn())
        return;
    g_stacks = r5_diag_gate::has("-r5_creation_stacks");
    void** vtable = *reinterpret_cast<void***>(device);
    R5_HOOK(ID3D12DeviceVtbl, CreateCommandAllocator);
    R5_HOOK(ID3D12DeviceVtbl, CreateGraphicsPipelineState);
    R5_HOOK(ID3D12DeviceVtbl, CreateComputePipelineState);
    R5_HOOK(ID3D12DeviceVtbl, CreateDescriptorHeap);
    R5_HOOK(ID3D12DeviceVtbl, CreateRootSignature);
    R5_HOOK(ID3D12DeviceVtbl, CreateCommittedResource);
    R5_HOOK(ID3D12DeviceVtbl, CreateHeap);
    R5_HOOK(ID3D12DeviceVtbl, CreatePlacedResource);
    R5_HOOK(ID3D12DeviceVtbl, CreateReservedResource);
    R5_HOOK(ID3D12DeviceVtbl, CreateFence);
    R5_HOOK(ID3D12DeviceVtbl, CreateQueryHeap);
    R5_HOOK(ID3D12DeviceVtbl, CreateCommandSignature);
    ID3D12Device2* newer = nullptr;
    if (SUCCEEDED(device->lpVtbl->QueryInterface(device, IID_ID3D12Device2, reinterpret_cast<void**>(&newer))))
    {
        vtable = *reinterpret_cast<void***>(newer);
        R5_HOOK(ID3D12Device2Vtbl, CreatePipelineState);
        newer->lpVtbl->Release(newer);
    }
}

#undef R5_HOOK
#undef R5_SLOT

Totals thread() noexcept { return g_thread; }
} // namespace r5_creations
