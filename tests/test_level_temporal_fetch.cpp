// The display resolve with fewer reads (R5_TAA_FETCH, fix temporal_fetch) beside the resolve it
// replaces, run on WARP over the same inputs. Author: claude-sonnet-5-6
#include "side.h"
#if R5T_DX12
#include "mini_test.h"

#include "../ogsr_engine/Include/level_r4_aces_shader.h"
#include "../ogsr_engine/Include/level_temporal_shader.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <d3d11.h>
#include <d3dcompiler.h>
#include <DirectXPackedVector.h>
#include <wrl/client.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <random>
#include <string>
#include <utility>
#include <vector>

#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "d3dcompiler.lib")

namespace
{
using Microsoft::WRL::ComPtr;

// Not square, so a swapped width and height shows.
constexpr UINT kWidth = 96, kHeight = 64, kPixels = kWidth * kHeight;

// The slots of the temporal table: current, history, velocity, id, HUD history, resolved, depth,
// previous motion magnitude, stored display image.
struct Scene
{
    std::vector<float> current = std::vector<float>(kPixels * 4);
    std::vector<float> history = std::vector<float>(kPixels * 4);
    std::vector<float> velocity = std::vector<float>(kPixels * 2);
    std::vector<std::uint32_t> id = std::vector<std::uint32_t>(kPixels);
    std::vector<float> depth = std::vector<float>(kPixels);
    std::vector<float> motion = std::vector<float>(kPixels);
    float jitter[2]{};
};

enum class Motion { still, wholePixels, anywhere };

Scene scene(Motion motion, unsigned seed)
{
    std::mt19937 rng(seed);
    std::uniform_real_distribution<float> unit(0.f, 1.f);
    std::uniform_int_distribution<int> step(-3, 3), surface(0, 7), depthStep(0, 3);
    Scene s;
    for (UINT i = 0; i < kPixels; ++i)
    {
        for (int c = 0; c < 3; ++c)
        {
            s.current[i * 4 + c] = unit(rng) * unit(rng) * 4.f;
            s.history[i * 4 + c] = unit(rng);
        }
        s.current[i * 4 + 3] = 1.f;
        // Four depths, so that neighbours tie often: the gathers must break ties as the loads do.
        const int d = depthStep(rng);
        s.depth[i] = d == 3 ? 1.f : 0.25f * float(d + 1);
        s.id[i] = surface(rng) == 0 ? 0u : (surface(rng) == 0 ? 0xE0000001u : 7u);
        s.motion[i] = surface(rng) < 6 ? 0.f : unit(rng) * 0.2f;
        if (motion == Motion::wholePixels)
        {
            // Every neighbour moves by its own whole number of pixels: a wrong depth choice shows.
            s.velocity[i * 2] = 2.f * float(step(rng)) / float(kWidth);
            s.velocity[i * 2 + 1] = 2.f * float(step(rng)) / float(kHeight);
        }
        else if (motion == Motion::anywhere)
        {
            s.velocity[i * 2] = (unit(rng) - 0.5f) * 0.2f;
            s.velocity[i * 2 + 1] = (unit(rng) - 0.5f) * 0.2f;
        }
    }
    return s;
}

// A still scene where every pixel moves by the same part of a pixel, (dx, dy) to its place in the history,
// under jitter, and the previous motion magnitude matches: the history keeps its full weight. A HUD or sky
// pixel takes no jitter out, so its shift differs by the jitter.
Scene shifted(float dx, float dy, unsigned seed)
{
    Scene s = scene(Motion::still, seed);
    s.jitter[0] = 0.4f / float(kWidth);
    s.jitter[1] = -0.3f / float(kHeight);
    const float x = -2.f * dx / float(kWidth), y = 2.f * dy / float(kHeight);
    for (UINT i = 0; i < kPixels; ++i)
    {
        s.velocity[i * 2] = x + s.jitter[0];
        s.velocity[i * 2 + 1] = y + s.jitter[1];
        s.motion[i] = std::sqrt(5.f * std::sqrt(x * x + y * y));
    }
    return s;
}

struct Result
{
    std::vector<float> colour, motion;
    bool ok = false;
};

struct Resolve
{
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    ComPtr<ID3D11VertexShader> vs;
    ComPtr<ID3D11PixelShader> plain, plainStored, fetch, fetchStored, tap;
    ComPtr<ID3D11RasterizerState> raster;
    ComPtr<ID3D11SamplerState> point, linear;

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

