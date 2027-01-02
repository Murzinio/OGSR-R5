// N9 volume_filter. Compare the real WARP combine pass with the fix off and on.
// By Claude Sonnet 5.6 (claude-sonnet-5-6). Split for integration by GPT-6.3 Astra.
#include "side.h"
#if R5T_DX12
#include "mini_test.h"

// As test_r5_native_ui.cpp, which defines r5_shader::compile for the tests: the plain compiler.
#define R5_SHADER_TOOL
#include "../ogsr_engine/Layers/xrRenderDX10/r5_native_volumetric.h"

#include <DirectXPackedVector.h>
#include <dxgi1_4.h>

#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

#pragma comment(lib, "d3d12.lib")
#pragma comment(lib, "d3dcompiler.lib")
#pragma comment(lib, "dxgi.lib")

namespace
{
using Microsoft::WRL::ComPtr;
using r5_fix_switches::Fix;

constexpr UINT kWidth = 13, kHeight = 9;

struct Gpu
{
    ComPtr<ID3D12Device> device;
    ComPtr<ID3D12CommandQueue> queue;
    ComPtr<ID3D12CommandAllocator> allocator;
    ComPtr<ID3D12GraphicsCommandList> list;
    ComPtr<ID3D12Fence> fence;
    UINT64 value = 0;
    std::vector<ComPtr<ID3D12Resource>> uploads; // alive until the list has run

