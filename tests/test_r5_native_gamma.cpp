// The particle pass's gamma scope on the WARP device: the scene view it keeps in its descriptor
// heap is written again for a new heap, and reset() and move assignment let the scene go.
// Needs R5 DX12 sources (side.h); empty on a tree without them.
// Author: Claude Sonnet 5.6 (claude-sonnet-5-6, Claude Code), 2 January 2027.
#include "side.h"
#if R5T_DX12
#include "mini_test.h"

// As test_r5_native_ui.cpp, which defines r5_shader::compile for the tests: the plain compiler.
#define R5_SHADER_TOOL
#pragma warning(push)
#pragma warning(disable : 4100 4244 4324 4389) // the engine builds at a lower level
#include "../ogsr_engine/Layers/xrRenderDX10/r5_native_particles.h"
#pragma warning(pop)

#include <dxgi1_4.h>

#include <cmath>
#include <vector>

#pragma comment(lib, "d3d12.lib")
#pragma comment(lib, "d3dcompiler.lib")
#pragma comment(lib, "dxgi.lib")

namespace
{
using Microsoft::WRL::ComPtr;
using r5::native::ParticlePass;

constexpr UINT kSide = 8;
constexpr UINT kPitch = D3D12_TEXTURE_DATA_PITCH_ALIGNMENT; // 8 texels of 8 bytes fit in one

float fromHalf(std::uint16_t h)
{
    const int exponent = (h >> 10) & 31;
    const float mantissa = static_cast<float>(h & 1023);
    const float value = exponent ? std::ldexp(mantissa + 1024.f, exponent - 25) : std::ldexp(mantissa, -24);
    return h & 0x8000 ? -value : value;
}

ULONG references(ID3D12Resource* resource)
{
    resource->AddRef();
    return resource->Release();
}

// The catalog is shared by every test: the pass only needs a sampler from it.
struct Sampler
{
    level_texture::Catalog held = level_texture::instance();
    Sampler()
    {
        level_texture::instance().ready = true;
        level_texture::instance().sampler.anisotropy = 1;
        level_texture::instance().sampler.mipBias = 0;
    }
    ~Sampler() { level_texture::instance() = held; }
};

struct Warp
{
    ComPtr<ID3D12Device> device;
    ComPtr<ID3D12CommandQueue> queue;
    ComPtr<ID3D12CommandAllocator> allocator;
    ComPtr<ID3D12GraphicsCommandList> list;
    ComPtr<ID3D12Fence> fence;
    ComPtr<ID3D12Resource> scene, drawn, result; // result and drawn: readback
    ComPtr<ID3D12Resource> other;                // the image of leaveAnotherImage
    ComPtr<ID3D12DescriptorHeap> rtv;
    HANDLE event = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    UINT64 value = 0;
    ~Warp() { CloseHandle(event); }

