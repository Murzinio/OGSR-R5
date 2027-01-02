// The native UI pass on the WARP device: the vertices in the frame's upload arena draw the same
// pixels as in a buffer of their own, and a frame the arena cannot take still draws.
// Needs R5 DX12 sources (side.h); empty on a tree without them.
// Author: Claude Sonnet 5.6 (claude-sonnet-5-6, Claude Code), 2 January 2027.
#include "side.h"
#if R5T_DX12
#include "mini_test.h"

// The shader cache and its timing need the engine, so this file gives the UI pass the plain compiler.
#define R5_SHADER_TOOL
#pragma warning(push)
#pragma warning(disable : 4100) // uploadTexture does not read its size; the engine builds at a lower level
#include "../ogsr_engine/Layers/xrRenderDX10/r5_native_ui.h"
#pragma warning(pop)

#include <dxgi1_4.h>

#include <memory>
#include <vector>

#pragma comment(lib, "d3d12.lib")
#pragma comment(lib, "d3dcompiler.lib")
#pragma comment(lib, "dxgi.lib")

namespace r5_shader
{
HRESULT compile(LPCVOID source, SIZE_T bytes, LPCSTR name, const D3D_SHADER_MACRO* defines, ID3DInclude* include,
    LPCSTR entry, LPCSTR target, UINT flags1, UINT flags2, ID3DBlob** code, ID3DBlob** errors,
    const std::source_location) noexcept
{
    return D3DCompile(source, bytes, name, defines, include, entry, target, flags1, flags2, code, errors);
}
HRESULT graphicsPipeline(ID3D12Device* device, const D3D12_GRAPHICS_PIPELINE_STATE_DESC* desc, REFIID riid,
    void** pipeline, const std::source_location) noexcept
{
    return device->CreateGraphicsPipelineState(desc, riid, pipeline);
}
} // namespace r5_shader

namespace
{
using Microsoft::WRL::ComPtr;

level_ui::Frame uiFrame()
{
    auto image = std::make_shared<level_ui::Image>();
    image->width = image->height = 2;
    image->rgba.assign(16, 200);
    image->hash = level_ui::hashBytes(image->rgba.data(), image->rgba.size());
    level_ui::Frame frame;
    frame.deviceFrame = 1;
    frame.width = frame.height = 32;
    frame.sample = true; // for the readbacks
    for (int i = 0; i < 2; ++i)
    {
        level_ui::Draw draw;
        draw.role = level_ui::Role::Artwork;
        draw.clip[2] = draw.clip[3] = 32;
        draw.name = "ui\\test";
        draw.image = image;
        const float x = 2.f + 12.f * i;
        draw.vertices = {{x, 2.f, 0xff804020u, 0.f, 0.f}, {x + 10.f, 2.f, 0xff804020u, 1.f, 0.f},
            {x, 20.f, 0xff804020u, 0.f, 1.f}};
        frame.draws.push_back(draw);
    }
    return frame;
}

struct Warp
{
    ComPtr<ID3D12Device> device;
    ComPtr<ID3D12CommandQueue> queue;
    ComPtr<ID3D12CommandAllocator> allocator;
    ComPtr<ID3D12GraphicsCommandList> list;
    ComPtr<ID3D12Fence> fence;
    ComPtr<ID3D12Resource> target;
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
        desc.Width = desc.Height = 32;
        desc.DepthOrArraySize = desc.MipLevels = 1;
        desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        desc.SampleDesc.Count = 1;
        desc.Flags = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
        return SUCCEEDED(device->CreateCommandQueue(&queueDesc, IID_PPV_ARGS(&queue))) &&
            SUCCEEDED(device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&allocator))) &&
            SUCCEEDED(device->CreateCommandList(
                0, D3D12_COMMAND_LIST_TYPE_DIRECT, allocator.Get(), nullptr, IID_PPV_ARGS(&list))) &&
            SUCCEEDED(device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence))) &&
            SUCCEEDED(device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc,
                D3D12_RESOURCE_STATE_RENDER_TARGET, nullptr, IID_PPV_ARGS(&target)));
    }

    std::uint64_t digest = 0; // of the last draw

    // Draws `frame` onto a black target and returns the pixels; the list is left open again.
    std::vector<std::uint8_t> draw(
        r5::native::NativeUi& ui, const level_ui::Frame& frame, r5::native::FrameArena* arena, unsigned issued = 2)
    {
        level_ui::Result result;
        std::vector<std::uint8_t> before, after;
        CHECK(SUCCEEDED(ui.render(device.Get(), list.Get(), target.Get(), 0, frame, result, true, arena)));
        CHECK_EQ(result.issued, issued);
        digest = result.digest;
        CHECK(SUCCEEDED(list->Close()));
        ID3D12CommandList* const lists[] = {list.Get()};
        queue->ExecuteCommandLists(1, lists);
        CHECK(SUCCEEDED(queue->Signal(fence.Get(), ++value)));
        CHECK(SUCCEEDED(fence->SetEventOnCompletion(value, event)));
        WaitForSingleObject(event, INFINITE);
        CHECK(SUCCEEDED(ui.finishSample(0, 32, 32, before, after)));
        CHECK(SUCCEEDED(allocator->Reset()));
        CHECK(SUCCEEDED(list->Reset(allocator.Get(), nullptr)));
        return after;
    }
};
} // namespace

