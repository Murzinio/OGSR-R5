#pragma once
// GPU pass timers of the native live frame, behind -r5_gpu_timers (docs/dx12/GPU_TIMERS.md).
// One timestamp query heap with a block per native frame slot, resolved on the frame's last list
// into a readback buffer. A slot is read only after its fence has passed: when the slot is used
// again, or after a drain. Which query means what is Include/r5_gpu_timer_slots.h.
//
// The recording code marks its passes with PassScope. Outside a timed frame that does nothing,
// so a run without the switch records the same command lists as before. Inside a timed frame
// PassScope also writes a D3D12 event of the same name (PIX, Nsight Graphics), and in the Tracy
// build a retired frame goes to Tracy as a GPU context of its own (r5_native_tracy.h).
//
// Author: Claude Sonnet 5.6 (claude-sonnet-5-6, Claude Code), 1 January 2027.

#include "../../Include/r5_gpu_timer_slots.h"

#include <d3d12.h>
#include <wrl/client.h>

#include <cstring>

#ifdef TRACY_ENABLE
#include "r5_native_tracy.h"
#endif

namespace r5::native
{
// An event on the command list, which PIX and Nsight Graphics show. The old encoding that both
// read without the PIX runtime: metadata 1 is a zero-terminated ANSI string.
inline void beginEvent(ID3D12GraphicsCommandList* list, const char* name)
{
    list->BeginEvent(1, name, static_cast<UINT>(std::strlen(name) + 1));
}

class GpuTimers;
// The timers of the frame being recorded; null outside a timed frame. Render thread only.
inline GpuTimers* activeTimers = nullptr;

class GpuTimers
{
public:
    // Receives the values of a retired frame.
    using Sink = void (*)(const r5_gpu::Result& result);

    ~GpuTimers() { release(); }

    HRESULT init(ID3D12Device* device, ID3D12CommandQueue* queue, Sink sink)
    {
        release();
        UINT64 frequency = 0;
        HRESULT hr = queue->GetTimestampFrequency(&frequency);
        if (FAILED(hr))
            return hr;
        D3D12_QUERY_HEAP_DESC queries{};
        queries.Type = D3D12_QUERY_HEAP_TYPE_TIMESTAMP;
        queries.Count = r5_gpu::kQueryCount;
        hr = device->CreateQueryHeap(&queries, IID_PPV_ARGS(&heap_));
        if (FAILED(hr))
            return hr;
        D3D12_HEAP_PROPERTIES memory{};
        memory.Type = D3D12_HEAP_TYPE_READBACK;
        D3D12_RESOURCE_DESC buffer{};
        buffer.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
        buffer.Width = r5_gpu::kQueryCount * sizeof(UINT64);
        buffer.Height = 1;
        buffer.DepthOrArraySize = 1;
        buffer.MipLevels = 1;
        buffer.SampleDesc.Count = 1;
        buffer.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        hr = device->CreateCommittedResource(&memory, D3D12_HEAP_FLAG_NONE, &buffer,
            D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(&readback_));
        void* mapped = nullptr;
        if (SUCCEEDED(hr))
            hr = readback_->Map(0, nullptr, &mapped);
        if (FAILED(hr))
        {
            release();
            return hr;
        }
        device_ = device;
        mapped_ = static_cast<const UINT64*>(mapped);
        frequency_ = frequency;
        sink_ = sink;
#ifdef TRACY_ENABLE
        tracy_gpu::announce(queue, frequency);
#endif
        return S_OK;
    }

    bool ready() const noexcept { return mapped_ != nullptr; }
    UINT64 frequency() const noexcept { return frequency_; }

    // Forgets pending values; call collectAll() first to keep them.
    void release() noexcept
    {
        abandon();
        for (r5_gpu::Slot& slot : slots_)
            slot.abandon();
        if (mapped_)
        {
            const D3D12_RANGE wrote{0, 0};
            readback_->Unmap(0, &wrote);
            mapped_ = nullptr;
        }
        readback_.Reset();
        heap_.Reset();
        device_.Reset();
#ifdef TRACY_ENABLE
        // A later device has its own clock: it announces a context of its own.
        tracy_gpu::context = 255;
#endif
    }

    // Every fenced acquisition of a native slot: its last values go to the sink first. A live
    // frame then starts a measurement and gets its first timestamp.
    void acquire(unsigned index, bool live, std::uint32_t frame, ID3D12GraphicsCommandList* list)
    {
        abandon();
        if (!ready())
            return;
        current_ = r5_gpu::acquire(slots_, index, live, frame, [this](unsigned i) { collect(i); });
        if (!current_)
            return;
        mark(list, current_->start());
        activeTimers = this;
    }
    void setView(ID3D12GraphicsCommandList* list, unsigned view)
    {
        if (current_)
            mark(list, current_->setView(view));
    }
    void setBatch(ID3D12GraphicsCommandList* list, unsigned batch)
    {
        if (current_)
            mark(list, current_->setBatch(batch));
    }
    void push(ID3D12GraphicsCommandList* list, r5_gpu::Pass pass, unsigned batch = r5_gpu::kNoBatch)
    {
        if (current_)
            mark(list, current_->push(pass, batch));
    }
    void pop(ID3D12GraphicsCommandList* list)
    {
        if (current_)
            mark(list, current_->pop());
    }

