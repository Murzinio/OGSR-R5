// r5_device.cpp — standalone D3D11on12 device bridge ("r5").
//
// Standalone: no PCH (compile with PrecompiledHeader=NotUsing), no engine
// includes, only the Windows SDK. C++20. Link d3d12.lib, d3d11.lib,
// dxgi.lib (pragma below). See r5_device.h for the ownership contract.
//
// One direct queue orders both APIs. For gameplay only, unwrap the
// 11On12 texture, consume it, then return it with the submission fence.
// Native yard frames never check out the compatibility texture.

#include "r5_device.h"
#include "../../Include/r5_posted_frame.h"
#include "../../Include/r5_diag_gate.h"
#include "../../Include/r5_fix_switches.h"
#include "../../Include/r5_audit.h"
#include "../../Include/r5_creations.h"
#include "../../Include/r5_device_idle.h"
#include "../../Include/r5_main_gate.h"
#include "../../Include/level_ui.h"
#include "r5_native_ui.h"
#include "r5_level_draw.h"
#include "r5_level_upload.h"
#include "r5_texture_upload.h"
#include "r5_native_draw.h"
#include "r5_native_frames.h"
#include "r5_native_level.h"
#include "r5_native_level_draw.h"
#include "r5_native_live.h"
#include "r5_native_probe.h"
#include "r5_native_textures.h"
#include "r5_native_timers.h"
#include "r5_scene.h"

#include <windows.h>
#include "../xrRenderPC_R4/level_interactive.h"
#include "r5_preview_label.h"
#include <algorithm>
#include <cassert>
#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <cwchar>
#include <limits>
#include <memory>
#include <new>
#include <vector>

#include <d3d11on12.h>
#include <d3d12sdklayers.h> // ID3D12Debug / ID3D12InfoQueue (debug path only)
#include <tracy/Tracy.hpp>
#include <shellapi.h> // 2H: -r5_debug_inject argv scan
#include <wrl/client.h>

#pragma comment(lib, "d3d12.lib")
#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dxgi.lib")
#pragma comment(lib, "d3dcompiler.lib") // Draw::init FXC VS/PS compile

namespace r5
{
// Native UI uses one slot per swap-chain index, retired by
// the per-index fence wait at the top of present().
static_assert(native::kUiSlots == kMaxBuffers, "UI slots must match swap-chain slots");
namespace
{

using Microsoft::WRL::ComPtr;

// All bridge state. Render-thread only; no locks by design (the engine
// calls create/surface/present/drain/destroy from its render thread).
struct State
{
    bool idleFailed = false; // the last drain did not reach an idle queue
    r5_idle::Owner owner; // who may use the device outside present()
    // -r5_render_thread=sync: everything below present() runs on it (N9 T1). It keeps its own state, so
    // the end of the program doesn't wait for it.
    r5_render::Thread renderThread;
    r5_render::Mode renderMode = r5_render::Mode::off;
    void (*refuse)(const char* reason) = nullptr; // ends the game after a failed join
    unsigned long long renderJobs = 0; // of the stopped thread
    double renderHandoff = 0;          // its cost per job, microseconds
    ComPtr<ID3D12Device> device12;
    ComPtr<ID3D12CommandQueue> directQueue;
    ComPtr<ID3D11Device> device11;
    ComPtr<ID3D11DeviceContext> immediateContext;
    ComPtr<ID3D11On12Device2> on12;
    ComPtr<ID3D12Fence> fence;
    HANDLE fenceEvent = nullptr;
    unsigned long long fenceNext = 1; // next value to signal; 0 = "no work"
    unsigned long long indexFence[kMaxBuffers] = {}; // per swapchain index
    ComPtr<ID3D12CommandAllocator> allocator[kMaxBuffers];
    ComPtr<ID3D12GraphicsCommandList> list;
    ComPtr<ID3D12DescriptorHeap> blankRtvHeap;
    UINT blankRtvStride = 0;
    ComPtr<ID3D11Texture2D> surface11;
    unsigned width = 0, height = 0;
    bool debug = false;
    // Native-only: copy of the last presented image, at rest in COPY_DEST.
    ComPtr<ID3D12Resource> lastPresent;
    // Set by the recorder, asked on the main thread without a join (waitingForFirstPresent).
    std::atomic<bool> lastPresentValid{false};
    bool worldSinceReset = false; // a native world frame was presented
    UINT64 debugSeen = 0; // info-queue messages debugStatus has reported
    // Hybrid native ring (N1): independent per-slot allocators, lists and
    // proof buffers. Active only after createNativeHybrid(); shares the
    // single directQueue and the one monotonic fenceNext timeline above.
    NativeFrames native;
    // Native memory exercise: per-slot arenas plus one device registry,
    // recorded on the slot's open native list every hybrid frame.
    native::Probe probe;
    // Level geometry has its own registry and arena, retained independently
    // of the native frame ring and across resize drains.
    native::LevelUpload level;
    native::LevelDiagnostic levelDraw;
    native::LevelLive levelLive;
    // The main thread's side: the frame being queued, and what it last saw of the recorder's results.
    native::LevelLive::Intake intake;
    // T2 (`on`): the one frame handed to the render thread without waiting, its swap chain and the audit
    // phase of the hand-over. The job writes the packet and the result; the main thread touches them only
    // after a join.
    r5_render::PostedFrame<FramePacket, FrameResult> posted;
    ComPtr<IDXGISwapChain3> postedChain;
    r5_audit::Context postedAudit{};
    void (*consume)() = nullptr; // collects a finished frame (dx10HW.cpp)
    unsigned long long seenArenaPeakBytes = 0;
    unsigned long long seenArenaLastBytes = 0;
    unsigned seenArenaPeakPages = 0;
    native::GpuTimers timers; // -r5_gpu_timers only; made at the first timed frame
    bool timersFailed = false;
    unsigned long long timerOverflows = 0;
    std::unique_ptr<native::LevelLive> prepared; // pipelines only, never recorded (lead 480)
    float preparedMipBias = 0.f;
    unsigned preparedGeneration = 0;
    DXGI_FORMAT lastLiveOutputFormat = DXGI_FORMAT_UNKNOWN;
    // Draws the flat HUD/menu overlay into the swap-chain
    // output after the world copy or blank clear, on native no-import only.
    native::NativeUi levelUi;
    // 3D PDA screen: its own presenter and a display-size texture that the
    // next frame's screen material samples (R4 rt_second_vp).
    native::NativeUi pdaUi;
    ComPtr<ID3D12Resource> pdaScreen;
    PreviewLabel previewLabel;
    native::TextureUpload levelTextures;
    // Native draw probe: one tiny offscreen draw per hybrid frame sampling the
    // memory probe texture; the PSO cache survives resize.
    native::Draw draw;
    bool nativeActive = false;
    bool nativeOnly = false;
    LevelPathCounters levelPath{};
    // N5 level-life evidence (M2/M3): device-wide generation counter, the
    // per-generation arena high-water, the most recent measured unload/drain
    // fence plus the actual completed value at that wait, and the first
    // buffer handle captured before unload for the stale-rejection proof at
    // the next successful levelEnd. The explicit bool keeps the captured
    // handle's validity independent of registry state across the unload.
    unsigned long long lifeGen = 0;
    unsigned long long lifeArenaBytes = 0;
    unsigned long long arenaPeakBytes = 0;
    unsigned long long arenaLastBytes = 0;
    unsigned arenaPeakPages = 0;
    unsigned long long lifeArenaDesc = 0;
    unsigned long long lifeFence = 0;
    unsigned long long lifeCompleted = 0;
    unsigned long long lifeStale = 0;
    native::Handle lifePrevHandle{};
    bool lifePrevValid = false;
};

// A timeout without device removal leaves objects the GPU may still read, so
// destroy() keeps them and the static destructor must not release them either.
bool abandonedAtExit = false;
struct Holder // Owns placement-constructed bridge state and allows unsafe device teardown to leave it to process exit.
{
    alignas(State) unsigned char bytes[sizeof(State)];
    Holder() { new (bytes) State; } // Constructs the bridge state inside its static lifetime storage.
    ~Holder() // Destroys the state unless a failed idle wait required retaining resources until process exit.
    {
        if (!abandonedAtExit)
            std::launder(reinterpret_cast<State*>(bytes))->~State();
    }
} holder;
State& g = *std::launder(reinterpret_cast<State*>(holder.bytes));

// A retired frame's pass times go to the CSV.
void timedFrame(const r5_gpu::Result& result)
{
    r5_timing::csvGpu(result);
    if (result.state != r5_gpu::State::overflow)
        return;
    const unsigned long long n = ++g.timerOverflows;
    if ((n & (n - 1)) != 0) // 1st, 2nd, 4th, ...
        return;
    char line[160];
    sprintf_s(line, "R5GPUTIMERS overflow frame=%u count=%llu queries_per_slot=%u", result.frame, n,
        r5_gpu::kQueriesPerSlot);
    r5_timing::log(line);
}

// Starts the pass timers of this live frame. A failure only leaves the GPU columns empty.
void openTimers(unsigned slot, ID3D12GraphicsCommandList* list)
{
    if (!r5_timing::csvOn() || g.timersFailed)
        return;
    if (!g.timers.ready())
    {
        const HRESULT hr = g.timers.init(g.device12.Get(), g.directQueue.Get(), &timedFrame);
        char line[160];
        if (FAILED(hr))
            sprintf_s(line, "R5GPUTIMERS failed hr=0x%08lx", static_cast<unsigned long>(hr));
        else
            sprintf_s(line, "R5GPUTIMERS on frequency=%llu queries_per_slot=%u", g.timers.frequency(),
                r5_gpu::kQueriesPerSlot);
        r5_timing::log(line);
        g.timersFailed = FAILED(hr);
        if (g.timersFailed)
            return;
    }
    g.timers.acquire(slot, true, r5_timing::state().frame, list);
}

// A native frame without a live view: the slot's last frame is still read now, in order.
void retireTimers(unsigned slot, ID3D12GraphicsCommandList* list)
{
    g.timers.acquire(slot, false, 0, list);
}

#if defined(OGSR_PRIVATE_FAULT)
// Private fault build only: -r5_fault=<close|signal|history|exposure|commit|wait|
// present|removed|drainwait|destroywait|bothwait>, fired from present number
// -r5_fault_at=<n> (200), once (bothwait: once in drain and once in destroy).
// -r5_fault_public leaves a failed present to the shipped R_CHK exit.
struct Fault
{
    char name[16]{};
    unsigned long long at = 200, presents = 0;
    bool fired = false, firedSecond = false, publicExit = false;
    Fault() // Reads the private fault selection and trigger frame from launch arguments.
    {
        const std::string fault = r5_diag_gate::after("-r5_fault=");
        fault.copy(name, sizeof name - 1);
        const std::string when = r5_diag_gate::after("-r5_fault_at=");
        if (!when.empty())
            at = _strtoui64(when.c_str(), nullptr, 10);
        publicExit = r5_diag_gate::has("-r5_fault_public");
    }
};
Fault& fault()
{
    static Fault f;
    return f;
}
bool faultHere(const char* name) // Tests whether the current operation should raise the configured private fault.
{
    Fault& f = fault();
    if (f.presents < f.at)
        return false;
    const bool second = std::strcmp(f.name, "bothwait") == 0 && std::strcmp(name, "destroywait") == 0;
    const bool first = std::strcmp(f.name, "bothwait") == 0 ? std::strcmp(name, "drainwait") == 0
                                                             : std::strcmp(f.name, name) == 0;
    if (second && !f.firedSecond)
        return f.firedSecond = true;
    if (!first || f.fired)
        return false;
    return f.fired = true;
}
#define R5_FAULT(name, hr, code) \
    if (faultHere(name))         \
    hr = (code)
#else
#define R5_FAULT(name, hr, code) static_cast<void>(0)
#endif

// A fresh device starts a fresh level-life history (first levelBegin is
// generation 1). Called from both create paths at commit time.
void resetLevelLife()
{
    g.idleFailed = false;
    g.lifeGen = 0;
    g.lifeArenaBytes = 0;
    g.lifeArenaDesc = 0;
    g.lifeFence = 0;
    g.lifeCompleted = 0;
    g.lifeStale = 0;
    g.lifePrevHandle = {};
    g.lifePrevValid = false;
}

// Defined below; createCore runs before them.
HRESULT EnableDebugLayer();
HRESULT ArmInfoQueue(ID3D12Device* device);
HRESULT ArmHybridInfoQueue(ID3D12Device* device);

// Native-owned core: the D3D12 device, the single DIRECT queue, the fence
// and its event. Built before any legacy service attaches (hybrid) or any
// 11On12 work runs (legacy). Locals commit to the caller on success only.
struct Core
{
    ComPtr<ID3D12Device> device12;
    ComPtr<ID3D12CommandQueue> directQueue;
    ComPtr<ID3D12Fence> fence;
    HANDLE event = nullptr;
};

// Legacy attach: the 11On12 device, its context, the per-swapchain-index
// allocators and the shared compose list. Identical for create() and
// createNativeHybrid(); the hybrid R4 world, loading, UI and compose keep
// running on exactly this.
struct Legacy
{
    ComPtr<ID3D11Device> device11;
    ComPtr<ID3D11DeviceContext> immediateContext;
    ComPtr<ID3D11On12Device2> on12;
    ComPtr<ID3D12CommandAllocator> allocator[kMaxBuffers];
    ComPtr<ID3D12GraphicsCommandList> list;
};
// Closes the uncommitted core's fence event when creation rolls back.
void closeCoreEvent(Core& core)
{
    if (core.event)
    {
        CloseHandle(core.event);
        core.event = nullptr;
    }
}

// Device + queue + fence + event. The debug layer must be requested BEFORE
// D3D12CreateDevice; a requested-but-unavailable layer fails closed.
HRESULT createCore(IDXGIAdapter* adapter, bool wantDebug, Core& core)
{
    if (wantDebug)
    {
        if (const HRESULT hr = EnableDebugLayer(); FAILED(hr))
            return hr;
    }

    ComPtr<ID3D12Device> device12;
    HRESULT hr = D3D12CreateDevice(
        adapter, D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&device12));
    if (FAILED(hr))
        return hr;

#if defined(OGSR_DIAG_BGMODE)
    // Diagnosis build only (lead item 188): R5_DIAG_BG=disable|intrusive sets
    // the driver's background processing before any pipeline or work.
    {
        char mode[16]{};
        const DWORD length = r5_diag_gate::envA("R5_DIAG_BG", mode, sizeof(mode));
        if (length > 0 && length < sizeof(mode))
        {
            ComPtr<ID3D12Device6> device6;
            HRESULT bg = device12.As(&device6);
            BOOL further = FALSE;
            if (SUCCEEDED(bg))
                bg = device6->SetBackgroundProcessingMode(std::strcmp(mode, "intrusive") == 0
                        ? D3D12_BACKGROUND_PROCESSING_MODE_ALLOW_INTRUSIVE_MEASUREMENTS
                        : D3D12_BACKGROUND_PROCESSING_MODE_DISABLE_PROFILING_BY_SYSTEM,
                    D3D12_MEASUREMENTS_ACTION_KEEP_ALL, nullptr, &further);
            // This file has no engine log; the launcher captures stderr.
            char line[96];
            const int size = wsprintfA(line, "R5BGMODE mode=%s hr=0x%08lx\r\n", mode, static_cast<unsigned long>(bg));
            DWORD written = 0;
            WriteFile(GetStdHandle(STD_ERROR_HANDLE), line, static_cast<DWORD>(size), &written, nullptr);
        }
    }
#endif

