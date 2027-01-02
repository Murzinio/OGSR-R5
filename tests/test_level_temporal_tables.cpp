// The temporal passes of one command list, in the engine's order, over several frames with history: the
// colour hub and the history of resolve_copy (the resolve reads the Scene plane, the hub is filled only
// by PSCopy) equal those of the path that draws the Scene into the hub first. With one SRV table for
// the resolve and the stored hub image, as the engine had, resolve_copy gives a black picture.
// WARP, D3D12. A GPU reads a volatile descriptor when the list runs, so a draw sees the last value
// written into its slot while the list was recorded. WARP took the value as recorded (a first form of
// this test stayed lit with one table), so each frame writes all its descriptors, in the engine's
// order, before it records a draw. Author: claude-sonnet-5-6
#include "side.h"
#if R5T_DX12
#include "mini_test.h"

#include "../ogsr_engine/Include/level_r4_aces_shader.h"
#include "../ogsr_engine/Include/level_temporal_shader.h"
#include "../ogsr_engine/Include/level_temporal_tables.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <d3d12.h>
#include <d3dcompiler.h>
#include <dxgi1_4.h>
#include <wrl/client.h>

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <utility>
#include <vector>

#pragma comment(lib, "d3d12.lib")
#pragma comment(lib, "d3dcompiler.lib")
#pragma comment(lib, "dxgi.lib")

extern std::string g_repoRoot;

namespace
{
using Microsoft::WRL::ComPtr;
using level_temporal_tables::Pass;

constexpr UINT kWidth = 32, kHeight = 16, kPixels = kWidth * kHeight; // an FP16 row is 256 bytes
constexpr UINT kBytes = kPixels * 8, kSlots = 3, kFrames = 5;
constexpr auto kRt = D3D12_RESOURCE_STATE_RENDER_TARGET;
constexpr auto kSrv = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;

// The half of a value in [0, 1] that is a multiple of 1/1024.
std::uint16_t half(float v)
{
    std::uint32_t bits = 0;
    std::memcpy(&bits, &v, sizeof(bits));
    return v == 0.f ? 0 : static_cast<std::uint16_t>((bits - (112u << 23)) >> 13);
}

struct Frames
{
    // The colour hub after each frame, then the last history.
    std::vector<std::vector<std::uint16_t>> hub;
    std::vector<std::uint16_t> history;
};

struct Gpu
{
    ComPtr<ID3D12Device> device;
    ComPtr<ID3D12CommandQueue> queue;
    ComPtr<ID3D12CommandAllocator> allocator;
    ComPtr<ID3D12GraphicsCommandList> list;
    ComPtr<ID3D12Fence> fence;
    ComPtr<ID3D12RootSignature> root;
    ComPtr<ID3D12PipelineState> tap, resolve, resolveFetch, copy, hubImage;
    UINT64 fenceValue = 0;

    static ComPtr<ID3DBlob> compile(const char* entry, const char* target, const D3D_SHADER_MACRO* defines)
    {
        const std::string text = "#define R5_TAA_DISPLAY\n" + std::string(level_r4_aces_shader::source) +
            level_temporal_shader::source;
        ComPtr<ID3DBlob> code, errors;
        D3DCompile(text.data(), text.size(), entry, defines, nullptr, entry, target,
            D3DCOMPILE_ENABLE_STRICTNESS | D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &code, &errors);
        if (!code && errors)
            std::printf("    %s\n", static_cast<const char*>(errors->GetBufferPointer()));
        return code;
    }

