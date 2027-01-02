// dx10HW.cpp: implementation of the DX10 specialisation of CHW.
//////////////////////////////////////////////////////////////////////

#include "stdafx.h"
#include "../../Include/r5_diag_gate.h"
#include "../../Include/r5_fix_switches.h"
#include "../../Include/r5_main_gate.h"
#include "../../Include/vk_game_api.h"

#include "../xrRender/HW.h"
#include "../../xr_3da/XR_IOConsole.h"
#include "../../xr_3da/xr_input.h"
#include "../../Include/xrAPI/xrAPI.h"

#include "StateManager/dx10SamplerStateCache.h"
#include "StateManager/dx10StateCache.h"

#include "imgui.h"
#include "imgui_impl_dx11.h"
#include "imgui_impl_win32.h"
#include "imgui/Stratum2_Bold.hpp"
#include "imgui/imgui_styles.hpp"

#include <dxgi1_6.h>
#include <d3d12.h>
#include "r5_device.h"
#if defined(OGSR_PRIVATE_FAULT)
#include "r5_native_frames.h" // fenceAudit()
#endif
#include "../../Include/r5_audit.h"
#include "../../Include/r5_timing.h"
#include "../xrRenderPC_R4/level_ui_tap.h"
#include "../xrRenderPC_R4/level_ui_bridge.h"
#include "../../Include/level_flare.h"
#include "../../Include/level_world_ui.h"
#include "r5_level_draw.h"
#include "r5_level_life_log.h"
#include "r5_scene.h"
#include "native_read_ahead.h"
#include "level_live_mode.h"
#include "../../Include/window_mode.h"
#pragma comment(lib, "d3d12.lib")

extern ENGINE_API int g_current_renderer;
extern ENGINE_API bool g_r5_native;
// The renderer number selects the R5 presenter. The separate native flag distinguishes its D3D12 paths.
// Vulkan is renderer 5 too and has no D3D12 presenter.
static bool usingR5() { return g_current_renderer == 5 && !vk_game::selected; }
static bool usingNative() { return g_r5_native; }
// Releases a swap chain that was kept because the GPU might still write it.
static void releaseWhenIdle(r5::TeardownStatus& teardown, IDXGISwapChain2*& swapchain)
{
    teardown.onIdleContext = &swapchain;
    teardown.onIdle = [](void* context) {
        auto& kept = *static_cast<IDXGISwapChain2**>(context);
        if (kept)
        {
            kept->Release();
            kept = nullptr;
        }
    };
}
static void collectPresented(); // `on`: ends the frame the render thread still has
static r5_render::Mode commandedRenderThread = r5_render::Mode::off; // -r5_render_thread=
extern bool use_reshade; // the ReShade compatibility add-on is registered (x_ray.cpp)
static unsigned long long nativePresents = 0;
static bool liveOutputFormatLogged = false;
static bool imguiDx11Active = false;

// Checks the exact switch that disables importing the legacy world into the live renderer.
static bool levelLiveNoImportRequested()
{
    int argc = 0;
    LPWSTR* const argv = r5_diag_gate::argv(&argc);
    if (!argv)
        return false;

    for (int i = 1; i < argc; ++i)
    {
        if (std::wcscmp(argv[i], L"-level_live_no_import") == 0)
        {
            LocalFree(argv);
            return true;
        }
    }
    LocalFree(argv);
    return false;
}

// Chooses the SDR swap-chain format, with BGRA available only in the opted-in native live configuration.
static DXGI_FORMAT swapChainFormat()
{
    if (!usingR5() || !usingNative() || !r5::levelPathCounters().disabled ||
        r5::legacyN7Mode())
    {
        return DXGI_FORMAT_R8G8B8A8_UNORM;
    }

    wchar_t value[2]{};
    if (r5_diag_gate::envW(L"OGSR_N8_BGRA", value, _countof(value)) != 1 ||
        value[0] != L'1')
    {
        return DXGI_FORMAT_R8G8B8A8_UNORM;
    }

    int argc = 0;
    LPWSTR* const argv = r5_diag_gate::argv(&argc);
    if (!argv)
        return DXGI_FORMAT_R8G8B8A8_UNORM;
    bool grade = false;
    bool yard = false;
    for (int i = 1; i < argc; ++i)
    {
        grade |= std::wcscmp(argv[i], L"-level_grade_present") == 0;
        yard |= _wcsicmp(argv[i], L"-r5_yard") == 0 ||
            _wcsicmp(argv[i], L"-r5_yard_test") == 0 ||
            _wcsicmp(argv[i], L"-r5_yard_bench") == 0;
    }
    LocalFree(argv);
    return grade && !yard ? DXGI_FORMAT_B8G8R8A8_UNORM : DXGI_FORMAT_R8G8B8A8_UNORM;
}

void fill_vid_mode_list(CHW* _hw);
void free_vid_mode_list();

// Shares one UI capture bridge between the game callbacks, draw collector and presenter.
// Vulkan definitions: vk_flat_bridge.inl (capture) and vk_ui.cpp (save pictures).
namespace vk_ui_tap_backend {
bool collecting();
void fail(const char* token);
void submit(level_ui::Draw&& draw);
void game();
void menu();
void invalidateSave(const char* path);
bool exitMenu();
}
// One definition per tap function; each passes the call to the selected renderer.
namespace level_ui_tap {
bool collecting() { return vk_game::selected ? vk_ui_tap_backend::collecting() : level_ui_bridge::captureOpen(); }
void fail(const char* token) {
    if (vk_game::selected)
        vk_ui_tap_backend::fail(token ? token : "unknown");
    else
        level_ui_bridge::fail(token ? token : "unknown");
}
void submit(level_ui::Draw&& draw) {
    if (vk_game::selected)
        vk_ui_tap_backend::submit(std::move(draw));
    else
        level_ui_bridge::submitDraw(std::move(draw));
}
void game() {
    if (vk_game::selected)
        vk_ui_tap_backend::game();
    else
        level_ui_bridge::beginFrame(false);
}
void menu() {
    if (vk_game::selected)
        vk_ui_tap_backend::menu();
    else
        level_ui_bridge::beginFrame(true);
}
void loading() { if (!vk_game::selected) level_ui_bridge::beginLoading(); }
void overlay() { if (!vk_game::selected) level_ui_bridge::beginOverlay(); }
void pda() { if (!vk_game::selected) level_ui_bridge::beginPda(); }
void pdaEnd() { if (!vk_game::selected) level_ui_bridge::endPda(); }
bool freezeMovies() { return !vk_game::selected && level_ui_bridge::freezeMovies(); }
bool exitMenu() { return vk_game::selected ? vk_ui_tap_backend::exitMenu() : level_ui_bridge::exitMenuOptIn(); }
void invalidateSave(const char* path) {
    if (vk_game::selected)
        vk_ui_tap_backend::invalidateSave(path);
    else
        level_ui_images::invalidateSave(path);
}
} // namespace level_ui_tap

CHW HW;

CHW::CHW()
{
    if (!ThisInstanceIsGlobal())
    {
        ASSERT_FMT(false, "non global CHW");
    }

    Device.seqAppActivate.Add(this);
    Device.seqAppDeactivate.Add(this);

    DEVMODE dmi{};
    EnumDisplaySettings(nullptr, ENUM_CURRENT_SETTINGS, &dmi);
    psCurrentVidMode[0] = dmi.dmPelsWidth;
    psCurrentVidMode[1] = dmi.dmPelsHeight;
}

CHW::~CHW()
{
    Device.seqAppActivate.Remove(this);
    Device.seqAppDeactivate.Remove(this);
}

//////////////////////////////////////////////////////////////////////
// Construction/Destruction
//////////////////////////////////////////////////////////////////////
void CHW::CreateD3D()
{
    // Минимально поддерживаемая версия Windows => Windows Vista SP2 или Windows 7.
    R_CHK(CreateDXGIFactory1(IID_PPV_ARGS(&m_pFactory)));

    
    UINT i = 0;
    while (m_pFactory->EnumAdapters1(i, &m_pAdapter) != DXGI_ERROR_NOT_FOUND)
    {
        DXGI_ADAPTER_DESC desc;
        m_pAdapter->GetDesc(&desc);

        Msg("* Avail GPU [vendor:%X]-[device:%X]: %S", desc.VendorId, desc.DeviceId, desc.Description);

        m_pAdapter->Release();
        m_pAdapter = nullptr;
        ++i;
    }

    // In the Windows 10 April 2018 Update, there is now a new IDXGIFactory6 interface that supports
    // a new EnumAdapterByGpuPreference method which lets you enumerate adapters by 'max performance' or 'minimum power'
    IDXGIFactory6* pFactory6 = nullptr;
    if (SUCCEEDED(CreateDXGIFactory1(IID_PPV_ARGS(&pFactory6))))
    {
        pFactory6->EnumAdapterByGpuPreference(
            0, DXGI_GPU_PREFERENCE_HIGH_PERFORMANCE,IID_PPV_ARGS(&m_pAdapter));

        Msg(" !CHW::CreateD3D() use DXGI_GPU_PREFERENCE_HIGH_PERFORMANCE");

        _RELEASE(pFactory6);

        b_modern = true;
    }
    else
    {
        Msg(" !CHW::CreateD3D() use EnumAdapters1(0)");

        m_pFactory->EnumAdapters1(0, &m_pAdapter);
    }

}

