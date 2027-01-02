#pragma once

// level_exposure_shader.h - native per-frame exposure reduction shader
// One constexpr HLSL source only.
//
// Fullscreen pass (SV_VertexID, no input layout) that reduces the
// deferred FP16 Scene plane (t0) to a 64x64 grid carrying R4's
// luminance-chain input values, not raw linear luminance. Per pixel
// it reproduces the GA chain measured from the ex74 reference:
//   generic0 sample g = pow(linear, 1/2.2)        (LinearTosRGB)
//   tonemap_high: pow(g^2.2 * prevScale, 1/2.2) / def_hdr (9)
//               = pow(linear * prevScale, 1/2.2) / 9
//   bloom_build average: ((s0+s1)+(s2+s3)) / 2  = 2 * mean(s)
//   $user$bloom1 is R8G8B8A8_UNORM: quantize to 8 bits
//   bloom_luminance_1: dot(q, LUMINANCE_VECTOR * def_hdr)
// The CPU averages the grid (the 64->8->1 stages are plain means of
// means) giving `result` before bloom_luminance_3's pow(result, 2.2),
// which level_exposure::targetScale applies. prevScale is the last
// folded adapted scale at record time (R4 uses the previous pool
// value; the native readback ring makes this a few frames older in
// transients, identical at steady state).
//
// Two draws (level_exposure.h, blocksOfCell): PSBlock sums one block of a cell
// into a 512x512 RG32F image (sum, texel count) and PSCells adds the 8x8 blocks
// of each cell. The same texels as PSMain, which loops a whole cell in one pixel.
//
// b0 root constants (8 words): uint width, uint height,
// float prevScale, float pad x5.

namespace level_exposure_shader
{

// Reduction text the caller compiles for VSMain and PSMain.
inline constexpr char source[] = R"(
cbuffer ExposureConstants : register(b0)
{
    uint width;
    uint height;
    float prevScale;
    float pad1;
    float pad2;
    float pad3;
    float pad4;
    float pad5;
};

Texture2D<float4> t_scene : register(t0);

struct VSOutput
{
    float4 position : SV_Position;
};

VSOutput VSMain(uint vertexId : SV_VertexID)
{
    VSOutput output;
    float x = vertexId == 1u ? 3.0f : -1.0f;
    float y = vertexId == 2u ? 3.0f : -1.0f;
    output.position = float4(x, y, 0.0f, 1.0f);
    return output;
}

// One texel's value for the average, as R4's bloom input chain reaches it.
float texelValue(int x, int y)
{
    float3 c = t_scene.Load(int3(x, y, 0)).rgb;
    float3 b = pow(max(c * prevScale, 0.0f), 0.45454545f) * (2.0f / 9.0f);
    float3 q = floor(saturate(b) * 255.0f + 0.5f) / 255.0f;
    return dot(q, float3(0.2125f, 0.7154f, 0.0721f)) * 9.0f;
}

float4 PSMain(VSOutput input) : SV_Target0
{
    int2 cell = int2(input.position.xy);
    int x0 = cell.x * (int)width / 64;
    int x1 = max(x0 + 1, (cell.x + 1) * (int)width / 64);
    int y0 = cell.y * (int)height / 64;
    int y1 = max(y0 + 1, (cell.y + 1) * (int)height / 64);
    float sum = 0.0f;
    int count = 0;
    for (int y = y0; y < y1; ++y)
        for (int x = x0; x < x1; ++x)
        {
            sum += texelValue(x, y);
            ++count;
        }
    float lum = count > 0 ? sum / (float)count : 0.0f;
    return float4(lum, lum, lum, 1.0f);
}

// Block (pixel % 8) of cell (pixel / 8): the cell's texels, cut into 8 parts along each axis.
float2 PSBlock(VSOutput input) : SV_Target0
{
    const int2 pixel = int2(input.position.xy);
    const int2 cell = pixel / 8, block = pixel % 8;
    const int2 size = int2(width, height);
    const int2 lo = cell * size / 64;
    const int2 n = max(lo + 1, (cell + 1) * size / 64) - lo;
    const int2 first = lo + block * n / 8, last = lo + (block + 1) * n / 8;
    float sum = 0.0f;
    int count = 0;
    for (int y = first.y; y < last.y; ++y)
        for (int x = first.x; x < last.x; ++x)
        {
            sum += texelValue(x, y);
            ++count;
        }
    return float2(sum, (float)count);
}

// t_scene holds PSBlock's image here.
float4 PSCells(VSOutput input) : SV_Target0
{
    const int2 first = int2(input.position.xy) * 8;
    float sum = 0.0f, count = 0.0f;
    for (int y = 0; y < 8; ++y)
        for (int x = 0; x < 8; ++x)
        {
            const float2 block = t_scene.Load(int3(first + int2(x, y), 0)).rg;
            sum += block.x;
            count += block.y;
        }
    const float lum = count > 0.0f ? sum / count : 0.0f;
    return float4(lum, lum, lum, 1.0f);
}
)";

} // namespace level_exposure_shader
