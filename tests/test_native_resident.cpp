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

namespace
{
using Microsoft::WRL::ComPtr;
using level_resident::Kind;
using r5::native::ResidentMeshes;

struct Mesh
{
    std::vector<std::uint32_t> vb;
    std::vector<std::uint16_t> ib;
    UINT64 vbBytes() const { return vb.size() * sizeof(std::uint32_t); }
    UINT64 ibBytes() const { return ib.size() * sizeof(std::uint16_t); }
};

std::shared_ptr<const Mesh> makeMesh(std::uint32_t vertices, std::uint32_t indices)
{
    auto mesh = std::make_shared<Mesh>();
    for (std::uint32_t i = 0; i < vertices; ++i)
        mesh->vb.push_back(i * 2654435761u);
    for (std::uint32_t i = 0; i < indices; ++i)
        mesh->ib.push_back(static_cast<std::uint16_t>(i * 257u));
    return mesh;
}

bool get(ResidentMeshes& memory, const std::shared_ptr<const Mesh>& mesh, ResidentMeshes::Views& views)
{
    return memory.get(Kind::skin, mesh, mesh->vb.data(), mesh->vbBytes(), mesh->ib.data(), mesh->ibBytes(), false,
        views);
}

// A WARP device with an open list.
struct Device
{
    ComPtr<ID3D12Device> device;
    ComPtr<ID3D12CommandQueue> queue;
    ComPtr<ID3D12CommandAllocator> allocator;
    ComPtr<ID3D12GraphicsCommandList> list;

    bool create()
    {
        ComPtr<IDXGIFactory4> factory;
        ComPtr<IDXGIAdapter> warp;
        D3D12_COMMAND_QUEUE_DESC queueDesc{};
        return SUCCEEDED(CreateDXGIFactory1(IID_PPV_ARGS(&factory))) &&
            SUCCEEDED(factory->EnumWarpAdapter(IID_PPV_ARGS(&warp))) &&
            SUCCEEDED(D3D12CreateDevice(warp.Get(), D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&device))) &&
            SUCCEEDED(device->CreateCommandQueue(&queueDesc, IID_PPV_ARGS(&queue))) &&
            SUCCEEDED(device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&allocator))) &&
            SUCCEEDED(device->CreateCommandList(
                0, D3D12_COMMAND_LIST_TYPE_DIRECT, allocator.Get(), nullptr, IID_PPV_ARGS(&list)));
    }
};
} // namespace