void CHW::DestroyD3D()
{
    _SHOW_REF("refCount:m_pAdapter", m_pAdapter);
    _RELEASE(m_pAdapter);

    _SHOW_REF("refCount:pFactory", m_pFactory);
    _RELEASE(m_pFactory);
}

void CHW::CreateSwapChain2(HWND hw)
{
    if (vk_game::selected)
    {
        Msg("! R5VK forbidden D3D path %s", __FUNCTION__);
        std::abort();
    }
    // Set up the presentation parameters
    DXGI_SWAP_CHAIN_DESC1 desc{};

    SelectResolution(desc.Width, desc.Height);

    desc.Format = swapChainFormat();
    desc.AlphaMode = DXGI_ALPHA_MODE_IGNORE;

    desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD; // DXGI_SWAP_EFFECT_FLIP_DISCARD or DXGI_SWAP_EFFECT_DISCARD
    desc.Scaling = DXGI_SCALING_STRETCH;

    desc.BufferCount = desc.SwapEffect == DXGI_SWAP_EFFECT_FLIP_DISCARD ? r_back_buffer_count : 1; // For DXGI_SWAP_EFFECT_FLIP_DISCARD we need at least two
    desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;

    // Multisample
    desc.SampleDesc.Count = 1;
    desc.SampleDesc.Quality = 0;

    // Additional setup
    desc.Flags = DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH | DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING | DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT;

    DXGI_SWAP_CHAIN_FULLSCREEN_DESC fullscreen_desc{};
    fullscreen_desc.Windowed = true;

    fullscreen_desc.RefreshRate = {0, 1};

    IDXGIFactory2* pFactory2{};
    m_pAdapter->GetParent(IID_PPV_ARGS(&pFactory2));
    if (window_mode::background())
        R_CHK(pFactory2->MakeWindowAssociation(hw,
            DXGI_MWA_NO_WINDOW_CHANGES | DXGI_MWA_NO_ALT_ENTER));


    IDXGISwapChain1* swapchain{};
    IUnknown* presenter = usingR5() ? static_cast<IUnknown*>(r5::queue()) : static_cast<IUnknown*>(pDevice);
    {
        r5_audit::SwapchainScope swapchainCall;
        R_CHK(pFactory2->CreateSwapChainForHwnd(presenter, hw, &desc, &fullscreen_desc, nullptr, &swapchain));
    }

    _RELEASE(pFactory2);

    R_CHK(swapchain->GetDesc(&m_ChainDesc));
    R_CHK(swapchain->QueryInterface(IID_PPV_ARGS(&m_pSwapChain)));
    liveOutputFormatLogged = false;

    _RELEASE(swapchain);

    R_CHK(m_pSwapChain->SetMaximumFrameLatency(2));
    m_frameSlots.newSwapchain();
    m_frameLatencyWaitableObject = m_pSwapChain->GetFrameLatencyWaitableObject();
}

// Starts the render thread, or none for `off`. The new thread reports faults and is named as the main
// thread is; float settings are copied with every job.
static void startRender(r5_render::Mode mode)
{
    r5_render::syncCalls.report = [](const char* operation, DWORD error) {
        Msg("! R5THREAD %s failed: win32=%lu", operation, error);
    };
    if (!r5::startRenderThread(mode, [terminate = std::get_terminate()] {
            std::set_terminate(terminate);
            set_current_thread_name("R5 render");
            xrDebug::no_dialogs_on_this_thread();
        }, [](const char* reason) {
            Msg("! R5THREAD refused=%s", reason);
            FATAL("R5: the device was asked for while the render thread could not be joined");
        }, &collectPresented))
    {
        FATAL("R5: the render thread could not be started");
        std::terminate(); // a debugger's Continue returns from the report
    }
    level_ui_images::releaseFinishedFrame = &r5::releaseFinishedFrame;
    if (mode != r5_render::Mode::off)
        Msg("R5THREAD mode=%s", mode == r5_render::Mode::on ? "on" : "sync");
}

