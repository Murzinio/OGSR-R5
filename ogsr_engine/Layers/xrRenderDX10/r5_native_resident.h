#pragma once

// N9 W: model meshes in graphics memory, found by the pointer of their shared mesh.
//
// One default-heap buffer per mesh holds the vertex bytes and then the index bytes. It is filled
// on the frame's command list, before the first draw that reads it, from upload memory of its own:
// one fixed block per frame slot, so nothing here takes room from the frame's draws. A frame that
// has used up its block leaves the other meshes on the old path until a later frame. The passes
// ask here first and keep their own upload path for everything that gets no buffer: switched off,
// no room, a mesh seen for the first time, no memory. A view never fails here.
//
// Buffers of meshes that nobody else holds, and of a kind switched off, are released when the frame
// slot that retired them comes round again, so after every submission that could read them.
// reset() only while the GPU is idle. Runs where the frame is recorded; holds no engine handles.
//
// Author: Claude Sonnet 5.6 (claude-sonnet-5-6).

#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <windows.h>
#include <d3d12.h>
#include <wrl/client.h>

#include <climits>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <utility>
#include <vector>

#include "../../Include/level_resident.h"

namespace r5::native
{

class ResidentMeshes
{
public:
    struct Views
    {
        D3D12_GPU_VIRTUAL_ADDRESS vb = 0;
        D3D12_GPU_VIRTUAL_ADDRESS ib = 0;
        UINT vbBytes = 0;
        UINT ibBytes = 0;
    };
    // Mesh bytes one frame can move into graphics memory; each frame slot keeps a block of this size.
    static constexpr UINT64 kStagingBytes = 8ull << 20;

    enum class Result
    {
        resident, // `out` holds the views
        upload,   // the caller draws from its own upload memory
        invalid,  // the caller's check refused the mesh
    };

    explicit ResidentMeshes(level_resident::Limits limits = {}, UINT64 stagingBytes = kStagingBytes)
        : store_(limits), stagingBytes_(stagingBytes)
    {
    }
    ResidentMeshes(const ResidentMeshes&) = delete;
    ResidentMeshes& operator=(const ResidentMeshes&) = delete;

    // Start of a recorded frame, after the slot's fence: releases what this slot retired and
    // retires meshes nobody else holds. Without a begin(), get() returns Result::upload for new meshes.
    void begin(ID3D12Device* device, ID3D12GraphicsCommandList* list, unsigned slot) noexcept
    {
        uploaded_ = 0;
        compared_ = 0;
        device_ = device;
        list_ = list;
        try
        {
            if (slot >= staging_.size())
                staging_.resize(slot + 1);
            slot_ = slot;
            staging_[slot_].used = 0;
            store_.nextFrame(slot);
        }
        catch (...)
        {
            list_ = nullptr; // no new buffers in this frame
        }
    }

    // After begin(): a kind whose switch is off gives its buffers back, once, through this slot.
    void keep(level_resident::Kind kind, bool on) noexcept
    {
        if (on || !list_)
            return;
        try
        {
            store_.retire(kind);
        }
        catch (...)
        {
        } // tried again next frame
    }

    // End of the recording: the list is the caller's again.
    void end() noexcept
    {
        device_ = nullptr;
        list_ = nullptr;
    }

    // Views of a mesh that already has its buffer, false otherwise.
    bool find(const void* mesh, Views& out) const noexcept
    {
        const Buffer* buffer = store_.find(mesh);
        if (!buffer)
            return false;
        out = buffer->views;
        return true;
    }

    // Views of the mesh, making its buffer if it may have one. `vb` and `ib` are the mesh's own
    // arrays, read only here. check() runs once, before the buffer is made.
    template <class Mesh, class Check>
    Result get(level_resident::Kind kind, const std::shared_ptr<const Mesh>& mesh, const void* vb, UINT64 vbBytes,
        const void* ib, UINT64 ibBytes, bool secondSight, Views& out, Check check) noexcept
    {
        if (find(mesh.get(), out))
            return Result::resident;
        if (!device_ || !list_ || !vb || !ib || vbBytes == 0 || ibBytes == 0 || vbBytes > UINT_MAX / 2 ||
            ibBytes > UINT_MAX / 2)
            return Result::upload;
        try
        {
            if (!store_.admit(mesh, vbBytes + ibBytes, secondSight))
                return Result::upload;
            const UINT64 indexOffset = (vbBytes + 15) & ~UINT64{ 15 };
            const UINT64 total = indexOffset + ibBytes;
            Staging& staging = staging_[slot_];
            if (total > stagingBytes_ - staging.used)
                return Result::upload; // this frame's block is used up
            if (!check())
                return Result::invalid;

            // The buffer first: a failure costs nothing but the mesh's turn for a while.
            Buffer buffer;
            if ((!staging.resource && !createStaging(staging)) ||
                !createBuffer(D3D12_HEAP_TYPE_DEFAULT, total, D3D12_RESOURCE_STATE_COMMON, buffer.resource))
            {
                store_.refuse(mesh);
                return Result::upload;
            }
            const UINT64 at = staging.used;
            std::memcpy(staging.cpu + at, vb, static_cast<std::size_t>(vbBytes));
            std::memcpy(staging.cpu + at + indexOffset, ib, static_cast<std::size_t>(ibBytes));
            const UINT64 next = at + ((total + 15) & ~UINT64{ 15 });
            staging.used = next < stagingBytes_ ? next : stagingBytes_;
            buffer.views.vb = buffer.resource->GetGPUVirtualAddress();
            buffer.views.ib = buffer.views.vb + indexOffset;
            buffer.views.vbBytes = static_cast<UINT>(vbBytes);
            buffer.views.ibBytes = static_cast<UINT>(ibBytes);
            ID3D12Resource* const resource = buffer.resource.Get();

            // Published before the copy is recorded: a buffer the list writes is never dropped.
            out = store_.insert(mesh, std::move(buffer), vbBytes + ibBytes, kind).views;

            D3D12_RESOURCE_BARRIER barrier{};
            barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
            barrier.Transition.pResource = resource;
            barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
            barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_COMMON;
            barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_COPY_DEST;
            list_->ResourceBarrier(1, &barrier);
            list_->CopyBufferRegion(resource, 0, staging.resource.Get(), at, total);
            barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_COPY_DEST;
            barrier.Transition.StateAfter = static_cast<D3D12_RESOURCE_STATES>(
                D3D12_RESOURCE_STATE_VERTEX_AND_CONSTANT_BUFFER | D3D12_RESOURCE_STATE_INDEX_BUFFER);
            list_->ResourceBarrier(1, &barrier);
            uploaded_ += vbBytes + ibBytes;
            return Result::resident;
        }
        catch (...)
        {
            return Result::upload;
        }
    }

