#pragma once

#include "../../xrRenderPC_R4/r4_pass_inventory.h"
#include "dxGpuZones.h"

#ifdef TRACY_ENABLE
#include "dxPixEvents.h"

extern bool is_editor_active;
inline BOOL old_gpu_profiler_enable{};

class dxPixEventWrapper
{
    CBackend& cmd_list;

    size_t idx{};
    r4pass::Scope inventory; // opt-in -r4_pass_inventory; inert unless a selected frame is active

public:
    dxPixEventWrapper(CBackend& cmd_list_in, const char* name, const wchar_t* wname) : cmd_list(cmd_list_in), inventory(cmd_list_in.context_id, name)
    {
        cmd_list.gpu_mark_begin(wname);

        if (is_editor_active && old_gpu_profiler_enable && cmd_list.context_id == CHW::IMM_CTX_ID && !tracy::GetProfiler().IsConnected())
            idx = PIXEventsPushEvent(cmd_list.context_id, name);
    }
    ~dxPixEventWrapper()
    {
        cmd_list.gpu_mark_end();

        if (is_editor_active && old_gpu_profiler_enable && cmd_list.context_id == CHW::IMM_CTX_ID && !tracy::GetProfiler().IsConnected())
            PIXEventsPopEvent(cmd_list.context_id, idx);
    }
};

#define PIX_EVENT_CTX(C, Name) \
    dxPixEventWrapper pixEvent##Name(C, #Name, L## #Name); \
    TracyD3D11NamedZone(HW.profiler_ctx, tracyGpuPass##Name, #Name, HW.profiler_ctx && (C).context_id == CHW::IMM_CTX_ID); \
    GPU_ZONE(C, Name)

#define PIX_EVENT(Name) PIX_EVENT_CTX(RCache, Name)

#define PIX_FRAME_START() \
    if (is_editor_active && old_gpu_profiler_enable && !tracy::GetProfiler().IsConnected()) \
    PIXEventsBeginRendering()
#define PIX_FRAME_END() \
    if (is_editor_active && old_gpu_profiler_enable && !tracy::GetProfiler().IsConnected()) \
    PIXEventsEndRendering()

#define DXUT_SetDebugName(pObj, pstrName) pObj->SetPrivateData(WKPDID_D3DDebugObjectName, (UINT)strlen(pstrName), pstrName)

#else

// Release: no GPU marker. The scope only feeds the opt-in -r4_pass_inventory diagnostic
// (r4_pass_inventory.h); with the switch off it costs one relaxed atomic load.
#define PIX_EVENT(Name) r4pass::Scope pixEvent##Name(RCache.context_id, #Name)
#define PIX_EVENT_CTX(C, Name) r4pass::Scope pixEvent##Name((C).context_id, #Name)

#define PIX_FRAME_START()
#define PIX_FRAME_END()

#define DXUT_SetDebugName(pObj, pstrName) __noop(pObj, pstrName)

#endif