    if (wantDebug)
    {
        if (hr = ArmInfoQueue(device12.Get()); FAILED(hr))
            return hr;
    }

    D3D12_COMMAND_QUEUE_DESC queueDesc = {};
    queueDesc.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
    ComPtr<ID3D12CommandQueue> directQueue;
    hr = device12->CreateCommandQueue(&queueDesc, IID_PPV_ARGS(&directQueue));
    if (FAILED(hr))
        return hr;

    ComPtr<ID3D12Fence> fence;
    hr = device12->CreateFence(
        0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence));
    if (FAILED(hr))
        return hr;

    const HANDLE event =
        CreateEventEx(nullptr, nullptr, 0, EVENT_ALL_ACCESS);
    if (!event)
        return HRESULT_FROM_WIN32(GetLastError());

    r5_audit::installQueue(directQueue.Get());
    r5_creations::install(device12.Get());

    core.device12 = device12;
    core.directQueue = directQueue;
    core.fence = fence;
    core.event = event;
    return S_OK;
}

// 11On12 device + per-index allocators + shared compose list on top of the
// native-owned core. `chosen` receives the picked D3D11 feature level.
HRESULT attachLegacy(const Core& core, unsigned flags, Legacy& legacy,
    D3D_FEATURE_LEVEL& chosen)
{
    // Feature levels 11_1 first, then 11_0 — the 11on12 device picks the
    // highest the adapter supports.
    constexpr D3D_FEATURE_LEVEL kLevels[] = {
        D3D_FEATURE_LEVEL_11_1,
        D3D_FEATURE_LEVEL_11_0,
    };
    IUnknown* const queues[] = { core.directQueue.Get() };
    ComPtr<ID3D11Device> outDevice;
    ComPtr<ID3D11DeviceContext> outContext;
    chosen = D3D_FEATURE_LEVEL_11_0;
    r5_audit::count(r5_audit::Id::On12);
    HRESULT hr = D3D11On12CreateDevice(core.device12.Get(),
        static_cast<D3D11_CREATE_DEVICE_FLAG>(flags), kLevels,
        sizeof(kLevels) / sizeof(kLevels[0]), queues, 1, 0, &outDevice,
        &outContext, &chosen);
    if (FAILED(hr))
        return hr;
    r5_audit::installD3D11(outDevice.Get(), outContext.Get());

    ComPtr<ID3D11On12Device2> on12;
    hr = outDevice.As(&on12);
    if (FAILED(hr))
        return hr;

    ComPtr<ID3D12CommandAllocator> allocator[kMaxBuffers];
    for (unsigned i = 0; i < kMaxBuffers; ++i)
    {
        hr = core.device12->CreateCommandAllocator(
            D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&allocator[i]));
        if (FAILED(hr))
            return hr;
    }

    ComPtr<ID3D12GraphicsCommandList> list;
    hr = core.device12->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT,
        allocator[0].Get(), nullptr, IID_PPV_ARGS(&list));
    if (FAILED(hr))
        return hr;
    // New lists are open; start closed so every present() begins with a
    // Reset regardless of history.
    hr = list->Close();
    if (FAILED(hr))
        return hr;

    legacy.device11 = outDevice;
    legacy.immediateContext = outContext;
    legacy.on12 = on12;
    for (unsigned i = 0; i < kMaxBuffers; ++i)
        legacy.allocator[i] = allocator[i];
    legacy.list = list;
    return S_OK;
}

// Native-only presentation lists. These are the same D3D12 allocator/list
// objects used by the hybrid compose path, but no D3D11 object is attached.
HRESULT attachNativePresentation(const Core& core, Legacy& legacy)
{
    ComPtr<ID3D12CommandAllocator> allocator[kMaxBuffers];
    for (unsigned i = 0; i < kMaxBuffers; ++i)
    {
        const HRESULT hr = core.device12->CreateCommandAllocator(
            D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&allocator[i]));
        if (FAILED(hr))
            return hr;
    }

    ComPtr<ID3D12GraphicsCommandList> list;
    HRESULT hr = core.device12->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT,
        allocator[0].Get(), nullptr, IID_PPV_ARGS(&list));
    if (FAILED(hr))
        return hr;
    hr = list->Close();
    if (FAILED(hr))
        return hr;

    for (unsigned i = 0; i < kMaxBuffers; ++i)
        legacy.allocator[i] = allocator[i];
    legacy.list = list;
    return S_OK;
}

// Enables the D3D12 debug layer. Must run BEFORE D3D12CreateDevice.
// Fails closed: a requested-but-unavailable layer is an error, never a
// silent non-debug device.
HRESULT EnableDebugLayer()
{
    ComPtr<ID3D12Debug> debug;
    HRESULT hr = D3D12GetDebugInterface(IID_PPV_ARGS(&debug));
    if (FAILED(hr))
        return hr;
    debug->EnableDebugLayer();
    return S_OK;
}

// 2H negative control: one deliberately injected WARNING message. The id
// comes from -r5_debug_inject <n>; an absent token disables it. Malformed,
// duplicate, zero, negative, overflowing, or trailing-text values are rejected
// by debugStatus rather than silently becoming a no-op.
struct DebugInject
{
    bool present = false;
    bool valid = false;
    unsigned id = 0;
};

constexpr char kDebugInjectDescription[] =
    "R5DEBUGINJECT injected negative-control warning";

const DebugInject& debugInject()
{
    static const DebugInject parsed = [] {
        DebugInject out;
        int argc = 0;
        LPWSTR* const argv = r5_diag_gate::argv(&argc);
        if (!argv)
            return out;
        for (int i = 1; i < argc; ++i)
        {
            if (std::wcscmp(argv[i], L"-r5_debug_inject") != 0)
                continue;
            if (out.present)
            {
                out.valid = false;
                continue;
            }
            out.present = true;
            if (i + 1 >= argc)
                continue;
            const wchar_t* const text = argv[++i];
            if (!text || !text[0])
                continue;
            wchar_t* end = nullptr;
            errno = 0;
            const unsigned long value = std::wcstoul(text, &end, 10);
            if (errno == ERANGE || end == text || !end || *end != 0 ||
                value == 0 || value > 0x7fffffffu)
                continue;
            out.id = static_cast<unsigned>(value);
            out.valid = true;
        }
        LocalFree(argv);
        return out;
    }();
    return parsed;
}

// Arms break-on-corruption/error on the D3D12 info queue so driver
// complaints surface in the debugger. HRESULT-aware like everything else.
HRESULT ArmInfoQueue(ID3D12Device* device)
{
    ComPtr<ID3D12InfoQueue> queue;
    HRESULT hr = device->QueryInterface(IID_PPV_ARGS(&queue));
    if (FAILED(hr))
        return hr;
    if (!IsDebuggerPresent()) return S_OK;
    hr = queue->SetBreakOnSeverity(D3D12_MESSAGE_SEVERITY_CORRUPTION, TRUE);
    if (FAILED(hr))
        return hr;
    return queue->SetBreakOnSeverity(D3D12_MESSAGE_SEVERITY_ERROR, TRUE);
}

// Hybrid-only info-queue capacity: a bounded (256K) message history on the
// shared D3D12 device, set before any legacy service attaches so 11On12
// traffic is captured too. No filters or suppressions: every stored message
// stays retrievable and any loss is reported by debugStatus.
constexpr UINT64 kHybridInfoQueueLimit = 262144;
HRESULT ArmHybridInfoQueue(ID3D12Device* device) // Increases the hybrid device message limit so audit can account for 11On12 traffic.
{
    if (!device)
        return E_POINTER;
    ComPtr<ID3D12InfoQueue> queue;
    HRESULT hr = device->QueryInterface(IID_PPV_ARGS(&queue));
    if (FAILED(hr))
        return hr;
    return queue->SetMessageCountLimit(kHybridInfoQueueLimit);
}

// Fills a PRESENT<->RENDER_TARGET transition barrier for `resource`.
D3D12_RESOURCE_BARRIER Transition(ID3D12Resource* resource,
    D3D12_RESOURCE_STATES before, D3D12_RESOURCE_STATES after)
{
    D3D12_RESOURCE_BARRIER barrier = {};
    barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    barrier.Flags = D3D12_RESOURCE_BARRIER_FLAG_NONE;
    barrier.Transition.pResource = resource;
    barrier.Transition.StateBefore = before;
    barrier.Transition.StateAfter = after;
    barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    return barrier;
}

} // namespace

HRESULT create(IDXGIAdapter* adapter, unsigned flags, ID3D11Device** device11,
    ID3D11DeviceContext** immediateContext, D3D_FEATURE_LEVEL* chosenLevel)
{
    if (!device11 || !immediateContext || !chosenLevel)
        return E_POINTER;
    *device11 = nullptr;
    *immediateContext = nullptr;
    *chosenLevel = D3D_FEATURE_LEVEL_11_0;
    if (g.device12)
        return HRESULT_FROM_WIN32(ERROR_ALREADY_INITIALIZED);

    const bool wantDebug = (flags & D3D11_CREATE_DEVICE_DEBUG) != 0;

    // Native-owned core first, then the legacy attach. Same objects, same
    // failure contract as before; only the construction is split.
    Core core;
    HRESULT hr = createCore(adapter, wantDebug, core);
    if (FAILED(hr))
        return hr;

    Legacy legacy;
    D3D_FEATURE_LEVEL chosen = D3D_FEATURE_LEVEL_11_0;
    hr = attachLegacy(core, flags, legacy, chosen);
    if (FAILED(hr))
    {
        closeCoreEvent(core);
        return hr;
    }

    // Commit (all fallible work above succeeded). Caller outputs detach
    // last: a later failure cannot leave them half-initialized.
    g.device12 = core.device12;
    g.directQueue = core.directQueue;
    g.device11 = legacy.device11;
    g.immediateContext = legacy.immediateContext;
    g.on12 = legacy.on12;
    g.fence = core.fence;
    g.fenceEvent = core.event;
    core.event = nullptr;
    g.fenceNext = 1;
    for (unsigned i = 0; i < kMaxBuffers; ++i)
    {
        g.allocator[i] = legacy.allocator[i];
        g.indexFence[i] = 0;
    }
    g.list = legacy.list;
    g.debug = wantDebug;
    g.nativeOnly = false;
    g.levelPath = {};
    resetLevelLife();

    *device11 = legacy.device11.Detach();
    *immediateContext = legacy.immediateContext.Detach();
    *chosenLevel = chosen;
    return S_OK;
}

