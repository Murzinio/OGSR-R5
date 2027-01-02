// Lamp masks (Include/level_lamp_mask.h): a lamp that can change a pixel must have its bit in the
// masks of that pixel, and lamps that are plainly elsewhere must not. The reference is the lamp
// test of PSAccum, written again here in float.
// Author: Claude Sonnet 5.6 (claude-sonnet-5-6).

#define NOMINMAX // d3dcompiler.h brings windows.h
#include "mini_test.h"

#include "../ogsr_engine/Include/level_deferred_shader.h"
#include "../ogsr_engine/Include/level_gbuffer_shader.h"
#include "../ogsr_engine/Include/level_lamp_mask.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <random>
#include <string>
#include <string_view>
#include <vector>

#include <d3d11shader.h>
#include <d3dcompiler.h>
#include <wrl/client.h>
#pragma comment(lib, "d3dcompiler.lib")
#pragma comment(lib, "dxguid.lib")

namespace
{
using level_lighting::Kind;
using level_lighting::Light;
namespace masks = level_lamp_mask;

struct V3
{
    float x, y, z;
};
V3 operator+(V3 a, V3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
V3 operator-(V3 a, V3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
V3 operator*(V3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }
float dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
V3 unit(V3 a) { return a * (1.0f / std::sqrt(dot(a, a))); }

// A 2560 x 1440 view: rotated by yaw and pitch, the camera at the view-space origin.
struct Camera
{
    float view[16]{};
    float projection[16]{};
    std::uint32_t width = 2560, height = 1440;

    explicit Camera(float yaw = 0.0f, float pitch = 0.0f, float jitterX = 0.0f, float jitterY = 0.0f)
    {
        const float cy = std::cos(yaw), sy = std::sin(yaw), cp = std::cos(pitch), sp = std::sin(pitch);
        const float rows[16] = {cy, -sy * sp, sy * cp, 0, 0, cp, sp, 0, -sy, -cy * sp, cy * cp, 0, 0, 0, 0, 1};
        std::copy(rows, rows + 16, view);
        lens(0.48f, width, height);
        projection[8] = jitterX;
        projection[9] = jitterY;
        projection[10] = 1.0001f;
        projection[11] = 1.0f;
        projection[12] = jitterX * 0.1f;
        projection[13] = jitterY * 0.1f;
        projection[14] = -0.1f;
    }

    // The vertical half angle in radians and the target's size.
    void lens(float halfAngle, std::uint32_t w, std::uint32_t h)
    {
        width = w;
        height = h;
        const float p11 = 1.0f / std::tan(halfAngle);
        projection[0] = p11 * float(height) / float(width);
        projection[5] = p11;
    }

    masks::Screen screen() const { return {view, projection, width, height}; }

    // N7ReconstructViewPos of the pixel centre.
    V3 position(std::uint32_t x, std::uint32_t y, float depth) const
    {
        const float nx = (float(x) + 0.5f) / float(width) * 2.0f - 1.0f;
        const float ny = (1.0f - (float(y) + 0.5f) / float(height)) * 2.0f - 1.0f;
        return {(nx * depth - depth * projection[8] - projection[12]) / projection[0],
            (ny * depth - depth * projection[9] - projection[13]) / projection[5], depth};
    }

    // The pixel of a view-space point in front of the camera; false when off screen.
    bool pixel(V3 p, std::uint32_t& x, std::uint32_t& y) const
    {
        if (!(p.z > 0.01f))
            return false;
        const float nx = (p.x * projection[0] + p.z * projection[8] + projection[12]) / p.z;
        const float ny = (p.y * projection[5] + p.z * projection[9] + projection[13]) / p.z;
        const float px = (nx + 1.0f) * 0.5f * float(width), py = (1.0f - ny) * 0.5f * float(height);
        if (!(px >= 0.0f && px < float(width) && py >= 0.0f && py < float(height)))
            return false;
        x = static_cast<std::uint32_t>(px);
        y = static_cast<std::uint32_t>(py);
        return true;
    }

    // A world direction in view space.
    V3 direction(V3 w) const
    {
        return {w.x * view[0] + w.y * view[4] + w.z * view[8], w.x * view[1] + w.y * view[5] + w.z * view[9],
            w.x * view[2] + w.y * view[6] + w.z * view[10]};
    }
};

Light lamp(Kind kind, V3 at, float range, V3 direction = {}, float cosHalf = 0.0f)
{
    Light light{};
    light.position[0] = at.x;
    light.position[1] = at.y;
    light.position[2] = at.z;
    light.range = range;
    light.invRange2 = 1.0f / ((0.95f * range) * (0.95f * range));
    light.kind = kind;
    if (kind != Kind::Point)
    {
        const V3 d = unit(direction);
        light.direction[0] = d.x;
        light.direction[1] = d.y;
        light.direction[2] = d.z;
        light.cosHalf = cosHalf;
    }
    return light;
}

// Whether PSAccum would add this lamp at P with the normal N (range and gate; shadow can only remove).
bool reaches(const masks::Axes& axes, const Light& light, V3 p, V3 n)
{
    const V3 pref = light.kind == Kind::Point ? p : p + n * 0.015f;
    const V3 offset = pref - V3{light.position[0], light.position[1], light.position[2]};
    const float rsqr = dot(offset, offset);
    if (rsqr < 1e-12f || 1.0f - std::max(rsqr, 0.1f) * light.invRange2 <= 0.0f)
        return false;
    if (light.kind == Kind::Spot)
        return dot(offset * (1.0f / std::sqrt(rsqr)), {light.direction[0], light.direction[1], light.direction[2]}) >=
            light.cosHalf;
    if (light.kind == Kind::OmniFace)
        return axes.face(&offset.x) == axes.face(light.direction);
    return true;
}

std::vector<std::uint32_t> build(const Camera& camera, const std::vector<Light>& lights, std::uint32_t edge = masks::kTileEdge,
    std::size_t maxWords = 1u << 20)
{
    masks::Builder builder;
    std::vector<std::uint32_t> block;
    CHECK(builder.append(block, lights.data(), static_cast<std::uint32_t>(lights.size()), camera.screen(), maxWords, edge));
    CHECK(block.size() % 4 == 0);
    return block;
}

// Tiles whose mask holds the row, over the whole screen.
std::uint32_t tilesWith(const std::vector<std::uint32_t>& block, std::uint32_t row)
{
    const std::uint32_t words = block[2];
    std::uint32_t found = 0;
    for (std::size_t at = masks::kHeaderWords + std::size_t(masks::kDepthBins) * words; at + words <= block.size(); at += words)
        found += (block[at + row / 32] >> (row % 32)) & 1u;
    return found;
}

// Every pixel in a grid, at several depths and normals: a reaching lamp has its bit. Also aims
// pixels at points inside each lamp's ball, so small and far lamps get their share.
std::uint32_t checkLamps(const Camera& camera, const std::vector<Light>& lights, const std::vector<std::uint32_t>& block,
    std::uint32_t seed)
{
    const masks::Axes axes(camera.view);
    std::mt19937 rng(seed);
    const auto uniform = [&rng](float a, float b) { return std::uniform_real_distribution<float>(a, b)(rng); };
    const auto normal = [&uniform] {
        V3 n{uniform(-1, 1), uniform(-1, 1), uniform(-1, 1)};
        return dot(n, n) > 0.01f ? unit(n) : V3{0, 0, -1};
    };
    std::uint32_t reached = 0, missed = 0;
    const auto visit = [&](std::uint32_t x, std::uint32_t y, float depth) {
        const V3 p = camera.position(x, y, depth), n = normal();
        for (std::uint32_t i = 0; i < lights.size(); ++i)
            if (reaches(axes, lights[i], p, n))
            {
                ++reached;
                missed += masks::test(block.data(), x, y, depth, i) ? 0u : 1u;
            }
    };
    for (std::uint32_t y = 0; y < camera.height; y += 97)
        for (std::uint32_t x = 0; x < camera.width; x += 101)
            visit(x, y, std::exp(uniform(std::log(0.05f), std::log(400.0f))));
    for (const Light& light : lights)
    {
        const float reach = 0.95f * light.range;
        for (int k = 0; k < 600; ++k)
        {
            const V3 away = normal();
            // Half of the samples at the rim of the ball.
            const float distance = (k & 1) ? reach * uniform(0.99f, 1.005f) : reach * uniform(0.0f, 1.0f);
            const V3 p = V3{light.position[0], light.position[1], light.position[2]} + away * distance;
            std::uint32_t x = 0, y = 0;
            if (camera.pixel(p, x, y))
                visit(x, y, p.z);
        }
    }
    CHECK_EQ(missed, 0u);
    return reached;
}
} // namespace

TEST(LampMask, ShaderAndHeaderAgreeOnBinsAndLayout)
{
    const std::string_view shader = level_deferred::source;
    CHECK(shader.find("int(asuint(depth) >> 20) - 1000, 0, 127)") != std::string_view::npos);
    CHECK(shader.find("16u + maskBin * maskHead.z * 4u") != std::string_view::npos);
    CHECK(shader.find("16u + (128u + maskTile.y * maskHead.y + maskTile.x) * maskHead.z * 4u") != std::string_view::npos);
    CHECK_EQ(masks::depthBin(0.25f), 0u);
    CHECK_EQ(masks::depthBin(0.01f), 0u);
    CHECK_EQ(masks::depthBin(0.5f), 8u);
    CHECK_EQ(masks::depthBin(1.0f), 16u);
    CHECK_EQ(masks::depthBin(1.0e9f), masks::kDepthBins - 1);
    for (float z = 0.25f; z < 1000.0f; z *= 1.013f)
        CHECK(masks::depthBin(z * 1.013f) >= masks::depthBin(z));
}

TEST(LampMask, SmallLampStaysNearItsPlace)
{
    const Camera camera;
    const std::vector<Light> lights{lamp(Kind::Point, {0, 0, 20}, 2.0f)};
    const auto block = build(camera, lights);
    CHECK(masks::test(block.data(), 1280, 720, 20.0f, 0));
    CHECK(!masks::test(block.data(), 10, 10, 20.0f, 0)); // another part of the screen
    CHECK(!masks::test(block.data(), 1280, 720, 3.0f, 0)); // in front of the lamp
    CHECK(!masks::test(block.data(), 1280, 720, 60.0f, 0)); // behind it
    const std::uint32_t tiles = tilesWith(block, 0);
    CHECK(tiles > 0 && tiles < 150); // of 80 x 45
    CHECK(checkLamps(camera, lights, block, 1) > 0);
}

TEST(LampMask, VolumesAtTheScreenEdge)
{
    const Camera camera;
    // The visible half-width at z = 10 is about 9.2 m: one lamp straddles the right edge, one the
    // top, one the bottom left corner; the last two miss the screen.
    const std::vector<Light> lights{lamp(Kind::Point, {10, 0, 10}, 2.0f), lamp(Kind::Point, {0, 5.5f, 10}, 1.0f),
        lamp(Kind::Point, {-9.5f, -5.4f, 10}, 1.0f), lamp(Kind::Point, {16, 0, 10}, 2.0f),
        lamp(Kind::Point, {0, -12, 10}, 2.0f)};
    const auto block = build(camera, lights);
    CHECK(tilesWith(block, 0) > 0);
    CHECK(tilesWith(block, 1) > 0);
    CHECK(tilesWith(block, 2) > 0);
    CHECK_EQ(tilesWith(block, 3), 0u);
    CHECK_EQ(tilesWith(block, 4), 0u);
    CHECK(masks::test(block.data(), 2559, 720, 10.0f, 0));
    CHECK(!masks::test(block.data(), 0, 720, 10.0f, 0));
    CHECK(checkLamps(camera, lights, block, 2) > 0);
}

TEST(LampMask, BehindTheCameraAndAcrossTheNearPlane)
{
    const Camera camera(0.3f, -0.2f);
    const std::vector<Light> lights{lamp(Kind::Point, {0, 0, -10}, 5.0f), // wholly behind
        lamp(Kind::Spot, {0, 0, -1}, 20.0f, {0, 0, -1}, 0.8f), // behind, looking away
        lamp(Kind::Point, {0.5f, 0, -1}, 4.0f), // the camera is inside
        lamp(Kind::Spot, {0, 0, -3}, 12.0f, {0.1f, 0, 1}, 0.9f), // behind, looking forward
        lamp(Kind::Point, {3, 0, 0.1f}, 1.0f), // beside the camera, across the plane
        lamp(Kind::OmniFace, {0, 0, -0.5f}, 8.0f, camera.direction({0, 0, 1}), 0.7f)};
    const auto block = build(camera, lights);
    CHECK_EQ(tilesWith(block, 0), 0u);
    CHECK_EQ(tilesWith(block, 1), 0u);
    CHECK(tilesWith(block, 2) > 0);
    CHECK(tilesWith(block, 3) > 0);
    CHECK(checkLamps(camera, lights, block, 3) > 0);
}

TEST(LampMask, VeryLargeLampsCoverEverything)
{
    const Camera camera(1.1f, 0.15f);
    const std::vector<Light> lights{lamp(Kind::Point, {5, -3, 40}, 900.0f), lamp(Kind::Point, {0, 0, 0}, 5000.0f)};
    const auto block = build(camera, lights);
    for (std::uint32_t row = 0; row < 2; ++row)
    {
        CHECK_EQ(tilesWith(block, row), 80u * 45u);
        CHECK(masks::test(block.data(), 0, 0, 0.3f, row));
        CHECK(masks::test(block.data(), 2559, 1439, 300.0f, row));
    }
    CHECK(checkLamps(camera, lights, block, 4) > 0);
}

TEST(LampMask, SpotConesAndPointFaces)
{
    const Camera camera(-0.4f, 0.1f);
    std::vector<Light> lights{lamp(Kind::Spot, {-2, 1, 8}, 6.0f, {1, 0, 0}, 0.95f), // narrow, to the right
        lamp(Kind::Spot, {0, 0, 10}, 6.0f, {0, -1, 0}, 0.3f), // wide, down
        lamp(Kind::Spot, {0, 0, 10}, 6.0f, {0, 0, 1}, -0.5f)}; // wider than a half space
    for (const V3 axis : {V3{1, 0, 0}, V3{-1, 0, 0}, V3{0, 1, 0}, V3{0, -1, 0}, V3{0, 0, 1}, V3{0, 0, -1}})
        lights.push_back(lamp(Kind::OmniFace, {1, 0.5f, 12}, 5.0f, camera.direction(axis), 0.4f));
    const auto block = build(camera, lights);
    // The narrow cone keeps clearly less than the ball of the same range.
    const auto ball = build(camera, {lamp(Kind::Point, {-2, 1, 8}, 6.0f)});
    CHECK(tilesWith(block, 0) < tilesWith(ball, 0) * 3 / 4);
    // A face keeps less than the whole lamp.
    const auto omni = build(camera, {lamp(Kind::Point, {1, 0.5f, 12}, 5.0f)});
    std::uint32_t faces = 0;
    for (std::uint32_t row = 3; row < 9; ++row)
    {
        CHECK(tilesWith(block, row) <= tilesWith(omni, 0));
        faces += tilesWith(block, row) < tilesWith(omni, 0) ? 1u : 0u;
    }
    CHECK(faces >= 4);
    CHECK(checkLamps(camera, lights, block, 5) > 100);
}

TEST(LampMask, RandomLampsViewsAndJitter)
{
    std::mt19937 rng(77);
    const auto uniform = [&rng](float a, float b) { return std::uniform_real_distribution<float>(a, b)(rng); };
    std::uint32_t reached = 0;
    for (int trial = 0; trial < 12; ++trial)
    {
        const Camera camera(uniform(-3.1f, 3.1f), uniform(-1.2f, 1.2f), uniform(-0.001f, 0.001f), uniform(-0.001f, 0.001f));
        std::vector<Light> lights;
        for (int i = 0; i < 24; ++i)
        {
            const V3 at{uniform(-25, 25), uniform(-12, 12), uniform(-10, 60)};
            const float range = std::exp(uniform(std::log(0.4f), std::log(40.0f)));
            const V3 direction{uniform(-1, 1), uniform(-1, 1), uniform(-1, 1) + 0.01f};
            const int kind = i % 3;
            if (kind == 0)
                lights.push_back(lamp(Kind::Point, at, range));
            else if (kind == 1)
                lights.push_back(lamp(Kind::Spot, at, range, direction, uniform(-0.3f, 0.999f)));
            else
                for (const V3 axis : {V3{1, 0, 0}, V3{0, -1, 0}, V3{0, 0, 1}})
                    lights.push_back(lamp(Kind::OmniFace, at, range, camera.direction(axis), 0.4f));
        }
        const std::uint32_t edge = 16u << (trial % 3);
        reached += checkLamps(camera, lights, build(camera, lights, edge), 100 + trial);
    }
    CHECK(reached > 20000);
}

// A scope's view: a few degrees wide, a small square target that is no multiple of the tile.
TEST(LampMask, ScopeViewProjection)
{
    Camera camera(0.7f, -0.05f, 0.0007f, -0.0004f);
    camera.lens(0.04f, 900, 900);
    const std::vector<Light> lights{lamp(Kind::Point, {0, 0, 150}, 8.0f), lamp(Kind::Point, {3, -2, 80}, 4.0f),
        lamp(Kind::Point, {12, 0, 100}, 3.0f), // outside the scope
        lamp(Kind::Spot, {-4, 5, 120}, 15.0f, {0.2f, -1, 0}, 0.8f), lamp(Kind::Point, {0, 0, 1}, 3.0f),
        lamp(Kind::OmniFace, {2, 1, 60}, 6.0f, camera.direction({0, 0, 1}), 0.4f)};
    const auto block = build(camera, lights);
    CHECK_EQ(block[1], 29u);
    CHECK_EQ(tilesWith(block, 2), 0u);
    CHECK(tilesWith(block, 1) > 0 && tilesWith(block, 1) < 29u * 29u);
    CHECK(checkLamps(camera, lights, block, 8) > 100);
}

// Spots and faces are tested at P + 0.015 * N, so a pixel just outside their range can be lit.
TEST(LampMask, TheNormalOffsetReachesPastTheRange)
{
    const Camera camera(0.2f, 0.1f);
    const masks::Axes axes(camera.view);
    std::vector<Light> lights{lamp(Kind::Spot, {-1, 0, 6}, 2.0f, {0, 0, 1}, -0.9f),
        lamp(Kind::OmniFace, {1, 0, 9}, 3.0f, camera.direction({0, 0, 1}), 0.4f),
        lamp(Kind::OmniFace, {1, 0, 9}, 3.0f, camera.direction({1, 0, 0}), 0.4f)};
    const auto block = build(camera, lights);
    std::mt19937 rng(9);
    std::uniform_real_distribution<float> around(-1.0f, 1.0f);
    std::uint32_t reached = 0, missed = 0;
    for (std::uint32_t i = 0; i < lights.size(); ++i)
        for (int k = 0; k < 20000; ++k)
        {
            const V3 random{around(rng), around(rng), around(rng)};
            if (dot(random, random) < 0.01f)
                continue;
            const V3 away = unit(random);
            const float distance = 0.95f * lights[i].range + 0.0148f; // outside without the offset
            const V3 p = V3{lights[i].position[0], lights[i].position[1], lights[i].position[2]} + away * distance;
            std::uint32_t x = 0, y = 0;
            if (!camera.pixel(p, x, y))
                continue;
            const V3 q = camera.position(x, y, p.z);
            const V3 offset = q - V3{lights[i].position[0], lights[i].position[1], lights[i].position[2]};
            if (!reaches(axes, lights[i], q, unit(offset) * -1.0f))
                continue;
            ++reached;
            missed += masks::test(block.data(), x, y, p.z, i) ? 0u : 1u;
        }
    CHECK(reached > 1000);
    CHECK_EQ(missed, 0u);
}

TEST(LampMask, MoreLampsThanBitsInAWord)
{
    const Camera camera;
    std::vector<Light> lights;
    for (int i = 0; i < 70; ++i) // a row of small lamps from left to right
        lights.push_back(lamp(Kind::Point, {-17.5f + 0.5f * float(i), 0, 20}, 0.5f));
    const auto block = build(camera, lights);
    CHECK_EQ(block[2], 3u);
    std::uint32_t x = 0, y = 0;
    for (const std::uint32_t row : {31u, 32u, 35u, 63u, 64u})
    {
        CHECK(camera.pixel({lights[row].position[0], 0, 20}, x, y));
        CHECK(masks::test(block.data(), x, y, 20.0f, row));
        CHECK(!masks::test(block.data(), x, y, 20.0f, (row + 32) % 70));
    }
    CHECK(!masks::test(block.data(), 1280, 720, 20.0f, 96)); // past the words
    CHECK(checkLamps(camera, lights, block, 6) > 0);
}

// The positive control of the in-game check: one lamp's bits cleared, and exactly that lamp is missed.
TEST(LampMask, AClearedLampIsFound)
{
    const Camera camera;
    const std::vector<Light> lights{lamp(Kind::Point, {-6, 0, 12}, 2.0f), lamp(Kind::Point, {1, 0, 10}, 5.0f),
        lamp(Kind::Point, {7, 0, 14}, 2.0f)};
    auto block = build(camera, lights);
    masks::clearRow(block.data(), 1);
    masks::clearRow(block.data(), 40); // past the words: nothing happens
    const masks::Axes axes(camera.view);
    std::uint32_t missed[3]{};
    for (std::uint32_t y = 0; y < camera.height; y += 16)
        for (std::uint32_t x = 0; x < camera.width; x += 16)
            for (float depth = 8.0f; depth < 18.0f; depth += 0.5f)
                for (std::uint32_t i = 0; i < 3; ++i)
                    if (reaches(axes, lights[i], camera.position(x, y, depth), {0, 0, -1}))
                        missed[i] += masks::test(block.data(), x, y, depth, i) ? 0u : 1u;
    CHECK_EQ(missed[0], 0u);
    CHECK(missed[1] > 0u);
    CHECK_EQ(missed[2], 0u);
}

// The control clears the lamp that lit the most pixels of an earlier view; its row may have moved.
TEST(LampMask, TheSameLampOfALaterView)
{
    const Light wall = lamp(Kind::Point, {4, 1, 9}, 3.0f);
    const Light front = lamp(Kind::OmniFace, {1, 2, 3}, 5.0f, {0, 0, 1}, 0.4f);
    const Light right = lamp(Kind::OmniFace, {1, 2, 3}, 5.0f, {1, 0, 0}, 0.4f);
    const std::vector<Light> lights{lamp(Kind::Point, {1, 2, 3}, 5.0f), right, wall, front};
    CHECK_EQ(masks::sameLamp(lights.data(), 4, front), 3);
    CHECK_EQ(masks::sameLamp(lights.data(), 4, right), 1);
    CHECK_EQ(masks::sameLamp(lights.data(), 4, lamp(Kind::Point, {4.1f, 1, 9}, 3.0f)), 2); // moved a little
    CHECK_EQ(masks::sameLamp(lights.data(), 4, lamp(Kind::Point, {4, 1, 12}, 3.0f)), -1);
    CHECK_EQ(masks::sameLamp(lights.data(), 2, wall), -1);
}

// The counters exist in the check build only, as the raw UAV at u1 that the root signature binds.
TEST(LampMask, OnlyTheCheckBuildWritesCounters)
{
    const auto uavs = [](const char* defines)
    {
        const std::string text = std::string(defines) + level_gbuffer::source + "\n" + level_deferred::source;
        Microsoft::WRL::ComPtr<ID3DBlob> code, errors;
        CHECK(SUCCEEDED(D3DCompile(text.data(), text.size(), "r5_deferred", nullptr, nullptr, "PSAccum", "ps_5_0",
            D3DCOMPILE_ENABLE_STRICTNESS | D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &code, &errors)));
        std::uint32_t found = 0;
        Microsoft::WRL::ComPtr<ID3D11ShaderReflection> reflection;
        if (!code || FAILED(D3DReflect(code->GetBufferPointer(), code->GetBufferSize(), IID_PPV_ARGS(&reflection))))
            return 99u;
        D3D11_SHADER_DESC desc{};
        reflection->GetDesc(&desc);
        for (UINT i = 0; i < desc.BoundResources; ++i)
        {
            D3D11_SHADER_INPUT_BIND_DESC bind{};
            reflection->GetResourceBindingDesc(i, &bind);
            if (bind.Type != D3D_SIT_UAV_RWBYTEADDRESS)
                continue;
            ++found;
            CHECK_EQ(bind.BindPoint, 1u);
            CHECK_EQ(bind.Dimension, D3D_SRV_DIMENSION_BUFFER);
        }
        return found;
    };
    CHECK_EQ(uavs(""), 0u);
    CHECK_EQ(uavs("#define N7_LAMP_EARLY 1\n#define N7_LAMP_MASK 1\n"), 0u);
    CHECK_EQ(uavs("#define N7_LAMP_EARLY 1\n#define N7_LAMP_MASK 1\n#define N7_LAMP_MASK_CHECK 1\n"), 1u);
}

TEST(LampMask, LargerTilesWhenTheRoomIsSmall)
{
    const Camera camera;
    std::vector<Light> lights;
    for (int i = 0; i < 1024; ++i)
        lights.push_back(lamp(Kind::Point, {float(i % 32) - 16.0f, float(i / 32 % 16) - 8.0f, 25}, 1.0f));
    const auto block = build(camera, lights, 32, 32768);
    CHECK(block[0] > 32u);
    CHECK_EQ(block[2], 32u);
    CHECK(block.size() <= 32768u);
    CHECK(checkLamps(camera, lights, block, 7) > 0);

    // One tile for the whole screen still fits the smallest block; less than that is refused.
    const auto one = build(camera, lights, 32, 4 + 129 * 32 + 4);
    CHECK_EQ(one[1], 1u);
    masks::Builder builder;
    std::vector<std::uint32_t> out{42u};
    CHECK(!builder.append(out, lights.data(), 1024, camera.screen(), 100));
    CHECK(out == std::vector<std::uint32_t>{42u});
}

TEST(LampMask, BlocksFollowEachOtherAndNoLampsIsAHeaderOnly)
{
    const Camera camera;
    const Light light = lamp(Kind::Point, {0, 0, 10}, 3.0f);
    masks::Builder builder;
    std::vector<std::uint32_t> out;
    CHECK(builder.append(out, &light, 1, camera.screen(), 1u << 20));
    const std::size_t first = out.size();
    CHECK(first % 4 == 0);
    CHECK(builder.append(out, nullptr, 0, camera.screen(), 1u << 20));
    CHECK_EQ(out.size(), first + 4);
    CHECK_EQ(out[first], masks::kTileEdge);
    CHECK_EQ(out[first + 2], 0u);
    CHECK(builder.append(out, &light, 1, camera.screen(), 1u << 20));
    CHECK(masks::test(out.data() + first + 4, 1280, 720, 10.0f, 0));

    // The shader's index is relative to its batch: bit 0 is the first row the block was built from.
    const std::vector<Light> lights{lamp(Kind::Point, {-6, 0, 10}, 1.0f), lamp(Kind::Point, {6, 0, 10}, 1.0f)};
    out.clear();
    CHECK(builder.append(out, lights.data() + 1, 1, camera.screen(), 1u << 20));
    std::uint32_t x = 0, y = 0;
    CHECK(camera.pixel({6, 0, 10}, x, y));
    CHECK(masks::test(out.data(), x, y, 10.0f, 0));
    CHECK(camera.pixel({-6, 0, 10}, x, y));
    CHECK(!masks::test(out.data(), x, y, 10.0f, 0));
}