    bool init()
    {
        ComPtr<IDXGIFactory4> factory;
        ComPtr<IDXGIAdapter> warp;
        if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&factory))) || FAILED(factory->EnumWarpAdapter(IID_PPV_ARGS(&warp))) ||
            FAILED(D3D12CreateDevice(warp.Get(), D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&device))))
            return false;
        D3D12_COMMAND_QUEUE_DESC queueDesc{};
        D3D12_HEAP_PROPERTIES heap{};
        heap.Type = D3D12_HEAP_TYPE_DEFAULT;
        D3D12_RESOURCE_DESC desc{};
        desc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
        desc.Width = desc.Height = kSide;
        desc.DepthOrArraySize = desc.MipLevels = 1;
        desc.Format = DXGI_FORMAT_R16G16B16A16_FLOAT;
        desc.SampleDesc.Count = 1;
        desc.Flags = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
        D3D12_HEAP_PROPERTIES back{};
        back.Type = D3D12_HEAP_TYPE_READBACK;
        D3D12_RESOURCE_DESC buffer{};
        buffer.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
        buffer.Width = kPitch * kSide;
        buffer.Height = buffer.DepthOrArraySize = buffer.MipLevels = 1;
        buffer.SampleDesc.Count = 1;
        buffer.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        D3D12_DESCRIPTOR_HEAP_DESC rtvDesc{};
        rtvDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
        rtvDesc.NumDescriptors = 1;
        if (FAILED(device->CreateCommandQueue(&queueDesc, IID_PPV_ARGS(&queue))) ||
            FAILED(device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&allocator))) ||
            FAILED(device->CreateCommandList(
                0, D3D12_COMMAND_LIST_TYPE_DIRECT, allocator.Get(), nullptr, IID_PPV_ARGS(&list))) ||
            FAILED(device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence))) ||
            FAILED(device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc,
                D3D12_RESOURCE_STATE_RENDER_TARGET, nullptr, IID_PPV_ARGS(&scene))) ||
            FAILED(device->CreateCommittedResource(&back, D3D12_HEAP_FLAG_NONE, &buffer,
                D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(&drawn))) ||
            FAILED(device->CreateCommittedResource(&back, D3D12_HEAP_FLAG_NONE, &buffer,
                D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(&result))) ||
            FAILED(device->CreateDescriptorHeap(&rtvDesc, IID_PPV_ARGS(&rtv))))
            return false;
        device->CreateRenderTargetView(scene.Get(), nullptr, sceneRtv());
        return true;
    }

    D3D12_CPU_DESCRIPTOR_HANDLE sceneRtv() const { return rtv->GetCPUDescriptorHandleForHeapStart(); }

    // Copies an image that is in RENDER_TARGET and leaves it there.
    void copy(ID3D12Resource* image, ID3D12Resource* to)
    {
        D3D12_RESOURCE_BARRIER barrier{};
        barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        barrier.Transition.pResource = image;
        barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_RENDER_TARGET;
        barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_COPY_SOURCE;
        list->ResourceBarrier(1, &barrier);
        D3D12_TEXTURE_COPY_LOCATION from{}, target{};
        from.pResource = image;
        target.pResource = to;
        target.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
        target.PlacedFootprint.Footprint = {DXGI_FORMAT_R16G16B16A16_FLOAT, kSide, kSide, 1, kPitch};
        list->CopyTextureRegion(&target, 0, 0, 0, &from, nullptr);
        std::swap(barrier.Transition.StateBefore, barrier.Transition.StateAfter);
        list->ResourceBarrier(1, &barrier);
    }

    // One gamma scope that paints `columns` of the image it draws into grey. Keeps what the draws
    // found there in `drawn`.
    void scope(ParticlePass& pass, ParticlePass::Target& target, LONG left, LONG right)
    {
        const D3D12_VIEWPORT viewport{0, 0, kSide, kSide, 0, 1};
        const D3D12_RECT all{0, 0, kSide, kSide};
        const D3D12_RECT columns{left, 0, right, kSide};
        const float grey[4] = {0.5f, 0.5f, 0.5f, 1.f};
        ParticlePass::GammaScope gamma;
        CHECK(SUCCEEDED(gamma.begin(pass, list.Get(), target, scene.Get(), sceneRtv(), viewport, all)));
        CHECK(gamma.swapped);
        if (!gamma.swapped)
            return;
        copy(gamma.drawScene, drawn.Get());
        list->ClearRenderTargetView(gamma.drawRtv, grey, 1, &columns);
    }

    void run()
    {
        copy(scene.Get(), result.Get());
        CHECK(SUCCEEDED(list->Close()));
        ID3D12CommandList* const lists[] = {list.Get()};
        queue->ExecuteCommandLists(1, lists);
        CHECK(SUCCEEDED(queue->Signal(fence.Get(), ++value)));
        CHECK(SUCCEEDED(fence->SetEventOnCompletion(value, event)));
        WaitForSingleObject(event, INFINITE);
        CHECK(SUCCEEDED(allocator->Reset()));
        CHECK(SUCCEEDED(list->Reset(allocator.Get(), nullptr)));
    }

    // Red, green and blue of the texel in `column` of the middle row.
    static bool is(ID3D12Resource* readback, UINT column, float r, float g, float b)
    {
        const std::uint8_t* data = nullptr;
        if (FAILED(readback->Map(0, nullptr, reinterpret_cast<void**>(const_cast<std::uint8_t**>(&data)))))
            return false;
        const auto* texel = reinterpret_cast<const std::uint16_t*>(data + kPitch * (kSide / 2)) + column * 4;
        const float want[3] = {r, g, b};
        bool same = true;
        for (int i = 0; i < 3; ++i)
            same = same && std::fabs(fromHalf(texel[i]) - want[i]) < 0.003f;
        const D3D12_RANGE none{};
        readback->Unmap(0, &none);
        return same;
    }
};

float encoded(float linear) { return std::pow(linear, 1.f / 2.2f); }
const float kGrey = std::pow(0.5f, 2.2f); // what painted grey becomes in the linear scene