    // get() for a mesh that needs no check here.
    template <class Mesh>
    bool get(level_resident::Kind kind, const std::shared_ptr<const Mesh>& mesh, const void* vb, UINT64 vbBytes,
        const void* ib, UINT64 ibBytes, bool secondSight, Views& out) noexcept
    {
        return get(kind, mesh, vb, vbBytes, ib, ibBytes, secondSight, out, [] { return true; }) == Result::resident;
    }

    // For the tests: every buffer and upload block creation fails.
    void failCreation(bool fail) noexcept { failCreation_ = fail; }

    // The buffer of a resident mesh, for the tests; null otherwise.
    ID3D12Resource* resource(const void* mesh) const noexcept
    {
        const Buffer* buffer = store_.find(mesh);
        return buffer ? buffer->resource.Get() : nullptr;
    }

    // Releases every buffer. Call only while the caller has verified the queue is idle.
    void reset() noexcept
    {
        end();
        store_.clear();
        staging_.clear();
    }

    // Buffers owned: meshes, those waiting for their release included, and upload blocks.
    UINT64 count() const noexcept
    {
        UINT64 total = store_.held();
        for (const Staging& staging : staging_)
            total += staging.resource ? 1 : 0;
        return total;
    }

    // Mesh bytes of the running frame for the CSV, also from the passes' own upload paths.
    void noteUploaded(UINT64 bytes) noexcept { uploaded_ += bytes; }
    void noteCompared(UINT64 bytes) noexcept { compared_ += bytes; }
    UINT64 uploadedBytes() const noexcept { return uploaded_; }
    UINT64 comparedBytes() const noexcept { return compared_; }
    // Mesh bytes in graphics memory, those waiting for their release included.
    UINT64 residentBytes() const noexcept { return store_.bytes(); }

private:
    struct Buffer
    {
        Microsoft::WRL::ComPtr<ID3D12Resource> resource;
        Views views;
    };

    // The upload block of one frame slot.
    struct Staging
    {
        Microsoft::WRL::ComPtr<ID3D12Resource> resource;
        unsigned char* cpu = nullptr; // mapped for the life of the resource
        UINT64 used = 0;
    };

    bool createBuffer(D3D12_HEAP_TYPE type, UINT64 bytes, D3D12_RESOURCE_STATES state,
        Microsoft::WRL::ComPtr<ID3D12Resource>& out) const noexcept
    {
        if (failCreation_)
            return false;
        D3D12_HEAP_PROPERTIES heap{};
        heap.Type = type;
        D3D12_RESOURCE_DESC desc{};
        desc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
        desc.Width = bytes;
        desc.Height = 1;
        desc.DepthOrArraySize = 1;
        desc.MipLevels = 1;
        desc.SampleDesc.Count = 1;
        desc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        return SUCCEEDED(device_->CreateCommittedResource(
            &heap, D3D12_HEAP_FLAG_NONE, &desc, state, nullptr, IID_PPV_ARGS(&out)));
    }

    bool createStaging(Staging& staging) const noexcept
    {
        Microsoft::WRL::ComPtr<ID3D12Resource> resource;
        void* mapped = nullptr;
        const D3D12_RANGE noRead{ 0, 0 };
        if (!createBuffer(D3D12_HEAP_TYPE_UPLOAD, stagingBytes_, D3D12_RESOURCE_STATE_GENERIC_READ, resource) ||
            FAILED(resource->Map(0, &noRead, &mapped)))
            return false;
        staging.resource = std::move(resource);
        staging.cpu = static_cast<unsigned char*>(mapped);
        return true;
    }

    level_resident::Store<Buffer> store_;
    std::vector<Staging> staging_; // one per frame slot
    UINT64 stagingBytes_;
    unsigned slot_ = 0;
    bool failCreation_ = false;
    ID3D12Device* device_ = nullptr; // of the running frame; not owned
    ID3D12GraphicsCommandList* list_ = nullptr;
    UINT64 uploaded_ = 0;
    UINT64 compared_ = 0;
};

} // namespace r5::native
