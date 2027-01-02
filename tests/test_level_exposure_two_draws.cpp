// The native exposure reduction in one draw (PSMain) and in two (PSBlock, PSCells), run on WARP
// over the same scene. Author: claude-sonnet-5-6
#include "side.h"
#if R5T_DX12
#include "mini_test.h"

#include "../ogsr_engine/Include/level_exposure.h"
#include "../ogsr_engine/Include/level_exposure_shader.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <d3d11.h>
#include <d3dcompiler.h>
#include <wrl/client.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "d3dcompiler.lib")

namespace
{
using Microsoft::WRL::ComPtr;

struct Reduction
{
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    ComPtr<ID3D11VertexShader> vs;
    ComPtr<ID3D11PixelShader> one, block, cells;
    ComPtr<ID3D11RasterizerState> raster;

    ComPtr<ID3DBlob> compile(const char* entry, const char* target) const
    {
        ComPtr<ID3DBlob> code, errors;
        D3DCompile(level_exposure_shader::source, sizeof(level_exposure_shader::source) - 1, entry, nullptr,
            nullptr, entry, target, D3DCOMPILE_ENABLE_STRICTNESS | D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &code,
            &errors);
        if (!code && errors)
            std::printf("    %s\n", static_cast<const char*>(errors->GetBufferPointer()));
        return code;
    }

    bool create()
    {
        if (FAILED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION,
                &device, nullptr, &context)))
            return false;
        // No culling, as in the D3D12 pipelines: the full-screen triangle winds the other way.
        D3D11_RASTERIZER_DESC cull{};
        cull.FillMode = D3D11_FILL_SOLID;
        cull.CullMode = D3D11_CULL_NONE;
        cull.DepthClipEnable = TRUE;
        if (FAILED(device->CreateRasterizerState(&cull, &raster)))
            return false;
        const auto vertex = compile("VSMain", "vs_5_0");
        if (!vertex || FAILED(device->CreateVertexShader(vertex->GetBufferPointer(), vertex->GetBufferSize(),
                nullptr, &vs)))
            return false;
        const auto pixel = [&](const char* entry, ComPtr<ID3D11PixelShader>& out) {
            const auto code = compile(entry, "ps_5_0");
            return code && SUCCEEDED(device->CreatePixelShader(code->GetBufferPointer(), code->GetBufferSize(),
                nullptr, &out));
        };
        return pixel("PSMain", one) && pixel("PSBlock", block) && pixel("PSCells", cells);
    }

    ComPtr<ID3D11Texture2D> texture(UINT width, UINT height, DXGI_FORMAT format, UINT bind,
        const void* texels = nullptr, UINT pitch = 0) const
    {
        D3D11_TEXTURE2D_DESC desc{};
        desc.Width = width;
        desc.Height = height;
        desc.MipLevels = desc.ArraySize = 1;
        desc.Format = format;
        desc.SampleDesc.Count = 1;
        desc.BindFlags = bind;
        D3D11_SUBRESOURCE_DATA data{texels, pitch, 0};
        ComPtr<ID3D11Texture2D> result;
        device->CreateTexture2D(&desc, texels ? &data : nullptr, &result);
        return result;
    }

    void draw(ID3D11PixelShader* shader, ID3D11Texture2D* source, ID3D11Texture2D* target, UINT edge) const
    {
        ComPtr<ID3D11ShaderResourceView> view;
        ComPtr<ID3D11RenderTargetView> output;
        device->CreateShaderResourceView(source, nullptr, &view);
        device->CreateRenderTargetView(target, nullptr, &output);
        context->ClearState();
        const D3D11_VIEWPORT viewport{0.f, 0.f, float(edge), float(edge), 0.f, 1.f};
        context->RSSetState(raster.Get());
        context->RSSetViewports(1, &viewport);
        context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        context->VSSetShader(vs.Get(), nullptr, 0);
        context->PSSetShader(shader, nullptr, 0);
        context->PSSetShaderResources(0, 1, view.GetAddressOf());
        context->OMSetRenderTargets(1, output.GetAddressOf(), nullptr);
        context->PSSetConstantBuffers(0, 1, constants.GetAddressOf());
        context->Draw(3, 0);
    }

    // Red of a 64x64 RGBA32F image.
    std::vector<float> read(ID3D11Texture2D* source) const
    {
        D3D11_TEXTURE2D_DESC desc{};
        source->GetDesc(&desc);
        desc.BindFlags = 0;
        desc.Usage = D3D11_USAGE_STAGING;
        desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        ComPtr<ID3D11Texture2D> staging;
        std::vector<float> result;
        D3D11_MAPPED_SUBRESOURCE mapped{};
        if (FAILED(device->CreateTexture2D(&desc, nullptr, &staging)))
            return result;
        context->CopyResource(staging.Get(), source);
        if (FAILED(context->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &mapped)))
            return result;
        for (UINT y = 0; y < desc.Height; ++y)
        {
            const auto* row = reinterpret_cast<const float*>(static_cast<const char*>(mapped.pData) +
                y * mapped.RowPitch);
            for (UINT x = 0; x < desc.Width; ++x)
                result.push_back(row[4 * x]);
        }
        context->Unmap(staging.Get(), 0);
        return result;
    }

    ComPtr<ID3D11Buffer> constants;
};