    bool create()
    {
        if (FAILED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION,
                &device, nullptr, &context)))
            return false;
        D3D11_RASTERIZER_DESC cull{};
        cull.FillMode = D3D11_FILL_SOLID;
        cull.CullMode = D3D11_CULL_NONE;
        cull.DepthClipEnable = TRUE;
        if (FAILED(device->CreateRasterizerState(&cull, &raster)))
            return false;
        // The static samplers of the temporal root signature.
        D3D11_SAMPLER_DESC sampler{};
        sampler.Filter = D3D11_FILTER_MIN_MAG_MIP_POINT;
        sampler.AddressU = sampler.AddressV = sampler.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
        sampler.MaxLOD = D3D11_FLOAT32_MAX;
        if (FAILED(device->CreateSamplerState(&sampler, &point)))
            return false;
        sampler.Filter = D3D11_FILTER_MIN_MAG_LINEAR_MIP_POINT;
        if (FAILED(device->CreateSamplerState(&sampler, &linear)))
            return false;
        const auto vertex = compile("VSMain", "vs_5_0", nullptr);
        if (!vertex || FAILED(device->CreateVertexShader(vertex->GetBufferPointer(), vertex->GetBufferSize(),
                nullptr, &vs)))
            return false;
        const auto pixel = [&](const char* entry, const D3D_SHADER_MACRO* defines, ComPtr<ID3D11PixelShader>& out) {
            const auto code = compile(entry, "ps_5_0", defines);
            return code && SUCCEEDED(device->CreatePixelShader(code->GetBufferPointer(), code->GetBufferSize(),
                nullptr, &out));
        };
        const D3D_SHADER_MACRO stored[]{{"R5_TAA_STORED", "1"}, {nullptr, nullptr}};
        const D3D_SHADER_MACRO less[]{{"R5_TAA_FETCH", "1"}, {nullptr, nullptr}};
        const D3D_SHADER_MACRO both[]{{"R5_TAA_FETCH", "1"}, {"R5_TAA_STORED", "1"}, {nullptr, nullptr}};
        return pixel("PSMain", nullptr, plain) && pixel("PSMain", stored, plainStored) &&
            pixel("PSMain", less, fetch) && pixel("PSMain", both, fetchStored) && pixel("PSDisplayTap", nullptr, tap);
    }

    ComPtr<ID3D11Texture2D> texture(DXGI_FORMAT format, UINT bind, const void* texels = nullptr,
        UINT texelBytes = 0) const
    {
        D3D11_TEXTURE2D_DESC desc{};
        desc.Width = kWidth;
        desc.Height = kHeight;
        desc.MipLevels = desc.ArraySize = 1;
        desc.Format = format;
        desc.SampleDesc.Count = 1;
        desc.BindFlags = bind;
        D3D11_SUBRESOURCE_DATA data{texels, kWidth * texelBytes, 0};
        ComPtr<ID3D11Texture2D> out;
        device->CreateTexture2D(&desc, texels ? &data : nullptr, &out);
        return out;
    }

    ComPtr<ID3D11ShaderResourceView> view(const ComPtr<ID3D11Texture2D>& source) const
    {
        ComPtr<ID3D11ShaderResourceView> out;
        device->CreateShaderResourceView(source.Get(), nullptr, &out);
        return out;
    }

    // Reads an FP32 image.
    std::vector<float> read(const ComPtr<ID3D11Texture2D>& source, int channels) const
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
        context->CopyResource(staging.Get(), source.Get());
        if (FAILED(context->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &mapped)))
            return result;
        for (UINT y = 0; y < kHeight; ++y)
        {
            const auto* row = reinterpret_cast<const float*>(static_cast<const char*>(mapped.pData) +
                y * mapped.RowPitch);
            result.insert(result.end(), row, row + kWidth * channels);
        }
        context->Unmap(staging.Get(), 0);
        return result;
    }

    Result run(const Scene& s, bool less, bool stored, std::uint32_t historyValid, std::uint32_t opaque) const
    {
        constexpr UINT in = D3D11_BIND_SHADER_RESOURCE;
        constexpr UINT both = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
        const auto current = view(texture(DXGI_FORMAT_R32G32B32A32_FLOAT, in, s.current.data(), 16));
        // FP16, as the history target.
        std::vector<DirectX::PackedVector::HALF> half(s.history.size());
        for (std::size_t i = 0; i < half.size(); ++i)
            half[i] = DirectX::PackedVector::XMConvertFloatToHalf(s.history[i]);
        const auto history = view(texture(DXGI_FORMAT_R16G16B16A16_FLOAT, in, half.data(), 8));
        const auto velocity = view(texture(DXGI_FORMAT_R32G32_FLOAT, in, s.velocity.data(), 8));
        const auto id = view(texture(DXGI_FORMAT_R32_UINT, in, s.id.data(), 4));
        const auto depth = view(texture(DXGI_FORMAT_R32_FLOAT, in, s.depth.data(), 4));
        const auto motion = view(texture(DXGI_FORMAT_R32_FLOAT, in, s.motion.data(), 4));
        const auto taps = texture(DXGI_FORMAT_R32G32B32A32_FLOAT, both);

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
        } const values{0.925f, historyValid, kWidth, kHeight, {s.jitter[0], s.jitter[1]}, 1u, 0.f, 1.f, 1u, 1.f, 1.2f,
            {0.5f, 0.5f, 0.5f}, opaque};
        static_assert(sizeof(Constants) == 64);
        D3D11_BUFFER_DESC desc{sizeof(values), D3D11_USAGE_DEFAULT, D3D11_BIND_CONSTANT_BUFFER, 0, 0, 0};
        D3D11_SUBRESOURCE_DATA data{&values, 0, 0};
        ComPtr<ID3D11Buffer> constants;
        device->CreateBuffer(&desc, &data, &constants);

        const auto draw = [&](ID3D11PixelShader* shader, ID3D11ShaderResourceView* stores,
            ID3D11RenderTargetView* const* outputs, UINT outputCount) {
            context->ClearState();
            const D3D11_VIEWPORT viewport{0.f, 0.f, float(kWidth), float(kHeight), 0.f, 1.f};
            context->RSSetState(raster.Get());
            context->RSSetViewports(1, &viewport);
            context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
            context->VSSetShader(vs.Get(), nullptr, 0);
            context->PSSetShader(shader, nullptr, 0);
            ID3D11ShaderResourceView* table[9]{current.Get(), history.Get(), velocity.Get(), id.Get(), nullptr,
                nullptr, depth.Get(), motion.Get(), stores};
            context->PSSetShaderResources(0, 9, table);
            ID3D11SamplerState* samplers[2]{point.Get(), linear.Get()};
            context->PSSetSamplers(0, 2, samplers);
            context->PSSetConstantBuffers(0, 1, constants.GetAddressOf());
            context->OMSetRenderTargets(outputCount, outputs, nullptr);
            context->Draw(3, 0);
        };

        ComPtr<ID3D11RenderTargetView> tapTarget;
        device->CreateRenderTargetView(taps.Get(), nullptr, &tapTarget);
        ComPtr<ID3D11ShaderResourceView> storedView;
        if (stored)
        {
            draw(tap.Get(), nullptr, tapTarget.GetAddressOf(), 1);
            storedView = view(taps);
        }

        const auto colour = texture(DXGI_FORMAT_R32G32B32A32_FLOAT, D3D11_BIND_RENDER_TARGET);
        const auto hud = texture(DXGI_FORMAT_R8_UINT, D3D11_BIND_RENDER_TARGET);
        const auto magnitude = texture(DXGI_FORMAT_R32_FLOAT, D3D11_BIND_RENDER_TARGET);
        ComPtr<ID3D11RenderTargetView> colourTarget, hudTarget, magnitudeTarget;
        device->CreateRenderTargetView(colour.Get(), nullptr, &colourTarget);
        device->CreateRenderTargetView(hud.Get(), nullptr, &hudTarget);
        device->CreateRenderTargetView(magnitude.Get(), nullptr, &magnitudeTarget);
        ID3D11RenderTargetView* three[3]{colourTarget.Get(), hudTarget.Get(), magnitudeTarget.Get()};
        ID3D11RenderTargetView* two[2]{colourTarget.Get(), magnitudeTarget.Get()};
        auto* shader = less ? (stored ? fetchStored : fetch).Get() : (stored ? plainStored : plain).Get();
        draw(shader, storedView.Get(), less ? two : three, less ? 2u : 3u);

        Result result;
        result.colour = read(colour, 4);
        result.motion = read(magnitude, 1);
        const auto finite = [](const std::vector<float>& values) {
            return std::all_of(values.begin(), values.end(), [](float v) { return std::isfinite(v); });
        };
        // A result that isn't finite fails: a difference with NaN in it would pass every bound.
        result.ok = result.colour.size() == kPixels * 4 && result.motion.size() == kPixels &&
            finite(result.colour) && finite(result.motion);
        return result;
    }
};