// The store's buffer holds the vertex and then the index bytes of the mesh, one mesh object gets
// one buffer, and the buffer of a dropped mesh is kept and counted until its frame slot is back.
TEST(NativeResident, BufferHoldsTheMeshAndOutlivesItsFrameSlot)
{
    Device gpu;
    CHECK(gpu.create());
    ComPtr<ID3D12Fence> fence;
    if (!gpu.list || FAILED(gpu.device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence))))
        return;

    std::shared_ptr<const Mesh> mesh = makeMesh(301, 99);
    const UINT64 vbBytes = mesh->vbBytes();
    const UINT64 ibBytes = mesh->ibBytes();

    ResidentMeshes memory;
    ResidentMeshes::Views views;
    // Without a frame there is no list: the caller uploads.
    CHECK(!get(memory, mesh, views));
    memory.begin(gpu.device.Get(), gpu.list.Get(), 0);
    CHECK(get(memory, mesh, views));
    ResidentMeshes::Views again;
    CHECK(get(memory, mesh, again));
    CHECK_EQ(again.vb, views.vb);
    CHECK_EQ(memory.uploadedBytes(), vbBytes + ibBytes);
    CHECK_EQ(memory.residentBytes(), vbBytes + ibBytes);
    CHECK_EQ(memory.count(), UINT64{2}); // the mesh and this slot's upload block
    CHECK_EQ(views.vbBytes, static_cast<UINT>(vbBytes));
    CHECK_EQ(views.ibBytes, static_cast<UINT>(ibBytes));
    CHECK(views.ib >= views.vb + vbBytes);

    // Read the buffer back.
    ID3D12Resource* const buffer = memory.resource(mesh.get());
    CHECK(buffer != nullptr);
    if (!buffer)
        return;
    D3D12_RESOURCE_DESC desc = buffer->GetDesc();
    const UINT64 total = desc.Width;
    const UINT64 indexOffset = views.ib - views.vb;
    D3D12_HEAP_PROPERTIES heap{};
    heap.Type = D3D12_HEAP_TYPE_READBACK;
    ComPtr<ID3D12Resource> readback;
    CHECK(SUCCEEDED(gpu.device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc,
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
    gpu.list->ResourceBarrier(1, &barrier);
    gpu.list->CopyBufferRegion(readback.Get(), 0, buffer, 0, total);
    memory.end();
    CHECK(SUCCEEDED(gpu.list->Close()));
    ID3D12CommandList* lists[] = { gpu.list.Get() };
    gpu.queue->ExecuteCommandLists(1, lists);
    CHECK(SUCCEEDED(gpu.queue->Signal(fence.Get(), 1)));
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
    memory.begin(gpu.device.Get(), gpu.list.Get(), 1);
    memory.end();
    CHECK_EQ(memory.residentBytes(), vbBytes + ibBytes);
    CHECK_EQ(memory.count(), UINT64{2});
    memory.begin(gpu.device.Get(), gpu.list.Get(), 2);
    memory.end();
    CHECK_EQ(memory.count(), UINT64{2});
    memory.begin(gpu.device.Get(), gpu.list.Get(), 1);
    memory.end();
    CHECK_EQ(memory.residentBytes(), UINT64{0});
    CHECK_EQ(memory.count(), UINT64{1});
    memory.reset();
    CHECK_EQ(memory.count(), UINT64{0});
}

TEST(NativeResident, AFullUploadBlockLeavesTheMeshForALaterFrame)
{
    Device gpu;
    CHECK(gpu.create());
    if (!gpu.list)
        return;
    const auto first = makeMesh(300, 99);  // 1398 bytes
    const auto second = makeMesh(300, 99); // the same size
    const auto large = makeMesh(600, 99);  // more than a whole block
    ResidentMeshes memory({}, 2048);
    ResidentMeshes::Views views;
    memory.begin(gpu.device.Get(), gpu.list.Get(), 0);
    CHECK(!get(memory, large, views));
    CHECK(get(memory, first, views));
    CHECK(!get(memory, second, views));
    CHECK(get(memory, first, views)); // what is resident stays found
    CHECK_EQ(memory.uploadedBytes(), first->vbBytes() + first->ibBytes());
    memory.end();
    memory.begin(gpu.device.Get(), gpu.list.Get(), 1);
    CHECK(get(memory, second, views));
    CHECK(!get(memory, large, views));
    memory.end();
    CHECK(SUCCEEDED(gpu.list->Close()));
    memory.reset();
}

TEST(NativeResident, AFailedCreationIsNotRepeatedAtOnce)
{
    Device gpu;
    CHECK(gpu.create());
    if (!gpu.list)
        return;
    level_resident::Limits limits;
    limits.retryFrames = 2;
    ResidentMeshes memory(limits);
    const auto mesh = makeMesh(30, 9);
    ResidentMeshes::Views views;
    memory.begin(gpu.device.Get(), gpu.list.Get(), 0);
    memory.failCreation(true);
    CHECK(!get(memory, mesh, views));
    memory.failCreation(false);
    CHECK(!get(memory, mesh, views)); // the next pass
    CHECK_EQ(memory.uploadedBytes(), UINT64{0});
    memory.begin(gpu.device.Get(), gpu.list.Get(), 1);
    CHECK(!get(memory, mesh, views));
    memory.begin(gpu.device.Get(), gpu.list.Get(), 2);
    CHECK(get(memory, mesh, views));
    // Its kind switched off: gone at once, released when the slot comes back.
    memory.keep(Kind::skin, true);
    CHECK(get(memory, mesh, views));
    memory.keep(Kind::skin, false);
    CHECK(memory.resource(mesh.get()) == nullptr);
    CHECK_EQ(memory.residentBytes(), mesh->vbBytes() + mesh->ibBytes());
    memory.begin(gpu.device.Get(), gpu.list.Get(), 2);
    CHECK_EQ(memory.residentBytes(), UINT64{0});
    memory.end();
    CHECK(SUCCEEDED(gpu.list->Close()));
    memory.reset();
}
#endif