TEST(LevelExposureGpu, TwoDrawsGiveTheOneDrawGrid)
{
    Reduction gpu;
    if (!gpu.create())
    {
        std::printf("    WARP or a shader is not available: the reductions were NOT compared\n");
        CHECK(false);
        return;
    }
    constexpr UINT edge = level_exposure::kGrid * level_exposure::kBlocks;
    struct Size { UINT width, height; };
    // A usual size, one whose cells differ in width, and one narrower than the grid.
    for (const Size size : {Size{1280, 720}, Size{333, 197}, Size{40, 25}})
    {
        std::vector<float> scene(std::size_t(size.width) * size.height * 4);
        std::uint32_t state = 12345;
        for (std::size_t i = 0; i < scene.size(); ++i)
        {
            state = state * 1664525u + 1013904223u;
            const float unit = float(state >> 8) / float(1u << 24);
            // Mostly dark, some very bright, a few negative texels.
            scene[i] = unit < 0.02f ? -unit : unit * unit * unit * unit * 40.f;
        }
        struct Constants
        {
            std::uint32_t width, height;
            float prevScale;
            float pad[5];
        } values{size.width, size.height, 0.8f, {}};
        D3D11_BUFFER_DESC buffer{};
        buffer.ByteWidth = sizeof(values);
        buffer.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        const D3D11_SUBRESOURCE_DATA data{&values, 0, 0};
        gpu.constants.Reset();
        CHECK(SUCCEEDED(gpu.device->CreateBuffer(&buffer, &data, &gpu.constants)));

        const auto source = gpu.texture(size.width, size.height, DXGI_FORMAT_R32G32B32A32_FLOAT,
            D3D11_BIND_SHADER_RESOURCE, scene.data(), size.width * 16);
        const auto blocks = gpu.texture(edge, edge, DXGI_FORMAT_R32G32_FLOAT,
            D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET);
        const auto direct = gpu.texture(level_exposure::kGrid, level_exposure::kGrid,
            DXGI_FORMAT_R32G32B32A32_FLOAT, D3D11_BIND_RENDER_TARGET);
        const auto folded = gpu.texture(level_exposure::kGrid, level_exposure::kGrid,
            DXGI_FORMAT_R32G32B32A32_FLOAT, D3D11_BIND_RENDER_TARGET);
        CHECK(source && blocks && direct && folded);
        if (!source || !blocks || !direct || !folded)
            return;
        gpu.draw(gpu.one.Get(), source.Get(), direct.Get(), level_exposure::kGrid);
        gpu.draw(gpu.block.Get(), source.Get(), blocks.Get(), edge);
        gpu.draw(gpu.cells.Get(), blocks.Get(), folded.Get(), level_exposure::kGrid);

        const auto a = gpu.read(direct.Get()), b = gpu.read(folded.Get());
        CHECK(a.size() == 64 * 64 && b.size() == a.size());
        if (a.size() != b.size())
            return;
        double worst = 0, brightest = 0;
        for (std::size_t i = 0; i < a.size(); ++i)
        {
            brightest = std::max(brightest, double(a[i]));
            worst = std::max(worst, std::fabs(double(a[i]) - double(b[i])) / std::max(1e-6, double(a[i])));
        }
        CHECK(brightest > 0.1);
        CHECK(worst < 1e-5);
        // The value an exposure fold takes from the grid (P1's comparison of the fold values).
        const float foldOne = level_exposure::arithmeticMean(a.data(), a.size());
        const float foldTwo = level_exposure::arithmeticMean(b.data(), b.size());
        CHECK(std::fabs(double(foldOne) - double(foldTwo)) < 1e-5 * std::max(1e-6, double(foldOne)));
        std::printf("    %ux%u on WARP: largest relative difference %.2e\n", size.width, size.height, worst);
    }
}
} // namespace
#endif