    // The engine's temporal root signature and the pipelines of its default fixes (stored taps).
    bool create()
    {
        ComPtr<IDXGIFactory4> factory;
        ComPtr<IDXGIAdapter> warp;
        if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&factory))) ||
            FAILED(factory->EnumWarpAdapter(IID_PPV_ARGS(&warp))) ||
            FAILED(D3D12CreateDevice(warp.Get(), D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&device))))
            return false;
        D3D12_COMMAND_QUEUE_DESC queueDesc{};
        if (FAILED(device->CreateCommandQueue(&queueDesc, IID_PPV_ARGS(&queue))) ||
            FAILED(device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&allocator))) ||
            FAILED(device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, allocator.Get(), nullptr,
                IID_PPV_ARGS(&list))) ||
            FAILED(list->Close()) ||
            FAILED(device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence))))
            return false;

        D3D12_DESCRIPTOR_RANGE range{D3D12_DESCRIPTOR_RANGE_TYPE_SRV, level_temporal_tables::kSrvs, 0, 0, 0};
        D3D12_ROOT_PARAMETER params[2]{};
        params[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
        params[0].Constants.Num32BitValues = 16;
        params[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
        params[1].DescriptorTable = {1, &range};
        D3D12_STATIC_SAMPLER_DESC samplers[2]{};
        for (UINT i = 0; i < 2; ++i)
        {
            samplers[i].Filter = i ? D3D12_FILTER_MIN_MAG_LINEAR_MIP_POINT : D3D12_FILTER_MIN_MAG_MIP_POINT;
            samplers[i].AddressU = samplers[i].AddressV = samplers[i].AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
            samplers[i].MaxLOD = D3D12_FLOAT32_MAX;
            samplers[i].ShaderRegister = i;
        }
        const D3D12_ROOT_SIGNATURE_DESC rootDesc{2, params, 2, samplers, D3D12_ROOT_SIGNATURE_FLAG_NONE};
        ComPtr<ID3DBlob> blob, errors;
        if (FAILED(D3D12SerializeRootSignature(&rootDesc, D3D_ROOT_SIGNATURE_VERSION_1, &blob, &errors)) ||
            FAILED(device->CreateRootSignature(0, blob->GetBufferPointer(), blob->GetBufferSize(),
                IID_PPV_ARGS(&root))))
            return false;

        const auto vs = compile("VSMain", "vs_5_0", nullptr);
        if (!vs)
            return false;
        const auto pipeline = [&](const char* entry, const D3D_SHADER_MACRO* defines,
            std::initializer_list<DXGI_FORMAT> targets, ComPtr<ID3D12PipelineState>& out) {
            const auto ps = compile(entry, "ps_5_0", defines);
            if (!ps)
                return false;
            D3D12_GRAPHICS_PIPELINE_STATE_DESC desc{};
            desc.pRootSignature = root.Get();
            desc.VS = {vs->GetBufferPointer(), vs->GetBufferSize()};
            desc.PS = {ps->GetBufferPointer(), ps->GetBufferSize()};
            for (auto& target : desc.BlendState.RenderTarget)
                target.RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
            desc.SampleMask = UINT_MAX;
            desc.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
            desc.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
            desc.RasterizerState.DepthClipEnable = TRUE;
            desc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
            for (const DXGI_FORMAT format : targets)
                desc.RTVFormats[desc.NumRenderTargets++] = format;
            desc.SampleDesc.Count = 1;
            return SUCCEEDED(device->CreateGraphicsPipelineState(&desc, IID_PPV_ARGS(&out)));
        };
        constexpr auto fp16 = DXGI_FORMAT_R16G16B16A16_FLOAT;
        const D3D_SHADER_MACRO stored[]{{"R5_TAA_STORED", "1"}, {nullptr, nullptr}};
        const D3D_SHADER_MACRO fetch[]{{"R5_TAA_FETCH", "1"}, {"R5_TAA_STORED", "1"}, {nullptr, nullptr}};
        return pipeline("PSDisplayTap", nullptr, {fp16}, tap) &&
            pipeline("PSMain", stored, {fp16, DXGI_FORMAT_R8_UINT, DXGI_FORMAT_R16_FLOAT}, resolve) &&
            pipeline("PSMain", fetch, {fp16, DXGI_FORMAT_R16_FLOAT}, resolveFetch) &&
            pipeline("PSCopy", nullptr, {fp16}, copy) && pipeline("PSDisplayHub", nullptr, {fp16}, hubImage);
    }

    ComPtr<ID3D12Resource> resource(const D3D12_RESOURCE_DESC& desc, D3D12_HEAP_TYPE type,
        D3D12_RESOURCE_STATES state) const
    {
        const D3D12_HEAP_PROPERTIES heap{type};
        ComPtr<ID3D12Resource> out;
        device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc, state, nullptr, IID_PPV_ARGS(&out));
        return out;
    }

    ComPtr<ID3D12Resource> texture(DXGI_FORMAT format, bool target, D3D12_RESOURCE_STATES state) const
    {
        D3D12_RESOURCE_DESC desc{D3D12_RESOURCE_DIMENSION_TEXTURE2D, 0, kWidth, kHeight, 1, 1, format, {1, 0}};
        if (target)
            desc.Flags = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
        return resource(desc, D3D12_HEAP_TYPE_DEFAULT, state);
    }

    ComPtr<ID3D12Resource> buffer(D3D12_HEAP_TYPE type, D3D12_RESOURCE_STATES state) const
    {
        const D3D12_RESOURCE_DESC desc{D3D12_RESOURCE_DIMENSION_BUFFER, 0, kBytes, 1, 1, 1, DXGI_FORMAT_UNKNOWN,
            {1, 0}, D3D12_TEXTURE_LAYOUT_ROW_MAJOR};
        return resource(desc, type, state);
    }

    void barrier(ID3D12Resource* target, D3D12_RESOURCE_STATES before, D3D12_RESOURCE_STATES after) const
    {
        D3D12_RESOURCE_BARRIER b{};
        b.Transition = {target, D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES, before, after};
        list->ResourceBarrier(1, &b);
    }

    // Copies between an FP16 texture and a buffer.
    void move(ID3D12Resource* textureSide, ID3D12Resource* bufferSide, bool toBuffer) const
    {
        D3D12_TEXTURE_COPY_LOCATION image{textureSide, D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX};
        D3D12_TEXTURE_COPY_LOCATION bytes{bufferSide, D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT};
        bytes.PlacedFootprint.Footprint = {DXGI_FORMAT_R16G16B16A16_FLOAT, kWidth, kHeight, 1, kWidth * 8};
        list->CopyTextureRegion(toBuffer ? &bytes : &image, 0, 0, 0, toBuffer ? &image : &bytes, nullptr);
    }

    bool execute()
    {
        if (FAILED(list->Close()))
            return false;
        ID3D12CommandList* lists[]{list.Get()};
        queue->ExecuteCommandLists(1, lists);
        if (FAILED(queue->Signal(fence.Get(), ++fenceValue)) ||
            FAILED(fence->SetEventOnCompletion(fenceValue, nullptr)))
            return false;
        return SUCCEEDED(device->GetDeviceRemovedReason());
    }

    std::vector<std::uint16_t> read(ID3D12Resource* readback) const
    {
        std::vector<std::uint16_t> out(kPixels * 4);
        void* mapped = nullptr;
        if (FAILED(readback->Map(0, nullptr, &mapped)))
            return {};
        std::memcpy(out.data(), mapped, kBytes);
        readback->Unmap(0, nullptr);
        return out;
    }

    // fromScene: resolve_copy. fetch: temporal_fetch. hubPass: the table the stored hub image writes.
    bool run(bool fromScene, bool fetch, Pass hubPass, Frames& out)
    {
        constexpr auto fp16 = DXGI_FORMAT_R16G16B16A16_FLOAT;
        constexpr auto r16 = DXGI_FORMAT_R16_FLOAT;
        constexpr auto r8 = DXGI_FORMAT_R8_UINT;
        const auto hub = texture(fp16, true, kRt);
        const auto store = texture(fp16, true, kSrv);
        const auto velocity = texture(DXGI_FORMAT_R16G16_FLOAT, false, kSrv); // zero: a still camera
        const auto id = texture(DXGI_FORMAT_R32_UINT, false, kSrv);
        const auto depth = texture(DXGI_FORMAT_R32_FLOAT, false, kSrv);
        ComPtr<ID3D12Resource> history[2], motion[2], hud[2];
        for (int i = 0; i < 2; ++i)
        {
            history[i] = texture(fp16, true, kRt);
            motion[i] = texture(r16, true, kRt);
            hud[i] = texture(r8, true, kRt);
        }

        D3D12_DESCRIPTOR_HEAP_DESC heapDesc{D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV,
            level_temporal_tables::size(kSlots), D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE};
        ComPtr<ID3D12DescriptorHeap> srvs, rtvs;
        if (FAILED(device->CreateDescriptorHeap(&heapDesc, IID_PPV_ARGS(&srvs))))
            return false;
        heapDesc = {D3D12_DESCRIPTOR_HEAP_TYPE_RTV, 8};
        if (FAILED(device->CreateDescriptorHeap(&heapDesc, IID_PPV_ARGS(&rtvs))))
            return false;
        const UINT srvStep = device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
        const UINT rtvStep = device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
        const auto srvAt = [&](UINT index) {
            auto handle = srvs->GetCPUDescriptorHandleForHeapStart();
            handle.ptr += static_cast<SIZE_T>(index) * srvStep;
            return handle;
        };
        const auto view = [&](ID3D12Resource* source, DXGI_FORMAT format, UINT index) {
            D3D12_SHADER_RESOURCE_VIEW_DESC desc{};
            desc.Format = format;
            desc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
            desc.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
            desc.Texture2D.MipLevels = 1;
            device->CreateShaderResourceView(source, &desc, srvAt(index));
        };
        for (UINT i = 0; i < level_temporal_tables::size(kSlots); ++i)
            view(nullptr, fp16, i);
        const auto rtvAt = [&](UINT index) {
            auto handle = rtvs->GetCPUDescriptorHandleForHeapStart();
            handle.ptr += static_cast<SIZE_T>(index) * rtvStep;
            return handle;
        };
        // 0 hub, 1 stored image, 2-3 history, 4-5 motion magnitude, 6-7 HUD mask.
        ID3D12Resource* const targets[]{hub.Get(), store.Get(), history[0].Get(), history[1].Get(),
            motion[0].Get(), motion[1].Get(), hud[0].Get(), hud[1].Get()};
        for (UINT i = 0; i < 8; ++i)
            device->CreateRenderTargetView(targets[i], nullptr, rtvAt(i));

        // The Scene of each frame (alpha 0.25) and what the deferred draw puts in the hub (alpha 1).
        ComPtr<ID3D12Resource> scene[kFrames], drawn[kFrames], uploads[kFrames * 2];
        for (UINT f = 0; f < kFrames; ++f)
        {
            scene[f] = texture(fp16, false, D3D12_RESOURCE_STATE_COPY_DEST);
            drawn[f] = texture(fp16, false, D3D12_RESOURCE_STATE_COPY_DEST);
            for (UINT alpha = 0; alpha < 2; ++alpha)
            {
                auto& upload = uploads[f * 2 + alpha];
                upload = buffer(D3D12_HEAP_TYPE_UPLOAD, D3D12_RESOURCE_STATE_GENERIC_READ);
                std::uint16_t* texels = nullptr;
                if (!upload || FAILED(upload->Map(0, nullptr, reinterpret_cast<void**>(&texels))))
                    return false;
                for (UINT p = 0; p < kPixels; ++p)
                {
                    for (UINT c = 0; c < 3; ++c)
                        texels[p * 4 + c] = half(float(64 + (p * (37 + c * 11) + f * 149) % 700) / 1024.f);
                    texels[p * 4 + 3] = half(alpha ? 1.f : 0.25f);
                }
                upload->Unmap(0, nullptr);
            }
        }
        const auto readHub = buffer(D3D12_HEAP_TYPE_READBACK, D3D12_RESOURCE_STATE_COPY_DEST);
        const auto readHistory = buffer(D3D12_HEAP_TYPE_READBACK, D3D12_RESOURCE_STATE_COPY_DEST);

        struct Constants
        {
            float historyWeight;
            std::uint32_t historyValid, width, height;
            float jitter[2];
            std::uint32_t depthValid;
            float cas, exposureScale;
            std::uint32_t mainAces;
            float gradeExposure, gradeSaturation, gradeColor[3];
            std::uint32_t opaqueCurrent;
        };
        static_assert(sizeof(Constants) == 64);

        for (UINT f = 0; f < kFrames; ++f)
        {
            const bool useHistory = f != 0;
            const bool sceneNow = fromScene && useHistory; // as temporalReadsScene
            const UINT slot = f % kSlots, cur = f % 2, prev = cur ^ 1u;
            if (FAILED(allocator->Reset()) || FAILED(list->Reset(allocator.Get(), nullptr)))
                return false;
            if (f == 0)
            {
                constexpr float zero[4]{};
                for (UINT i = 1; i < 8; ++i)
                {
                    if (i == 1)
                        barrier(store.Get(), kSrv, kRt);
                    list->ClearRenderTargetView(rtvAt(i), zero, 0, nullptr);
                    if (i == 1)
                        barrier(store.Get(), kRt, kSrv);
                }
                for (UINT i = 0; i < kFrames; ++i)
                    for (UINT alpha = 0; alpha < 2; ++alpha)
                    {
                        ID3D12Resource* const image = (alpha ? drawn[i] : scene[i]).Get();
                        move(image, uploads[i * 2 + alpha].Get(), false);
                        barrier(image, D3D12_RESOURCE_STATE_COPY_DEST,
                            alpha ? D3D12_RESOURCE_STATE_COPY_SOURCE : kSrv);
                    }
            }
            // recordView: the hub is cleared, then the deferred display draws the Scene into it.
            constexpr float zero[4]{};
            list->ClearRenderTargetView(rtvAt(0), zero, 0, nullptr);
            if (!sceneNow)
            {
                barrier(hub.Get(), kRt, D3D12_RESOURCE_STATE_COPY_DEST);
                list->CopyResource(hub.Get(), drawn[f].Get());
                barrier(hub.Get(), D3D12_RESOURCE_STATE_COPY_DEST, kRt);
            }

            const D3D12_VIEWPORT viewport{0.f, 0.f, float(kWidth), float(kHeight), 0.f, 1.f};
            const D3D12_RECT scissor{0, 0, LONG(kWidth), LONG(kHeight)};
            list->RSSetViewports(1, &viewport);
            list->RSSetScissorRects(1, &scissor);
            list->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
            ID3D12DescriptorHeap* heaps[]{srvs.Get()};
            list->SetDescriptorHeaps(1, heaps);
            list->SetGraphicsRootSignature(root.Get());
            const auto bind = [&](UINT first) {
                auto table = srvs->GetGPUDescriptorHandleForHeapStart();
                table.ptr += static_cast<UINT64>(first) * srvStep;
                list->SetGraphicsRootDescriptorTable(1, table);
            };
            const auto draw = [&](ID3D12PipelineState* pso, std::initializer_list<UINT> into) {
                D3D12_CPU_DESCRIPTOR_HANDLE handles[3]{};
                UINT count = 0;
                for (const UINT index : into)
                    handles[count++] = rtvAt(index);
                list->OMSetRenderTargets(count, handles, FALSE, nullptr);
                list->SetPipelineState(pso);
                list->DrawInstanced(3, 1, 0, 0);
            };
            const auto drawStore = [&](ID3D12PipelineState* pso) {
                barrier(store.Get(), kSrv, kRt);
                draw(pso, {1});
                barrier(store.Get(), kRt, kSrv);
            };

            // recordTemporal.
            Constants constants{0.925f, useHistory ? 1u : 0u, kWidth, kHeight, {}, 1u, 0.f, 1.f, 1u, 1.f, 1.2f,
                {0.5f, 0.5f, 0.5f}, sceneNow || fetch ? 1u : 0u};
            list->SetGraphicsRoot32BitConstants(0, 16, &constants, 0);
            ID3D12Resource* const current = sceneNow ? scene[f].Get() : hub.Get();
            const UINT resolveSrvs = level_temporal_tables::first(Pass::resolve, slot, kSlots);
            view(current, fp16, resolveSrvs + 0);
            view(history[prev].Get(), fp16, resolveSrvs + 1);
            view(velocity.Get(), DXGI_FORMAT_R16G16_FLOAT, resolveSrvs + 2);
            view(id.Get(), DXGI_FORMAT_R32_UINT, resolveSrvs + 3);
            view(fetch ? nullptr : hud[prev].Get(), r8, resolveSrvs + 4);
            view(history[cur].Get(), fp16, resolveSrvs + 5);
            view(depth.Get(), DXGI_FORMAT_R32_FLOAT, resolveSrvs + 6);
            view(motion[prev].Get(), r16, resolveSrvs + 7);
            view(store.Get(), fp16, resolveSrvs + 8);
            // recordDisplayHub writes its t0 later in the same recording: the GPU sees that before any draw.
            const UINT hubSrvs = level_temporal_tables::first(hubPass, slot, kSlots);
            view(hub.Get(), fp16, hubSrvs);
            if (!sceneNow)
                barrier(hub.Get(), kRt, kSrv);
            ID3D12Resource* const previous[]{history[prev].Get(), motion[prev].Get(), hud[prev].Get()};
            for (ID3D12Resource* image : previous)
                barrier(image, kRt, kSrv);
            bind(resolveSrvs);
            drawStore(tap.Get());
            if (fetch)
                draw(resolveFetch.Get(), {2 + cur, 4 + cur});
            else
                draw(resolve.Get(), {2 + cur, 6 + cur, 4 + cur});
            if (!sceneNow)
                barrier(hub.Get(), kSrv, kRt);
            for (ID3D12Resource* image : previous)
                barrier(image, kSrv, kRt);
            barrier(history[cur].Get(), kRt, kSrv);
            if (useHistory)
                draw(copy.Get(), {0});

            // recordDisplayHub.
            barrier(hub.Get(), kRt, kSrv);
            bind(hubSrvs);
            drawStore(hubImage.Get());
            barrier(hub.Get(), kSrv, D3D12_RESOURCE_STATE_COPY_SOURCE);

            move(hub.Get(), readHub.Get(), true);
            barrier(hub.Get(), D3D12_RESOURCE_STATE_COPY_SOURCE, kRt);
            barrier(history[cur].Get(), kSrv, D3D12_RESOURCE_STATE_COPY_SOURCE);
            move(history[cur].Get(), readHistory.Get(), true);
            barrier(history[cur].Get(), D3D12_RESOURCE_STATE_COPY_SOURCE, kRt);
            if (!execute())
                return false;
            out.hub.push_back(read(readHub.Get()));
        }
        out.history = read(readHistory.Get());
        return true;
    }
};