// The largest difference in 8-bit code values; colour holds display values.
float codes(const std::vector<float>& a, const std::vector<float>& b, float scale)
{
    float worst = 0.f;
    for (std::size_t i = 0; i < a.size(); ++i)
        worst = std::max(worst, std::fabs(a[i] - b[i]) * scale);
    return worst;
}

TEST(LevelTemporalFetchGpu, FewerReadsGiveTheSameResolve)
{
    Resolve gpu;
    if (!gpu.create())
    {
        std::printf("    WARP or a shader is not available: the resolves were NOT compared\n");
        CHECK(false);
        return;
    }
    struct Case
    {
        Motion motion;
        std::uint32_t historyValid;
        float colourBound; // codes
    };
    // A still picture and motion by whole pixels sample on pixel centres: the same values. Elsewhere
    // the sampler's 1/256 fraction steps allow less than one code, over noise as the worst history.
    for (const Case& c : {Case{Motion::still, 1, 0.001f}, Case{Motion::wholePixels, 1, 0.001f},
             Case{Motion::anywhere, 1, 1.f}, Case{Motion::anywhere, 2, 0.001f}, Case{Motion::anywhere, 0, 0.001f}})
        for (const bool stored : {false, true})
        {
            const Scene s = scene(c.motion, 11u + unsigned(c.motion));
            const Result before = gpu.run(s, false, stored, c.historyValid, 0);
            const Result after = gpu.run(s, true, stored, c.historyValid, 0);
            CHECK(before.ok);
            CHECK(after.ok);
            if (!before.ok || !after.ok)
                return;
            const float colour = codes(before.colour, after.colour, 255.f);
            if (colour > c.colourBound)
                std::printf("    motion %d history %u stored %d: %.4f codes\n", int(c.motion), c.historyValid,
                    int(stored), colour);
            CHECK(colour <= c.colourBound);
            // The same velocity was picked everywhere: the same depth offset.
            CHECK(codes(before.motion, after.motion, 1.f) <= 1e-6f);
        }
}