ID3D12CommandQueue* queue()
{
    return g.directQueue.Get();
}

HRESULT createNativeHybrid(IDXGIAdapter* adapter, unsigned flags, ID3D11Device** device11,
    ID3D11DeviceContext** immediateContext, D3D_FEATURE_LEVEL* chosenLevel)
{
    if (!device11 || !immediateContext || !chosenLevel)
        return E_POINTER;
    *device11 = nullptr;
    *immediateContext = nullptr;
    *chosenLevel = D3D_FEATURE_LEVEL_11_0;
    if (g.device12)
        return HRESULT_FROM_WIN32(ERROR_ALREADY_INITIALIZED);

    const bool wantDebug = (flags & D3D11_CREATE_DEVICE_DEBUG) != 0;

    // Native owns the core first: device, queue and fence exist before any
    // legacy service attaches. The ring shares only this queue + timeline.
    Core core;
    HRESULT hr = createCore(adapter, wantDebug, core);
    if (FAILED(hr))
        return hr;

    // Bounded hybrid-only history before legacy attaches, debug builds
    // only (the queue may not exist without the debug layer; the compat
    // path always keeps the default limit). Failure rolls back as usual.
    if (wantDebug)
    {
        hr = ArmHybridInfoQueue(core.device12.Get());
        if (FAILED(hr))
        {
            closeCoreEvent(core);
            return hr;
        }
    }

    // Ring before Detach: a ring failure rolls back with caller outputs
    // still null (never half-initialized) and nothing committed to g.
    hr = g.native.init(core.device12.Get());
    if (FAILED(hr))
    {
        closeCoreEvent(core);
        return hr;
    }

    // Probe before Detach for the same rollback contract.
    hr = g.probe.init(core.device12.Get());
    if (FAILED(hr))
    {
        g.native.release();
        closeCoreEvent(core);
        return hr;
    }

    // Pipe after the probe (it samples the M2 epoch texture) with the
    // same rollback contract.
    hr = g.draw.init(core.device12.Get());
    if (FAILED(hr))
    {
        g.probe.reset();
        g.native.release();
        closeCoreEvent(core);
        return hr;
    }

    // Optional legacy services attach on top for the hybrid R4 world,
    // loading, UI and compose. They never touch the native ring.
    Legacy legacy;
    D3D_FEATURE_LEVEL chosen = D3D_FEATURE_LEVEL_11_0;
    hr = attachLegacy(core, flags, legacy, chosen);
    if (FAILED(hr))
    {
        g.draw.reset();
        g.probe.reset();
        g.native.release();
        closeCoreEvent(core);
        return hr;
    }

    // Commit (all fallible work above succeeded). Detach last so any
    // failure above leaves caller outputs null and g untouched.
    g.device12 = core.device12;
    g.directQueue = core.directQueue;
    g.device11 = legacy.device11;
    g.immediateContext = legacy.immediateContext;
    g.on12 = legacy.on12;
    g.fence = core.fence;
    g.fenceEvent = core.event;
    core.event = nullptr;
    g.fenceNext = 1;
    for (unsigned i = 0; i < kMaxBuffers; ++i)
    {
        g.allocator[i] = legacy.allocator[i];
        g.indexFence[i] = 0;
    }
    g.list = legacy.list;
    g.debug = wantDebug;
    g.nativeActive = true;
    g.nativeOnly = false;
    g.levelPath = {};
    resetLevelLife();

    *device11 = legacy.device11.Detach();
    *immediateContext = legacy.immediateContext.Detach();
    *chosenLevel = chosen;
    return S_OK;
}

HRESULT createNativeOnly(IDXGIAdapter* adapter, unsigned flags)
{
    if (g.device12)
        return HRESULT_FROM_WIN32(ERROR_ALREADY_INITIALIZED);

    const bool wantDebug = (flags & D3D11_CREATE_DEVICE_DEBUG) != 0;
    Core core;
    HRESULT hr = createCore(adapter, wantDebug, core);
    if (FAILED(hr))
        return hr;

    if (wantDebug)
    {
        hr = ArmHybridInfoQueue(core.device12.Get());
        if (FAILED(hr))
        {
            closeCoreEvent(core);
            return hr;
        }
    }

    hr = g.native.init(core.device12.Get());
    if (FAILED(hr))
    {
        closeCoreEvent(core);
        return hr;
    }
    hr = g.probe.init(core.device12.Get());
    if (FAILED(hr))
    {
        g.native.release();
        closeCoreEvent(core);
        return hr;
    }
    hr = g.draw.init(core.device12.Get());
    if (FAILED(hr))
    {
        g.probe.reset();
        g.native.release();
        closeCoreEvent(core);
        return hr;
    }

    Legacy presentation;
    hr = attachNativePresentation(core, presentation);
    if (FAILED(hr))
    {
        g.draw.reset();
        g.probe.reset();
        g.native.release();
        closeCoreEvent(core);
        return hr;
    }

    // Commit only after every fallible native object exists. In particular,
    // no D3D11 output or compatibility surface is part of this state.
    g.device12 = core.device12;
    g.directQueue = core.directQueue;
    g.fence = core.fence;
    g.fenceEvent = core.event;
    core.event = nullptr;
    g.fenceNext = 1;
    for (unsigned i = 0; i < kMaxBuffers; ++i)
    {
        g.allocator[i] = presentation.allocator[i];
        g.indexFence[i] = 0;
    }
    g.list = presentation.list;
    g.device11.Reset();
    g.immediateContext.Reset();
    g.on12.Reset();
    g.surface11.Reset();
    g.width = g.height = 0;
    g.debug = wantDebug;
    g.nativeActive = true;
    g.nativeOnly = true;
    g.levelPath = {};
    g.levelPath.disabled = true;
    resetLevelLife();
    return S_OK;
}

bool nativeOnlyActive()
{
    return g.nativeActive && g.nativeOnly && g.device12 && !g.device11 &&
        !g.immediateContext && !g.on12 && !g.surface11;
}

HRESULT createNativeCoreProbe(IDXGIAdapter* adapter, unsigned flags)
{
    if (g.device12)
        return HRESULT_FROM_WIN32(ERROR_ALREADY_INITIALIZED);

    const bool wantDebug = (flags & D3D11_CREATE_DEVICE_DEBUG) != 0;

    Core core;
    HRESULT hr = createCore(adapter, wantDebug, core);
    if (FAILED(hr))
        return hr;

    if (wantDebug)
    {
        hr = ArmHybridInfoQueue(core.device12.Get());
        if (FAILED(hr))
        {
            closeCoreEvent(core);
            return hr;
        }
    }

    hr = g.native.init(core.device12.Get());
    if (FAILED(hr))
    {
        closeCoreEvent(core);
        return hr;
    }

    hr = g.probe.init(core.device12.Get());
    if (FAILED(hr))
    {
        g.native.release();
        closeCoreEvent(core);
        return hr;
    }

    hr = g.draw.init(core.device12.Get());
    if (FAILED(hr))
    {
        g.probe.reset();
        g.native.release();
        closeCoreEvent(core);
        return hr;
    }

    // Stop strictly before attachLegacy: zero D3D11 creation, release all
    // temporary native core resources via the existing rollback path.
    g.draw.reset();
    g.probe.reset();
    g.native.release();
    closeCoreEvent(core);
    return S_OK;
}

// A caller that could not join may not go on: the render thread still records or presents.
static void refuseDevice(const char* reason) noexcept
{
    if (g.refuse)
        g.refuse(reason);
    std::terminate();
}

// The join of the engine's deferred window messages, level load and unload (r5_main_gate.h).
static void joinForEngine()
{
    if (!completeFrame())
        refuseDevice("window_message");
}

// N9 T0: every entry that reads or changes the recorder, its resources or the queue from outside
// present() calls this first. N9 T1: with the render thread it is the join. N9 T2: and the completion of
// a handed-over frame, so that a failed one ends the game before any more device work and before the
// timers are retired. It fails only for a message handler run while the job is inside Present; window
// messages that use the device are deferred (r5_main_gate.h), so that is a fault in every build. A call
// from the job itself passes the join and is counted busy.
void deviceIdle(r5_idle::Reason reason) noexcept
{
    if (!completeFrame())
        refuseDevice(r5_idle::kNames[static_cast<unsigned>(reason)]);
    if (!g.owner.idle(reason))
        assert(!"r5 device used while a present is running");
}

std::string deviceIdleReport()
{
    const char* const mode = g.renderMode == r5_render::Mode::on ? " thread=on"
        : g.renderMode == r5_render::Mode::sync                 ? " thread=sync"
                                                                : " thread=off";
    const double handoff = g.renderThread.started() ? g.renderThread.handoffMicroseconds() : g.renderHandoff;
    return g.owner.report() + mode +
        " jobs=" + std::to_string(g.renderJobs + g.renderThread.jobs()) +
        " handoff_us=" + std::to_string(static_cast<int>(handoff + 0.5));
}

bool startRenderThread(r5_render::Mode mode, std::function<void()> onStart, void (*refuse)(const char*),
    void (*consume)())
{
    g.refuse = refuse;
    g.consume = consume;
    g.renderMode = r5_render::Mode::off;
    g.owner.recordHere();
    if (mode == r5_render::Mode::off)
        return true;
    if (!g.renderThread.start([onStart = std::move(onStart)] {
            if (onStart)
                onStart();
            g.owner.recordHere(); // from here on presents belong to this thread
        }))
        return false;
    g.renderMode = mode;
    r5_render::mainJoin = &joinForEngine;
    r5_render::frameOut = [] { return !g.posted.empty(); };
    return true;
}

void stopRenderThread() noexcept
{
    // The running job counts too, so join before reading its numbers, and its frame is completed.
    if (!completeFrame())
        refuseDevice("stop");
    if (!g.renderThread.started())
        return;
    g.renderJobs += g.renderThread.jobs();
    g.renderHandoff = g.renderThread.handoffMicroseconds();
    r5_render::mainJoin = nullptr;
    r5_render::frameOut = nullptr;
    g.renderThread.stop();
    g.owner.recordHere();
}

unsigned long long nativeRetired()
{
    deviceIdle(r5_idle::Reason::counters);
    return g.native.verified();
}

NativeMemCounters nativeMemCounters()
{
    deviceIdle(r5_idle::Reason::counters);
    NativeMemCounters counters{};
    counters.uploads = g.probe.uploads();
    counters.verified = g.probe.verified();
    counters.tables = g.probe.tables();
    counters.epochs = g.probe.epochs();
    return counters;
}

bool levelBegin()
{
    deviceIdle(r5_idle::Reason::level_load);
    if (!g.nativeActive || !g.device12 || !g.directQueue || !g.fence || !g.fenceEvent)
        return false;
    // Fail closed at the counter ceiling instead of wrapping to zero.
    if (g.lifeGen == (std::numeric_limits<unsigned long long>::max)())
        return false;
    if (FAILED(g.level.begin(g.device12.Get())))
        return false;
    ++g.lifeGen;
    g.lifeArenaBytes = 0;
    g.lifeArenaDesc = 0;
    return true;
}

bool levelBuffer(bool alternate, bool indices, std::uint32_t id,
    const void* src, std::uint32_t bytes, std::uint64_t& verifiedHash)
{
    deviceIdle(r5_idle::Reason::level_load);
    if (!g.nativeActive || !g.device12 || !g.directQueue || !g.fence || !g.fenceEvent)
        return false;
    return SUCCEEDED(g.level.buffer(g.device12.Get(), g.directQueue.Get(),
        g.fence.Get(), g.fenceEvent, g.fenceNext, alternate, indices,
        id, src, bytes, verifiedHash));
}

bool levelEnd()
{
    deviceIdle(r5_idle::Reason::level_load);
    if (!g.nativeActive)
        return false;
    if (FAILED(g.level.end()))
        return false;
    if (g.lifePrevValid)
    {
        // Prove the captured pre-unload handle stays rejected while its
        // replacement resolves; a reused stale identity fails the load.
        if (!g.level.rejectsOld(g.lifePrevHandle))
            return false;
        g.lifeStale = 1;
        g.lifePrevHandle = {};
        g.lifePrevValid = false;
    }
    else
        g.lifeStale = 0; // first generation: nothing to reject
    return true;
}

bool textureBegin(uint32_t count, const level_texture::Sampler& sampler)
{
    deviceIdle(r5_idle::Reason::level_load);
    if (!g.nativeActive || !g.device12)
        return false;
    return SUCCEEDED(g.levelTextures.begin(
        g.device12.Get(), static_cast<UINT>(count), sampler));
}