    bool create()
    {
        ComPtr<IDXGIFactory4> factory;
        ComPtr<IDXGIAdapter> warp;
        if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&factory))) || FAILED(factory->EnumWarpAdapter(IID_PPV_ARGS(&warp))) ||
            FAILED(D3D12CreateDevice(warp.Get(), D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&device))))
            return false;
        const D3D12_COMMAND_QUEUE_DESC queueDesc{};
        return SUCCEEDED(device->CreateCommandQueue(&queueDesc, IID_PPV_ARGS(&queue))) &&
            SUCCEEDED(device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&allocator))) &&
            SUCCEEDED(device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, allocator.Get(), nullptr,
                IID_PPV_ARGS(&list))) &&
            SUCCEEDED(device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence)));
    }

    bool run()
    {
        if (FAILED(list->Close()))
            return false;
        ID3D12CommandList* lists[] = {list.Get()};
        queue->ExecuteCommandLists(1, lists);
        if (FAILED(queue->Signal(fence.Get(), ++value)) || FAILED(fence->SetEventOnCompletion(value, nullptr)))
            return false;
        uploads.clear();
        return device->GetDeviceRemovedReason() == S_OK && SUCCEEDED(allocator->Reset()) &&
            SUCCEEDED(list->Reset(allocator.Get(), nullptr));
    }

    ComPtr<ID3D12Resource> buffer(D3D12_HEAP_TYPE type, UINT64 size, D3D12_RESOURCE_STATES state)
    {
        D3D12_HEAP_PROPERTIES heap{};
        heap.Type = type;
        D3D12_RESOURCE_DESC desc{};
        desc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
        desc.Width = size;
        desc.Height = desc.DepthOrArraySize = desc.MipLevels = 1;
        desc.SampleDesc.Count = 1;
        desc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        ComPtr<ID3D12Resource> out;
        CHECK(SUCCEEDED(device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc, state, nullptr,
            IID_PPV_ARGS(&out))));
        return out;
    }

    void barrier(ID3D12Resource* resource, D3D12_RESOURCE_STATES before, D3D12_RESOURCE_STATES after)
    {
        D3D12_RESOURCE_BARRIER b{};
        b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        b.Transition = {resource, D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES, before, after};
        list->ResourceBarrier(1, &b);
    }

    // A texture filled from rows of `pixel` bytes, left in `state`.
    ComPtr<ID3D12Resource> texture(DXGI_FORMAT format, UINT width, UINT height, UINT pixel, const void* data,
        D3D12_RESOURCE_STATES state)
    {
        D3D12_HEAP_PROPERTIES heap{};
        heap.Type = D3D12_HEAP_TYPE_DEFAULT;
        D3D12_RESOURCE_DESC desc{};
        desc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
        desc.Width = width;
        desc.Height = height;
        desc.DepthOrArraySize = desc.MipLevels = 1;
        desc.Format = format;
        desc.SampleDesc.Count = 1;
        desc.Flags = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
        ComPtr<ID3D12Resource> out;
        CHECK(SUCCEEDED(device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc,
            D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(&out))));
        const D3D12_PLACED_SUBRESOURCE_FOOTPRINT footprint = layout(desc);
        auto upload = buffer(D3D12_HEAP_TYPE_UPLOAD, UINT64(footprint.Footprint.RowPitch) * height,
            D3D12_RESOURCE_STATE_GENERIC_READ);
        BYTE* mapped = nullptr;
        CHECK(SUCCEEDED(upload->Map(0, nullptr, reinterpret_cast<void**>(&mapped))));
        for (UINT y = 0; y < height; ++y)
            std::memcpy(mapped + y * footprint.Footprint.RowPitch,
                static_cast<const BYTE*>(data) + std::size_t(y) * width * pixel, std::size_t(width) * pixel);
        upload->Unmap(0, nullptr);
        D3D12_TEXTURE_COPY_LOCATION to{out.Get(), D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX, {}};
        D3D12_TEXTURE_COPY_LOCATION from{upload.Get(), D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT, {}};
        from.PlacedFootprint = footprint;
        list->CopyTextureRegion(&to, 0, 0, 0, &from, nullptr);
        barrier(out.Get(), D3D12_RESOURCE_STATE_COPY_DEST, state);
        uploads.push_back(std::move(upload));
        return out;
    }

    D3D12_PLACED_SUBRESOURCE_FOOTPRINT layout(const D3D12_RESOURCE_DESC& desc)
    {
        D3D12_PLACED_SUBRESOURCE_FOOTPRINT footprint{};
        device->GetCopyableFootprints(&desc, 0, 1, 0, &footprint, nullptr, nullptr, nullptr);
        return footprint;
    }

    // Runs the list, then returns the FP16 RGBA texels of a texture that is in RENDER_TARGET.
    std::vector<float> read(ID3D12Resource* source)
    {
        const D3D12_RESOURCE_DESC desc = source->GetDesc();
        const D3D12_PLACED_SUBRESOURCE_FOOTPRINT footprint = layout(desc);
        auto back = buffer(D3D12_HEAP_TYPE_READBACK, UINT64(footprint.Footprint.RowPitch) * desc.Height,
            D3D12_RESOURCE_STATE_COPY_DEST);
        barrier(source, D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_COPY_SOURCE);
        D3D12_TEXTURE_COPY_LOCATION to{back.Get(), D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT, {}};
        to.PlacedFootprint = footprint;
        const D3D12_TEXTURE_COPY_LOCATION from{source, D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX, {}};
        list->CopyTextureRegion(&to, 0, 0, 0, &from, nullptr);
        barrier(source, D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET);
        std::vector<float> out;
        CHECK(run());
        BYTE* mapped = nullptr;
        if (FAILED(back->Map(0, nullptr, reinterpret_cast<void**>(&mapped))))
            return out;
        for (UINT y = 0; y < desc.Height; ++y)
        {
            const auto* row = reinterpret_cast<const DirectX::PackedVector::HALF*>(mapped + y * footprint.Footprint.RowPitch);
            for (UINT x = 0; x < UINT(desc.Width) * 4; ++x)
                out.push_back(DirectX::PackedVector::XMConvertHalfToFloat(row[x]));
        }
        back->Unmap(0, nullptr);
        return out;
    }
};

// The channels that differ by more than 2e-3 of the value (absolute below 1) or are not numbers; prints the first.
std::size_t different(const std::vector<float>& off, const std::vector<float>& on, UINT width)
{
    std::size_t count = 0;
    for (std::size_t i = 0; i < off.size(); ++i)
    {
        const float scale = std::fabs(off[i]) > 1.0f ? std::fabs(off[i]) : 1.0f;
        const float d = std::fabs(off[i] - on[i]) / scale;
        if (!(d <= 2e-3f) && !count++)
        {
            std::printf("    x %zu y %zu channel %zu: off %f on %f\n", (i / 4) % width, i / 4 / width, i % 4,
                static_cast<double>(off[i]), static_cast<double>(on[i]));
        }
    }
    return count;
}