// Every pixel samples the history between its centres, over the borders too, with the history weight high.
TEST(LevelTemporalFetchGpu, AShiftByPartOfAPixelGivesTheSameResolve)
{
    Resolve gpu;
    if (!gpu.create())
    {
        CHECK(false);
        return;
    }
    // One shift each way, so all four borders sample past the edge.
    for (const auto& [dx, dy] : {std::pair{-0.3f, 0.29f}, std::pair{0.31f, -0.27f}})
        for (const bool stored : {false, true})
        {
            const Scene s = shifted(dx, dy, 21u);
            const Result before = gpu.run(s, false, stored, 1, 0);
            const Result after = gpu.run(s, true, stored, 1, 0);
            const Result without = gpu.run(s, false, stored, 0, 0);
            CHECK(before.ok);
            CHECK(after.ok);
            CHECK(without.ok);
            if (!before.ok || !after.ok || !without.ok)
                return;
            const float colour = codes(before.colour, after.colour, 255.f);
            std::printf("    shift %.2f %.2f stored %d: %.4f codes\n", dx, dy, int(stored), colour);
            CHECK(colour <= 1.f);
            CHECK(codes(before.motion, after.motion, 1.f) <= 1e-6f);
            // The history counts.
            CHECK(codes(before.colour, without.colour, 255.f) > 20.f);
        }
}

