// Needs R5 DX12 headers or sources (side.h); empty on a tree without them. Gate by claude-sonnet-5-6.
#include "side.h"
#if R5T_DX12
#include "mini_test.h"

#include "../ogsr_engine/Include/level_scope_depth.h"

#include <cmath>
#include <string>
#include <string_view>

#ifdef _WIN32
#include <d3dcompiler.h>
#include <wrl/client.h>
#pragma comment(lib, "d3dcompiler.lib")
#endif




namespace {

// Build an input vertex with known clip coordinates and texture coordinates.
level_reticle::Vertex MakeVertex(float x, float y, float z, float w, float u, float v) {
    level_reticle::Vertex out{};
    out.hpos = {x, y, z, w};
    out.tc0 = {u, v};
    out.w_P = {x, y, z};
    out.v_P = {x, y, z};
    return out;
}

} // namespace

// Preserve the original clip coordinates even when the draw contains scaled vertices and a scale word.
TEST(LevelScopeDepth, UnscaledVerbatimEvenWithScaleWord) {
    level_reticle::Stream stream{};
    level_reticle::Draw draw{};
    draw.params.pipParams = {0.f, 1.f, 1.f, 2.0f}; // PiP-era scale word present
    draw.inputVertices = {
        MakeVertex(-0.5f, -0.5f, 0.25f, 1.f, 0.f, 0.f),
        MakeVertex( 0.5f, -0.5f, 0.50f, 1.f, 1.f, 0.f),
        MakeVertex( 0.0f,  0.5f, 0.75f, 1.f, 2.0f, 1.f), // marked body vertex
    };
    draw.vertices = draw.inputVertices;
    for (auto& vertex : draw.vertices)
        vertex.hpos.x *= 2.f;
    stream.draws.push_back(draw);

    std::vector<level_scope_depth::Vertex> out;
    CHECK(level_scope_depth::buildVertices(stream, out));
    CHECK_EQ(out.size(), std::size_t{3});
    for (std::size_t i = 0; i < 3; ++i) {
        CHECK(out[i].clip.x == draw.inputVertices[i].hpos.x);
        CHECK(out[i].clip.y == draw.inputVertices[i].hpos.y);
        // Retain clip Z for clipping. The PS supplies the actual write depth.
        CHECK(out[i].clip.z == draw.inputVertices[i].hpos.z);
        CHECK(out[i].clip.w == draw.inputVertices[i].hpos.w);
    }
}

// Reject a nonfinite input vertex and leave the depth-restore vertex output empty.
TEST(LevelScopeDepth, NonFiniteFailsClosed) {
    level_reticle::Stream stream{};
    level_reticle::Draw draw{};
    auto bad = MakeVertex(0.f, 0.f, 0.f, 1.f, 0.f, 0.f);
    bad.hpos.z = std::nanf("");
    draw.inputVertices = {bad, bad, bad};
    stream.draws.push_back(draw);
    std::vector<level_scope_depth::Vertex> out;
    CHECK(!level_scope_depth::buildVertices(stream, out));
    CHECK(out.empty());
}

#ifdef _WIN32
// Inspect the compiled pixel shader for the world-depth texture load and explicit depth output.
TEST(LevelScopeDepth, PixelShaderWritesLoadedWorldDepth) {
    using Microsoft::WRL::ComPtr;
    using level_scope_depth_shader::source;
    ComPtr<ID3DBlob> code, disassembly;
    const HRESULT compiled = D3DCompile(source, sizeof(source) - 1, "scope_depth", nullptr, nullptr,
        "PSMain", "ps_5_0", D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &code, nullptr);
    CHECK(SUCCEEDED(compiled));
    if (FAILED(compiled))
        return;

    const HRESULT decoded = D3DDisassemble(code->GetBufferPointer(), code->GetBufferSize(), 0, nullptr, &disassembly);
    CHECK(SUCCEEDED(decoded));
    if (FAILED(decoded))
        return;

    const std::string_view assembly(static_cast<const char*>(disassembly->GetBufferPointer()),
        disassembly->GetBufferSize());
    // The texture load must supply oDepth. Fixed-function mesh depth has
    // neither the shader depth output nor a load from the saved texture.
    const auto load = assembly.find("ld_indexable");
    CHECK(load != std::string_view::npos);
    if (load == std::string_view::npos)
        return;

    const auto end = assembly.find('\n', load);
    const auto instruction = assembly.substr(load, end - load);
    CHECK(instruction.find("t0") != std::string_view::npos);
    const auto operands = instruction.find(' ');
    const auto comma = instruction.find(',', operands);
    CHECK(comma != std::string_view::npos);
    if (comma == std::string_view::npos)
        return;

    const auto destination = instruction.substr(operands + 1, comma - operands - 1);
    // FXC can lower the load through a temporary before writing SV_Depth.
    const std::string copyToDepth = "mov oDepth, " + std::string(destination);
    CHECK(destination == "oDepth" || assembly.find(copyToDepth, end) != std::string_view::npos);
}
#endif
#endif
