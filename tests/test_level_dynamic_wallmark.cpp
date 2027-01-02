// Needs R5 DX12 headers or sources (side.h); empty on a tree without them. Gate by claude-sonnet-5-6.
#include "side.h"
#if R5T_DX12

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <limits>
#include "mini_test.h"

#include "../ogsr_engine/Include/level_dynamic_wallmark.h"
// The shader functions are the ones test_r5_native_ui.cpp defines for the whole test program.
#define R5_SHADER_TOOL
#include "../ogsr_engine/Layers/xrRenderDX10/r5_native_dynamic_wallmark.h"

#include <dxgi1_4.h>

#pragma comment(lib, "d3d12.lib")
#pragma comment(lib, "dxgi.lib")
#pragma comment(lib, "d3dcompiler.lib")

// Accept a contiguous textured triangle stream and reject malformed batch ranges, textures or vertices.
TEST(LevelDynamicWallmark, ValidateRequiresContiguousTexturedTriangleBatches) {
    level_dynamic_wallmark::Stream s{};
    CHECK(!level_dynamic_wallmark::validate(s));
    s.vertices.resize(9);
    level_dynamic_wallmark::Batch b;
    b.count = 3;
    b.texture = std::make_shared<level_post_pp::NoiseImage>();
    s.batches.push_back(b);
    b.first = 3;
    b.count = 6;
    s.batches.push_back(b);
    CHECK(level_dynamic_wallmark::validate(s));
    s.batches[1].first = 6;
    CHECK(!level_dynamic_wallmark::validate(s));
    s.batches[1].first = 3;
    s.batches[1].count = 3;
    CHECK(!level_dynamic_wallmark::validate(s));
    s.batches[1].count = 6;
    s.batches[0].texture.reset();
    CHECK(!level_dynamic_wallmark::validate(s));
    s.batches[0].texture = s.batches[1].texture;
    s.bloodScale[0] = std::numeric_limits<float>::infinity();
    CHECK(!level_dynamic_wallmark::validate(s));
}

// Frames whose fences have not retired: each frame slot writes its own upload buffer, a buffer that grows
// leaves the others alive and unchanged, and a value that is no frame slot is refused. Uses the WARP device.
TEST(LevelDynamicWallmark, UnfinishedFramesUseSeparateBuffers)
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
    ComPtr<ID3D12CommandAllocator> allocator;
    ComPtr<ID3D12GraphicsCommandList> list;
    CHECK(SUCCEEDED(device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&allocator))));
    CHECK(SUCCEEDED(device->CreateCommandList(
        0, D3D12_COMMAND_LIST_TYPE_DIRECT, allocator.Get(), nullptr, IID_PPV_ARGS(&list))));
    ComPtr<ID3D12DescriptorHeap> rtvHeap, dsvHeap;
    const D3D12_DESCRIPTOR_HEAP_DESC rtvDesc{D3D12_DESCRIPTOR_HEAP_TYPE_RTV, 1, D3D12_DESCRIPTOR_HEAP_FLAG_NONE, 0};
    const D3D12_DESCRIPTOR_HEAP_DESC dsvDesc{D3D12_DESCRIPTOR_HEAP_TYPE_DSV, 1, D3D12_DESCRIPTOR_HEAP_FLAG_NONE, 0};
    CHECK(SUCCEEDED(device->CreateDescriptorHeap(&rtvDesc, IID_PPV_ARGS(&rtvHeap))));
    CHECK(SUCCEEDED(device->CreateDescriptorHeap(&dsvDesc, IID_PPV_ARGS(&dsvHeap))));
    if (!list || !rtvHeap || !dsvHeap)
        return;
    D3D12_RENDER_TARGET_VIEW_DESC rtv{DXGI_FORMAT_R8G8B8A8_UNORM, D3D12_RTV_DIMENSION_TEXTURE2D, {}};
    device->CreateRenderTargetView(nullptr, &rtv, rtvHeap->GetCPUDescriptorHandleForHeapStart());
    D3D12_DEPTH_STENCIL_VIEW_DESC dsv{DXGI_FORMAT_D32_FLOAT, D3D12_DSV_DIMENSION_TEXTURE2D, {}, {}};
    device->CreateDepthStencilView(nullptr, &dsv, dsvHeap->GetCPUDescriptorHandleForHeapStart());

    // Marks whose every vertex carries the frame's own number.
    const auto marks = [](std::uint32_t number, std::uint32_t count) {
        level_dynamic_wallmark::Stream s{};
        s.vertices.resize(count);
        for (auto& v : s.vertices)
            std::memcpy(&v, &number, sizeof(number));
        level_dynamic_wallmark::Batch b;
        b.count = count;
        b.texture = std::make_shared<level_post_pp::NoiseImage>();
        s.batches.push_back(b);
        return s;
    };
    r5::native::DynamicWallmarkPass pass;
    ID3D12Resource* const textures[1]{};
    const D3D12_VIEWPORT viewport{0.f, 0.f, 32.f, 32.f, 0.f, 1.f};
    const D3D12_RECT scissor{0, 0, 32, 32};
    const auto record = [&](unsigned slot, const level_dynamic_wallmark::Stream& stream) {
        return pass.record(device.Get(), list.Get(), slot, stream, textures,
            rtvHeap->GetCPUDescriptorHandleForHeapStart(), dsvHeap->GetCPUDescriptorHandleForHeapStart(),
            viewport, scissor, 16, 0.f);
    };
    const auto first = [&](unsigned slot) {
        std::uint32_t number = 0;
        ID3D12Resource* buffer = pass.vertexBuffer(slot, false);
        const D3D12_RANGE read{0, sizeof(number)};
        void* mapped = nullptr;
        if (buffer && SUCCEEDED(buffer->Map(0, &read, &mapped)))
        {
            std::memcpy(&number, mapped, sizeof(number));
            buffer->Unmap(0, nullptr);
        }
        return number;
    };

    // Nothing is executed, so no frame of the three is finished.
    CHECK(SUCCEEDED(record(0, marks(1, 3))));
    ID3D12Resource* const oldest = pass.vertexBuffer(0, false);
    CHECK(SUCCEEDED(record(1, marks(2, 3))));
    CHECK(SUCCEEDED(record(2, marks(3, 6000)))); // past one 64 KiB step: this lane's buffer is the larger one
    CHECK(oldest && pass.vertexBuffer(1, false) && pass.vertexBuffer(2, false));
    CHECK(oldest != pass.vertexBuffer(1, false) && oldest != pass.vertexBuffer(2, false) &&
        pass.vertexBuffer(1, false) != pass.vertexBuffer(2, false));
    CHECK_EQ(pass.vertexBuffer(0, false), oldest);
    CHECK_EQ(first(0), 1u);
    CHECK_EQ(first(1), 2u);
    CHECK_EQ(first(2), 3u);

    // Slot 0 comes back after its fence: growing replaces its own buffer only.
    ID3D12Resource* const second = pass.vertexBuffer(1, false);
    CHECK(SUCCEEDED(record(0, marks(4, 12000))));
    CHECK_EQ(pass.vertexBuffer(1, false), second);
    CHECK_EQ(first(1), 2u);
    CHECK_EQ(first(2), 3u);
    CHECK_EQ(first(0), 4u);

    // The value the renderer holds while it records is no slot.
    CHECK_EQ(record(r5::kNativeFrameSlots, marks(5, 3)), E_INVALIDARG);
    CHECK(SUCCEEDED(list->Close()));
}
#endif