bool textureUpload(const level_texture::Image& image,
    uint64_t& verifiedHash)
{
    deviceIdle(r5_idle::Reason::level_load);
    if (!g.nativeActive || !g.device12 || !g.directQueue ||
        !g.fence || !g.fenceEvent)
    {
        return false;
    }
    return SUCCEEDED(g.levelTextures.upload(
        g.device12.Get(), g.directQueue.Get(), g.fence.Get(),
        g.fenceEvent, g.fenceNext, image, verifiedHash));
}

bool textureEnd()
{
    deviceIdle(r5_idle::Reason::level_load);
    if (!g.nativeActive)
        return false;
    return SUCCEEDED(g.levelTextures.end());
}

bool textureSequence(const level_texture::Animation& animation)
{
    deviceIdle(r5_idle::Reason::level_load);
    return g.nativeActive && SUCCEEDED(g.levelTextures.sequence(animation));
}

// Before a call that drains the recorder or drops its caches: what is queued is handed over first, so
// the recorder treats it as it treats anything queued.
static void handOverQueued()
{
    g.levelLive.adopt(g.intake.packet);
}

// After a call that can reset or stop the recorder: queuing learns its state.
static void takeRecorderState()
{
    g.intake.broken = g.levelLive.brokenHr();
}

void textureTime(uint32_t timeMs)
{
    g.intake.packet.textureTimeMs = timeMs;
}

bool releaseLiveCaches()
{
    deviceIdle(r5_idle::Reason::quickload);
    if (!g.nativeActive || !g.directQueue || !g.fence || !g.fenceEvent)
        return false;

    const unsigned long long value = g.fenceNext;
    HRESULT hr = g.directQueue->Signal(g.fence.Get(), value);
    if (FAILED(hr))
        return false;
    noteSignal(value);
    ++g.fenceNext;
    hr = WaitForValue(g.fence.Get(), value, g.fenceEvent);
    if (FAILED(hr))
        return false;
    g.timers.collectAll();
    handOverQueued();
    hr = g.levelLive.dropCaches(g.fence->GetCompletedValue());
    takeRecorderState();
    return SUCCEEDED(hr);
}

bool finishTimers()
{
    deviceIdle(r5_idle::Reason::timers);
    if (!g.timers.ready() || !g.directQueue || !g.fence || !g.fenceEvent)
        return false;
    const unsigned long long value = g.fenceNext;
    if (FAILED(g.directQueue->Signal(g.fence.Get(), value)))
        return false;
    noteSignal(value);
    ++g.fenceNext;
    if (FAILED(WaitForValue(g.fence.Get(), value, g.fenceEvent)))
        return false;
    g.timers.collectAll();
    return true;
}

bool levelUnload()
{
    deviceIdle(r5_idle::Reason::level_unload);
    if (!g.nativeActive || !g.directQueue || !g.fence || !g.fenceEvent)
        return false;

    const unsigned long long value = g.fenceNext;
    HRESULT hr = g.directQueue->Signal(g.fence.Get(), value);
    if (FAILED(hr))
        return false;
    noteSignal(value);
    ++g.fenceNext;
    hr = WaitForValue(g.fence.Get(), value, g.fenceEvent);
    if (FAILED(hr))
        return false;
    g.timers.collectAll();
    // N5: the actual unload signal just waited, and the actual completed
    // value observed at that wait.
    g.lifeFence = g.fenceNext - 1;
    g.lifeCompleted = g.fence->GetCompletedValue();
    hr = g.levelDraw.drain(g.fence->GetCompletedValue());
    if (FAILED(hr))
        return false;
    handOverQueued();
    hr = g.levelLive.drain(g.fence->GetCompletedValue());
    takeRecorderState();
    if (FAILED(hr))
        return false;
    // N5: capture the first live buffer handle before the registries clear
    // so the next successful levelEnd can prove the old identity rejected.
    // Generation zero is never issued, so it marks "no previous handle".
    g.lifePrevHandle = g.level.firstHandle();
    g.lifePrevValid = g.lifePrevHandle.generation != 0;
    const HRESULT textureHr = g.levelTextures.unloadIdle();
    const HRESULT geometryHr = g.level.unloadIdle();
    const HRESULT uiHr = g.levelUi.unloadIdle();
    const HRESULT pdaHr = g.pdaUi.unloadIdle();
    native::pdaScreen = nullptr;
    g.pdaScreen.Reset();
    return SUCCEEDED(textureHr) && SUCCEEDED(geometryHr) && SUCCEEDED(uiHr) && SUCCEEDED(pdaHr);
}

LevelLife levelLife()
{
    deviceIdle(r5_idle::Reason::counters);
    LevelLife life{};
    life.gen = g.lifeGen;
    life.buffers = g.level.bufferCount();
    life.geoBytes = g.level.geometryBytes();
    life.textures = g.levelTextures.textureCount();
    life.texBytes = g.levelTextures.bytes();
    life.heaps = g.levelTextures.heapCount();
    life.targets = g.levelLive.targetCount();
    life.fence = g.lifeFence;
    life.completed = g.lifeCompleted;
    life.arenaBytes = g.lifeArenaBytes;
    life.arenaDesc = g.lifeArenaDesc;
    life.stale = g.lifeStale;
    return life;
}

bool enqueueLevelView(const level_view::View& view, const LevelDrawOptions& options)
{
    deviceIdle(r5_idle::Reason::diagnostic_view);
    if (!g.nativeActive || !g.device12 || !g.directQueue || !g.fence)
        return false;
    return SUCCEEDED(g.levelDraw.enqueue(view, options));
}

bool enqueueWorldUi(level_world_ui::Stream&& stream)
{
    if (!g.nativeActive || !g.device12)
    {
        level_world_ui::drop("device_inactive", stream.frame, stream.vertices.size());
        return false;
    }
    return SUCCEEDED(native::LevelLive::enqueueWorldUi(g.intake, std::move(stream)));
}

bool enqueueDynamicWallmarks(level_dynamic_wallmark::Stream&& stream)
{
    if (!g.nativeActive || !g.device12)
        return false;
    return SUCCEEDED(native::LevelLive::enqueueDynamicWallmarks(g.intake, std::move(stream)));
}

void levelArenaPeak(unsigned long long& bytes, unsigned& pages)
{
    bytes = g.seenArenaPeakBytes;
    pages = g.seenArenaPeakPages;
}

unsigned long long levelArenaLast()
{
    return g.seenArenaLastBytes;
}

void discardOrphanLiveViews()
{
    native::LevelLive::discardOrphanViews(g.intake);
}

bool enqueueLiveView(const level_checked::Sealed& sealed)
{
    if (!g.nativeActive || !g.device12 || !g.directQueue || !g.fence)
        return false;
    return SUCCEEDED(native::LevelLive::enqueue(g.intake, sealed));
}

void liveRejectInfo(const char** guard, int* ordinal, long* hr)
{
    if (guard)
        *guard = g.intake.rejectGuard;
    if (ordinal)
        *ordinal = g.intake.rejectOrdinal;
    if (hr)
        *hr = static_cast<long>(g.intake.broken);
}

namespace native
{
HRESULT levelLookup(bool alternate, bool indices, UINT32 id,
    ID3D12Resource** borrowed, UINT64* bytes)
{
    return g.level.lookup(alternate, indices, id, borrowed, bytes);
}

HRESULT textureLookup(UINT32 id, ID3D12Resource** borrowed,
    D3D12_SHADER_RESOURCE_VIEW_DESC* descriptor,
    D3D12_CPU_DESCRIPTOR_HANDLE* cpu,
    D3D12_GPU_DESCRIPTOR_HANDLE* gpu)
{
    return g.levelTextures.lookup(
        id, borrowed, descriptor, cpu, gpu);
}

HRESULT textureTables(ID3D12DescriptorHeap** srv,
    ID3D12DescriptorHeap** samplers)
{
    return g.levelTextures.tables(srv, samplers);
}

std::uint64_t textureSerial() { return g.levelTextures.serial(); }
} // namespace native

NativePipeCounters nativePipeCounters()
{
    deviceIdle(r5_idle::Reason::counters);
    NativePipeCounters counters{};
    counters.draws = g.draw.draws();
    counters.verified = g.draw.verified();
    counters.psos = g.draw.psos();
    counters.hits = g.draw.hits();
    return counters;
}

native::Resources* nativeRegistry()
{
    return g.probe.registry();
}

void setLevelLiveNoImport(bool disabled)
{
    deviceIdle(r5_idle::Reason::diagnostic_view);
    if (g.device12)
        g.levelPath.disabled = disabled;
}

HRESULT prepareLevelPipelines(DXGI_FORMAT outputFormat, unsigned& created)
try
{
    deviceIdle(r5_idle::Reason::pipelines);
    created = 0;
    // Without the lookup this would compile 20 shaders here; that run keeps 3e's behaviour.
    if (!g.device12 || !g.nativeOnly || r5_shader::builtIn().count() == 0)
        return S_FALSE;
    const float bias = r5_sampler::mainMipBias(); // part of both root signatures
    if (g.prepared && g.preparedMipBias == bias)
        return S_FALSE;
    g.prepared = std::make_unique<native::LevelLive>();
    g.preparedMipBias = bias;
    const HRESULT hr = g.prepared->preparePipelines(g.device12.Get(), outputFormat, created);
    if (FAILED(hr))
        g.prepared.reset();
    else
        ++g.preparedGeneration;
    return hr;
}
catch (const std::exception&)
{
    g.prepared.reset();
    return E_OUTOFMEMORY;
}

unsigned preparedGeneration()
{
    return g.prepared ? g.preparedGeneration : 0;
}

HRESULT prepareReticleShader(const char* name, const void* code, std::size_t bytes)
try
{
    deviceIdle(r5_idle::Reason::sight_shader);
    return g.prepared ? g.prepared->prepareReticleShader(g.device12.Get(), name, code, bytes) : S_FALSE;
}
catch (const std::exception&)
{
    return E_OUTOFMEMORY;
}

LevelPathCounters levelPathCounters()
{
    deviceIdle(r5_idle::Reason::counters);
    return g.levelPath;
}

DXGI_FORMAT lastLiveOutputFormat()
{
    return g.lastLiveOutputFormat;
}

HRESULT surface(unsigned width, unsigned height, ID3D11Texture2D** outTexture)
{
    deviceIdle(r5_idle::Reason::surface);
    if (!outTexture)
        return E_POINTER;
    *outTexture = nullptr;
    if (g.nativeOnly)
        return E_UNEXPECTED; // native-only has no D3D11 surface
    if (!g.device12)
        return E_UNEXPECTED; // create() first
    if (width == 0 || height == 0)
        return E_INVALIDARG;
    if (g.surface11) {
        if (g.width != width || g.height != height) return E_INVALIDARG;
        return g.surface11.CopyTo(outTexture);
    }
    // Create with a real D3D11 descriptor. Wrapping a D3D12-allocated
    // target triggered debug message 916 on each initialization/reset.
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = width;
    desc.Height = height;
    desc.MipLevels = desc.ArraySize = desc.SampleDesc.Count = 1;
    desc.Format = kSurfaceFormat;
    desc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
    HRESULT hr = g.device11->CreateTexture2D(&desc, nullptr, &g.surface11);
    if (FAILED(hr)) return hr;
    g.width = width;
    g.height = height;
    return g.surface11.CopyTo(outTexture);
}

HRESULT pixels12(ID3D12Device*, ID3D12GraphicsCommandList*, ID3D12Resource*);
HRESULT savePixels12(const wchar_t*);

enum class UiOrder { Off, Normal, Early };
// Reads the private UI order override once so recording uses one stable diagnostic order.
static UiOrder uiOrderDiagnostic()
{
    static const UiOrder order = [] {
        wchar_t value[7]{};
        const DWORD length = r5_diag_gate::envW(L"OGSR_N8_UI_ORDER", value, _countof(value));
        if (length == 6 && std::wcscmp(value, L"normal") == 0)
            return UiOrder::Normal;
        if (length == 5 && std::wcscmp(value, L"early") == 0)
            return UiOrder::Early;
        return UiOrder::Off;
    }();
    return order;
}
// Creates the descriptor heap used when a native present has only a blank backing image.
static HRESULT ensureBlankRtvHeap()
{
    if (g.blankRtvHeap)
        return S_OK;

    D3D12_DESCRIPTOR_HEAP_DESC desc{};
    desc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
    desc.NumDescriptors = kMaxBuffers;
    desc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_NONE;
    ComPtr<ID3D12DescriptorHeap> heap;
    HRESULT hr = g.device12->CreateDescriptorHeap(&desc, IID_PPV_ARGS(&heap));
    if (FAILED(hr))
        return hr;

    const UINT stride =
        g.device12->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
    if (stride == 0)
        return E_FAIL;

    g.blankRtvHeap = heap;
    g.blankRtvStride = stride;
    return S_OK;
}

// Last present() step entered, for the failure log.
const char* presentStep = "";