void CHW::CreateDevice(HWND m_hWnd)
{
    if (vk_game::selected)
    {
        Msg("! R5VK forbidden D3D path %s", __FUNCTION__);
        std::abort();
    }
    CreateD3D();

    // Display the name of video board
    DXGI_ADAPTER_DESC1 Desc;
    R_CHK(m_pAdapter->GetDesc1(&Desc));

    DumpVideoMemoryUsage();

    //	Warning: Desc.Description is wide string
    Msg("* Selected GPU [vendor:%X]-[device:%X]: %S", Desc.VendorId, Desc.DeviceId, Desc.Description);

    const bool UseDXDBG = !!strstr(Core.Params, "-dxdbg");

    UINT createDeviceFlags{};

    if (UseDXDBG)
        createDeviceFlags |= D3D11_CREATE_DEVICE_DEBUG;

    auto& pContext = d3d_contexts_pool[CHW::IMM_CTX_ID];

    constexpr D3D_FEATURE_LEVEL pFeatureLevels[] = {
        D3D_FEATURE_LEVEL_11_1,
        D3D_FEATURE_LEVEL_11_0,
    };

    const bool noLegacyWanted = r5_audit::noLegacyRequested();
    const bool nativeOnlyWanted = r5_audit::nativeOnlyRequested();
    r5_timing::setCpuZones(usingR5() && usingNative());
    if (nativeOnlyWanted)
    {
        const bool strictOk = usingR5() && usingNative() && r5::liveStaticMode() &&
            levelLiveNoImportRequested() && r5_audit::nativeOnlyFlagsValid(true);
        if (!strictOk)
        {
            r5_audit::emitStop([](const char* line) { Msg("%s", line); }, "invalid_flags");
            DestroyD3D();
            return;
        }
        // N9 T1: a render thread for everything below present(), off unless a diagnostic run asks.
        r5_render::Mode renderThread = r5_render::Mode::off;
        if (!r5_render::modeFrom(r5_diag_gate::process(), renderThread))
            FATAL("R5: -r5_render_thread= takes off, sync or on");
        const HRESULT nativeHr = r5::createNativeOnly(m_pAdapter, createDeviceFlags);
        if (FAILED(nativeHr))
        {
            Msg("* R5 native-only: native core init failed hr=0x%08x", static_cast<unsigned>(nativeHr));
            r5_audit::emitStop([](const char* line) { Msg("%s", line); }, "core_init");
            DestroyD3D();
            return;
        }
        noLegacy = true;
        nativeOnly = true;
        // Recording reads these log sinks, so they are set before it has a thread of its own.
        level_world_ui::logLine = [](const char* line) { Msg("%s", line); };
        level_flare::sink = [](const char* line) { Msg("%s", line); };
        commandedRenderThread = renderThread;
        startRender(r5_render::Mode::off); // the thread itself follows the swap chain
        r5_timing::setVideoMemory([](unsigned long long& used, unsigned long long& budget) {
            IDXGIAdapter3* adapter = nullptr;
            if (!HW.m_pAdapter || FAILED(HW.m_pAdapter->QueryInterface(&adapter)))
                return false;
            DXGI_QUERY_VIDEO_MEMORY_INFO info{};
            const HRESULT hr = adapter->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_LOCAL, &info);
            adapter->Release();
            used = info.CurrentUsage;
            budget = info.Budget;
            return SUCCEEDED(hr);
        });
        nativePresents = 0;
        FeatureLevel = D3D_FEATURE_LEVEL_11_0;
        Msg("* R5 native-only: D3D12 core and presentation lists created (d3d11=0 d3d11on12=0)");
    }
    else if (noLegacyWanted)
    {
        const bool strictOk = usingR5() && usingNative() && r5::liveStaticMode() &&
            levelLiveNoImportRequested() && r5_audit::noLegacyFlagsValid(true);
        if (!strictOk)
        {
            r5_audit::emitStop([](const char* line) { Msg("%s", line); }, "invalid_flags");
            DestroyD3D();
            return;
        }
        const HRESULT probeHr = r5::createNativeCoreProbe(m_pAdapter, createDeviceFlags);
        if (FAILED(probeHr))
        {
            Msg("* R5 no-legacy probe: native core init failed hr=0x%08x", static_cast<unsigned>(probeHr));
            r5_audit::emitStop([](const char* line) { Msg("%s", line); }, "core_init");
            DestroyD3D();
            return;
        }
        Msg("* R5 no-legacy probe: native core created and rolled back before attachLegacy (d3d11=0)");

        // CPU-only startup needs adapter caps and display size. It returns before creating graphics and overlay state.
        noLegacy = true;
        FeatureLevel = D3D_FEATURE_LEVEL_11_0;
        m_ChainDesc.BufferDesc.Width = psCurrentVidMode[0];
        m_ChainDesc.BufferDesc.Height = psCurrentVidMode[1];
        return;
    }
    else if (usingR5())
    {
        nativePresents = 0;
        if (usingNative())
            R_CHK(r5::createNativeHybrid(m_pAdapter, createDeviceFlags, &pDevice, &pContext, &FeatureLevel));
        else
            R_CHK(r5::create(m_pAdapter, createDeviceFlags, &pDevice, &pContext, &FeatureLevel));
        r5::setLevelLiveNoImport(
            usingNative() && r5::liveStaticMode() && levelLiveNoImportRequested());
    }
    else
    {
    r5_audit::count(r5_audit::Id::Device11);
    R_CHK(D3D11CreateDevice(
        m_pAdapter
        , D3D_DRIVER_TYPE_UNKNOWN // Если мы выбираем конкретный адаптер, то мы обязаны использовать D3D_DRIVER_TYPE_UNKNOWN.
        , nullptr
        , createDeviceFlags
        , pFeatureLevels
        , std::size(pFeatureLevels)
        , D3D11_SDK_VERSION
        , &pDevice
        , &FeatureLevel
        , &pContext));
    r5_audit::installD3D11(pDevice, pContext);
    }

    R_ASSERT(FeatureLevel >= D3D_FEATURE_LEVEL_11_0); //На всякий случай

    if (!nativeOnly)
    {
        for (int id = 0; id < R__NUM_PARALLEL_CONTEXTS; ++id)
        {
            r5_audit::count(r5_audit::Id::Deferred);
            const HRESULT R = pDevice->CreateDeferredContext(0, &d3d_contexts_pool[id]);
            R_ASSERT(SUCCEEDED(R));
            r5_audit::registerContext(d3d_contexts_pool[id], id + 1);
        }
    }

    CreateSwapChain2(m_hWnd);
    // Threaded frames are paced on the swap chain's wait handle: without one there is no thread.
    if (commandedRenderThread != r5_render::Mode::off)
    {
        if (m_frameLatencyWaitableObject)
            startRender(commandedRenderThread);
        else
        {
            commandedRenderThread = r5_render::Mode::off;
            Msg("! R5THREAD mode=off reason=no_frame_latency_wait_handle");
        }
    }

    //// https://habr.com/ru/post/308980/
    //IDXGIDevice1* pDeviceDXGI = nullptr;
    //R_CHK(pDevice->QueryInterface(IID_PPV_ARGS(&pDeviceDXGI)));
    //R_CHK(pDeviceDXGI->SetMaximumFrameLatency(1));
    //_RELEASE(pDeviceDXGI);

    if (nativeOnly)
    {
        Msg("R5NATIVE active=renderer_r5_native api=d3d12 mode=native partial=0 d11on12=0 world=static present=direct vendor=%04x device=%04x size=%ux%u",
            Desc.VendorId, Desc.DeviceId, m_ChainDesc.BufferDesc.Width, m_ChainDesc.BufferDesc.Height);
        Msg("R5NATIVE services=native-load,native-resources,native-world,native-ui");
    }
    else if (usingNative())
    {
        if (r5::liveStaticMode())
        {
            // N3 live: static identity world, direct main-colour present, no
            // world service; marker syntax is validated by
            // tools/renderer_research/startup/startup.py --mode live.
            Msg("R5NATIVE active=renderer_r5_native api=d3d12 mode=hybrid partial=1 d11on12=1 world=static present=direct vendor=%04x device=%04x size=%ux%u",
                Desc.VendorId, Desc.DeviceId, m_ChainDesc.BufferDesc.Width, m_ChainDesc.BufferDesc.Height);
            Msg("R5NATIVE services=load,resources,ui,imgui");
        }
        else
        {
            // Native hybrid: D3D12 device with the D3D11On12 present path over the
            // shared R4 world. Services reuse the shared engine stack; the line
            // order (active before services) matches the startup validator.
            Msg("R5NATIVE active=renderer_r5_native api=d3d12 mode=hybrid partial=1 d11on12=1 world=r4 present=unwrap vendor=%04x device=%04x size=%ux%u",
                Desc.VendorId, Desc.DeviceId, m_ChainDesc.BufferDesc.Width, m_ChainDesc.BufferDesc.Height);
            Msg("R5NATIVE services=load,resources,world,ui,imgui");
        }
    }
    else
    Msg("R5START active=%s vendor=%04x device=%04x size=%ux%u feature=%x",
        usingR5() ? "renderer_r5 d3d12 11on12" : "renderer_r4 d3d11",
        Desc.VendorId, Desc.DeviceId, m_ChainDesc.BufferDesc.Width, m_ChainDesc.BufferDesc.Height, FeatureLevel);


    _SHOW_REF("* CREATE: DeviceREF:", pDevice);

     // Register immediate context in profiler
    if (!nativeOnly)
    {
        r5_audit::ToolScope tool("tracy");
        profiler_ctx = TracyD3D11Context(pDevice, pContext);
        gpu_zones::create();
    }

    SetFullscreenState(psDeviceFlags.test(rsFullscreen));

    const size_t memory = Desc.DedicatedVideoMemory;
    Msg("*     Texture memory: %d M", memory / (1024 * 1024));

    fill_vid_mode_list(this);

    if (UseDXDBG && !nativeOnly)
    { // https://walbourn.github.io/direct3d-sdk-debug-layer-tricks/
        Microsoft::WRL::ComPtr<ID3D11Debug> d3dDebug;
        if (SUCCEEDED(pDevice->QueryInterface(IID_PPV_ARGS(&d3dDebug))))
        {
            Microsoft::WRL::ComPtr<ID3D11InfoQueue> d3dInfoQueue;
            if (SUCCEEDED(d3dDebug->QueryInterface(IID_PPV_ARGS(&d3dInfoQueue))))
            {
                if (IsDebuggerPresent())
                {
                    d3dInfoQueue->SetBreakOnSeverity(D3D11_MESSAGE_SEVERITY_CORRUPTION, true);
                    // d3dInfoQueue->SetBreakOnSeverity(D3D11_MESSAGE_SEVERITY_ERROR, true);
                }

                // Add more message IDs here as needed
                D3D11_MESSAGE_ID hide[]{
                    D3D11_MESSAGE_ID_SETPRIVATEDATA_CHANGINGPARAMS,
                };

                D3D11_INFO_QUEUE_FILTER filter{};
                filter.DenyList.NumIDs = std::size(hide);
                filter.DenyList.pIDList = hide;
                d3dInfoQueue->AddStorageFilterEntries(&filter);
            }
        }
    }

    // You can use ImGui::SetAllocatorFunctions() before calling ImGui::CreateContext() to rewire memory allocation functions.
    ImGui::SetAllocatorFunctions([](size_t size, void* /*user_data*/) { return xr_malloc(size); }, [](void* ptr, void* /*user_data*/) { xr_free(ptr); });

    //-- Init ImGui
    //IMGUI_CHECKVERSION();
    ImGui::CreateContext(); //-- !!! should be

    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;

    static string_path fname_ini{};
    FS.update_path(fname_ini, fsgame::app_data_root, "imgui.ini");
    io.IniFilename = fname_ini;

    ImFontConfig def_font_config{};
    def_font_config.GlyphOffset.x = +1;
    def_font_config.GlyphOffset.y = -1;
    def_font_config.OversampleH = 2;
    strcpy_s(def_font_config.Name, "Stratum2_Bold 16");
    io.Fonts->AddFontFromMemoryCompressedBase85TTF(Stratum2_Bold_compressed_data_base85, 16.f, &def_font_config, io.Fonts->GetGlyphRangesCyrillic());

    string_path fname;
    FS.update_path(fname, fsgame::app_data_root, "imgui.ltx");
    CInifile imgui_custom_ltx{fname};
    const u32 style_idx = READ_IF_EXISTS(reinterpret_cast<CInifile*>(&imgui_custom_ltx), r_u32, "im_style", "theme_selected", 0);
    SetupStyle(style_idx);

    ImGui_ImplWin32_Init(m_hWnd);
    if (!nativeOnly)
    {
        r5_audit::ToolScope tool("imgui");
        ImGui_ImplDX11_Init(pDevice, pContext);
        imguiDx11Active = true; // preserve the legacy shutdown contract
    }
}

