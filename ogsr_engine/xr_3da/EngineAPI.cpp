// EngineAPI.cpp: implementation of the CEngineAPI class.
//
//////////////////////////////////////////////////////////////////////

#include "stdafx.h"
#include "EngineAPI.h"
#include "xr_ioconsole.h"
#include "xr_ioc_cmd.h"
#include "../Include/level_rules.h"
#include "../Include/vk_game_api.h"
#include "vk_startup.h"

//////////////////////////////////////////////////////////////////////
// Construction/Destruction
//////////////////////////////////////////////////////////////////////

CEngineAPI::CEngineAPI()
{
    hGame = nullptr;
    hRender = nullptr;
    hTuner = nullptr;
    pCreate = nullptr;
    pDestroy = nullptr;
}

CEngineAPI::~CEngineAPI()
{
}

ENGINE_API int g_current_renderer = 0;
ENGINE_API bool g_level_collect = false; // Collects the scene through the R4 CPU path for Vulkan diagnostics.
ENGINE_API void (*g_level_collect_flush)() = nullptr; // submits the collected frame after its UI

// Selects the native device path while renderer number 5 remains the public R5 identifier.
ENGINE_API bool g_r5_native = false;

//ENGINE_API bool is_enough_address_space_available()
//{
//    SYSTEM_INFO system_info;
//    GetSystemInfo(&system_info);
//
//    return (*(size_t*)&system_info.lpMaximumApplicationAddress) > 0x90000000ull;
//}

#ifdef XRGAME_STATIC
extern "C" {
DLL_Pure* xrFactory_Create(CLASS_ID clsid);
void xrFactory_Destroy(DLL_Pure* O);
}
#endif

void CEngineAPI::Initialize()
{
    void AttachRender();
    // The renderer was joined from the command line in WinMain (vk_startup::Join).
    // Select before CHW creates a device. The swap chain cannot change API mid-game.
    if (vk_game::selected)
    {
        level_rules::select(true); // before any level data is read
        void AttachVkRender();
        AttachVkRender();
        g_current_renderer = 5;
        Msg("R5VK requested=renderer_r5_vk mode=game");
    }
    else
    {
        // R4 and DX12 share the engine services registered by AttachRender.
        AttachRender();
        namespace rs = renderer_selection;
        const rs::Selection& sel = vk_startup::selection;
        R_ASSERT(!rs::is_conflict(sel)); // WinMain refused these before any system setting changed
        // Native keeps g_current_renderer at 5 so the existing renderer console
        // service keeps working; g_r5_native selects the native device path.
        g_r5_native = sel.native;
        g_current_renderer = rs::renderer_number(sel);
        if (g_r5_native)
            Msg("R5NATIVE requested=renderer_r5_native");
        else
            Msg("R5START requested=%s", rs::requested_name(sel));
    }

    Device.ConnectToRender();

    pCreate = &xrFactory_Create;
    pDestroy = &xrFactory_Destroy;
    void AttachGame();
    AttachGame();
}

void CEngineAPI::Destroy()
{
    pCreate = nullptr;
    pDestroy = nullptr;
    Engine.Event.Destroy();
}