    // The last timestamp and the resolve, on the frame's last list.
    void close(ID3D12GraphicsCommandList* list)
    {
        if (!current_ || !current_->recording())
            return;
        mark(list, current_->finish());
        list->ResolveQueryData(heap_.Get(), D3D12_QUERY_TYPE_TIMESTAMP, current_->base(), current_->used(),
            readback_.Get(), static_cast<UINT64>(current_->base()) * sizeof(UINT64));
        if (activeTimers == this)
            activeTimers = nullptr;
    }
    // Right before ExecuteCommandLists takes the frame's lists.
    void executing() noexcept
    {
#ifdef TRACY_ENABLE
        if (current_)
            current_->executing({tracy::Profiler::GetTime(), tracy::GetProfiler().ConnectionId(),
                tracy::GetProfiler().IsConnected()});
#endif
    }
    // The frame's lists were submitted and their fence was signalled.
    void publish() noexcept
    {
        if (!current_)
            return;
        current_->publish();
        current_ = nullptr;
    }
    // The frame never ran; nothing of it is read. Does nothing after publish().
    void abandon() noexcept
    {
        if (current_)
            current_->abandon();
        current_ = nullptr;
        if (activeTimers == this)
            activeTimers = nullptr;
    }

    // Only with the queue idle: every published frame, oldest first.
    void collectAll()
    {
        if (!ready())
            return;
        for (unsigned n = 0; n < r5_gpu::kSlots; ++n)
        {
            unsigned oldest = r5_gpu::kSlots;
            for (unsigned i = 0; i < r5_gpu::kSlots; ++i)
                if (slots_[i].pending() && (oldest == r5_gpu::kSlots || slots_[i].frame() < slots_[oldest].frame()))
                    oldest = i;
            if (oldest == r5_gpu::kSlots)
                return;
            collect(oldest);
        }
    }

private:
    void mark(ID3D12GraphicsCommandList* list, int query)
    {
        if (query >= 0)
            list->EndQuery(heap_.Get(), D3D12_QUERY_TYPE_TIMESTAMP, static_cast<UINT>(query));
    }
    void collect(unsigned index)
    {
        r5_gpu::Slot& slot = slots_[index];
        if (!slot.pending())
            return;
        // A removed device completes every fence without having written the values.
        if (device_->GetDeviceRemovedReason() != S_OK)
        {
            slot.abandon();
            return;
        }
        r5_gpu::Result result;
        if (!slot.collect(mapped_ + slot.base(), frequency_, result))
            return;
        if (sink_)
            sink_(result);
#ifdef TRACY_ENABLE
        if (result.state == r5_gpu::State::ok)
            tracy_gpu::emitFrame(slot, mapped_ + slot.base());
#endif
    }

    Microsoft::WRL::ComPtr<ID3D12Device> device_;
    Microsoft::WRL::ComPtr<ID3D12QueryHeap> heap_;
    Microsoft::WRL::ComPtr<ID3D12Resource> readback_;
    const UINT64* mapped_ = nullptr;
    UINT64 frequency_ = 0;
    Sink sink_ = nullptr;
    r5_gpu::Slot slots_[r5_gpu::kSlots];
    r5_gpu::Slot* current_ = nullptr;
};

// The GPU time of what is recorded on `list` while this lives belongs to `pass`.
class PassScope
{
public:
    // batch: for `lights`, the lamp batch whose time starts here.
    PassScope(ID3D12GraphicsCommandList* list, r5_gpu::Pass pass, unsigned batch = r5_gpu::kNoBatch)
        : list_(list), timers_(activeTimers)
    {
        if (timers_)
        {
            beginEvent(list_, r5_gpu::name(pass));
            timers_->push(list_, pass, batch);
#ifdef TRACY_ENABLE
            zone_.begin(r5_gpu::name(pass));
#endif
        }
    }
    ~PassScope() { end(); }
    PassScope(const PassScope&) = delete;
    PassScope& operator=(const PassScope&) = delete;
    // The lamp batch of the time from here on; kNoBatch when none.
    void batch(unsigned index)
    {
        if (timers_)
            timers_->setBatch(list_, index);
    }
    // Ends this pass and starts the next one of a sequence.
    void next(r5_gpu::Pass pass)
    {
        if (!timers_)
            return;
        timers_->pop(list_);
        list_->EndEvent();
        beginEvent(list_, r5_gpu::name(pass));
        timers_->push(list_, pass);
#ifdef TRACY_ENABLE
        zone_.end();
        zone_.begin(r5_gpu::name(pass));
#endif
    }
    // Ends the pass before the scope does.
    void end()
    {
        if (timers_)
        {
            timers_->pop(list_);
            list_->EndEvent();
#ifdef TRACY_ENABLE
            zone_.end();
#endif
        }
        timers_ = nullptr;
    }

private:
    ID3D12GraphicsCommandList* list_;
    GpuTimers* timers_;
#ifdef TRACY_ENABLE
    tracy_gpu::RecordZone zone_;
#endif
};

// The recording of one view: its time is the view's, and its passes sit under one event.
class ViewScope
{
public:
    ViewScope(ID3D12GraphicsCommandList* list, unsigned view) : list_(activeTimers ? list : nullptr)
    {
        if (!list_)
            return;
        activeTimers->setView(list_, view);
        beginEvent(list_, view ? "view pip" : "view main");
    }
    ~ViewScope()
    {
        if (list_)
            list_->EndEvent();
    }
    ViewScope(const ViewScope&) = delete;
    ViewScope& operator=(const ViewScope&) = delete;

private:
    ID3D12GraphicsCommandList* list_;
};
} // namespace r5::native