const char* presentFailureStep() { return presentStep; }
// On the thread that recorded: the failure site is per thread.
static std::string failedRecordCall()
{
    if (!r5::native::gFailFile)
        return g.levelLive.failedCall();
    char text[256];
    std::snprintf(text, sizeof(text), "%s at %s:%d", g.levelLive.failedCall(), r5::native::gFailFile, r5::native::gFailLine);
    return text;
}
// Reuses or allocates the most recent presentation copy for the current output signature.
static HRESULT ensureLastPresent(const D3D12_RESOURCE_DESC& output)
{
    if (g.lastPresent)
    {
        const D3D12_RESOURCE_DESC kept = g.lastPresent->GetDesc();
        if (kept.Width == output.Width && kept.Height == output.Height && kept.Format == output.Format)
            return S_OK;
        // The drain at resize already dropped it; a change without one is a fault.
        return E_UNEXPECTED;
    }
    D3D12_HEAP_PROPERTIES heap{};
    heap.Type = D3D12_HEAP_TYPE_DEFAULT;
    D3D12_RESOURCE_DESC desc = output;
    desc.Flags = D3D12_RESOURCE_FLAG_NONE;
    return g.device12->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc,
        D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(&g.lastPresent));
}

bool worldPresentedSinceReset() noexcept { return g.worldSinceReset; }
bool waitingForFirstPresent() noexcept { return g.device12 && g.nativeOnly && !g.lastPresentValid; }

void noteDeviceReset() noexcept
{
    deviceIdle(r5_idle::Reason::device_reset);
    g.worldSinceReset = false;
    g.levelLive.noteDeviceReset();
}

HRESULT captureLastPresent(std::vector<unsigned char>& pixels, unsigned& width,
    unsigned& height, DXGI_FORMAT& format)
try
{
    deviceIdle(r5_idle::Reason::capture);
    if (!g.device12 || !g.nativeOnly || !g.lastPresent || !g.lastPresentValid)
        return E_UNEXPECTED;
    const D3D12_RESOURCE_DESC desc = g.lastPresent->GetDesc();
    D3D12_PLACED_SUBRESOURCE_FOOTPRINT layout{};
    UINT64 bytes = 0;
    g.device12->GetCopyableFootprints(&desc, 0, 1, 0, &layout, nullptr, nullptr, &bytes);
    D3D12_HEAP_PROPERTIES heap{};
    heap.Type = D3D12_HEAP_TYPE_READBACK;
    D3D12_RESOURCE_DESC buffer{};
    buffer.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    buffer.Width = bytes;
    buffer.Height = 1;
    buffer.DepthOrArraySize = 1;
    buffer.MipLevels = 1;
    buffer.SampleDesc.Count = 1;
    buffer.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    ComPtr<ID3D12Resource> readback;
    ComPtr<ID3D12CommandAllocator> allocator;
    ComPtr<ID3D12GraphicsCommandList> list;
    HRESULT hr = g.device12->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &buffer,
        D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(&readback));
    if (SUCCEEDED(hr))
        hr = g.device12->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&allocator));
    if (SUCCEEDED(hr))
        hr = g.device12->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, allocator.Get(), nullptr,
            IID_PPV_ARGS(&list));
    if (FAILED(hr))
        return hr;
    const auto source = Transition(g.lastPresent.Get(), D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_COPY_SOURCE);
    list->ResourceBarrier(1, &source);
    D3D12_TEXTURE_COPY_LOCATION to{};
    to.pResource = readback.Get();
    to.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
    to.PlacedFootprint = layout;
    D3D12_TEXTURE_COPY_LOCATION from{};
    from.pResource = g.lastPresent.Get();
    from.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
    list->CopyTextureRegion(&to, 0, 0, 0, &from, nullptr);
    const auto back = Transition(g.lastPresent.Get(), D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_COPY_DEST);
    list->ResourceBarrier(1, &back);
    hr = list->Close();
    if (FAILED(hr))
        return hr;
    {
        ID3D12CommandList* const lists[] = { list.Get() };
        r5_audit::SubmitScope submit("screen_capture");
        g.directQueue->ExecuteCommandLists(1, lists);
    }
    const unsigned long long value = g.fenceNext;
    // The copy is queued. Without an idle wait or a removed device, native-only
    // keeps its objects for the rest of the process.
    const auto keepQueued = [&] {
        if (g.nativeOnly && g.device12->GetDeviceRemovedReason() == S_OK)
        {
            readback.Detach();
            allocator.Detach();
            list.Detach();
        }
    };
    hr = g.directQueue->Signal(g.fence.Get(), value);
    if (FAILED(hr))
    {
        keepQueued();
        return hr;
    }
    noteSignal(value);
    ++g.fenceNext;
    hr = WaitForValue(g.fence.Get(), value, g.fenceEvent);
    if (FAILED(hr))
    {
        keepQueued();
        return hr;
    }
    const D3D12_RANGE read{ 0, static_cast<SIZE_T>(bytes) };
    void* mapped = nullptr;
    hr = readback->Map(0, &read, &mapped);
    if (FAILED(hr))
        return hr;
    width = static_cast<unsigned>(desc.Width);
    height = desc.Height;
    format = desc.Format;
    const std::size_t row = static_cast<std::size_t>(width) * 4u;
    pixels.resize(row * height);
    for (unsigned y = 0; y < height; ++y)
        std::memcpy(pixels.data() + row * y,
            static_cast<const unsigned char*>(mapped) + static_cast<std::size_t>(layout.Footprint.RowPitch) * y, row);
    const D3D12_RANGE none{ 0, 0 };
    readback->Unmap(0, &none);
    return S_OK;
}
catch (...) { return E_OUTOFMEMORY; }