void CHW::DestroyDevice()
{
    if (noLegacy && !nativeOnly)
    {
        DestroyD3D();
        return;
    }

    if (!nativeOnly)
    {
        gpu_zones::destroy();
        r5::resetYard11();
    }
    extern unsigned r5TaaPasses, r5OtherPasses;
    Msg("R5AA taa=%u other=%u", r5TaaPasses, r5OtherPasses);
    r5_audit::frameEnd(r5_audit::Phase::Shutdown);
    if (imguiDx11Active)
    {
        r5_audit::ToolScope tool("imgui");
        ImGui_ImplDX11_Shutdown();
        imguiDx11Active = false;
    }

    //	Destroy state managers
    if (!nativeOnly)
    {
        RSManager.ClearStateArray();
        DSSManager.ClearStateArray();
        BSManager.ClearStateArray();
        SSManager.ClearStateArray();
    }

    if (usingNative())
    {
        // N9 T1: the render thread ends before the drain; the rest runs here. The last frame's result
        // is read first.
        collectPresented();
        r5::stopRenderThread();
        // A failed drain is named and teardown goes on: destroy() decides what
        // may be released.
        // A failed hybrid drain is fatal because only native-only teardown can retain in-flight resources.
        const HRESULT drained = r5::drain();
        if (!nativeOnly)
            R_CHK(drained);
        else if (FAILED(drained))
            Msg("! R5NATIVE error=drain hr=0x%08x removed=0x%08x", static_cast<unsigned>(drained),
                static_cast<unsigned>(r5::deviceRemovedReason()));
        // Memory exercise evidence: exactly one line, after R5AA and
        // before R5NATIVE end. After the successful drain above,
        // verified == retired == tables and uploads == 3 * epochs hold.
        const r5::NativeMemCounters mem = r5::nativeMemCounters();
        Msg("R5MEM uploads=%llu verified=%llu tables=%llu epochs=%llu",
            static_cast<unsigned long long>(mem.uploads),
            static_cast<unsigned long long>(mem.verified),
            static_cast<unsigned long long>(mem.tables),
            static_cast<unsigned long long>(mem.epochs));
        const r5::NativePipeCounters pipe = r5::nativePipeCounters();
        Msg("R5PIPE draws=%llu verified=%llu psos=%u hits=%llu",
            static_cast<unsigned long long>(pipe.draws),
            static_cast<unsigned long long>(pipe.verified),
            static_cast<unsigned>(pipe.psos),
            static_cast<unsigned long long>(pipe.hits));
        if (r5::liveStaticMode())
        {
            r5::logLevelLife("shutdown");
            const r5::LevelPathCounters path = r5::levelPathCounters();
            Msg("LEVELPATH disabled=%d unwrap=%llu compose=%llu direct=%llu blank=%llu",
                path.disabled ? 1 : 0,
                static_cast<unsigned long long>(path.unwrap),
                static_cast<unsigned long long>(path.compose),
                static_cast<unsigned long long>(path.direct),
                static_cast<unsigned long long>(path.blank));
        }
        UINT errors = 0, warnings = 0;
        UINT64 discarded = 0;
        // Native keeps per-message diagnostics visible under a separate
        // R5NINFO prefix (never R5INFO, which is forbidden in native logs).
        // A diagnostics failure is logged explicitly and teardown continues
        // (no R_CHK/FATAL here, so OS restoration still runs); the missing
        // end marker fails validation instead.
        const auto diagnostics = r5::debugStatus(errors, warnings, discarded, [](UINT severity, UINT id, const char* text) {
            Msg("R5NINFO severity=%u id=%u %.950s", severity, id, text);
        }, true, nativeOnly);
        if (FAILED(diagnostics))
        {
            Msg("R5NATIVE error=diagnostics hr=0x%08x errors=%u warnings=%u discarded=%llu",
                static_cast<unsigned>(diagnostics), errors, warnings,
                static_cast<unsigned long long>(discarded));
        }
        else
        {
            Msg("R5NATIVE debug=%d errors=%u warnings=%u", int(diagnostics == S_OK), errors, warnings);
            if (SUCCEEDED(drained))
                Msg("R5NATIVE end presents=%llu retired=%llu", nativePresents,
                    static_cast<unsigned long long>(r5::nativeRetired()));
        }
    }
    else if (usingR5())
    {
        R_CHK(r5::drain());
        UINT errors = 0, warnings = 0;
        UINT64 discarded = 0;
        const auto diagnostics = r5::debugStatus(errors, warnings, discarded, [](UINT severity, UINT id, const char* text) {
            Msg("R5INFO severity=%u id=%u %.950s", severity, id, text);
        }, false);
        R_CHK(diagnostics);
        Msg("R5DEBUG enabled=%d errors=%u warnings=%u", int(diagnostics == S_OK), errors, warnings);
        Msg("R5END retired=%llu", nativePresents);
    }
    if (m_frameLatencyWaitableObject)
    {
        CloseHandle(m_frameLatencyWaitableObject);
        m_frameLatencyWaitableObject = nullptr;
    }

    _SHOW_REF("refCount:m_pSwapChain", m_pSwapChain);
    if (!(usingR5() && r5::gpuMayBeBusy())) // its buffers may still be written
        _RELEASE(m_pSwapChain);

    if (m_frameLatencyWaitableObject)
    {
        CloseHandle(m_frameLatencyWaitableObject);
        m_frameLatencyWaitableObject = nullptr;
    }

    for (auto& id : d3d_contexts_pool)
    {
        _SHOW_REF("refCount:pContext", id);
        _RELEASE(id);
    }

    ID3D11Debug* d3dDebug = nullptr;
    if (pDevice && SUCCEEDED(pDevice->QueryInterface(IID_PPV_ARGS(&d3dDebug))))
    {
        d3dDebug->ReportLiveDeviceObjects(D3D11_RLDO_DETAIL | D3D11_RLDO_IGNORE_INTERNAL);

        _RELEASE(d3dDebug);
    }

    _SHOW_REF("DeviceREF:", pDevice);

    void LogD3D11DebugMessages();
    LogD3D11DebugMessages();

    _RELEASE(pDevice);

    if (!nativeOnly)
    {
        r5_audit::ToolScope tool("tracy");
        TracyD3D11Destroy(profiler_ctx);
    }
    if (usingR5())
    {
        r5::TeardownStatus teardown;
        releaseWhenIdle(teardown, m_pSwapChain);
        r5::destroy(&teardown, [](UINT severity, UINT id, const char* text) {
            Msg("R5NINFO teardown severity=%u id=%u %.900s", severity, id, text);
        });
        if (FAILED(teardown.idle))
            Msg("! R5NATIVE error=teardown_idle hr=0x%08x removed=0x%08x abandoned=%d",
                static_cast<unsigned>(teardown.idle), static_cast<unsigned>(teardown.removed),
                int(teardown.abandoned));
#if defined(OGSR_PRIVATE_FAULT)
        if (usingNative())
        {
            Msg("R5FAULT shutdown fired=%s swapchain_kept=%d", r5::faultFired() ? r5::faultFired() : "none",
                int(m_pSwapChain != nullptr));
            Msg("R5FAULT fence signals=%llu last=%llu reuse=%llu", r5::fenceAudit().signals, r5::fenceAudit().last,
                r5::fenceAudit().reuse);
        }
#endif
        if (teardown.checked)
            Msg("R5NATIVE teardown complete=%d refs=%u errors=%u warnings=%u", int(!teardown.failed),
                teardown.refs, teardown.errors, teardown.warnings);
        if (r5_diag_gate::frameLog())
            Msg("R5IDLE %s", r5::deviceIdleReport().c_str());
    }

    if (r5_audit::enabled() && !r5_audit::stopped())
    {
        // "native" only when no legacy device was ever created; the checker verifies it.
        const bool legacy = r5_audit::read(r5_audit::Id::On12) || r5_audit::read(r5_audit::Id::Device11);
        const char* mode = !usingR5() ? "r4" : (usingNative() && !legacy) ? "native" : "hybrid";
        r5_audit::emitCompleted([](const char* line) { Msg("%s", line); }, mode);
    }

    DestroyD3D();

    free_vid_mode_list();

    level_ui_bridge::onDeviceDestroy();
}