// A small heap with another image in all three entries, freed at once: the next heap of this size
// tends to get its memory, so an entry nobody writes shows that image.
bool leaveAnotherImage(ID3D12Device* device, ComPtr<ID3D12Resource>& other)
{
    D3D12_HEAP_PROPERTIES heap{};
    heap.Type = D3D12_HEAP_TYPE_DEFAULT;
    D3D12_RESOURCE_DESC desc{};
    desc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    desc.Width = desc.Height = kSide;
    desc.DepthOrArraySize = desc.MipLevels = 1;
    desc.Format = DXGI_FORMAT_R16G16B16A16_FLOAT;
    desc.SampleDesc.Count = 1;
    D3D12_DESCRIPTOR_HEAP_DESC heapDesc{};
    heapDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
    heapDesc.NumDescriptors = 3;
    heapDesc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
    ComPtr<ID3D12DescriptorHeap> descriptors;
    if (FAILED(device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc,
            D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, nullptr, IID_PPV_ARGS(&other))) ||
        FAILED(device->CreateDescriptorHeap(&heapDesc, IID_PPV_ARGS(&descriptors))))
        return false;
    D3D12_CPU_DESCRIPTOR_HANDLE slot = descriptors->GetCPUDescriptorHandleForHeapStart();
    for (int i = 0; i < 3; ++i)
    {
        device->CreateShaderResourceView(other.Get(), nullptr, slot);
        slot.ptr += device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
    }
    return true;
}
} // namespace

TEST(NativeGamma, AResetTargetViewsTheSameSceneAgain)
{
    const Sampler sampler;
    Warp warp;
    CHECK(warp.init());
    if (!warp.scene)
        return;
    ParticlePass pass;
    CHECK(SUCCEEDED(pass.prepare(warp.device.Get())));
    ParticlePass::Target target;
    const float colour[4] = {0.25f, 0.5f, 0.75f, 1.f};
    warp.list->ClearRenderTargetView(warp.sceneRtv(), colour, 0, nullptr);

    warp.scope(pass, target, 0, 2);
    warp.scope(pass, target, 2, 4); // the second of a list does not write the view again
    warp.run();
    CHECK_EQ(references(warp.scene.Get()), 2u);
    CHECK(Warp::is(warp.drawn.Get(), 1, 0.5f, 0.5f, 0.5f)); // the second found the first's result
    CHECK(Warp::is(warp.drawn.Get(), 6, encoded(0.25f), encoded(0.5f), encoded(0.75f)));
    CHECK(Warp::is(warp.result.Get(), 1, kGrey, kGrey, kGrey));
    CHECK(Warp::is(warp.result.Get(), 3, kGrey, kGrey, kGrey));
    CHECK(Warp::is(warp.result.Get(), 6, 0.25f, 0.5f, 0.75f));

    target.reset();
    CHECK_EQ(references(warp.scene.Get()), 1u); // the scene is let go
    CHECK(leaveAnotherImage(warp.device.Get(), warp.other));
    warp.scope(pass, target, 4, 6); // the same scene, a fresh heap
    warp.run();
    CHECK_EQ(references(warp.scene.Get()), 2u);
    CHECK(Warp::is(warp.drawn.Get(), 1, 0.5f, 0.5f, 0.5f));
    CHECK(Warp::is(warp.drawn.Get(), 6, encoded(0.25f), encoded(0.5f), encoded(0.75f)));
    CHECK(Warp::is(warp.result.Get(), 1, kGrey, kGrey, kGrey));
    CHECK(Warp::is(warp.result.Get(), 5, kGrey, kGrey, kGrey));
    CHECK(Warp::is(warp.result.Get(), 6, 0.25f, 0.5f, 0.75f));
}

TEST(NativeGamma, MovingATargetMovesItsViewOfTheScene)
{
    const Sampler sampler;
    Warp warp;
    CHECK(warp.init());
    if (!warp.scene)
        return;
    ParticlePass pass;
    CHECK(SUCCEEDED(pass.prepare(warp.device.Get())));
    ParticlePass::Target target;
    warp.scope(pass, target, 0, 2);
    warp.run();
    CHECK_EQ(references(warp.scene.Get()), 2u);

    ParticlePass::Target moved(std::move(target));
    CHECK_EQ(references(warp.scene.Get()), 2u);
    moved = ParticlePass::Target{};
    CHECK_EQ(references(warp.scene.Get()), 1u); // an empty target leaves nothing held
}
#endif
