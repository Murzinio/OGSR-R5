#pragma once
// Tracy build only: the R5 DX12 pass timers as a Tracy GPU context. A retired frame is sent at once,
// as a zone "frame" with one zone per run of a pass; passes of the scope view are named "pip/<pass>".
// The zones carry the CPU time of the frame's submit. Like dxGpuZones.cpp it writes Tracy's queue
// items directly. Used from r5_native_timers.h, render thread only.
//
// Author: Claude Sonnet 5.6 (claude-sonnet-5-6, Claude Code), 1 January 2027.

#include "../../Include/r5_gpu_timer_slots.h"

#include <d3d12.h>
#include <tracy/Tracy.hpp>
#include <tracy/TracyC.h>

#include <cstdio>
#include <cstring>

namespace r5::native::tracy_gpu
{
// The one context of the process; 255 until announced.
inline std::uint8_t context = 255;
inline std::uint16_t nextQuery = 0;

// Names the context and ties the queue's clock to Tracy's. Kept for connections made later.
inline void announce(ID3D12CommandQueue* queue, UINT64 frequency)
{
    using namespace tracy;
    UINT64 gpu = 0, cpu = 0;
    if (context != 255 || !frequency || FAILED(queue->GetClockCalibration(&gpu, &cpu)))
        return;
    const std::int64_t now = Profiler::GetTime();
    context = static_cast<std::uint8_t>(NextGpuContextId());

    auto* item = Profiler::QueueSerial();
    MemWrite(&item->hdr.type, QueueType::GpuNewContext);
    MemWrite(&item->gpuNewContext.cpuTime, now);
    MemWrite(&item->gpuNewContext.gpuTime, static_cast<std::int64_t>(gpu));
    MemWrite(&item->gpuNewContext.thread, std::uint32_t(0));
    MemWrite(&item->gpuNewContext.period, static_cast<float>(1e9 / static_cast<double>(frequency)));
    MemWrite(&item->gpuNewContext.context, context);
    MemWrite(&item->gpuNewContext.flags, GpuContextFlags(0));
    MemWrite(&item->gpuNewContext.type, GpuContextType::Direct3D12);
#ifdef TRACY_ON_DEMAND
    GetProfiler().DeferItem(*item);
#endif
    Profiler::QueueSerialFinish();

    static constexpr char name[] = "R5 D3D12 queue";
    auto* text = static_cast<char*>(tracy_malloc(sizeof(name) - 1));
    std::memcpy(text, name, sizeof(name) - 1);
    item = Profiler::QueueSerial();
    MemWrite(&item->hdr.type, QueueType::GpuContextName);
    MemWrite(&item->gpuContextNameFat.context, context);
    MemWrite(&item->gpuContextNameFat.ptr, reinterpret_cast<std::uint64_t>(text));
    MemWrite(&item->gpuContextNameFat.size, static_cast<std::uint16_t>(sizeof(name) - 1));
#ifdef TRACY_ON_DEMAND
    GetProfiler().DeferItem(*item);
#endif
    Profiler::QueueSerialFinish();
}

inline std::uint16_t zoneBegin(const char* name, std::int64_t cpuTime)
{
    using namespace tracy;
    const std::uint16_t query = nextQuery++;
    const auto source = Profiler::AllocSourceLocation(
        0, __FILE__, sizeof(__FILE__) - 1, "R5 GPU pass", 11, name, std::strlen(name));
    auto* item = Profiler::QueueSerial();
    MemWrite(&item->hdr.type, QueueType::GpuZoneBeginAllocSrcLocSerial);
    MemWrite(&item->gpuZoneBegin.cpuTime, cpuTime);
    MemWrite(&item->gpuZoneBegin.srcloc, source);
    MemWrite(&item->gpuZoneBegin.thread, GetThreadHandle());
    MemWrite(&item->gpuZoneBegin.queryId, query);
    MemWrite(&item->gpuZoneBegin.context, context);
    Profiler::QueueSerialFinish();
    return query;
}

inline std::uint16_t zoneEnd(std::int64_t cpuTime)
{
    using namespace tracy;
    const std::uint16_t query = nextQuery++;
    auto* item = Profiler::QueueSerial();
    MemWrite(&item->hdr.type, QueueType::GpuZoneEndSerial);
    MemWrite(&item->gpuZoneEnd.cpuTime, cpuTime);
    MemWrite(&item->gpuZoneEnd.thread, GetThreadHandle());
    MemWrite(&item->gpuZoneEnd.queryId, query);
    MemWrite(&item->gpuZoneEnd.context, context);
    Profiler::QueueSerialFinish();
    return query;
}

inline void time(std::uint16_t query, UINT64 ticks)
{
    using namespace tracy;
    auto* item = Profiler::QueueSerial();
    MemWrite(&item->hdr.type, QueueType::GpuTime);
    MemWrite(&item->gpuTime.gpuTime, static_cast<std::int64_t>(ticks));
    MemWrite(&item->gpuTime.queryId, query);
    MemWrite(&item->gpuTime.context, context);
    Profiler::QueueSerialFinish();
}

// The CPU time of recording one pass, a zone "record <pass>" on the recording thread. A nested
// pass is a nested zone.
class RecordZone
{
public:
    void begin(const char* pass)
    {
        if (!tracy::GetProfiler().IsConnected())
            return;
        char name[64];
        _snprintf_s(name, _TRUNCATE, "record %s", pass);
        zone_ = ___tracy_emit_zone_begin_alloc(___tracy_alloc_srcloc_name(0, __FILE__, sizeof(__FILE__) - 1,
                                                   "PassScope", 9, name, std::strlen(name), 0),
            1);
    }
    void end()
    {
        ___tracy_emit_zone_end(zone_); // nothing when the zone never began
        zone_ = {};
    }

private:
    TracyCZoneCtx zone_{};
};

// `slot` has just been read; `ticks` is its block of timestamps.
inline void emitFrame(const r5_gpu::Slot& slot, const UINT64* ticks)
{
    auto& profiler = tracy::GetProfiler();
    if (context == 255 || slot.used() < 2 || !slot.sameCapture(profiler.IsConnected(), profiler.ConnectionId()))
        return;
    const std::int64_t submitTime = slot.submitted().cpuTime;
    const std::uint16_t frame = zoneBegin("frame", submitTime);
    time(frame, ticks[0]);
    slot.forEachRun([&](r5_gpu::Pass pass, unsigned view, unsigned, unsigned first, unsigned end) {
        char name[64];
        _snprintf_s(name, _TRUNCATE, "%s%s", view ? "pip/" : "", r5_gpu::name(pass));
        const std::uint16_t begin = zoneBegin(name, submitTime);
        const std::uint16_t finish = zoneEnd(submitTime);
        time(begin, ticks[first]);
        time(finish, ticks[end]);
    });
    time(zoneEnd(submitTime), ticks[slot.used() - 1]);
}
} // namespace r5::native::tracy_gpu
