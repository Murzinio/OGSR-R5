// Needs R5 DX12 headers or sources (side.h); empty on a tree without them.
// Author: Claude Sonnet 5.6 (claude-sonnet-5-6).
#include "side.h"
#if R5T_DX12
#include "mini_test.h"

#include "../ogsr_engine/Layers/xrRenderDX10/r5_native_resident.h"

#include <dxgi1_4.h>

#include <memory>
#include <vector>

#pragma comment(lib, "d3d12.lib")
#pragma comment(lib, "dxgi.lib")

// On WARP: the store's buffer holds the vertex and then the index bytes of the mesh, one mesh
// object gets one buffer, and the buffer of a dropped mesh is kept until its frame slot is back.
TEST(NativeResident, BufferHoldsTheMeshAndOutlivesItsFrameSlot)
{
    using Microsoft::WRL::ComPtr;
    ComPtr<IDXGIFactory4> factory;
    ComPtr<IDXGIAdapter> warp;
    ComPtr<ID3D12Device> device;
    CHECK(SUCCEEDED(CreateDXGIFactory1(IID_PPV_ARGS(&factory))));
    CHECK(SUCCEEDED(factory->EnumWarpAdapter(IID_PPV_ARGS(&warp))));
    CHECK(SUCCEEDED(D3D12CreateDevice(warp.Get(), D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&device))));
    if (!device)
        return;
    ComPtr<ID3D12CommandQueue> queue;
    ComPtr<ID3D12CommandAllocator> allocator;
    ComPtr<ID3D12GraphicsCommandList> list;
    ComPtr<ID3D12Fence> fence;
    D3D12_COMMAND_QUEUE_DESC queueDesc{};
    CHECK(SUCCEEDED(device->CreateCommandQueue(&queueDesc, IID_PPV_ARGS(&queue))));
    CHECK(SUCCEEDED(device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&allocator))));
    CHECK(SUCCEEDED(device->CreateCommandList(
        0, D3D12_COMMAND_LIST_TYPE_DIRECT, allocator.Get(), nullptr, IID_PPV_ARGS(&list))));
    CHECK(SUCCEEDED(device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence))));
    if (!queue || !list || !fence)
        return;

    struct Mesh
    {
        std::vector<std::uint32_t> vb;
        std::vector<std::uint16_t> ib;
    };
    auto source = std::make_shared<Mesh>();
    for (std::uint32_t i = 0; i < 301; ++i)
        source->vb.push_back(i * 2654435761u);
    for (std::uint16_t i = 0; i < 99; ++i)
        source->ib.push_back(static_cast<std::uint16_t>(i * 257u));
    const UINT64 vbBytes = source->vb.size() * sizeof(std::uint32_t);
    const UINT64 ibBytes = source->ib.size() * sizeof(std::uint16_t);
    std::shared_ptr<const Mesh> mesh = source;
    source.reset();

    r5::native::FrameArena arena;
    CHECK(SUCCEEDED(arena.init(device.Get(), 64 * 1024, 4)));
    CHECK(SUCCEEDED(arena.begin(0)));
    r5::native::ResidentMeshes memory;
    r5::native::ResidentMeshes::Views views;
    // Without a frame there is no list: the caller uploads.
    CHECK(!memory.get(mesh, mesh->vb.data(), vbBytes, mesh->ib.data(), ibBytes, false, views));
    memory.begin(device.Get(), list.Get(), &arena, 0);
    CHECK(memory.get(mesh, mesh->vb.data(), vbBytes, mesh->ib.data(), ibBytes, false, views));
    r5::native::ResidentMeshes::Views again;
    CHECK(memory.get(mesh, mesh->vb.data(), vbBytes, mesh->ib.data(), ibBytes, false, again));
    CHECK_EQ(again.vb, views.vb);
    CHECK_EQ(memory.uploadedBytes(), vbBytes + ibBytes);
    CHECK_EQ(memory.residentBytes(), vbBytes + ibBytes);
    CHECK_EQ(memory.count(), UINT64{1});
    CHECK_EQ(views.vbBytes, static_cast<UINT>(vbBytes));
    CHECK_EQ(views.ibBytes, static_cast<UINT>(ibBytes));
    CHECK(views.ib >= views.vb + vbBytes);

    // Read the buffer back.
    ID3D12Resource* const buffer = memory.resource(mesh.get());
    CHECK(buffer != nullptr);
    if (!buffer)
        return;
    const UINT64 total = buffer->GetDesc().Width;
    const UINT64 indexOffset = views.ib - views.vb;
    D3D12_HEAP_PROPERTIES heap{};
    heap.Type = D3D12_HEAP_TYPE_READBACK;
    D3D12_RESOURCE_DESC desc = buffer->GetDesc();
    ComPtr<ID3D12Resource> readback;
    CHECK(SUCCEEDED(device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc,
        D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(&readback))));
    if (!readback)
        return;
    D3D12_RESOURCE_BARRIER barrier{};
    barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    barrier.Transition.pResource = buffer;
    barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    barrier.Transition.StateBefore = static_cast<D3D12_RESOURCE_STATES>(
        D3D12_RESOURCE_STATE_VERTEX_AND_CONSTANT_BUFFER | D3D12_RESOURCE_STATE_INDEX_BUFFER);
    barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_COPY_SOURCE;
    list->ResourceBarrier(1, &barrier);
    list->CopyBufferRegion(readback.Get(), 0, buffer, 0, total);
    memory.end();
    CHECK(SUCCEEDED(list->Close()));
    ID3D12CommandList* lists[] = { list.Get() };
    queue->ExecuteCommandLists(1, lists);
    CHECK(SUCCEEDED(queue->Signal(fence.Get(), 1)));
    CHECK(SUCCEEDED(fence->SetEventOnCompletion(1, nullptr)));
    void* data = nullptr;
    const D3D12_RANGE all{ 0, static_cast<SIZE_T>(total) };
    CHECK(SUCCEEDED(readback->Map(0, &all, &data)));
    if (data)
    {
        const auto* bytes = static_cast<const unsigned char*>(data);
        CHECK_EQ(std::memcmp(bytes, mesh->vb.data(), static_cast<std::size_t>(vbBytes)), 0);
        CHECK_EQ(std::memcmp(bytes + indexOffset, mesh->ib.data(), static_cast<std::size_t>(ibBytes)), 0);
        readback->Unmap(0, nullptr);
    }

    // Dropping the mesh: its buffer waits in the slot that saw it drop, then goes.
    mesh.reset();
    memory.begin(device.Get(), list.Get(), &arena, 1);
    memory.end();
    CHECK_EQ(memory.residentBytes(), UINT64{0});
    CHECK_EQ(memory.count(), UINT64{1});
    memory.begin(device.Get(), list.Get(), &arena, 2);
    memory.end();
    CHECK_EQ(memory.count(), UINT64{1});
    memory.begin(device.Get(), list.Get(), &arena, 1);
    memory.end();
    CHECK_EQ(memory.count(), UINT64{0});
    memory.reset();
}
#endif