// A NaN that reaches the output fails the comparison's precondition.
TEST(LevelTemporalFetchGpu, AResultWithNaNIsRejected)
{
    Resolve gpu;
    if (!gpu.create())
    {
        CHECK(false);
        return;
    }
    Scene s = scene(Motion::still, 11u);
    s.current[3] = std::numeric_limits<float>::quiet_NaN(); // the alpha the resolve keeps
    for (const bool less : {false, true})
        CHECK(!gpu.run(s, less, false, 1, 0).ok);
}

// With a history the still picture is not the current image: the comparison above is not empty.
TEST(LevelTemporalFetchGpu, TheStillCaseBlendsHistory)
{
    Resolve gpu;
    if (!gpu.create())
    {
        CHECK(false);
        return;
    }
    const Scene s = scene(Motion::still, 11u);
    const Result with = gpu.run(s, true, false, 1, 0);
    const Result without = gpu.run(s, true, false, 0, 0);
    CHECK(with.ok && without.ok);
    if (with.ok && without.ok)
        CHECK(codes(with.colour, without.colour, 255.f) > 20.f);
}

// The opaque flag writes alpha 1 whatever the current image holds there; without it alpha is kept.
TEST(LevelTemporalFetchGpu, OpaqueCurrentWritesAlphaOne)
{
    Resolve gpu;
    if (!gpu.create())
    {
        CHECK(false);
        return;
    }
    Scene s = scene(Motion::anywhere, 5u);
    for (UINT i = 0; i < kPixels; ++i)
        s.current[i * 4 + 3] = float(i % 5) * 0.25f;
    for (const bool less : {false, true})
    {
        const Result kept = gpu.run(s, less, false, 1, 0);
        const Result opaque = gpu.run(s, less, false, 1, 1);
        CHECK(kept.ok && opaque.ok);
        if (!kept.ok || !opaque.ok)
            return;
        float alphaKept = 0.f, alphaOne = 0.f, rgb = 0.f;
        for (UINT i = 0; i < kPixels; ++i)
        {
            alphaKept = std::max(alphaKept, std::fabs(kept.colour[i * 4 + 3] - s.current[i * 4 + 3]));
            alphaOne = std::max(alphaOne, std::fabs(opaque.colour[i * 4 + 3] - 1.f));
            for (int c = 0; c < 3; ++c)
                rgb = std::max(rgb, std::fabs(kept.colour[i * 4 + c] - opaque.colour[i * 4 + c]));
        }
        CHECK_EQ(alphaKept, 0.f);
        CHECK_EQ(alphaOne, 0.f);
        CHECK_EQ(rgb, 0.f);
    }
}
} // namespace
#endif