// Every texel different, so that a sample one texel off shows.
std::vector<DirectX::PackedVector::HALF> noise(UINT width, UINT height, unsigned seed)
{
    std::vector<DirectX::PackedVector::HALF> out(std::size_t(width) * height * 4);
    for (auto& value : out)
    {
        seed = seed * 1664525u + 1013904223u;
        value = DirectX::PackedVector::XMConvertFloatToHalf(static_cast<float>(seed >> 24) / 64.0f);
    }
    return out;
}

void checkVolumetric(bool withSun, bool withCones, UINT width, UINT height)
{
    Gpu gpu;
    CHECK(gpu.create());
    if (!gpu.list)
        return;
    const auto sunData = noise(width, height, 1), conesData = noise(width, height, 2);
    const auto zero = std::vector<DirectX::PackedVector::HALF>(std::size_t(width) * height * 4);
    constexpr auto format = DXGI_FORMAT_R16G16B16A16_FLOAT;
    auto sun = gpu.texture(format, width, height, 8, sunData.data(), D3D12_RESOURCE_STATE_RENDER_TARGET);
    auto cones = gpu.texture(format, width, height, 8, conesData.data(), D3D12_RESOURCE_STATE_RENDER_TARGET);

    D3D12_DESCRIPTOR_HEAP_DESC rtvDesc{};
    rtvDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
    rtvDesc.NumDescriptors = 1;
    ComPtr<ID3D12DescriptorHeap> rtvHeap;
    CHECK(SUCCEEDED(gpu.device->CreateDescriptorHeap(&rtvDesc, IID_PPV_ARGS(&rtvHeap))));
    const D3D12_CPU_DESCRIPTOR_HANDLE rtv = rtvHeap->GetCPUDescriptorHandleForHeapStart();

    r5::native::FrameArena arena;
    CHECK(SUCCEEDED(arena.init(gpu.device.Get(), 64 * 1024, 16)));
    r5::native::VolumetricCombine combine;
    CHECK(SUCCEEDED(combine.ensure(gpu.device.Get())));

    std::vector<float> images[2];
    for (int on = 0; on < 2; ++on)
    {
        auto scene = gpu.texture(format, width, height, 8, zero.data(), D3D12_RESOURCE_STATE_RENDER_TARGET);
        gpu.device->CreateRenderTargetView(scene.Get(), nullptr, rtv);
        CHECK(SUCCEEDED(arena.begin(gpu.value)));
        const r5_fix_switches::ViewScope scope(on ? 0u : r5_fix_switches::bit(Fix::volume_filter));
        const D3D12_VIEWPORT viewport{0, 0, static_cast<float>(width), static_cast<float>(height), 0, 1};
        const D3D12_RECT scissor{0, 0, static_cast<LONG>(width), static_cast<LONG>(height)};
        gpu.list->RSSetViewports(1, &viewport);
        gpu.list->RSSetScissorRects(1, &scissor);
        gpu.list->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        CHECK(SUCCEEDED(combine.record(gpu.device.Get(), gpu.list.Get(), arena, withSun ? sun.Get() : nullptr,
            withCones ? cones.Get() : nullptr, rtv)));
        CHECK(SUCCEEDED(arena.seal(gpu.value + 1)));
        images[on] = gpu.read(scene.Get());
    }
    CHECK(images[0].size() == std::size_t(width) * height * 4 && images[0].size() == images[1].size());
    if (images[0].size() != images[1].size())
        return;
    float sum = 0.0f;
    for (float value : images[0])
        sum += value;
    CHECK(sum > 0.0f);
    CHECK_EQ(different(images[0], images[1], width), std::size_t(0));
}
} // namespace

TEST(VolumeFilter, VolumetricBoxIsTheSame)
{
    for (const UINT size : {0u, 1u})
    {
        const UINT width = size ? 4 : kWidth, height = size ? 3 : kHeight; // the second has no interior row
        checkVolumetric(true, false, width, height);
        checkVolumetric(false, true, width, height);
        checkVolumetric(true, true, width, height);
    }
}
#endif