TEST(NativeUi, ArenaVerticesDrawTheSamePixels)
{
    Warp warp;
    CHECK(warp.init());
    if (!warp.target)
        return;
    r5::native::NativeUi ui;
    r5::native::FrameArena arena;
    CHECK(SUCCEEDED(arena.init(warp.device.Get(), 64 * 1024, 4)));

    level_ui::Frame frame = uiFrame();
    const auto own = warp.draw(ui, frame, &arena); // the switch off: the arena is not touched
    CHECK(SUCCEEDED(arena.begin(0)));
    frame.frameArena = true;
    const auto shared = warp.draw(ui, frame, &arena);
    CHECK_EQ(arena.usedBytes(), 6u * sizeof(level_ui::Vertex));
    CHECK(SUCCEEDED(arena.seal(1)));
    const auto closed = warp.draw(ui, frame, &arena); // a sealed arena takes nothing

    CHECK_EQ(own.size(), 32u * 32u * 4u);
    CHECK(own[(5 * 32 + 4) * 4] != 0); // something was drawn
    CHECK(shared == own);
    CHECK(closed == own);
}

// The largest legal line frame, 262,144 vertices or 5 MiB. The arena takes it on its open page, opens
// another page for it, or refuses it; each draws like a buffer of its own. An empty frame follows.
TEST(NativeUi, LargestFrameSurvivesAFullArena)
{
    Warp warp;
    CHECK(warp.init());
    if (!warp.target)
        return;
    level_ui::Frame frame;
    frame.deviceFrame = 1;
    frame.width = frame.height = 32;
    frame.sample = true;
    level_ui::Draw draw;
    draw.role = level_ui::Role::Reticle;
    draw.clip[2] = draw.clip[3] = 32;
    for (int i = 0; i < 262144 / 2; ++i)
    {
        const float y = 2.5f + i % 20;
        draw.vertices.push_back({2.f, y, 0xff804020u, 0.f, 0.f});
        draw.vertices.push_back({30.f, y, 0xff804020u, 0.f, 0.f});
    }
    frame.draws.push_back(std::move(draw));
    CHECK(level_ui::validate(frame));
    constexpr UINT64 kBytes = 262144u * sizeof(level_ui::Vertex);

    r5::native::NativeUi ui;
    const auto own = warp.draw(ui, frame, nullptr, 1);
    CHECK_EQ(own.size(), 32u * 32u * 4u);
    CHECK(own[(5 * 32 + 5) * 4] != 0); // something was drawn
    frame.frameArena = true;

    r5::native::FrameArena arena;
    CHECK(SUCCEEDED(arena.init(warp.device.Get(), 6 * 1024 * 1024, 4)));
    CHECK(SUCCEEDED(arena.begin(0)));
    r5::native::UploadSlice slice{};
    CHECK(SUCCEEDED(arena.upload(2 * 1024 * 1024, 16, slice))); // 4 MiB left: the frame needs page 2
    CHECK(warp.draw(ui, frame, &arena, 1) == own);
    CHECK_EQ(arena.pageCount(), 2u);
    CHECK_EQ(arena.usedBytes(), 2 * 1024 * 1024 + kBytes);

    // Fill every page the arena may have, until it refuses the frame's size.
    HRESULT hr = S_OK;
    for (int i = 0; i < 32 && SUCCEEDED(hr); ++i)
        hr = arena.upload(kBytes, 16, slice);
    CHECK_EQ(hr, E_OUTOFMEMORY);
    const UINT64 full = arena.usedBytes();
    CHECK(warp.draw(ui, frame, &arena, 1) == own); // a buffer of its own
    CHECK_EQ(arena.usedBytes(), full);

    level_ui::Frame empty = frame;
    empty.draws.clear();
    const auto black = warp.draw(ui, empty, &arena, 0);
    CHECK_EQ(arena.usedBytes(), full);
    CHECK_EQ(black[(5 * 32 + 5) * 4], 0);
    CHECK(SUCCEEDED(arena.seal(1)));
}

// Without a digest the draws and their count are the same, and the digest is 0.
TEST(NativeUi, NoDigestOnlyDropsTheDigest)
{
    Warp warp;
    CHECK(warp.init());
    if (!warp.target)
        return;
    r5::native::NativeUi ui;
    level_ui::Frame frame = uiFrame();
    const auto with = warp.draw(ui, frame, nullptr);
    CHECK_EQ(warp.digest, level_ui::digest(frame));
    frame.noDigest = true;
    CHECK(warp.draw(ui, frame, nullptr) == with);
    CHECK_EQ(warp.digest, 0u);
}
#endif