//////////////////////////////////////////////////////////////////////
// Resetting device
//////////////////////////////////////////////////////////////////////
void CHW::ResetDevice(HWND m_hWnd)
{
    // ResizeTarget below enters the swap chain before the drain in ResizeSwapChainBuffers does.
    if (usingR5())
    {
        collectPresented();
        r5::deviceIdle(r5_idle::Reason::device_reset);
    }
    r5_audit::PhaseScope resizing(r5_audit::Phase::Resize);
    if (imguiDx11Active)
    {
        r5_audit::ToolScope tool("imgui");
        ImGui_ImplDX11_InvalidateDeviceObjects();
    }

    DXGI_SWAP_CHAIN_DESC& cd = m_ChainDesc;

    DXGI_MODE_DESC& desc = cd.BufferDesc;

    SelectResolution(desc.Width, desc.Height);

    // DXGI ScenarioResizeTarget calls SetWindowPos without SWP_NOACTIVATE and
    // steals foreground during vid_restart. Background mode already applies
    // the same extent/position in UpdateWindowProps below, without activation.
    // Keep ResizeBuffers and every renderer reset step; normal mode is unchanged.
    if (!window_mode::background())
        CHK_DX(m_pSwapChain->ResizeTarget(&desc));
    ResizeSwapChainBuffers(desc.Width, desc.Height);

    SetFullscreenState(psDeviceFlags.test(rsFullscreen));

    Device.ShowMainWindow();

    if (imguiDx11Active)
    {
        r5_audit::ToolScope tool("imgui");
        ImGui_ImplDX11_CreateDeviceObjects();
    }
}

bool CHW::CheckFormatSupport(const DXGI_FORMAT format, const u32 feature) const
{
    u32 supports;

    if (nativeOnly)
    {
        r5_audit::emitStopWithStack([](const char* line) { Msg("%s", line); }, "format_support");
        FATAL("R5 native-only: unsupported D3D11 format query");
        return false;
    }
    if (SUCCEEDED(pDevice->CheckFormatSupport(format, &supports)))
    {
        if (supports & feature)
            return true;
    }

    return false;
}

void CHW::SelectResolution(u32& dwWidth, u32& dwHeight)
{
    fill_vid_mode_list(this);

    {
        dwWidth = psCurrentVidMode[0];
        dwHeight = psCurrentVidMode[1];
    }
}

void CHW::OnAppActivate()
{
}

void CHW::OnAppDeactivate()
{
}

// Borrows a legacy context from the device pool. Native-only callers are reported and rejected.
ID3D11DeviceContext* CHW::get_context(u32 context_id) const
{
    ASSERT_FMT(context_id < R__NUM_CONTEXTS, "wrong context id: [%u]", context_id);
    if (nativeOnly)
    {
        r5_audit::emitStopWithStack([](const char* line) { Msg("%s", line); }, "legacy_context");
        FATAL("R5 native-only: unsupported D3D11 context caller");
        return nullptr;
    }
    // vk_collect has no D3D contexts; fail loudly instead of indexing the pool.
    if (noLegacy && vk_game::selected)
        FATAL("R5VK vk_collect: D3D device use: context");
    return d3d_contexts_pool[context_id];
}

bool CHW::ThisInstanceIsGlobal() const
{
    return this == &HW;
}

// N9 T2: with a render thread one wait for a present-queue slot lasts a second and handles sent messages.
// After one that ran out or failed, a finished frame is completed (a failed one ends the game there) and a
// removed device gives up. A hidden window may stop giving slots back: its frames are then not drawn.
static constexpr int kSlotWaits = 10;
static DWORD slotWaitError = 0;
static bool framesSkipped = false; // the hidden window has given no slot since its waits ran out
static r5_wait::SlotWait waitForSlot(HANDLE slot)
{
    return r5_render::waitPumpingSends(slot, 1000, &slotWaitError);
}
static const char* checkSlotWait()
{
    if (!r5::completeFrame())
        return "the render thread could not be joined";
    return r5::deviceRemovedReason() != S_OK ? "the device was removed" : nullptr;
}
static void noSlot(const char* why)
{
    FATAL("R5: %s (wait error %lu); no frame can be handed over", why, slotWaitError);
    std::terminate(); // a debugger's Continue returns from the report
}
static bool windowHidden(IDXGISwapChain* swapchain)
{
    return IsIconic(Device.m_hWnd) || (swapchain && swapchain->Present(0, DXGI_PRESENT_TEST) == DXGI_STATUS_OCCLUDED);
}
// True when the next frame has its slot. False: there is none and the window is hidden.
static bool takeSlot(r5_wait::FrameSlots& slots, HANDLE handle, IDXGISwapChain* swapchain)
{
    slotWaitError = 0;
    // A window already seen not to give any gets one wait a frame, so that its messages are not held up.
    const char* const why = r5_wait::acquire(
        slots, [handle] { return waitForSlot(handle); }, &checkSlotWait, framesSkipped ? 1 : kSlotWaits);
    if (!why)
    {
        framesSkipped = false;
        return true;
    }
    if (!r5_wait::skipsFrame(why, windowHidden(swapchain)))
        noSlot(why);
    if (!std::exchange(framesSkipped, true))
        Msg("R5THREAD frames=skipped reason=hidden_window");
    return false;
}

void CHW::WaitOnSwapChain()
{ 
    // https://learn.microsoft.com/en-us/windows/uwp/gaming/reduce-latency-with-dxgi-1-3-swap-chains
    // Every successful wait takes a present-queue slot and only Present gives it back, so wait at most once per handed-over frame:
    // a frame that waited but did not present (window inactive, device lost) would otherwise eat a slot and the next waits would block forever.
    // With a render thread no frame is handed over without a slot, and its Present may need this thread
    // meanwhile.
    if (r5_render::threadExists())
    {
        // None for a hidden window: the next frame's start asks again.
        takeSlot(m_frameSlots, m_frameLatencyWaitableObject, m_pSwapChain);
        return;
    }
    if (!m_frameLatencyWaitableObject || !m_frameSlots.take())
        return;

    // Blocking wait (no spinning). The timeout only guards against a hung GPU / lost signal
    if (WaitForSingleObjectEx(m_frameLatencyWaitableObject, 1000, TRUE) == WAIT_OBJECT_0)
        m_frameSlots.confirm(); // threaded mode drops a hold that no wait confirmed
}

void CHW::DumpVideoMemoryUsage() const
{
    if (b_modern)
    {
        DXGI_ADAPTER_DESC1 Desc;
        R_CHK(m_pAdapter->GetDesc1(&Desc));

        IDXGIAdapter3* adapter3;
        DXGI_QUERY_VIDEO_MEMORY_INFO videoMemoryInfo;

        if (SUCCEEDED(m_pAdapter->QueryInterface(&adapter3)) 
            && SUCCEEDED(adapter3->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_LOCAL, &videoMemoryInfo)))
        {
            Msg("\n\tDedicated VRAM: %zu MB (%zu bytes)\n\tDedicated Memory: %zu MB (%zu bytes)\n\tShared Memory: %zu MB (%zu bytes)\n\tCurrentUsage: %zu MB (%zu bytes)\n\tBudget: %zu MB (%zu bytes)",
                Desc.DedicatedVideoMemory / 1024 / 1024, Desc.DedicatedVideoMemory, 
                Desc.DedicatedSystemMemory / 1024 / 1024, Desc.DedicatedSystemMemory,
                Desc.SharedSystemMemory / 1024 / 1024, Desc.SharedSystemMemory,
                videoMemoryInfo.CurrentUsage / 1024 / 1024, videoMemoryInfo.CurrentUsage,
                videoMemoryInfo.Budget/ 1024 / 1024, videoMemoryInfo.Budget
            );
        }
        else
        {
            Msg("\n\tDedicated VRAM: %zu MB (%zu bytes)\n\tDedicated Memory: %zu MB (%zu bytes)\n\tShared Memory: %zu MB (%zu bytes)",
                Desc.DedicatedVideoMemory / 1024 / 1024, Desc.DedicatedVideoMemory, 
                Desc.DedicatedSystemMemory / 1024 / 1024, Desc.DedicatedSystemMemory,
                Desc.SharedSystemMemory / 1024 / 1024, Desc.SharedSystemMemory
            );            
        }

        _RELEASE(adapter3);
    }
}

