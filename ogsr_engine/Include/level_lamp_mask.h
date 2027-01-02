#pragma once
// Lamp masks (N9 candidate 9): which lamp rows of one batch can light which part of the screen.
// Author: Claude Sonnet 5.6 (claude-sonnet-5-6), 2 January 2027.
//
// Standard library and level_lighting.h only, no D3D or Vulkan types, so either renderer can use it.
//
// One block per lamp batch, in 32-bit words:
//   [tile edge in pixels, tiles across, words per mask, 0]
//   kDepthBins masks, one per depth bin
//   tiles across * tiles down masks, row by row
// Bit i of a mask is row i of the batch, so a shader that walks the set bits from the lowest one
// adds the lamps in their original order. A pixel takes the AND of its tile's and its depth's
// mask. The masks only ever say "too near": a lamp that can change a pixel has its bit in both.
//
// What "can change a pixel" means, as PSAccum in level_deferred_shader.h decides it: P is the
// position rebuilt from the pixel and its stored view depth; the lamp is tested at P (point lamps)
// or P + 0.015 * N (spot and omni faces), inside 0.95 * range, inside the cone of a spot, and on
// the side of the dominant world axis for a face of a point lamp with shadows. N is unit length.
//
// The tile part is the screen rectangle of the lamp's volume, found with the planes of the tile
// columns and rows, so it stays right for volumes that cross the camera plane or lie behind it.
// The depth part is the volume's view depth range. Depth bins come from the float's bits (eight
// per doubling of the depth), so the CPU and the shader get the same bin without rounding.