// Records, submits and presents one handed-over frame. Reads the packet, the recorder's own state and
// data fixed at loading.
static HRESULT presentFrame(IDXGISwapChain3* swapchain, FramePacket& packet, FrameResult& result)
{
    const unsigned syncInterval = packet.syncInterval;
    const unsigned presentFlags = packet.presentFlags;
    const level_ui::Frame* const ui = packet.ui ? &*packet.ui : nullptr;
    level_ui::Result* const uiResult = packet.ui ? &result.uiResult : nullptr;
    const level_ui::Frame* const pda = packet.pda ? &*packet.pda : nullptr;
    r5_audit::count(r5_audit::Id::Present);
    presentStep = "validation";
#if defined(OGSR_PRIVATE_FAULT)
    ++fault().presents;
    if (faultHere("removed"))
    {
        ComPtr<ID3D12Device5> device5;
        if (g.device12 && SUCCEEDED(g.device12.As(&device5)))
            device5->RemoveDevice();
    }
#endif
    if (!swapchain)
        return E_POINTER;
    if (!g.device12 || (!g.nativeOnly && !g.surface11))
        return E_UNEXPECTED; // create() + surface() first, no live frame
    if (g.nativeOnly && (!g.nativeActive || g.device11 || g.immediateContext || g.on12 || g.surface11))
        return E_UNEXPECTED; // native-only state must never acquire legacy objects

    const unsigned index = swapchain->GetCurrentBackBufferIndex();
    if (index >= kMaxBuffers)
        return DXGI_ERROR_INVALID_CALL; // more buffers than we track

    ComPtr<ID3D12Resource> output;
    HRESULT hr =
        swapchain->GetBuffer(index, IID_PPV_ARGS(&output));
    if (FAILED(hr))
        return hr;

    // Hybrid native proof (N1): acquire the next ring slot first, while the
    // compose list is still closed, so a native failure returns with the
    // legacy path untouched. A poisoned ring fails here via its sticky
    // HRESULT: it never silently reverts to compatibility-only work.
    ID3D12GraphicsCommandList* nativeList = nullptr;
    unsigned nativeSlot = 0;
    unsigned long long nativeSerial = 0;
    const bool useNative = g.nativeActive;
    if (useNative)
    {
        presentStep = "g.levelLive.presentStatus", hr = g.levelLive.presentStatus();
        if (FAILED(hr))
            return hr;
    }
    const bool useLive = useNative && g.levelLive.hasMain();
    const bool useBlank = useNative && g.levelPath.disabled && !useLive;
    const DXGI_FORMAT outputFormat = output->GetDesc().Format;
    // The compatibility compose and yard capture still require RGBA8.
    if (outputFormat != kSurfaceFormat &&
        (outputFormat != DXGI_FORMAT_B8G8R8A8_UNORM ||
            !useNative || !g.levelPath.disabled || yardActive || samplePath[0]))
    {
        return E_INVALIDARG;
    }
    if (useBlank)
    {
        LevelLivePresent stale{};
        g.levelLive.takePresent(stale);
    }
    // Every early return below leaves the timed frame unread; publish() after the signal keeps it.
    struct TimedFrame
    {
        ~TimedFrame() { g.timers.abandon(); }
    } timedFrameGuard;
    if (useNative)
    {
        // A live frame's pass timers start as the first command of its first list.
        presentStep = "g.native.begin", hr = g.native.begin(g.fence.Get(), g.fenceEvent,
            &nativeList, &nativeSlot, &nativeSerial, useLive ? &openTimers : &retireTimers);
        if (FAILED(hr))
            return hr;
        presentStep = "g.levelDraw.collect", hr = g.levelDraw.collect(g.fence->GetCompletedValue());
        if (FAILED(hr))
        {
            g.native.abandon(nativeSlot);
            return hr;
        }
    }

    // The single GPU wait on this path: only when THIS index's allocator
    // is still busy with a previous frame. Otherwise fire-and-forget.
    if (g.indexFence[index] != 0)
    {
        presentStep = "WaitForValue", hr = WaitForValue(g.fence.Get(), g.indexFence[index], g.fenceEvent);
        R5_FAULT("wait", hr, DXGI_ERROR_DEVICE_HUNG);
        if (FAILED(hr))
        {
            if (useNative)
                g.native.abandon(nativeSlot);
            return hr;
        }
    }
    presentStep = "g.allocator[index]->Reset", hr = g.allocator[index]->Reset();
    if (FAILED(hr))
    {
        if (useNative)
            g.native.abandon(nativeSlot);
        return hr;
    }
    presentStep = "g.list->Reset", hr = g.list->Reset(g.allocator[index].Get(), nullptr);
    if (FAILED(hr))
    {
        if (useNative)
            g.native.abandon(nativeSlot);
        return hr;
    }

    ComPtr<ID3D12Resource> scene;
    if (useLive || useBlank)
    {
        if (!g.nativeOnly)
        {
            r5_audit::count(r5_audit::Id::Flush);
            g.immediateContext->Flush();
        }
    }
    else if (!yardActive) {
        if (g.nativeOnly)
        {
            // No compatibility compose is legal here. Close and abandon the
            // already-acquired native work rather than leaking an open list.
            g.list->Close();
            if (useNative)
            {
                g.draw.abandon();
                g.probe.abandon();
                g.levelDraw.abandon();
                if (useLive)
                    g.levelLive.abandon();
                g.native.abandon(nativeSlot);
            }
            return E_UNEXPECTED;
        }
        r5_audit::count(r5_audit::Id::Flush);
        g.immediateContext->Flush();
        ++g.levelPath.unwrap;
        if (g.levelPath.disabled)
        {
            if (useNative)
                g.native.abandon(nativeSlot);
            g.list->Close();
            return E_UNEXPECTED;
        }
        r5_audit::count(r5_audit::Id::Unwrap);
        presentStep = "g.on12->UnwrapUnderlyingResource", hr = g.on12->UnwrapUnderlyingResource(g.surface11.Get(), g.directQueue.Get(), IID_PPV_ARGS(&scene));
        if (FAILED(hr))
        {
            if (useNative)
                g.native.abandon(nativeSlot);
            g.list->Close();
            return hr;
        }
        // Native hybrid only: Unwrap schedules GPU work without flushing,
        // so flush again before the D3D12 side touches the resource.
        if (useNative)
        {
            r5_audit::count(r5_audit::Id::Flush);
            g.immediateContext->Flush();
        }
        const auto read = Transition(scene.Get(), D3D12_RESOURCE_STATE_COMMON,
            D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
        g.list->ResourceBarrier(1, &read);
    }
    // An abandoned list never executed and therefore has no fence. The
    // native slot (proof recorded but never submitted) is closed without
    // executing and never counted; the probe rolls its frame back the
    // same way.
    auto abandon = [&]() {
        if (useNative)
        {
            g.draw.abandon();
            g.probe.abandon();
            g.levelDraw.abandon();
            if (useLive)
                g.levelLive.abandon();
            g.native.abandon(nativeSlot);
        }
        if (scene) g.on12->ReturnUnderlyingResource(g.surface11.Get(), 0, nullptr, nullptr);
    };

    // Probe exercise on the slot's still-open native list, after the
    // verified slot wait above. Failure abandons everything: neither list
    // executes, nothing is signalled or counted.
    bool probeDraws = false;
    if (useNative)
    {
        const unsigned long long completed = g.fence->GetCompletedValue();
        // Live native-only frames use the probe's upload memory and registry, not its test draws. The
        // switch is that of the frame being recorded.
        const r5_fix_switches::Mask fixes = useLive ? g.levelLive.pendingFixOff() : r5_fix_switches::current();
        probeDraws = !(useLive && g.nativeOnly) || (fixes & r5_fix_switches::bit(r5_fix_switches::Fix::leftovers)) != 0;
        presentStep = "g.probe.beginFrame", hr = g.probe.beginFrame(nativeList, nativeSlot, completed, probeDraws);
        if (FAILED(hr))
        {
            g.list->Close();
            abandon();
            return hr;
        }
        // Pipe draw on the same open list: samples the M2 epoch texture
        // through the probe's fresh t0 table with a per-frame b0 serial.
        presentStep = "g.draw.beginFrame";
        hr = probeDraws ? g.draw.beginFrame(nativeList, nativeSlot, nativeSerial,
            g.probe.arenaFor(nativeSlot), g.probe.frameTable()) : S_OK;
        if (FAILED(hr))
        {
            g.list->Close();
            abandon();
            return hr;
        }
        presentStep = "g.levelDraw.record", hr = g.levelDraw.record(
            g.device12.Get(), nativeList, g.probe.arenaFor(nativeSlot));
        if (FAILED(hr))
        {
            g.list->Close();
            abandon();
            return hr;
        }
        if (useLive)
        {
            // Never reuse a history write slot before its fence
            // retires; wait on the same fence/event as the frame ring.
            const unsigned long long historyBusy = g.levelLive.pendingHistoryBusyFence(
                g.fence->GetCompletedValue());
            if (historyBusy != 0)
            {
                presentStep = "WaitForValue", hr = WaitForValue(g.fence.Get(), historyBusy, g.fenceEvent);
                if (FAILED(hr))
                {
                    g.list->Close();
                    abandon();
                    return hr;
                }
            }
            presentStep = "g.levelLive.record", hr = g.levelLive.record(
                g.device12.Get(), nativeList, g.probe.arenaFor(nativeSlot), nativeSlot,
                g.fence->GetCompletedValue(), outputFormat);
            if (FAILED(hr))
            {
                g.list->Close();
                abandon();
                return hr;
            }
            // N5: per-generation arena high-water, sampled after all
            // recording and before any commit, live path only. The cursors
            // never rewind between here and commit.
            if (native::FrameArena* arena = g.probe.arenaFor(nativeSlot))
            {
                const UINT64 usedBytes = arena->usedBytes();
                const UINT64 usedDescriptors = arena->usedDescriptors();
                g.arenaLastBytes = usedBytes;
                if (usedBytes > g.arenaPeakBytes)
                    g.arenaPeakBytes = usedBytes;
                if (arena->pageCount() > g.arenaPeakPages)
                    g.arenaPeakPages = static_cast<unsigned>(arena->pageCount());
                if (usedBytes > g.lifeArenaBytes)
                    g.lifeArenaBytes = usedBytes;
                if (usedDescriptors > g.lifeArenaDesc)
                    g.lifeArenaDesc = usedDescriptors;
            }
        }
    }

    // CSV: the compose list's recording, and inside it the HUD and menu draws on their own.
    std::optional<r5_timing::CsvPhase> composeTime;
    composeTime.emplace("present_compose");
    const auto renderUi = [&](native::NativeUi& pass_, ID3D12Resource* target, const level_ui::Frame& frame,
                              level_ui::Result& result, bool clear) {
        composeTime.reset();
        HRESULT drawn;
        {
            r5_timing::CsvPhase uiTime("present_ui");
            drawn = pass_.render(g.device12.Get(), g.list.Get(), target, index, frame, result, clear,
                useNative ? g.probe.arenaFor(nativeSlot) : nullptr);
        }
        composeTime.emplace("present_compose");
        return drawn;
    };
    const D3D12_RESOURCE_BARRIER toOutputWork = Transition(
        output.Get(), D3D12_RESOURCE_STATE_PRESENT,
        D3D12_RESOURCE_STATE_RENDER_TARGET);
    g.list->ResourceBarrier(1, &toOutputWork);

    const bool wantUi = (ui != nullptr) || (uiResult != nullptr);
    UiOrder uiOrder = UiOrder::Off;
    // Match the UI device-frame sample to the live play-frame archive that
    // will hold the final back-buffer readback.
    if (useLive && g.levelPath.disabled && ui && uiResult && ui->sample && !ui->menu)
    {
        const UiOrder requested = uiOrderDiagnostic();
        if (requested != UiOrder::Off && g.levelLive.hasSampledGradeOutput(ui->deviceFrame) &&
            std::any_of(ui->draws.begin(), ui->draws.end(), [](const level_ui::Draw& draw) {
                return !draw.vertices.empty() && draw.clip[0] < draw.clip[2] && draw.clip[1] < draw.clip[3];
            }))
        {
            uiOrder = requested;
        }
    }
    if (pda && useNative)
    {
        presentStep = "pdaScreen";
        if (g.pdaScreen)
        {
            const D3D12_RESOURCE_DESC old = g.pdaScreen->GetDesc();
            if (old.Width != pda->width || old.Height != pda->height || old.Format != outputFormat)
                hr = E_UNEXPECTED; // a resize drains and releases it first
        }
        else
        {
            D3D12_HEAP_PROPERTIES heap{};
            heap.Type = D3D12_HEAP_TYPE_DEFAULT;
            D3D12_RESOURCE_DESC desc{};
            desc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
            desc.Width = pda->width;
            desc.Height = pda->height;
            desc.DepthOrArraySize = 1;
            desc.MipLevels = 1;
            desc.Format = outputFormat;
            desc.SampleDesc.Count = 1;
            desc.Flags = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
            hr = g.device12->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc,
                D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, nullptr, IID_PPV_ARGS(&g.pdaScreen));
            native::pdaScreen = g.pdaScreen.Get();
        }
        if (SUCCEEDED(hr))
        {
            D3D12_RESOURCE_BARRIER barrier{};
            barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
            barrier.Transition.pResource = g.pdaScreen.Get();
            barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
            barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
            barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_RENDER_TARGET;
            g.list->ResourceBarrier(1, &barrier);
            level_ui::Result drawn{};
            {
                const native::PassScope pass(g.list.Get(), r5_gpu::Pass::ui);
                hr = renderUi(g.pdaUi, g.pdaScreen.Get(), *pda, drawn, true);
            }
            std::swap(barrier.Transition.StateBefore, barrier.Transition.StateAfter);
            g.list->ResourceBarrier(1, &barrier);
        }
        if (FAILED(hr))
        {
            g.list->Close();
            abandon();
            return hr;
        }
    }
    if (uiOrder == UiOrder::Early)
    {
        const native::PassScope pass(g.list.Get(), r5_gpu::Pass::ui);
        presentStep = "g.levelUi.render", hr = renderUi(g.levelUi, output.Get(), *ui, *uiResult, true);
        if (FAILED(hr))
        {
            g.list->Close();
            abandon();
            return hr;
        }
    }

    if (useLive)
    {
        const native::PassScope pass(g.list.Get(), r5_gpu::Pass::final_copy);
        presentStep = "g.levelLive.copyToOutput", hr = g.levelLive.copyToOutput(g.list.Get(), output.Get());
        if (SUCCEEDED(hr))
            ++g.levelPath.direct;
    }
    else if (useBlank)
    {
        presentStep = "ensureBlankRtvHeap", hr = ensureBlankRtvHeap();
        if (SUCCEEDED(hr))
        {
            D3D12_RENDER_TARGET_VIEW_DESC view{};
            view.Format = outputFormat;
            view.ViewDimension = D3D12_RTV_DIMENSION_TEXTURE2D;
            view.Texture2D.MipSlice = 0;
            view.Texture2D.PlaneSlice = 0;
            D3D12_CPU_DESCRIPTOR_HANDLE target =
                g.blankRtvHeap->GetCPUDescriptorHandleForHeapStart();
            target.ptr += static_cast<SIZE_T>(index) * g.blankRtvStride;
            g.device12->CreateRenderTargetView(output.Get(), &view, target);
            constexpr float kBlack[] = { 0.0f, 0.0f, 0.0f, 1.0f };
            g.list->ClearRenderTargetView(target, kBlack, 0, nullptr);
            ++g.levelPath.blank;
        }
    }
    else
    {
        // Native pass (other worker): input enters/exits PIXEL_SHADER_RESOURCE,
        // output enters/exits RENDER_TARGET.
        ++g.levelPath.compose;
        if (g.levelPath.disabled)
            hr = E_UNEXPECTED;
        else
            presentStep = "compose", hr = compose(g.device12.Get(), g.list.Get(), scene.Get(),
                output.Get(), index);
    }
    // Draw UI after the world copy or blank clear by default,
    // before PRESENT. The output stays RENDER_TARGET while drawing
    // except for the brief COPY_SOURCE windows of the sampled readbacks.
    // Both null keeps every earlier mode identical; a half pair or a UI
    // request off the native no-import world/blank path fails closed.
    bool uiSampled = false;
    // Never overwrite a world copy / blank / compose failure with a
    // successful UI render: the existing FAILED(hr) cleanup below stays.
    if (SUCCEEDED(hr) && wantUi)
    {
        if (ui == nullptr || uiResult == nullptr)
            hr = E_POINTER;
        else if (!useNative || !g.levelPath.disabled || (!useLive && !useBlank))
            hr = E_UNEXPECTED;
        else if (uiOrder != UiOrder::Early)
        {
            const native::PassScope pass(g.list.Get(), r5_gpu::Pass::ui);
            presentStep = "g.levelUi.render", hr = renderUi(g.levelUi, output.Get(), *ui, *uiResult, false);
        }
        if (FAILED(hr))
        {
            g.list->Close();
            if (useNative)
                abandon();
            return hr;
        }
        uiSampled = ui->sample;
    }
    if (SUCCEEDED(hr) && samplePath[0])
        presentStep = "pixels12", hr = pixels12(g.device12.Get(), g.list.Get(), output.Get());
    if (FAILED(hr))
    {
        g.list->Close();
        abandon();
        return hr;
    }
    if (scene) {
        const auto release = Transition(scene.Get(), D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE,
            D3D12_RESOURCE_STATE_COMMON);
        g.list->ResourceBarrier(1, &release);
    }
    const auto drawPreviewLabel = [&] {
        if (packet.textOverlay)
            return;
        if (!g.previewLabel.prepare(g.device12.Get(), output.Get()))
            return;
        const native::PassScope pass(g.list.Get(), r5_gpu::Pass::ui);
        const auto dest = Transition(output.Get(), D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_COPY_DEST);
        g.list->ResourceBarrier(1, &dest);
        g.previewLabel.draw(g.list.Get(), output.Get());
        const auto restore = Transition(output.Get(), D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_RENDER_TARGET);
        g.list->ResourceBarrier(1, &restore);
    };
#if !defined(OGSR_PRIVATE_N8_B5_LABEL)
    if (useNative && level_interactive::enabled())
        drawPreviewLabel();
#endif
    if (uiOrder != UiOrder::Off)
    {
        presentStep = "g.levelLive.recordUiPresentSample", hr = g.levelLive.recordUiPresentSample(g.list.Get(), output.Get(), uiOrder == UiOrder::Early);
        if (FAILED(hr))
        {
            g.list->Close();
            abandon();
            return hr;
        }
    }
#if defined(OGSR_PRIVATE_N8_B5_LABEL)
    if (useNative)
        drawPreviewLabel();
#endif
    if (g.nativeOnly)
    {
        presentStep = "ensureLastPresent", hr = ensureLastPresent(output->GetDesc());
        if (FAILED(hr))
        {
            g.list->Close();
            abandon();
            return hr;
        }
        const native::PassScope pass(g.list.Get(), r5_gpu::Pass::final_copy);
        const auto source = Transition(output.Get(), D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_COPY_SOURCE);
        g.list->ResourceBarrier(1, &source);
        g.list->CopyResource(g.lastPresent.Get(), output.Get());
        const auto target = Transition(output.Get(), D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET);
        g.list->ResourceBarrier(1, &target);
    }
    const D3D12_RESOURCE_BARRIER toPresent = Transition(output.Get(),
        D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_PRESENT);
    g.list->ResourceBarrier(1, &toPresent);
    g.timers.close(g.list.Get()); // last timestamp and resolve; nothing without a timed frame
    presentStep = "g.list->Close", hr = g.list->Close();
    R5_FAULT("close", hr, E_FAIL);
    if (FAILED(hr))
    {
        abandon();
        return hr;
    }
    // The native proof list stays open for the upload and draw probes; close
    // it alongside compose. A Close failure abandons everything: neither
    // list executes, nothing is signalled or counted.
    if (useNative)
    {
        presentStep = "nativeList->Close", hr = nativeList->Close();
        if (FAILED(hr))
        {
            abandon();
            return hr;
        }
    }

    composeTime.reset();

    // One Execute for every open list; one shared signal covers all of
    // them on the monotonic fence timeline.
    std::optional<r5_timing::CsvPhase> executeTime;
    executeTime.emplace("present_execute");
    g.timers.executing(); // the Tracy build stamps the submit
    {
    ZoneScopedN("execute_lists");
    if (useNative)
    {
        if (useLive)
        {
            ID3D12CommandList* const lists[] = { nativeList, g.list.Get() };
            r5_audit::count(r5_audit::Id::Execute12);
            r5_audit::SubmitScope submit("present");
            g.directQueue->ExecuteCommandLists(2, lists);
        }
        else
        {
            ID3D12CommandList* const lists[] = { g.list.Get(), nativeList };
            r5_audit::count(r5_audit::Id::Execute12);
            r5_audit::SubmitScope submit("present");
            g.directQueue->ExecuteCommandLists(2, lists);
        }
        g.probe.executed();
    }
    else
    {
        ID3D12CommandList* const lists[] = { g.list.Get() };
        r5_audit::count(r5_audit::Id::Execute12);
        r5_audit::SubmitScope submit("present");
        g.directQueue->ExecuteCommandLists(1, lists);
    }
    }

    executeTime.reset();
    std::optional<r5_timing::CsvPhase> signalTime;
    signalTime.emplace("present_signal");
    presentStep = "g.directQueue->Signal";
#if defined(OGSR_PRIVATE_FAULT)
    if (faultHere("signal"))
        hr = E_FAIL; // the work is queued; no signal follows it
    else
#endif
        hr = g.directQueue->Signal(g.fence.Get(), g.fenceNext);
    signalTime.reset();
    if (FAILED(hr))
    {
        // Work is queued with no fence to retire it: poison the ring so
        // its slots are never reused while busy. Compose keeps its legacy
        // contract (no fence recorded, device presumably lost).
        if (useNative)
        {
            g.native.poison(hr);
            g.probe.poison(hr);
            g.levelDraw.poison(hr);
        }
        return hr;
    }
    // The value is used up once signalled, whatever fails after this point.
    const unsigned long long signalled = g.fenceNext;
    g.indexFence[index] = g.fenceNext++;
    noteSignal(signalled);
    if (useLive)
    {
        // Stamp the history writes with the fence just signalled
        // before commit, which never sees the fence value.
        presentStep = "g.levelLive.publishHistory", hr = g.levelLive.publishHistory(signalled);
        R5_FAULT("history", hr, E_FAIL);
        if (FAILED(hr))
        {
            return hr;
        }
        // Stamp this frame's exposure reduction too.
        presentStep = "g.levelLive.publishExposure", hr = g.levelLive.publishExposure(signalled);
        R5_FAULT("exposure", hr, E_FAIL);
        if (FAILED(hr))
        {
            return hr;
        }
        presentStep = "g.levelLive.commit", hr = g.levelLive.commit();
        R5_FAULT("commit", hr, E_FAIL);
        if (FAILED(hr))
        {
            return hr;
        }
    }
    if (useNative)
    {
        g.native.publish(nativeSlot, nativeSerial, signalled);
        g.timers.publish();
        // Seal with the actual submission fence; a seal failure poisons
        // both sides so the frame never counts half-committed. The signal
        // above already carries a real fence, so return the checked-out
        // scene first and never leak the checkout on this path.
        presentStep = "g.probe.commit", hr = g.probe.commit(signalled);
        if (FAILED(hr))
        {
            if (scene)
            {
                ID3D12Fence* fence = g.fence.Get();
                g.on12->ReturnUnderlyingResource(g.surface11.Get(), 1, &g.indexFence[index], &fence);
            }
            return hr;
        }
        presentStep = "g.levelDraw.commit", hr = g.levelDraw.commit(signalled);
        if (FAILED(hr))
        {
            if (scene)
            {
                ID3D12Fence* fence = g.fence.Get();
                g.on12->ReturnUnderlyingResource(
                    g.surface11.Get(), 1, &g.indexFence[index], &fence);
            }
            return hr;
        }
        // Seal the pipe draw with the same submission fence; a seal
        // failure poisons the draw and returns the checked-out scene the
        // same way.
        presentStep = "g.draw.commit", hr = probeDraws ? g.draw.commit(signalled) : S_OK;
        if (FAILED(hr))
        {
            if (scene)
            {
                ID3D12Fence* fence = g.fence.Get();
                g.on12->ReturnUnderlyingResource(g.surface11.Get(), 1, &g.indexFence[index], &fence);
            }
            return hr;
        }
    }
    if (scene) {
        ID3D12Fence* fence = g.fence.Get();
        presentStep = "g.on12->ReturnUnderlyingResource", hr = g.on12->ReturnUnderlyingResource(g.surface11.Get(), 1, &g.indexFence[index], &fence);
        if (FAILED(hr)) return hr;
    }
    if (samplePath[0])
    {
        presentStep = "WaitForValue", hr = WaitForValue(g.fence.Get(), g.indexFence[index], g.fenceEvent);
        if (FAILED(hr)) return hr;
        presentStep = "savePixels12", hr = savePixels12(samplePath);
        if (FAILED(hr)) return hr;
    }
    if (uiSampled)
    {
        // The UI copies ran on g.list above; the fence already covers them.
        // No mapped upload is read: only the retired readback maps.
        presentStep = "WaitForValue", hr = WaitForValue(g.fence.Get(), g.indexFence[index], g.fenceEvent);
        if (FAILED(hr)) return hr;
        presentStep = "g.levelUi.finishSample", hr = g.levelUi.finishSample(index, ui->width, ui->height,
            uiResult->before, uiResult->after);
        if (FAILED(hr)) return hr;
    }
    if (useLive)
    {
        if (g.levelLive.needsSampleWait())
        {
            presentStep = "WaitForValue", hr = WaitForValue(g.fence.Get(), g.indexFence[index], g.fenceEvent);
            if (FAILED(hr)) return hr;
            presentStep = "g.levelLive.finishSample", hr = g.levelLive.finishSample();
        }
        else
        {
            presentStep = "g.levelLive.finishUnsampled", hr = g.levelLive.finishUnsampled();
        }
        if (FAILED(hr))
            return hr;
    }

    // Present AFTER the compose execute is queued; the runtime orders the
    // present behind the RENDER_TARGET->PRESENT transition on this queue.
    {
        r5_audit::PresentScope presenting;
        // DXGI may send the window a message from here and wait for the main thread to handle it.
        const r5_render::Thread::Dxgi sending(g.renderThread);
        r5_timing::Span span("swapchain", nullptr, r5_timing::Kind::Phase);
        presentStep = "swapchain->Present", hr = swapchain->Present(syncInterval, presentFlags);
        // For the frame CSV, before the span and any lock.
        if (r5_timing::csvOn())
            result.presentTicks = r5_timing::ticks();
    }
    R5_FAULT("present", hr, DXGI_ERROR_INVALID_CALL);
    if (SUCCEEDED(hr) && useLive)
        result.outputFormat = static_cast<std::uint32_t>(outputFormat);
    if (SUCCEEDED(hr) && g.nativeOnly)
        g.lastPresentValid = true;
    // Lead 44B: a frame before the first measured exposure makes no thumbnail.
    if (SUCCEEDED(hr) && g.nativeOnly && useLive && g.levelLive.exposureApplied())
        result.worldPresented = true;
    return hr;
}