void CHW::UpdateWindowProps(HWND m_hWnd) const
{
    LONG_PTR dwWindowStyle{};

    // Set window properties depending on what mode were in.
    static const bool bBordersMode = !!strstr(Core.Params, "-draw_borders");
    if (bBordersMode)
        dwWindowStyle |= WS_BORDER | WS_DLGFRAME | WS_SYSMENU | WS_MINIMIZEBOX;

    SetWindowLongPtr(m_hWnd, GWL_STYLE, dwWindowStyle);

    // When moving from fullscreen to windowed mode, it is important to
    // adjust the window size after recreating the device rather than
    // beforehand to ensure that you get the window size you want.  For
    // example, when switching from 640x480 fullscreen to windowed with
    // a 1000x600 window on a 1024x768 desktop, it is impossible to set
    // the window size to 1000x600 until after the display mode has
    // changed to 1024x768, because windows cannot be larger than the
    // desktop.

    RECT m_rcWindowBounds;
    int fYOffset = 0;

    auto& dxgi_mode_desc = m_ChainDesc.BufferDesc;

    static const bool bCenter = !!strstr(Core.Params, "-center_screen");

    if (bCenter)
    {
        RECT DesktopRect;

        GetClientRect(GetDesktopWindow(), &DesktopRect);

        SetRect(&m_rcWindowBounds, 
            (DesktopRect.right - dxgi_mode_desc.Width) / 2, 
            (DesktopRect.bottom - dxgi_mode_desc.Height) / 2,
            (DesktopRect.right + dxgi_mode_desc.Width) / 2, 
            (DesktopRect.bottom + dxgi_mode_desc.Height) / 2);
    }
    else
    {
        if (bBordersMode)
            fYOffset = GetSystemMetrics(SM_CYCAPTION); // size of the window title bar

        SetRect(&m_rcWindowBounds, 0, 0, dxgi_mode_desc.Width, dxgi_mode_desc.Height);
    }

    if (bBordersMode)
        AdjustWindowRect(&m_rcWindowBounds, DWORD(dwWindowStyle), FALSE);

    const auto& position = window_mode::position();
    if (window_mode::background() && position.valid)
    {
        const LONG width = m_rcWindowBounds.right - m_rcWindowBounds.left;
        const LONG height = m_rcWindowBounds.bottom - m_rcWindowBounds.top;
        m_rcWindowBounds.left = position.x;
        m_rcWindowBounds.top = position.y - fYOffset;
        m_rcWindowBounds.right = position.x + width;
        m_rcWindowBounds.bottom = position.y - fYOffset + height;
    }
    SetWindowPos(m_hWnd, HWND_NOTOPMOST
        , m_rcWindowBounds.left
        , m_rcWindowBounds.top + fYOffset
        , (m_rcWindowBounds.right - m_rcWindowBounds.left)
        , (m_rcWindowBounds.bottom - m_rcWindowBounds.top)
        , SWP_NOCOPYBITS | SWP_FRAMECHANGED |
            (window_mode::background() ? SWP_NOACTIVATE : 0));
}

struct _uniq_mode
{
    _uniq_mode(LPCSTR v) : _val(v) {}
    LPCSTR _val;
    bool operator()(LPCSTR _other) const { return !_stricmp(_val, _other); }
};

void free_vid_mode_list()
{
    for (int i = 0; vid_mode_token[i].name; i++)
    {
        xr_free(vid_mode_token[i].name);
    }
    xr_free(vid_mode_token);
    vid_mode_token = nullptr;
}

void fill_vid_mode_list(CHW* _hw)
{
    if (vid_mode_token != nullptr)
        return;

    xr_vector<LPCSTR> _tmp;
    xr_vector<DXGI_MODE_DESC> modes;

    IDXGIOutput* pOutput;
    _hw->m_pAdapter->EnumOutputs(0, &pOutput);
    VERIFY(pOutput);

    UINT num = 0;
    DXGI_FORMAT format = DXGI_FORMAT_R8G8B8A8_UNORM;
    UINT flags = 0;

    // Get the number of display modes available
    pOutput->GetDisplayModeList(format, flags, &num, nullptr);

    // Get the list of display modes
    modes.resize(num);
    pOutput->GetDisplayModeList(format, flags, &num, &modes.front());

    _RELEASE(pOutput);

    for (u32 i = 0; i < num; ++i)
    {
        const DXGI_MODE_DESC& desc = modes[i];

        string32 str;

        if (desc.Width < 800)
            continue;

        xr_sprintf(str, sizeof(str), "%dx%d", desc.Width, desc.Height);

        if (_tmp.end() != std::find_if(_tmp.begin(), _tmp.end(), _uniq_mode(str)))
            continue;

        _tmp.push_back(nullptr);
        _tmp.back() = xr_strdup(str);
    }

    u32 _cnt = _tmp.size() + 1;

    vid_mode_token = xr_alloc<xr_token>(_cnt);

    vid_mode_token[_cnt - 1].id = -1;
    vid_mode_token[_cnt - 1].name = nullptr;

#ifdef DEBUG
    Msg("Available video modes[%d]:", _tmp.size());
#endif // DEBUG
    for (u32 i = 0; i < _tmp.size(); ++i)
    {
        vid_mode_token[i].id = i;
        vid_mode_token[i].name = _tmp[i];
#ifdef DEBUG
        Msg("[%s]", _tmp[i]);
#endif // DEBUG
    }
}

void LogD3D11DebugMessages()
{
    if (!HW.pDevice || !strstr(Core.Params, "-dxdbg") || IsDebuggerPresent())
        return;

    static std::recursive_mutex logCS;
    std::scoped_lock lock(logCS); // на всякий случай

    Microsoft::WRL::ComPtr<ID3D11InfoQueue> infoQueue;
    if (SUCCEEDED(HW.pDevice->QueryInterface(IID_PPV_ARGS(&infoQueue))) && infoQueue)
    {
        const UINT64 numMessages = infoQueue->GetNumStoredMessages();
        for (UINT64 i{}; i < numMessages; ++i)
        {
            SIZE_T messageLength{};
            infoQueue->GetMessage(i, nullptr, &messageLength); // Получаем размер

            xr_vector<char> messageData(messageLength);
            auto message = reinterpret_cast<D3D11_MESSAGE*>(messageData.data());

            if (SUCCEEDED(infoQueue->GetMessage(i, message, &messageLength)))
            { // Теперь у нас есть текст сообщения
                Log("---------[" __FUNCTION__ "]------------");
                Log(std::string{message->pDescription, message->DescriptionByteLength});
                Log("----------------------------------------");
            }
            else
            {
                Msg("!![%s] Failed infoQueue->GetMessage", __FUNCTION__);
            }
        }

        infoQueue->ClearStoredMessages(); // Очистить очередь сообщений
    }
    else
    {
        Msg("!![%s] Failed infoQueue", __FUNCTION__);
    }
}

void CHW::SetFullscreenState(bool fullscreen)
{
    if (!m_pSwapChain)
        return;

    if (fullscreen)
    {
        ApplyBorderlessFullscreen();
    }
    else
    {
        ApplyWindowedMode();
    }
}