// The mean red value of an image of non-negative FP16 texels.
float mean(const std::vector<std::uint16_t>& image)
{
    float sum = 0.f;
    for (std::size_t i = 0; i < image.size(); i += 4)
    {
        const int exponent = image[i] >> 10, mantissa = image[i] & 1023;
        sum += exponent ? std::ldexp(float(1024 + mantissa), exponent - 25) : std::ldexp(float(mantissa), -24);
    }
    return sum / float(kPixels);
}

TEST(LevelTemporalTablesGpu, TheResolveThatReadsTheSceneGivesTheOldPicture)
{
    Gpu gpu;
    if (!gpu.create())
    {
        std::printf("    WARP or a shader is not available: the passes were NOT run\n");
        CHECK(false);
        return;
    }
    for (const bool fetch : {true, false})
    {
        Frames old, fromScene, shared, sharedOld;
        CHECK(gpu.run(false, fetch, Pass::hub, old));
        CHECK(gpu.run(true, fetch, Pass::hub, fromScene));
        CHECK(gpu.run(true, fetch, Pass::resolve, shared));
        CHECK(gpu.run(false, fetch, Pass::resolve, sharedOld));
        CHECK(old.hub.size() == kFrames && fromScene.hub.size() == kFrames && shared.hub.size() == kFrames);
        if (old.hub.size() != kFrames || fromScene.hub.size() != kFrames || shared.hub.size() != kFrames)
            return;
        for (UINT f = 0; f < kFrames; ++f)
        {
            CHECK(mean(old.hub[f]) > 0.1f);
            CHECK(fromScene.hub[f] == old.hub[f]);
            // One table: from the first frame that reads the Scene, the resolve reads the black hub.
            if (f == 0)
                CHECK(shared.hub[f] == old.hub[f]);
            else
                CHECK(mean(shared.hub[f]) < 0.05f * mean(old.hub[f]));
        }
        std::printf("    fetch %d last frame: hub mean %.4f, reading the Scene %.4f, with one table %.6f\n",
            fetch ? 1 : 0, mean(old.hub.back()), mean(fromScene.hub.back()), mean(shared.hub.back()));
        CHECK(fromScene.history == old.history && mean(old.history) > 0.1f);
        // The shared table did no harm while the resolve's current image was the hub itself.
        CHECK(sharedOld.hub == old.hub);
    }
}

// The engine's stored hub image must not write the resolve's table.
TEST(LevelTemporalTables, TheStoredHubImageHasItsOwnTable)
{
    static_assert(level_temporal_tables::first(Pass::resolve, 2, 3) + level_temporal_tables::kSrvs <=
        level_temporal_tables::first(Pass::hub, 0, 3));
    static_assert(level_temporal_tables::size(3) == 6 * level_temporal_tables::kSrvs);
    std::ifstream in(g_repoRoot + "/ogsr_engine/Layers/xrRenderDX10/r5_native_live.h", std::ios::binary);
    const std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    const std::size_t from = text.find("HRESULT recordDisplayHub(");
    const std::size_t to = text.find("HRESULT recordTemporal(");
    CHECK(from != std::string::npos && to != std::string::npos && from < to);
    if (from == std::string::npos || to == std::string::npos || from >= to)
        return;
    const std::string body = text.substr(from, to - from);
    CHECK(body.find("Pass::hub") != std::string::npos);
    CHECK(body.find("Pass::resolve") == std::string::npos && body.find("kTemporalSrvsPerSlot") == std::string::npos);
}
} // namespace
#endif