FramePacket takeFramePacket()
{
    // The next packet may only go when the last present is done, loading and menu frames too.
    deviceIdle(r5_idle::Reason::hand_over);
    FramePacket packet = std::exchange(g.intake.packet, {});
    packet.fixOff = r5_fix_switches::current();
    packet.textOverlay = r5_audit::textOverlay.load(std::memory_order_relaxed);
    return packet;
}

// Everything that records and presents one packet. Runs on the render thread if there is one.
static void recordAndPresent(IDXGISwapChain3* swapchain, FramePacket& packet, FrameResult& result)
{
    const r5_idle::Owner::Present running(g.owner);
    result.frame = packet.frame;
    result.timeGlobal = packet.timeGlobal;
    result.levelReady = packet.levelReady;
    result.precache = packet.precache;
    {
        // On the render thread the timers of everything below name the packet's frame. Without a
        // thread they stay with the running frame.
        std::optional<r5_timing::FrameScope> timed;
        if (g.renderThread.current())
            timed.emplace(packet.frame);
        // Whatever reads a fix switch below answers for the frame being presented.
        const r5_fix_switches::ViewScope fixes(packet.fixOff);
        // The recorder takes the packet over before anything can fail: it is never dropped.
        if (packet.textureTimeMs)
            g.levelTextures.time(*packet.textureTimeMs);
        g.levelLive.adopt(packet);
        result.hr = presentFrame(swapchain, packet, result);
    }
    result.step = presentStep;
    if (FAILED(result.hr))
        result.failedCall = failedRecordCall();
    result.recorderFailed = g.levelLive.brokenHr();
    if (LevelLivePresent live{}; g.levelLive.takePresent(live))
        result.live = live;
    result.arenaPeakBytes = g.arenaPeakBytes;
    result.arenaLastBytes = g.arenaLastBytes;
    result.arenaPeakPages = g.arenaPeakPages;
    result.ui = std::move(packet.ui);
    result.uiLoading = packet.uiLoading;
}

// The main thread's copy of a finished present's results, and the emptied queue's storage for the next
// packet. Only after the job has ended.
static void adoptResult(FramePacket& packet, const FrameResult& result) noexcept
{
    g.intake.packet.views.recycle(packet.views);
    if (result.recorderFailed != 0)
        g.intake.broken = result.recorderFailed;
    g.seenArenaPeakBytes = result.arenaPeakBytes;
    g.seenArenaLastBytes = result.arenaLastBytes;
    g.seenArenaPeakPages = result.arenaPeakPages;
    if (result.outputFormat != 0)
        g.lastLiveOutputFormat = static_cast<DXGI_FORMAT>(result.outputFormat);
    if (result.worldPresented)
        g.worldSinceReset = true;
}

// Once after the posted job (PostedFrame): what queuing needs, and our reference to the swap chain.
static void adoptPosted(FramePacket& packet, const FrameResult& result) noexcept
{
    adoptResult(packet, result);
    g.postedChain.Reset();
}

// The wait alone; the consumer is completeFrame()'s.
static bool joinRender() noexcept
{
    return g.posted.join(g.renderThread, &adoptPosted);
}

bool completeFrame() noexcept
{
    return g.posted.complete(g.renderThread, &adoptPosted, [] {
        if (g.consume)
            g.consume();
    });
}

bool releaseFinishedFrame() noexcept
{
    if (g.posted.empty() || !g.posted.onPostingThread())
        return false;
    if (!completeFrame())
        refuseDevice("ui_cache");
    return true;
}

FrameResult present(IDXGISwapChain3* swapchain, FramePacket&& handedOver)
{
    FramePacket packet = std::move(handedOver);
    FrameResult result;
    // Waited for here. It counts its audit events under the phase and view of this moment.
    const r5_audit::Context audit = r5_audit::currentContext();
    const bool ran = g.renderThread.run([&] {
        const r5_audit::ContextScope counted(audit);
        recordAndPresent(swapchain, packet, result);
    });
    if (!ran)
        refuseDevice("present");
    adoptResult(packet, result);
    return result;
}

static void runPosted(void*)
{
    const r5_audit::ContextScope counted(g.postedAudit);
    const r5_timing::FrameScope timed(g.posted.packet.frame);
    // Also tells the frame CSV that this frame's present did not wait for the job.
    const r5_timing::CsvPhase job("render_job");
    recordAndPresent(g.postedChain.Get(), g.posted.packet, g.posted.result);
}

bool renderOverlaps() noexcept
{
    return g.renderMode == r5_render::Mode::on && g.renderThread.started();
}

void presentLater(IDXGISwapChain3* swapchain, FramePacket&& handedOver)
{
    // takeFramePacket() joined, and the frame before was collected: one frame is out at a time.
    if (!g.posted.empty() || !renderOverlaps())
        refuseDevice("present_later");
    g.posted.packet = std::move(handedOver);
    g.postedChain = swapchain; // our own reference while the job runs
    g.postedAudit = r5_audit::currentContext();
    if (!g.posted.post(g.renderThread, &runPosted, nullptr))
        refuseDevice("post");
}

bool collectPresent(FrameResult& out)
{
    if (!joinRender())
        refuseDevice("collect");
    return g.posted.take(out);
}

bool gpuMayBeBusy() noexcept
{
    return g.device12 && g.nativeOnly && g.idleFailed && g.device12->GetDeviceRemovedReason() == S_OK;
}

HRESULT deviceRemovedReason() noexcept
{
    return g.device12 ? g.device12->GetDeviceRemovedReason() : S_OK;
}

#if defined(OGSR_PRIVATE_FAULT)
const char* faultFired() noexcept
{
    return fault().fired ? fault().name : nullptr;
}