#include "level_lighting.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace level_lamp_mask
{
// Console r5_zero_lamps and -r5_zero_lamps, both only with -r5_diag: the lamp loop gets no rows.
// Uploads, shadow draws, cones and the sun stay, so the GPU time saved is the upper limit of culling
// lamps from the loop. The main thread copies it into the view it finishes (level_view::View).
inline int zeroLamps = 0;

inline constexpr std::uint32_t kTileEdge = 32;
inline constexpr std::uint32_t kDepthBins = 128;
inline constexpr std::uint32_t kDepthShift = 20; // float bits -> eight bins per doubling
inline constexpr std::uint32_t kDepthBase = 0x3E800000u >> kDepthShift; // 0.25 m is bin 0
static_assert(kDepthBase == 1000u, "PSAccum subtracts this number");
inline constexpr std::uint32_t kHeaderWords = 4;

// The counters of the checking mode, one set per batch: word 0 counts the lamp hits that the masks
// missed, word 1 + row the pixels that the row adds light to.
inline constexpr std::uint32_t kCheckRows = 1024;
inline constexpr std::uint32_t kCheckStride = 4112; // bytes; a multiple of 16
static_assert(kCheckStride >= (1 + kCheckRows) * 4);

// The shader's bin of a pixel's view depth (> 0).
inline std::uint32_t depthBin(float z) noexcept
{
    const auto raw = static_cast<std::int32_t>(std::bit_cast<std::uint32_t>(z) >> kDepthShift);
    return static_cast<std::uint32_t>(
        std::clamp(raw - static_cast<std::int32_t>(kDepthBase), 0, static_cast<std::int32_t>(kDepthBins) - 1));
}

// The view's matrices are row-major with row vectors, as in level_lighting::Stream.
struct Screen
{
    const float* view = nullptr;
    const float* projection = nullptr;
    std::uint32_t width = 0;
    std::uint32_t height = 0;
};

// A lamp's volume in view space: a ball, and for spots and faces also a convex set of points around
// the lit part of that ball. The volume is what both of them hold, grown by slack.
struct Shape
{
    float center[3]{};
    float radius = 0.0f; // includes slack
    float slack = 0.0f; // normal offset of the shader and rounding
    std::uint32_t points = 0;
    float point[9][3]{};
};

// Inverse of the view rotation: a world offset w is the view offset w0*col0 + w1*col1 + w2*col2.
struct Axes
{
    float column[3][3]{};
    const float* view = nullptr;

    explicit Axes(const float* matrix) noexcept : view(matrix)
    {
        const float* const r0 = matrix;
        const float* const r1 = matrix + 4;
        const float* const r2 = matrix + 8;
        const auto cross = [](const float* a, const float* b, float* out) noexcept {
            out[0] = a[1] * b[2] - a[2] * b[1];
            out[1] = a[2] * b[0] - a[0] * b[2];
            out[2] = a[0] * b[1] - a[1] * b[0];
        };
        cross(r1, r2, column[0]);
        cross(r2, r0, column[1]);
        cross(r0, r1, column[2]);
        const float det = r0[0] * column[0][0] + r0[1] * column[0][1] + r0[2] * column[0][2];
        const float inverse = det != 0.0f ? 1.0f / det : 0.0f;
        for (auto& c : column)
            for (float& v : c)
                v *= inverse;
    }

    // The shader's N7FaceId(N7ToWorld(d)): axis * 2 + negative, ties X before Y before Z.
    int face(const float* d) const noexcept
    {
        float w[3];
        for (int j = 0; j < 3; ++j)
            w[j] = d[0] * view[j * 4] + d[1] * view[j * 4 + 1] + d[2] * view[j * 4 + 2];
        const float ax = std::fabs(w[0]), ay = std::fabs(w[1]), az = std::fabs(w[2]);
        int axis = 0;
        if (ay > ax && ay >= az)
            axis = 1;
        else if (az > ax && az > ay)
            axis = 2;
        return axis * 2 + (w[axis] < 0.0f ? 1 : 0);
    }
};

inline Shape shapeOf(const level_lighting::Light& light, const Axes& axes) noexcept
{
    Shape s;
    for (int i = 0; i < 3; ++i)
        s.center[i] = light.position[i];
    // Point lamps are tested at P, the others at P + 0.015 * N; the rest is rounding.
    s.slack = light.kind == level_lighting::Kind::Point ? 0.005f : 0.022f;
    const float reach = (1.0f / std::sqrt(light.invRange2)) * 1.0005f + 0.002f;
    s.radius = reach + s.slack;
    const auto add = [&s](float x, float y, float z) noexcept {
        float* const p = s.point[s.points++];
        p[0] = x;
        p[1] = y;
        p[2] = z;
    };
    if (light.kind == level_lighting::Kind::OmniFace)
    {
        // The face holds the offsets whose dominant world axis is the face's own: a square pyramid.
        const int face = axes.face(light.direction);
        const int a = face / 2, b = (a + 1) % 3, c = (a + 2) % 3;
        const float sign = (face & 1) ? -reach : reach;
        add(s.center[0], s.center[1], s.center[2]);
        for (const float u : {-reach, reach})
            for (const float v : {-reach, reach})
            {
                float p[3];
                for (int i = 0; i < 3; ++i)
                    p[i] = s.center[i] + axes.column[a][i] * sign + axes.column[b][i] * u + axes.column[c][i] * v;
                add(p[0], p[1], p[2]);
            }
    }
    else if (light.kind == level_lighting::Kind::Spot)
    {
        // The shader's gate is dot(unit offset, direction) >= cosHalf; direction is unit within 1e-4.
        const float cosine = std::clamp(light.cosHalf - 0.0003f, -1.0f, 1.0f);
        const float* const d = light.direction;
        const float length = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
        if (cosine > 0.25f && length > 0.0f) // wider cones stay the ball
        {
            const float axis[3] = {d[0] / length, d[1] / length, d[2] / length};
            const float side[3] = {std::fabs(axis[0]) < 0.9f ? 1.0f : 0.0f, std::fabs(axis[0]) < 0.9f ? 0.0f : 1.0f, 0.0f};
            float u[3] = {axis[1] * side[2] - axis[2] * side[1], axis[2] * side[0] - axis[0] * side[2],
                axis[0] * side[1] - axis[1] * side[0]};
            const float ul = std::sqrt(u[0] * u[0] + u[1] * u[1] + u[2] * u[2]);
            for (float& v : u)
                v /= ul;
            const float v[3] = {axis[1] * u[2] - axis[2] * u[1], axis[2] * u[0] - axis[0] * u[2],
                axis[0] * u[1] - axis[1] * u[0]};
            // An octagon around the circle at distance reach along the axis: 1 / cos(22.5 degrees).
            const float rim = reach * std::sqrt(1.0f - cosine * cosine) / cosine * 1.0824f;
            constexpr float kTurn[8][2] = {{1.0f, 0.0f}, {0.70710678f, 0.70710678f}, {0.0f, 1.0f},
                {-0.70710678f, 0.70710678f}, {-1.0f, 0.0f}, {-0.70710678f, -0.70710678f}, {0.0f, -1.0f},
                {0.70710678f, -0.70710678f}};
            add(s.center[0], s.center[1], s.center[2]);
            for (const auto& turn : kTurn)
            {
                float p[3];
                for (int i = 0; i < 3; ++i)
                    p[i] = s.center[i] + axis[i] * reach + (u[i] * turn[0] + v[i] * turn[1]) * rim;
                add(p[0], p[1], p[2]);
            }
        }
    }
    return s;
}

// A plane through the eye with the unit normal (across * x, up * y, depth * z): true when the whole
// volume is on its negative side.
inline bool outside(const Shape& s, float nx, float ny, float nz) noexcept
{
    if (nx * s.center[0] + ny * s.center[1] + nz * s.center[2] < -s.radius)
        return true;
    if (!s.points)
        return false;
    for (std::uint32_t k = 0; k < s.points; ++k)
        if (nx * s.point[k][0] + ny * s.point[k][1] + nz * s.point[k][2] >= -s.slack)
            return false;
    return true;
}

// Rows and columns of tiles, and the depth bins, that the volume can reach. Empty when none.
struct Reach
{
    std::uint32_t left = 1, right = 0, top = 1, bottom = 0, nearBin = 1, farBin = 0;
    bool empty() const noexcept { return left > right || top > bottom || nearBin > farBin; }
};

// The builder keeps its working memory from frame to frame.
class Builder
{
public:
    // Appends the block of lights[0, count) to out, which grows by a multiple of four words. The tile
    // edge doubles until the block fits maxWords. False, and out unchanged, when no edge fits or the
    // view is unusable; a caller then draws without masks.
    bool append(std::vector<std::uint32_t>& out, const level_lighting::Light* lights, std::uint32_t count,
        const Screen& screen, std::size_t maxWords, std::uint32_t edge = kTileEdge)
    {
        if (!screen.view || !screen.projection || !screen.width || !screen.height || !edge || (count && !lights))
            return false;
        const float p00 = screen.projection[0], p11 = screen.projection[5];
        const float p20 = screen.projection[8], p21 = screen.projection[9];
        if (!(p00 > 0.0f) || !(p11 > 0.0f))
            return false;
        const std::uint32_t words = (count + 31u) / 32u;
        std::uint32_t across = 0, down = 0;
        std::size_t size = 0;
        for (;; edge *= 2)
        {
            across = (screen.width + edge - 1) / edge;
            down = (screen.height + edge - 1) / edge;
            size = kHeaderWords + (static_cast<std::size_t>(kDepthBins) + static_cast<std::size_t>(across) * down) * words;
            size = (size + 3) & ~static_cast<std::size_t>(3);
            if (size <= maxWords)
                break;
            if (across == 1 && down == 1)
                return false;
        }

        // The planes of the tile borders. NDC x = (x * p00 + z * p20 + p30) / z; moving the lamp by
        // p30 / p00 (and p31 / p11) puts the jitter's translation away, and the planes go through the eye.
        columns_.resize(across);
        for (std::uint32_t t = 0; t < across; ++t)
        {
            const float lo = 2.0f * static_cast<float>(t * edge) / static_cast<float>(screen.width) - 1.0f;
            const float hi =
                2.0f * static_cast<float>(std::min((t + 1) * edge, screen.width)) / static_cast<float>(screen.width) - 1.0f;
            columns_[t] = border(p00, p20, lo, hi);
        }
        rows_.resize(down);
        for (std::uint32_t t = 0; t < down; ++t)
        {
            const float hi = 1.0f - 2.0f * static_cast<float>(t * edge) / static_cast<float>(screen.height);
            const float lo =
                1.0f - 2.0f * static_cast<float>(std::min((t + 1) * edge, screen.height)) / static_cast<float>(screen.height);
            rows_[t] = border(p11, p21, lo, hi);
        }

        const std::size_t base = out.size();
        out.resize(base + size, 0u);
        out[base] = edge;
        out[base + 1] = across;
        out[base + 2] = words;
        std::uint32_t* const bins = out.data() + base + kHeaderWords;
        std::uint32_t* const tiles = bins + static_cast<std::size_t>(kDepthBins) * words;

        const Axes axes(screen.view);
        const float shiftX = screen.projection[12] / p00, shiftY = screen.projection[13] / p11;
        for (std::uint32_t i = 0; i < count; ++i)
        {
            Shape shape = shapeOf(lights[i], axes);
            shape.center[0] += shiftX;
            shape.center[1] += shiftY;
            for (std::uint32_t k = 0; k < shape.points; ++k)
            {
                shape.point[k][0] += shiftX;
                shape.point[k][1] += shiftY;
            }
            const Reach reach = reachOf(shape);
            if (reach.empty())
                continue;
            const std::uint32_t word = i / 32u, bit = 1u << (i % 32u);
            for (std::uint32_t b = reach.nearBin; b <= reach.farBin; ++b)
                bins[static_cast<std::size_t>(b) * words + word] |= bit;
            for (std::uint32_t y = reach.top; y <= reach.bottom; ++y)
                for (std::uint32_t x = reach.left; x <= reach.right; ++x)
                    tiles[(static_cast<std::size_t>(y) * across + x) * words + word] |= bit;
        }
        return true;
    }

private:
    // The two planes of one column or row: (low.a, low.z) keeps NDC >= lo, (high.a, high.z) NDC <= hi.
    struct Border
    {
        float lowA, lowZ, highA, highZ;
    };

    static Border border(float scale, float offset, float lo, float hi) noexcept
    {
        const float low = 1.0f / std::sqrt(scale * scale + (offset - lo) * (offset - lo));
        const float high = 1.0f / std::sqrt(scale * scale + (hi - offset) * (hi - offset));
        return {scale * low, (offset - lo) * low, -scale * high, (hi - offset) * high};
    }

    Reach reachOf(const Shape& shape) const noexcept
    {
        Reach reach;
        // View depth first: nothing at or behind the camera plane is drawn.
        float lo = shape.center[2] - shape.radius, hi = shape.center[2] + shape.radius;
        if (shape.points)
        {
            float first = shape.point[0][2], last = shape.point[0][2];
            for (std::uint32_t k = 1; k < shape.points; ++k)
            {
                first = std::min(first, shape.point[k][2]);
                last = std::max(last, shape.point[k][2]);
            }
            lo = std::max(lo, first - shape.slack);
            hi = std::min(hi, last + shape.slack);
        }
        if (!(hi > 0.0f))
            return reach;
        reach.nearBin = lo > 0.0f ? depthBin(lo * 0.9999f) : 0u;
        reach.farBin = depthBin(hi * 1.0001f);

        span(columns_, shape, true, reach.left, reach.right);
        if (reach.left <= reach.right)
            span(rows_, shape, false, reach.top, reach.bottom);
        return reach;
    }

    static void span(const std::vector<Border>& borders, const Shape& shape, bool column, std::uint32_t& first,
        std::uint32_t& last) noexcept
    {
        const auto missed = [&](const Border& b) noexcept {
            return column ? outside(shape, b.lowA, 0.0f, b.lowZ) || outside(shape, b.highA, 0.0f, b.highZ)
                          : outside(shape, 0.0f, b.lowA, b.lowZ) || outside(shape, 0.0f, b.highA, b.highZ);
        };
        const auto count = static_cast<std::uint32_t>(borders.size());
        std::uint32_t a = 0;
        while (a < count && missed(borders[a]))
            ++a;
        if (a == count)
            return;
        std::uint32_t b = count - 1;
        while (b > a && missed(borders[b]))
            --b;
        first = a;
        last = b;
    }

    std::vector<Border> columns_, rows_;
};

// What PSAccum reads for one pixel: the word of the tile and of the depth bin, ANDed.
inline bool test(const std::uint32_t* block, std::uint32_t x, std::uint32_t y, float depth, std::uint32_t row) noexcept
{
    const std::uint32_t edge = block[0], across = block[1], words = block[2];
    const std::uint32_t word = row / 32u;
    if (word >= words)
        return false;
    const std::size_t bin = static_cast<std::size_t>(depthBin(depth)) * words + word;
    const std::size_t tile = (kDepthBins + static_cast<std::size_t>(y / edge) * across + x / edge) * words + word;
    return ((block[kHeaderWords + bin] & block[kHeaderWords + tile]) >> (row % 32u)) & 1u;
}

// Positive control of the checking mode: clears the row's bit in every depth bin, so every pixel it
// reaches misses it.
inline void clearRow(std::uint32_t* block, std::uint32_t row) noexcept
{
    const std::uint32_t words = block[2];
    if (row / 32u >= words)
        return;
    for (std::uint32_t b = 0; b < kDepthBins; ++b)
        block[kHeaderWords + static_cast<std::size_t>(b) * words + row / 32u] &= ~(1u << (row % 32u));
}

// The row of lights[0, count) that is the lamp of an earlier view: the same kind, within half a
// metre, the nearest in place and direction (the faces of one point lamp share a place). -1 if none.
inline int sameLamp(const level_lighting::Light* lights, std::uint32_t count, const level_lighting::Light& lamp) noexcept
{
    int row = -1;
    float nearest = 0.25f;
    for (std::uint32_t i = 0; i < count; ++i)
    {
        if (lights[i].kind != lamp.kind)
            continue;
        float distance = 0.0f;
        for (int a = 0; a < 3; ++a)
        {
            const float place = lights[i].position[a] - lamp.position[a];
            const float turn = lights[i].direction[a] - lamp.direction[a];
            distance += place * place + turn * turn;
        }
        if (distance < nearest)
        {
            nearest = distance;
            row = static_cast<int>(i);
        }
    }
    return row;
}
} // namespace level_lamp_mask