void CHW::ApplyBorderlessFullscreen()
{
    const auto& position = window_mode::position();
    const bool backgroundPosition = window_mode::background() && position.valid;
    HMONITOR hMonitor = backgroundPosition
        ? MonitorFromPoint(POINT{ position.x, position.y }, MONITOR_DEFAULTTOPRIMARY)
        : MonitorFromWindow(Device.m_hWnd, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO mi{};
    mi.cbSize = sizeof(MONITORINFO);
    GetMonitorInfo(hMonitor, &mi);

    const int desktopWidth = mi.rcMonitor.right - mi.rcMonitor.left;
    const int desktopHeight = mi.rcMonitor.bottom - mi.rcMonitor.top;

    LONG_PTR dwWindowStyle{};
    SetWindowLongPtr(Device.m_hWnd, GWL_STYLE, dwWindowStyle);

    const int left = backgroundPosition ? position.x : mi.rcMonitor.left;
    const int top = backgroundPosition ? position.y : mi.rcMonitor.top;
    SetWindowPos(Device.m_hWnd, HWND_NOTOPMOST, left, top, desktopWidth, desktopHeight,
        SWP_NOCOPYBITS | SWP_FRAMECHANGED | (window_mode::background() ? SWP_NOACTIVATE : 0));
}

void CHW::ApplyWindowedMode()
{
    const u32 gameWidth = psCurrentVidMode[0];
    const u32 gameHeight = psCurrentVidMode[1];

    ResizeSwapChainBuffers(gameWidth, gameHeight);

    UpdateWindowProps(Device.m_hWnd);
}

// Returns a reference to the back-buffer surface used by the legacy render-target path.
HRESULT CHW::AcquireBackBufferSurface(ID3D11Texture2D** ppSurface)
{
    if (nativeOnly)
    {
        r5_audit::emitStopWithStack([](const char* line) { Msg("%s", line); }, "legacy_surface");
        return E_UNEXPECTED;
    }
    if (usingR5())
        return r5::surface(m_ChainDesc.BufferDesc.Width, m_ChainDesc.BufferDesc.Height, ppSurface);
    return m_pSwapChain->GetBuffer(0, IID_PPV_ARGS(ppSurface));
}

namespace
{
// Classifies the frame for audit accounting, with loading taking precedence over menu or pause.
r5_audit::Phase auditPhase()
{
    if (!g_loading_events.empty() || load_screen_renderer.IsActive())
        return r5_audit::Phase::Loading;
    if (IsMainMenuActive())
        return r5_audit::Phase::Menu;
    if (Device.Paused())
        return r5_audit::Phase::Pause;
    return g_pGameLevel ? r5_audit::Phase::Game : r5_audit::Phase::Menu;
}
} // namespace

#if defined(OGSR_PRIVATE_FAULT)
// Private fault build only: after an injected present failure, take the same
// drain and teardown a shutdown takes, log what they report, and end the process.
namespace
{
// Drains and tears down the presenter after an injected failure before ending the process.
[[noreturn]] void faultExit(IDXGISwapChain2*& swapchain, HRESULT failure)
{
    Msg("! R5FAULT fired=%s present_hr=0x%08x removed=0x%08x", r5::faultFired(), static_cast<unsigned>(failure),
        static_cast<unsigned>(r5::deviceRemovedReason()));
    const HRESULT drained = r5::drain();
    Msg("R5FAULT drain hr=0x%08x", static_cast<unsigned>(drained));
    UINT errors = 0, warnings = 0;
    UINT64 discarded = 0;
    const HRESULT diagnostics = r5::debugStatus(errors, warnings, discarded, [](UINT severity, UINT id, const char* text) {
        Msg("R5FAULT info severity=%u id=%u %.900s", severity, id, text);
    }, true, true);
    Msg("R5FAULT debug hr=0x%08x errors=%u warnings=%u discarded=%llu", static_cast<unsigned>(diagnostics), errors,
        warnings, static_cast<unsigned long long>(discarded));
    if (swapchain && !r5::gpuMayBeBusy())
    {
        swapchain->Release();
        swapchain = nullptr;
    }
    r5::TeardownStatus teardown;
    releaseWhenIdle(teardown, swapchain);
    r5::destroy(&teardown, [](UINT severity, UINT id, const char* text) {
        Msg("R5FAULT teardown_info severity=%u id=%u %.900s", severity, id, text);
    });
    Msg("R5FAULT teardown idle=0x%08x removed=0x%08x abandoned=%d checked=%d complete=%d refs=%u errors=%u warnings=%u",
        static_cast<unsigned>(teardown.idle), static_cast<unsigned>(teardown.removed), int(teardown.abandoned),
        int(teardown.checked), int(!teardown.failed), teardown.refs, teardown.errors, teardown.warnings);
    const r5::FenceAudit& fence = r5::fenceAudit();
    Msg("R5FAULT fence signals=%llu last=%llu reuse=%llu", fence.signals, fence.last, fence.reuse);
    Msg("R5FAULT exit=93");
    // log.cpp flushes every line, so nothing is lost here.
    TerminateProcess(GetCurrentProcess(), 93);
    std::abort(); // TerminateProcess does not return
}
} // namespace
#endif

// N9 T2: the fix switch render_thread (r5_fix_off, -r5_diag only) takes the render thread away and gives
// it back between two frames, so that one start can compare both. Only with no frame handed over.
static void applyRenderThreadSwitch()
{
    if (commandedRenderThread == r5_render::Mode::off)
        return;
    const bool wanted = !r5_fix_switches::off(r5_fix_switches::Fix::render_thread);
    if (wanted == r5_render::threadExists())
        return;
    if (wanted)
        startRender(commandedRenderThread);
    else
    {
        r5::stopRenderThread();
        Msg("R5THREAD mode=off");
    }
}

// What follows a present of R5, from its result: the timers' row, the failure, the receipts and the UI
// check. With `on` this runs a frame after the hand-over.
static void consumePresent(const r5::FrameResult& presented)
{
    const bool threaded = r5_render::threadExists();
    // A handed-over frame's timers and checks belong to its own row.
    std::optional<r5_timing::FrameScope> timed;
    if (threaded)
        timed.emplace(presented.frame);
    const HRESULT result = presented.hr;
    // The frame CSV keeps only a presented frame, before any logging or callback.
    // With a render thread the values are the handed-over frame's own. Without one they are the
    // device's, as ever.
    const bool level = threaded ? presented.levelReady : g_pGameLevel && g_pGameLevel->bReady;
    r5_timing::csvPresent(presented.frame, SUCCEEDED(result) && level,
        threaded ? presented.timeGlobal : Device.dwTimeGlobal, presented.presentTicks);
    if (FAILED(result))
    {
        Msg("! r5 present failed: hr=0x%08x step=[%s] native_record=[%s]", static_cast<u32>(result),
            presented.step, presented.failedCall.c_str());
        if (HW.nativeOnly)
            native_read_ahead::stop("device_loss");
    }
#if defined(OGSR_PRIVATE_FAULT)
    if (FAILED(result) && r5::faultFired())
    {
        if (!r5::faultPublicExit())
            faultExit(HW.m_pSwapChain, result);
        Msg("! R5FAULT fired=%s public_exit=1", r5::faultFired());
    }
#endif
    R_CHK(result);
    if (threaded && FAILED(result))
        std::terminate(); // a debugger's Continue: nothing may follow a failed frame
    if (SUCCEEDED(result))
        r5_render::frameSucceeded(); // what waited for this frame's real result
    if (presented.live)
    {
        const r5::LevelLivePresent& live = *presented.live;
        if (!liveOutputFormatLogged)
        {
            const DXGI_FORMAT format = r5::lastLiveOutputFormat();
            Msg("LEVELSDR present=%u format=%s dxgi=%u readback=RGBA8",
                live.deviceFrame,
                format == DXGI_FORMAT_B8G8R8A8_UNORM ? "B8G8R8A8_UNORM" : "R8G8B8A8_UNORM",
                static_cast<unsigned>(format));
            liveOutputFormatLogged = true;
        }
        const bool frameLog = r5_diag_gate::frameLog();
        if (frameLog && live.hasPip)
        {
            Msg("LEVELIVE present %u %u %u %016llx %u %016llx import=0",
                live.deviceFrame, live.playFrame, live.mainDraws,
                static_cast<unsigned long long>(live.mainDigest), live.pipDraws,
                static_cast<unsigned long long>(live.pipDigest));
        }
        else if (frameLog)
        {
            Msg("LEVELIVE present %u %u %u %016llx 0 - import=0",
                live.deviceFrame, live.playFrame, live.mainDraws,
                static_cast<unsigned long long>(live.mainDigest));
        }
        if (frameLog && live.exposureValid)
        {
            Msg("LEVELGRADE present=%u frame=%u gen=%u measured=%.6g adapted=%.6g scale=%.6g",
                live.deviceFrame, live.exposureFrame, live.exposureGeneration,
                live.exposureMeasured, live.exposureAdapted,
                live.exposureScale);
        }
    }
    if (++nativePresents == 1)
    {
        if (usingNative())
            Msg("R5NATIVE first_present=1");
        else
            Msg("R5PRESENT first d3d12");
    }
    level_ui_bridge::finishPresent(presented);
    // The slow-frame report between two of these sums what both threads did in that time.
    if (threaded && SUCCEEDED(result))
        r5_timing::presented(presented.frame, presented.levelReady, presented.precache);
}

// `on`: ends the frame that was handed over without waiting, if there is one.
static void collectPresented()
{
    r5::FrameResult presented;
    bool collected = false;
    try
    {
        // The main thread's wait for the render thread, charged to the frame that waits.
        std::optional<r5_timing::CsvPhase> wait;
        if (r5::renderOverlaps())
            wait.emplace("render_wait");
        collected = r5::collectPresent(presented);
    }
    // This also runs inside the device's entry points, which can't pass an exception on.
    catch (const std::exception& error)
    {
        FATAL("R5: the frame on the render thread threw: %s", error.what());
        std::terminate();
    }
    catch (...)
    {
        FATAL("R5: the frame on the render thread threw");
        std::terminate();
    }
    if (collected)
        consumePresent(presented);
}

// Only a frame of a running level goes out without waiting: menus, loading screens and warm-up frames
// are waited for at once, as with `sync`. So is every frame while ReShade's add-on is registered.
static bool mayOverlap()
{
    if (!r5::renderOverlaps())
        return false;
    const r5_audit::Phase phase = auditPhase();
    const bool running = (phase == r5_audit::Phase::Game || phase == r5_audit::Phase::Pause) && g_pGameLevel &&
        g_pGameLevel->bReady && Device.dwPrecacheFrame == 0;
    if (use_reshade)
    {
        static bool logged = false;
        if (!std::exchange(logged, true))
            Msg("R5THREAD overlap=0 reason=reshade: the ReShade compatibility add-on is registered, frames are waited for as with sync");
    }
    return r5_render::overlapAllowed(true, running, use_reshade);
}

// The frame's start: the fix switch render_thread applies here, and a threaded frame takes its slot.
bool CHW::FrameMayStart()
{
    if (!usingR5() || !m_pSwapChain)
        return true;
    const bool was = r5_render::threadExists();
    applyRenderThreadSwitch();
    if (!r5_render::threadExists())
        return true;
    if (!was)
        m_frameSlots.dropUnconfirmed();
    return takeSlot(m_frameSlots, m_frameLatencyWaitableObject, m_pSwapChain);
}

// Presents through the hardware adapter and counts the frame as handed over for the latency wait.
void CHW::PresentSwapChain(u32 syncInterval, u32 flags)
{
    if (!m_pSwapChain)
        return;

    // Records the frame timing when the present wrapper exits.
    struct TimedPresent
    {
        bool withResult = false; // with a render thread consumePresent() publishes the frame's values
        // Publishes the current device frame and precache state to the timing collector.
        ~TimedPresent()
        {
            if (!withResult)
                r5_timing::presented(Device.dwFrame, g_pGameLevel && g_pGameLevel->bReady, Device.dwPrecacheFrame);
        }
    } timedPresent;

    // Closes the optional frame audit when the present wrapper exits.
    struct AuditFrame
    {
        // Publishes the classified phase if audit collection is enabled.
        ~AuditFrame()
        {
            if (r5_audit::enabled())
                r5_audit::frameEnd(auditPhase());
        }
    } auditFrame;


    if (usingR5())
    {
        // `on`: the frame before, if it is still out, ends first.
        collectPresented();
        timedPresent.withResult = r5_render::threadExists();
        Microsoft::WRL::ComPtr<IDXGISwapChain3> chain;
        R_CHK(m_pSwapChain->QueryInterface(IID_PPV_ARGS(&chain)));
        std::optional<r5::FrameResult> presented;
        const auto post = [&] {
            presented = level_ui_bridge::present(chain.Get(), syncInterval, flags, mayOverlap());
        };
        if (r5_render::threadExists())
        {
            // The slot was taken after the frame before; a frame that got none does not go out.
            if (const char* const why = r5_wait::handOver(
                    m_frameSlots, [this] { return waitForSlot(m_frameLatencyWaitableObject); }, &checkSlotWait,
                    kSlotWaits, post))
                noSlot(why); // not reached: the frame took its slot when it started
        }
        else
        {
            // Counted where the frame leaves the main thread, not where Present returns (N9 T0).
            FrameHandedOver();
            post();
        }
        chain.Reset();
        if (presented)
            consumePresent(*presented);
        return;
    }
    {
        r5_audit::PresentScope presenting;
        HRESULT shown;
        long long presentedAt = 0;
        {
            // The same column as R5's Present call (r5_device.cpp).
            // Known limit: the span takes the frame number when it closes. If Present moves to
            // another thread, pass the presented frame's number to the timer and csvPresent first.
            r5_timing::CsvPhase timed("swapchain");
            shown = m_pSwapChain->Present(syncInterval, flags);
            presentedAt = r5_timing::csvOn() ? r5_timing::ticks() : 0;
        }
        r5_timing::csvPresent(Device.dwFrame, SUCCEEDED(shown) && g_pGameLevel && g_pGameLevel->bReady,
            Device.dwTimeGlobal, presentedAt);
        CHK_DX(shown);
        FrameHandedOver();
    }
    level_ui_bridge::bypassPresent();
}

// Resizes the presentation buffers and stores the new dimensions for the next frame.
void CHW::ResizeSwapChainBuffers(u32 width, u32 height)
{
    if (!m_pSwapChain)
        return;

    r5_audit::PhaseScope resizing(r5_audit::Phase::Resize);


    if (!nativeOnly)
        r5::resetYard11();
    if (usingR5())
    {
        R_CHK(r5::drain());
        r5::logLevelLife("resize");
        Msg("R5RESIZE %u %u", width, height);
        r5::noteDeviceReset();
    }
    // Keep the swap chain's selected SDR format across resize.
    {
        r5_audit::SwapchainScope swapchainCall;
        R_CHK(m_pSwapChain->ResizeBuffers(
            m_ChainDesc.BufferCount,
            width,
            height,
            m_ChainDesc.BufferDesc.Format,
            DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH | DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING | DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT));
    }

    m_ChainDesc.BufferDesc.Width = width;
    m_ChainDesc.BufferDesc.Height = height;
    liveOutputFormatLogged = false;
}

//
// Complete bounded scene. Keep engine startup, window events, reset,
// pacing and shutdown, bypass the gameplay render graph in both arms.
// The timestamps include presentation and use independent launch windows.
//
bool RunR5YardFrame()
{
    using namespace r5;
    static const bool enabled = (configureYard(), yardActive);
    if (!enabled) return false;
    static LARGE_INTEGER frequency{}, stamp[361]{};
    static UINT width = psCurrentVidMode[0], height = psCurrentVidMode[1];
    static bool wasActive = true;
    if (yardTest && yardBench) FATAL("Select either the yard test or the benchmark");
    if (!window_mode::background() && (GetAsyncKeyState(VK_ESCAPE) & 0x8000)) { PostQuitMessage(0); return true; }
    if (wasActive != !!Device.b_is_Active)
    {
        wasActive = !!Device.b_is_Active;
        Msg("R5YARD active=%d frame=%u", int(wasActive), yardFrame);
    }
    if (!Device.b_is_Active) { Sleep(5); return true; }
    if (yardFrame == 0)
    {
        Msg("R5YARD begin api=%d width=%u height=%u test=%d bench=%d",
            g_current_renderer, width, height, int(yardTest), int(yardBench));
        QueryPerformanceFrequency(&frequency);
        QueryPerformanceCounter(&stamp[0]);
    }
    // Exercise the real WM_ACTIVATE handlers without sending global keys
    // or choosing an unrelated user's window as the alternate application.
    if (yardTest && yardFrame == 200 && window_mode::background())
        Msg("R5YARD activation_test=skipped_bg_window");
    if (yardTest && yardFrame == 200 && !window_mode::background())
    {
        // A locked desktop may refuse foreground ownership. Test actual
        // thread activation and log system foreground ownership separately.
        const bool always = psDeviceFlags.test(rsAlwaysActive);
        psDeviceFlags.set(rsAlwaysActive, FALSE);
        SetActiveWindow(Device.m_hWnd);
        HWND other = CreateWindowExW(WS_EX_TOOLWINDOW, L"STATIC", L"R5 activation test",
            WS_OVERLAPPEDWINDOW | WS_VISIBLE, 40, 40, 300, 100, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
        R_ASSERT(other);
        SetActiveWindow(other);
        const bool left = GetActiveWindow() == other;
        const bool paused = !Device.b_is_Active;
        const bool foregroundLeft = GetForegroundWindow() == other;
        SetActiveWindow(Device.m_hWnd);
        DestroyWindow(other);
        psDeviceFlags.set(rsAlwaysActive, always);
        Msg("R5YARD desktop away=%d back=%d", int(foregroundLeft), int(GetForegroundWindow() == Device.m_hWnd));
        Msg("R5YARD focus left=%d paused=%d restored=%d", int(left), int(paused),
            int(GetActiveWindow() == Device.m_hWnd && Device.b_is_Active));
    }
    if (yardTest && (yardFrame == 80 || yardFrame == 160))
    {
        const bool reducedSize = yardFrame == 80;
        psCurrentVidMode[0] = reducedSize ? 1280 : width;
        psCurrentVidMode[1] = reducedSize ? 720 : height;
        Device.Reset(false);
        Msg("R5YARD reset frame=%u size=%ux%u", yardFrame, Device.dwWidth, Device.dwHeight);
    }
    prepareSample();
    HW.WaitOnSwapChain();
    if (!usingR5())
    {
        auto* ctx = HW.get_context(CHW::IMM_CTX_ID);
        R_CHK(yard11(HW.pDevice, ctx, HW.m_pSwapChain, yardFrame % 600));
        if (samplePath[0]) R_CHK(pixels11(HW.pDevice, ctx, HW.m_pSwapChain, samplePath));
    }
    HW.PresentSwapChain(0, DXGI_PRESENT_ALLOW_TEARING);
    if (yardTest) Sleep(12);
    if (!yardTest && !yardBench) { ++yardFrame; return true; }
    QueryPerformanceCounter(&stamp[++yardFrame]);
    if (yardFrame == 360)
    {
        if (yardBench)
        {
            Msg("R5YARD clock=%lld", frequency.QuadPart);
            for (unsigned i = 0; i < 360; ++i)
                Msg("R5YARD tick %u %lld", i, stamp[i+1].QuadPart - stamp[i].QuadPart);
        }
        Msg("R5YARD end frames=%u", yardFrame);
        PostQuitMessage(0);
    }
    return true;
}