bool faultPublicExit() noexcept
{
    return fault().publicExit;
}
#endif

HRESULT drain()
{
    deviceIdle(r5_idle::Reason::drain);
    if (!g.device12)
        return S_FALSE; // never created: nothing to do

    if (!g.nativeOnly)
    {
        r5_audit::count(r5_audit::Id::Flush);
        g.immediateContext->Flush();
    }

    // Whole direct queue idle: every signalled value (all per-index
    // fences ride this one queue) is covered by one signal + wait.
    g.idleFailed = true;
    const unsigned long long value = g.fenceNext;
    HRESULT hr = g.directQueue->Signal(g.fence.Get(), value);
    if (FAILED(hr))
        return hr;
    noteSignal(value);
    ++g.fenceNext;
    hr = WaitForValue(g.fence.Get(), value, g.fenceEvent);
    R5_FAULT("drainwait", hr, DXGI_ERROR_DEVICE_HUNG);
    if (FAILED(hr))
        return hr;
    g.idleFailed = false;
    g.timers.collectAll();
    // N5: the actual drain signal just waited (resize/shutdown included),
    // and the actual completed value observed at that wait.
    g.lifeFence = g.fenceNext - 1;
    g.lifeCompleted = g.fence->GetCompletedValue();

    // Drain before teardown/resize: verify every pending native proof while
    // the queue is known idle. The count is cumulative, so resize keeps it.
    // A poisoned ring fails here via its sticky HRESULT — never silently.
    // The probe verifies its own pending readbacks the same way, then ends
    // the epoch (collect per completed fence, clearIdle after verification).
    if (g.nativeActive)
    {
        hr = g.native.drainVerify();
        if (FAILED(hr))
            return hr;
        hr = g.probe.drain(g.fence->GetCompletedValue());
        if (FAILED(hr))
            return hr;
        hr = g.draw.drain(g.fence->GetCompletedValue());
        if (FAILED(hr))
            return hr;
        hr = g.levelDraw.drain(g.fence->GetCompletedValue());
        if (FAILED(hr))
            return hr;
        handOverQueued();
        hr = g.levelLive.drain(g.fence->GetCompletedValue());
        takeRecorderState();
        if (FAILED(hr))
            return hr;
        hr = g.levelUi.drain();
        if (FAILED(hr))
            return hr;
        hr = g.pdaUi.drain();
        if (FAILED(hr))
            return hr;
        native::pdaScreen = nullptr;
        g.pdaScreen.Reset();
        g.previewLabel = {};
    }

    // Reset the frame list/allocators while the GPU is known idle so the
    // next surface() starts from pristine state.
    for (unsigned i = 0; i < kMaxBuffers; ++i)
    {
        hr = g.allocator[i]->Reset();
        if (FAILED(hr))
            return hr;
        g.indexFence[i] = 0;
    }
    hr = g.list->Reset(g.allocator[0].Get(), nullptr);
    if (FAILED(hr))
        return hr;
    hr = g.list->Close();
    if (FAILED(hr))
        return hr;

    // Drop the surface; device/queue/fence/allocators/list are preserved
    // for the next surface() (resize path).
    g.lastPresent.Reset();
    g.lastPresentValid = false;
    g.worldSinceReset = false;
    g.surface11.Reset();
    g.width = 0;
    g.height = 0;

    // Compose-side state must forget the dropped input texture.
    resetComposition();
    return S_OK;
}

// Query only after the drain fence to keep diagnostic work out of timing.
// Counts every stored message exactly (never a false zero) and reports the
// actual discard count through `discarded`. One callback per stored message
// at severity WARNING or worse; no INFO/MESSAGE, no aggregation and no
// suppressions even when messages repeat. Always fails on message loss;
// error-severity messages fail only when `failOnErrors` is set (native).
// Warnings pass only when failOnWarnings is false (the hybrid compatibility
// contract). Native-only passes failOnWarnings=true. The caller logs the counts
// and keeps tearing down (no fatal here): the missing end marker fails
// validation instead of aborting OS restoration.
HRESULT debugStatus(UINT& errors, UINT& warnings, UINT64& discarded,
    void (*report)(UINT, UINT, const char*), bool failOnErrors, bool failOnWarnings)
try
{
    deviceIdle(r5_idle::Reason::counters);
    errors = warnings = 0;
    discarded = 0;
    if (!g.debug) return S_FALSE;
    ComPtr<ID3D12InfoQueue> info;
    HRESULT hr = g.device12.As(&info);
    if (FAILED(hr)) return hr;
    const DebugInject& inject = debugInject();
    if (inject.present)
    {
        if (!inject.valid)
            return E_INVALIDARG;
        hr = info->AddMessage(D3D12_MESSAGE_CATEGORY_APPLICATION_DEFINED,
            D3D12_MESSAGE_SEVERITY_WARNING,
            static_cast<D3D12_MESSAGE_ID>(inject.id),
            kDebugInjectDescription);
        if (FAILED(hr))
            return hr;
    }
    discarded = info->GetNumMessagesDiscardedByMessageCountLimit();
    const UINT64 n = info->GetNumStoredMessagesAllowedByRetrievalFilter();
    for (UINT64 i = 0; i < n; ++i)
    {
        SIZE_T bytes = 0;
        hr = info->GetMessage(i, nullptr, &bytes);
        if (FAILED(hr)) return hr;
        std::vector<unsigned char> data(bytes);
        auto* msg = reinterpret_cast<D3D12_MESSAGE*>(data.data());
        hr = info->GetMessage(i, msg, &bytes);
        if (FAILED(hr)) return hr;
        D3D12_MESSAGE_ID reportedId = msg->ID;
        // The runtime canonicalizes application strings to
        // D3D12_MESSAGE_ID_STRING_FROM_APPLICATION (1), so an arbitrary enum
        // cast is not preserved. Tag only our exact signed negative control
        // with its requested ID; every driver/runtime message keeps its real
        // ID, and category, severity, description and counts are untouched.
        if (inject.present && inject.valid &&
            msg->Category == D3D12_MESSAGE_CATEGORY_APPLICATION_DEFINED &&
            msg->ID == D3D12_MESSAGE_ID_STRING_FROM_APPLICATION &&
            msg->pDescription &&
            std::strcmp(msg->pDescription, kDebugInjectDescription) == 0)
            reportedId = static_cast<D3D12_MESSAGE_ID>(inject.id);
        if (report && msg->Severity <= D3D12_MESSAGE_SEVERITY_WARNING)
            report(msg->Severity, reportedId, msg->pDescription);
        errors += msg->Severity <= D3D12_MESSAGE_SEVERITY_ERROR;
        warnings += msg->Severity == D3D12_MESSAGE_SEVERITY_WARNING;
    }
    g.debugSeen = n;
    if (discarded || (failOnErrors && errors) || (failOnWarnings && warnings))
        return E_FAIL;
    return S_OK;
}
catch (...) { return E_OUTOFMEMORY; }

// Runs with only g.device12 left of this module's objects. Releases it.
static void checkTeardown(TeardownStatus& out, void (*report)(UINT, UINT, const char*))
{
    out.checked = true;
    ComPtr<ID3D12InfoQueue> info;
    ComPtr<ID3D12DebugDevice> live;
    if (FAILED(g.device12.As(&info)) || FAILED(g.device12.As(&live)))
    {
        out.failed = true;
        return;
    }
    g.device12.Reset();
    live->AddRef();
    // Two references are ours: `info` and `live`.
    const ULONG refs = live->Release();
    out.refs = refs > 2 ? refs - 2 : 0;
    if (out.refs && FAILED(live->ReportLiveDeviceObjects(static_cast<D3D12_RLDO_FLAGS>(
            D3D12_RLDO_DETAIL | D3D12_RLDO_IGNORE_INTERNAL))))
        out.failed = true;
    const UINT64 n = info->GetNumStoredMessagesAllowedByRetrievalFilter();
    out.failed |= info->GetNumMessagesDiscardedByMessageCountLimit() != 0;
    for (UINT64 i = g.debugSeen; i < n; ++i)
    {
        SIZE_T bytes = 0;
        if (FAILED(info->GetMessage(i, nullptr, &bytes)))
        {
            out.failed = true;
            continue;
        }
        std::vector<unsigned char> data(bytes);
        auto* msg = reinterpret_cast<D3D12_MESSAGE*>(data.data());
        if (FAILED(info->GetMessage(i, msg, &bytes)))
        {
            out.failed = true;
            continue;
        }
        if (report && msg->Severity <= D3D12_MESSAGE_SEVERITY_WARNING)
            report(msg->Severity, msg->ID, msg->pDescription);
        out.errors += msg->Severity <= D3D12_MESSAGE_SEVERITY_ERROR;
        out.warnings += msg->Severity == D3D12_MESSAGE_SEVERITY_WARNING;
    }
}

void destroy(TeardownStatus* out, void (*report)(UINT, UINT, const char*))
{
    stopRenderThread();
    deviceIdle(r5_idle::Reason::shutdown);
    if (out)
    {
        const auto onIdle = out->onIdle;
        void* const context = out->onIdleContext;
        *out = {};
        out->onIdle = onIdle;
        out->onIdleContext = context;
    }
    if (!g.device12)
        return;
    const bool check = out && g.debug && g.nativeOnly;

    // Retire every per-index fence (shutdown path). Best effort: destroy()
    // is void, so failures here cannot propagate; the releases below run
    // regardless.
    if (!g.nativeOnly)
    {
        r5_audit::count(r5_audit::Id::Flush);
        g.immediateContext->Flush();
    }
    const unsigned long long value = g.fenceNext++;
    HRESULT idle = g.directQueue->Signal(g.fence.Get(), value);
    if (SUCCEEDED(idle))
    {
        noteSignal(value);
        idle = WaitForValue(g.fence.Get(), value, g.fenceEvent);
    }
    R5_FAULT("destroywait", idle, DXGI_ERROR_DEVICE_HUNG);
    const bool queueIdle = SUCCEEDED(idle);
    // A removed device reads nothing more; a timeout without removal may.
    const HRESULT removed = queueIdle ? S_OK : g.device12->GetDeviceRemovedReason();
    if (out)
    {
        out->idle = idle;
        out->removed = removed;
    }
    if (!queueIdle && g.nativeOnly && removed == S_OK)
    {
        if (out)
            out->abandoned = true;
        abandonedAtExit = true; // process exit returns the memory
        return;
    }
    if (queueIdle)
        g.timers.collectAll();
    g.timers.release();
    g.timersFailed = false;
    if (out && out->onIdle)
        out->onIdle(out->onIdleContext);
    for (unsigned i = 0; i < kMaxBuffers; ++i)
        g.indexFence[i] = 0;

    // Best effort: count already-retired proofs while tearing down (the
    // total survives release for shutdown logging). destroy() stays void.
    if (g.nativeActive && queueIdle)
    {
        g.native.drainVerify();
        g.probe.drain(g.fence->GetCompletedValue());
        g.draw.drain(g.fence->GetCompletedValue());
        g.levelDraw.drain(g.fence->GetCompletedValue());
        g.levelLive.drain(g.fence->GetCompletedValue());
        g.level.reset();
        g.levelDraw.reset();
        g.levelLive.reset();
        g.levelTextures.reset();
    }
    else
    {
        g.levelLive.reset();
        if (g.nativeOnly) // removed: nothing is read any more
        {
            g.level.reset();
            g.levelDraw.reset();
            g.levelTextures.reset();
        }
    }
    g.intake = {};
    g.prepared.reset(); // never used by the GPU
    g.draw.reset();
    g.probe.reset();
    g.previewLabel = {};
    g.lastPresent.Reset();
    g.lastPresentValid = false;
    g.worldSinceReset = false;
    g.levelUi.reset();
    g.pdaUi.reset();
    native::pdaScreen = nullptr;
    g.pdaScreen.Reset();
    g.native.release();
    g.nativeActive = false;

    // NOTE: no resetComposition() here — drain() owns the compose-side
    // reset. Call drain() before destroy() when composition state must be
    // reset; destroy() alone only retires fences and releases objects.
    g.surface11.Reset();
    g.width = 0;
    g.height = 0;
    g.blankRtvHeap.Reset();
    g.blankRtvStride = 0;

    g.list.Reset();
    for (unsigned i = 0; i < kMaxBuffers; ++i)
        g.allocator[i].Reset();
    if (g.fenceEvent)
    {
        CloseHandle(g.fenceEvent);
        g.fenceEvent = nullptr;
    }
    g.fence.Reset();
    g.on12.Reset();
    g.immediateContext.Reset();
    g.device11.Reset();
    g.directQueue.Reset();
    if (check)
        checkTeardown(*out, report);
    g.device12.Reset();
    g.debugSeen = 0;
    g.fenceNext = 1;
    g.debug = false;
    g.nativeOnly = false;
    g.levelPath = {};
}

} // namespace r5
