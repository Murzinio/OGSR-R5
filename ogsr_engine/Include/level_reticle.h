#pragma once
// R5 DX12 and R5 Vulkan versions combined by Claude Sonnet 5.6 (claude-sonnet-5-6).

#include "shader_stage.h"
// Portable 3DSS reticle stream and CPU geometry helpers. The stock collector
// uses the original VS vertices for the native scope-depth pass.
// The sight colour draw is hybrid-only: native-only recordReticle returns
// before composition, while recordDeferredView draws the stock scope depth.
// An inactive stream is skipped; the second view keeps its own targets and
// the lens samples the fallback scope texture. Invalid streams fail validation.
//
// Vulkan rules (level_rules.h): the original 3dss.s binds VS/PS only, with no
// geometry shader and no SUSAT/PSO variant, and that renderer draws no scope.
// So geometry passes through unchanged, and only rigid "3dss_reticle" and
// "3dss_reticle_0" passes are accepted.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "level_rules.h"

namespace level_reticle {

// The main view's ACES CDL, for the scope samples the lens shader reads.
struct ScopeGrade
{
    float color[3];
    float exposure;
    float saturation;
};

// Geometry-branch words: mark cutoff, lens-scale gate, degeneracy floor, rim ratio, bezel width.
inline constexpr float kMarkedUvXThreshold = 1.5f;
inline constexpr float kFlagThreshold = 0.5f;
inline constexpr float kScaleThreshold = 1.001f;
inline constexpr float kDegenerateUvDet = 1e-8f;
inline constexpr float kUvToRimRatio = 0.5f / 0.48f;
inline constexpr float kSusatBezelThick = 0.25f;

// Two floats for UV and clip math.
struct Vec2 {
    float x = 0.f;
    float y = 0.f;
};

// Three floats for positions and directions.
struct Vec3 {
    float x = 0.f;
    float y = 0.f;
    float z = 0.f;
};

// Four floats for planes, params and homogeneous positions.
struct Vec4 {
    float x = 0.f;
    float y = 0.f;
    float z = 0.f;
    float w = 0.f;
};

// Mirrors struct vf in 3dss_reticle.gs and 3dss_reticle_susat.gs.
struct Vertex {
    Vec4 hpos{}; // SV_Position
    Vec2 tc0{};  // TEXCOORD0
    Vec3 w_P{};  // POSITION0
    Vec3 w_T{};  // TANGENT0
    Vec3 w_B{};  // BINORMAL0
    Vec3 w_N{};  // NORMAL0
    Vec3 v_P{};  // POSITION1
    Vec3 v_T{};  // TANGENT1
    Vec3 v_B{};  // BINORMAL1
    Vec3 v_N{};  // NORMAL1
};

enum class Variant {
    Standard, // 3dss_reticle.gs
    Susat,    // 3dss_reticle_susat.gs
};

// Per-triangle verdict: dropped, kept, or lens-expanded.
enum class Outcome {
    Discard,
    Pass,
    Expand,
};

// Which geometry rule decided the triangle.
enum class Branch {
    InvalidInput,
    MarkedDiscard,
    MarkedPass,
    ScaleDisabledOrUnity,
    DegenerateUv,
    ExpandBezel,
    Pass, // Vulkan rules: passed through
};

// Geometry transform inputs retained for the collector and R4 compatibility.
struct Params {
    Variant variant = Variant::Standard;
    // s3ds_pip_params:
    //   x > 0.5 -> discard triangles with any vertex tc0.x > 1.5
    //   y > 0.5 -> enable lens scaling when w > 1.001
    //   z       -> unused by .gs, preserved for 1:1 uniform mapping
    //   w       -> scale K
    Vec4 pipParams{};
    // Legacy eyecup fields retained for stream validation.
    float eyecupCW = 0.f;
    float eyecupFitZ = 0.f;
};

// One triangle's verdict with its outputs for the caller.
struct Result {
    Outcome outcome = level_rules::vulkan() ? Outcome::Pass : Outcome::Discard;
    Branch branch = Branch::InvalidInput;
    std::array<Vertex, 3> out{};
    float scaleK = 1.f;
    float meshScale = 0.f;
    float detUv = 0.f;
    float w0 = 0.f;
    float w1 = 0.f;
    float w2 = 0.f;
    Vec4 hposCenter{};
    Vec3 vPCenter{};
    Vec3 wPCenter{};
};

// Accepted/discarded/expanded triangle counts of one list.
struct BatchStats {
    std::size_t inputTriangles = 0;
    std::size_t discarded = 0;
    std::size_t passed = 0;
    std::size_t expanded = 0;
    std::size_t emittedVertices = 0;
};

// Normalized UV bounds (u0, v0, u1, v1) for the R4 compatibility path.
// u1 < u0 indicates an inactive clamp (no-op sampling).
struct ClampRect {
    float u0 = 0.f;
    float v0 = 0.f;
    float u1 = -1.f;
    float v1 = -1.f;
};

// Both lanes are finite.
inline bool isFiniteVec2(const Vec2& v) {
    return std::isfinite(v.x) && std::isfinite(v.y);
}

// All three lanes are finite.
inline bool isFiniteVec3(const Vec3& v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

// All four lanes are finite.
inline bool isFiniteVec4(const Vec4& v) {
    return std::isfinite(v.x) && std::isfinite(v.y) &&
           std::isfinite(v.z) && std::isfinite(v.w);
}

// Every vertex lane is finite.
inline bool isFiniteVertex(const Vertex& v) {
    return isFiniteVec4(v.hpos) && isFiniteVec2(v.tc0) &&
           isFiniteVec3(v.w_P) && isFiniteVec3(v.w_T) &&
           isFiniteVec3(v.w_B) && isFiniteVec3(v.w_N) &&
           isFiniteVec3(v.v_P) && isFiniteVec3(v.v_T) &&
           isFiniteVec3(v.v_B) && isFiniteVec3(v.v_N);
}

// Clamps to [0,1].
inline float saturate(float x) {
    return x < 0.f ? 0.f : (x > 1.f ? 1.f : x);
}

// True for a known geometry variant.
inline bool validVariant(Variant v) {
    return v == Variant::Standard || (v == Variant::Susat && !level_rules::vulkan());
}

// Bezel mesh scale for one lens constant K; SUSAT keeps the eyepiece wall.
inline float computeBezelMeshScale(Variant variant, float K) {
    if (variant == Variant::Susat) {
        // Constant physical wall thickness matching the 1:1 SUSAT eyepiece ring.
        const float rimT = saturate((K - 1.f) / 0.08f);
        const float bezelExtra = (kSusatBezelThick * rimT) / K;
        return K * (1.f + bezelExtra) * kUvToRimRatio;
    }
    const float rimT = saturate((K - 1.f) / 0.12f);
    const float hardT = saturate((K - 1.35f) / 0.15f);
    const float bezelExtra = (0.09f + 0.04f * hardT) * rimT;
    return K * (1.f + bezelExtra) * kUvToRimRatio;
}

// Scales a position about the triangle centre.
inline Vec3 lerpScale3(const Vec3& center, const Vec3& v, float scale) {
    return Vec3{
        center.x + scale * (v.x - center.x),
        center.y + scale * (v.y - center.y),
        center.z + scale * (v.z - center.z),
    };
}

// Scales a homogeneous position about the centre.
inline Vec4 lerpScale4(const Vec4& center, const Vec4& v, float scale) {
    return Vec4{
        center.x + scale * (v.x - center.x),
        center.y + scale * (v.y - center.y),
        center.z + scale * (v.z - center.z),
        center.w + scale * (v.w - center.w),
    };
}

// Barycentric blend of three positions.
inline Vec3 bary3(float w0, const Vec3& a, float w1, const Vec3& b, float w2, const Vec3& c) {
    return Vec3{
        w0 * a.x + w1 * b.x + w2 * c.x,
        w0 * a.y + w1 * b.y + w2 * c.y,
        w0 * a.z + w1 * b.z + w2 * c.z,
    };
}

// Barycentric blend of three homogeneous positions.
inline Vec4 bary4(float w0, const Vec4& a, float w1, const Vec4& b, float w2, const Vec4& c) {
    return Vec4{
        w0 * a.x + w1 * b.x + w2 * c.x,
        w0 * a.y + w1 * b.y + w2 * c.y,
        w0 * a.z + w1 * b.z + w2 * c.z,
        w0 * a.w + w1 * b.w + w2 * c.w,
    };
}

// Evaluates one triangle against the exact branch order of 3dss_reticle.gs /
// 3dss_reticle_susat.gs. Returns false only on invalid/non-finite input or
// invalid output; valid Discard/Pass/Expand results all return true.
inline bool transformTriangle(const std::array<Vertex, 3>& in,
                              const Params& params,
                              Result& result,
                              std::string& error) {
    result = Result{};
    if (level_rules::vulkan()) {
        // No geometry shader: the VS output is the rasterizer input, whatever the pip uniforms hold.
        if (!isFiniteVec4(params.pipParams)) {
            error = "reticle_non_finite_params";
            return false;
        }
        for (const Vertex& v : in) {
            if (!isFiniteVertex(v)) {
                error = "reticle_non_finite_vertex";
                return false;
            }
        }
        result.outcome = Outcome::Pass;
        result.branch = Branch::Pass;
        result.out = in;
        return true;
    }
    if (!validVariant(params.variant)) {
        error = "reticle_bad_variant";
        return false;
    }
    if (!isFiniteVec4(params.pipParams)) {
        error = "reticle_non_finite_params";
        return false;
    }
    if (!std::isfinite(params.eyecupCW) || !std::isfinite(params.eyecupFitZ)) {
        error = "reticle_non_finite_eyecup";
        return false;
    }
    for (const Vertex& v : in) {
        if (!isFiniteVertex(v)) {
            error = "reticle_non_finite_vertex";
            return false;
        }
    }

    // Branch 1: any vertex with tc0.x > 1.5 marks this triangle.
    const bool marked = (in[0].tc0.x > kMarkedUvXThreshold) ||
                        (in[1].tc0.x > kMarkedUvXThreshold) ||
                        (in[2].tc0.x > kMarkedUvXThreshold);
    if (marked) {
        if (params.pipParams.x > kFlagThreshold) {
            result.outcome = Outcome::Discard;
            result.branch = Branch::MarkedDiscard;
            result.meshScale = 0.f;
            return true;
        }
        result.outcome = Outcome::Pass;
        result.branch = Branch::MarkedPass;
        result.out = in;
        result.meshScale = 1.f;
        return true;
    }

    // Branch 2: effective scale K.
    const float K = (params.pipParams.y > kFlagThreshold && params.pipParams.w > kScaleThreshold)
                        ? params.pipParams.w
                        : 1.f;
    result.scaleK = K;
    if (K <= kScaleThreshold) {
        result.outcome = Outcome::Pass;
        result.branch = Branch::ScaleDisabledOrUnity;
        result.out = in;
        result.meshScale = 1.f;
        return true;
    }

    // Branch 3: degenerate UV determinant check.
    const Vec2 du1{in[1].tc0.x - in[0].tc0.x, in[1].tc0.y - in[0].tc0.y};
    const Vec2 du2{in[2].tc0.x - in[0].tc0.x, in[2].tc0.y - in[0].tc0.y};
    const float det = du1.x * du2.y - du1.y * du2.x;
    result.detUv = det;
    if (std::fabs(det) < kDegenerateUvDet) {
        result.outcome = Outcome::Pass;
        result.branch = Branch::DegenerateUv;
        result.out = in;
        result.meshScale = 1.f;
        return true;
    }

    // Barycentric coordinates of UV (0.5, 0.5).
    const Vec2 u0d{in[0].tc0.x - 0.5f, in[0].tc0.y - 0.5f};
    const float w1 = -(u0d.x * du2.y - u0d.y * du2.x) / det;
    const float w2 = -(-u0d.x * du1.y + u0d.y * du1.x) / det;
    const float w0 = 1.f - w1 - w2;
    result.w0 = w0;
    result.w1 = w1;
    result.w2 = w2;

    // Branch 4: expand the geometry for callers that request a scale above unity.
    const float sMesh = computeBezelMeshScale(params.variant, K);
    const Branch branch = Branch::ExpandBezel;

    const Vec4 hposC = bary4(w0, in[0].hpos, w1, in[1].hpos, w2, in[2].hpos);
    const Vec3 vPC = bary3(w0, in[0].v_P, w1, in[1].v_P, w2, in[2].v_P);
    const Vec3 wPC = bary3(w0, in[0].w_P, w1, in[1].w_P, w2, in[2].w_P);
    if (!std::isfinite(w0) || !std::isfinite(w1) || !std::isfinite(w2) ||
        !std::isfinite(sMesh) || !isFiniteVec4(hposC) ||
        !isFiniteVec3(vPC) || !isFiniteVec3(wPC)) {
        error = "reticle_non_finite_result";
        return false;
    }

    result.outcome = Outcome::Expand;
    result.branch = branch;
    result.meshScale = sMesh;
    result.hposCenter = hposC;
    result.vPCenter = vPC;
    result.wPCenter = wPC;

    for (std::size_t i = 0; i < 3; ++i) {
        Vertex o = in[i]; // Preserves tc0, w_T/w_B/w_N, v_T/v_B/v_N verbatim.
        o.hpos = lerpScale4(hposC, in[i].hpos, sMesh);
        o.v_P = lerpScale3(vPC, in[i].v_P, sMesh);
        o.w_P = lerpScale3(wPC, in[i].w_P, sMesh);
        if (!isFiniteVertex(o)) {
            error = "reticle_non_finite_result";
            return false;
        }
        result.out[i] = o;
    }
    return true;
}

// Transforms a flat triangle list (vertexCount must be a multiple of 3).
// Discarded triangles are omitted from outVertices. On error, outVertices
// and stats are cleared so partial invalid geometry is never returned.
inline bool transformTriangles(const Vertex* inVertices,
                               std::size_t vertexCount,
                               const Params& params,
                               std::vector<Vertex>& outVertices,
                               BatchStats& stats,
                               std::string& error) {
    outVertices.clear();
    stats = BatchStats{};
    if ((vertexCount % 3) != 0) {
        error = "reticle_bad_triangle_count";
        return false;
    }
    if (vertexCount == 0) {
        return true;
    }
    if (!inVertices) {
        error = "reticle_null_input";
        return false;
    }
    outVertices.reserve(vertexCount);
    const std::size_t triCount = vertexCount / 3;
    stats.inputTriangles = triCount;
    for (std::size_t t = 0; t < triCount; ++t) {
        const std::array<Vertex, 3> tri{
            inVertices[t * 3 + 0],
            inVertices[t * 3 + 1],
            inVertices[t * 3 + 2],
        };
        Result r{};
        if (!transformTriangle(tri, params, r, error)) {
            outVertices.clear();
            stats = BatchStats{};
            return false;
        }
        if (r.outcome == Outcome::Discard) {
            ++stats.discarded;
            continue;
        }
        if (r.outcome == Outcome::Pass) {
            ++stats.passed;
        } else {
            ++stats.expanded;
        }
        outVertices.push_back(r.out[0]);
        outVertices.push_back(r.out[1]);
        outVertices.push_back(r.out[2]);
    }
    stats.emittedVertices = outVertices.size();
    return true;
}

// ---- UV bounds helpers ----

inline ClampRect inactiveClampRect() {
    return ClampRect{0.f, 0.f, -1.f, -1.f};
}

inline bool clampActive(const ClampRect& rect) {
    return std::isfinite(rect.u0) && std::isfinite(rect.v0) &&
           std::isfinite(rect.u1) && std::isfinite(rect.v1) &&
           rect.u1 >= rect.u0 && rect.v1 >= rect.v0;
}

inline bool validClampRect(const ClampRect& rect) {
    return clampActive(rect) &&
           rect.u0 >= 0.f && rect.v0 >= 0.f &&
           rect.u1 <= 1.f && rect.v1 <= 1.f;
}

// Applies a half-texel inset to normalized texture bounds
// [minU, minV, maxU, maxV]. Returns inactiveClampRect() if inputs are invalid
// or the inset collapses the rect.
inline ClampRect insetHalfTexelClampRect(int rtWidth, int rtHeight,
                                         float minU, float minV,
                                         float maxU, float maxV) {
    if (rtWidth <= 0 || rtHeight <= 0) {
        return inactiveClampRect();
    }
    if (!std::isfinite(minU) || !std::isfinite(minV) ||
        !std::isfinite(maxU) || !std::isfinite(maxV)) {
        return inactiveClampRect();
    }
    if (minU < 0.f || minV < 0.f || maxU > 1.f || maxV > 1.f) {
        return inactiveClampRect();
    }
    if (maxU < minU || maxV < minV) {
        return inactiveClampRect();
    }
    const float halfU = 0.5f / static_cast<float>(rtWidth);
    const float halfV = 0.5f / static_cast<float>(rtHeight);
    const ClampRect r{minU + halfU, minV + halfV, maxU - halfU, maxV - halfV};
    return validClampRect(r) ? r : inactiveClampRect();
}

inline Vec2 clampSampleUv(const ClampRect& rect, Vec2 uv) {
    if (!clampActive(rect)) {
        return uv;
    }
    const float u = uv.x < rect.u0 ? rect.u0 : (uv.x > rect.u1 ? rect.u1 : uv.x);
    const float v = uv.y < rect.v0 ? rect.v0 : (uv.y > rect.v1 ? rect.v1 : uv.y);
    return Vec2{u, v};
}

// ---- Live per-view scope draw export contract ----
// Self-contained CPU payload consumed by DX12 composition. No borrowed GPU
// pointers, no D3D11 readbacks, and no fabricated fallback geometry.

// Stream caps: draws, vertices per draw and visited passes.
inline constexpr std::size_t kMaxReticleDraws = 64u;
inline constexpr std::size_t kMaxReticleVerticesPerDraw = 65535u;
inline constexpr std::size_t kMaxReticleVisits = 256u;

// Which pixel shader a draw needs.
enum class PsVariant : std::uint8_t {
    Unknown = 0,
    Generic, // 3dss_reticle.ps
    Pso,     // 3dss_reticle_pso.ps (only when t_base contains "3dss_pso")
    Susat,   // 3dss_reticle_susat.ps (when t_base contains "susat")
};

// Where a draw's pixels come from.
enum class SourceMap : std::uint8_t {
    None = 0,
    ScopeHudSorted2, // E[4] ($user$generic_combine_scope)
    ScopeHudSorted,  // E[2] ($user$generic_combine)
};

// Why a draw was refused from the stream.
enum class RejectReason : std::uint8_t {
    None = 0,
    NullVisual,
    NullShaderElement,
    BadPassCount,
    ShaderMismatch,
    UnsupportedSkinMode,
    ReplicaMismatch,
    NonFiniteTransform,
    MissingTexture,
    MissingClamp,
    BadGeometry,
    Overflow,
    FrameMismatch,
    Reentry,
};

// Row-major 4x4 matrix for the CPU-side transforms.
struct Mat4 {
    float m[16]{};
};

// Actual s_base material texture identity and owned immutable CPU pixel data.
// ownedPixels may share ownership of an immutable cache entry via the
// std::shared_ptr aliasing constructor (zero-copy, never a borrowed pointer).
struct TextureIdentity {
    std::string name{};
    std::uint64_t hash = 0;
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::uint32_t mipCount = 0;
    std::uint32_t format = 0;
    std::uint32_t byteSize = 0;
    bool hasData = false;
    std::shared_ptr<const std::vector<std::uint8_t>> ownedPixels{};
};

// R4's values for the constants the compiled reticle shaders read beyond the exports.
struct R4Globals {
    bool valid = false; // native-only harvest
    Vec4 timers{}, fogParams{}, fogColor{}, ambient{}, hemiColor{}, sunColor{}, sunDir{};
    Vec4 eyePosition{}, screenParams{};
    std::array<Vec4, 8> eyecup{}; // PEC_C .. PEC_P
};

// One live scope draw: shaders, textures, matrices and the transformed vertices.
struct Draw {
    std::uint32_t ordinal = 0;
    float sortKey = 0.f;
    float ssa = 0.f;
    std::uint32_t object = 0;
    std::uint32_t child = 0;
    std::uint32_t bone = 0;
    std::uint32_t influences = 0; // 0 = RM_SINGLE (rigid one bone)
    std::uint64_t modelHash = 0;
    std::string modelName{};
    std::string vsName{};
    std::string gsName{};
    std::string psName{};
    Variant gsVariant = Variant::Standard;
    PsVariant psVariant = PsVariant::Unknown;
    TextureIdentity sBase{};
    TextureIdentity sInside{};
    Params params{};
    Mat4 world{};
    Mat4 view{};
    Mat4 projection{};
    Mat4 wv{};
    Mat4 wvp{};
    std::vector<Vertex> inputVertices{};
    std::vector<Vertex> vertices{};
    BatchStats stats{};
    Vec4 lMaterial{}; // R4 L_material of this draw
    // Further file textures of the R4 pass, by sampler name.
    std::vector<std::pair<std::string, TextureIdentity>> r4Textures{};
};

// Harvest totals of one collection pass.
struct Counts {
    std::uint32_t visited = 0;
    std::uint32_t skippedNonReticle = 0;
    std::uint32_t draws = 0;
    std::uint32_t rejected = 0;
    std::uint32_t inputTriangles = 0;
    std::uint32_t discardedTriangles = 0;
    std::uint32_t passedTriangles = 0;
    std::uint32_t expandedTriangles = 0;
    std::uint32_t emittedVertices = 0;
    std::uint32_t texturedDraws = 0;
    std::uint32_t insideDraws = 0;
};

// Actual live shader exports read from R4's shader_exports / m_hud_params / ogse_c_screen
// (r4.cpp cl_custom_export::setup, cl_hud_params, cl_screen_params). No hardcoded GA constants.
struct ShaderExports {
    bool valid = false;
    Vec4 param1{};      // s3ds_param_1: x=RETICLE_SIZE, y=EYE_RELIEF, z=EXIT_PUPIL, w=FFP
    Vec4 param2{};      // s3ds_param_2: x=REFLECTION_HUE, y=unused, z=MIN_ZOOM_1X, w=ZOOM_FACTOR
    Vec4 param3{};      // s3ds_param_3: x=IMAGE_TYPE, y=RETICLE_TYPE, z=DIRT_INTENSITY, w=CHROMA_POWER
    Vec4 param4{};      // s3ds_param_4: xyz=LENS_COLOR, w=SETTINGS bitmask
    Vec4 markNumber{};  // mark_number: x=mode, y=LG_STRENGTH, z=LG_WIDTH, w=packed offset
    Vec4 markColor{};   // mark_color: rgb=mark color, a=unused
    Vec4 hudParams{};   // m_hud_params: x=aim factor, y=max_zoom_fov, z=unused, w=min_zoom_fov
    float fov = 0.f;    // ogse_c_screen.x (Device.fFOV)
};

// CPU-side clip/NDC coverage estimate of emitted reticle vertices (no GPU readback).
struct CoverageEstimate {
    std::uint32_t validTriangles = 0;
    std::uint32_t totalTriangles = 0;
    float minNdcX = 0.f;
    float maxNdcX = 0.f;
    float minNdcY = 0.f;
    float maxNdcY = 0.f;
    std::uint32_t minPxX = 0;
    std::uint32_t maxPxX = 0;
    std::uint32_t minPxY = 0;
    std::uint32_t maxPxY = 0;
    bool hasCoverage = false;
};

// Live per-view scope export for one level generation; its colour draw runs on the hybrid path only.
struct Stream {
    R4Globals r4{};
    bool active = false;
    std::uint32_t frame = 0;
    std::uint32_t play = 0;
    std::uint32_t generation = 0;
    SourceMap sourceMap = SourceMap::None;
    bool upscaled = false;
    bool clampActive = false;
    bool lensMaskControl = false;
    ClampRect clampRect = inactiveClampRect();
    std::uint32_t pipWidth = 0;
    std::uint32_t pipHeight = 0;
    Vec4 pipParams{};
    float eyecupCW = 0.f;
    float eyecupFitZ = 0.f;
    Vec4 eyecupPupil{};
    std::vector<Draw> draws{};
    Vec3 eyeWorld{};
    Vec3 sunDirWorld{0.f, -1.f, 0.f};
    Counts counts{};
    RejectReason lastReject = RejectReason::None;
    std::string lastRejectDetail{};
    ShaderExports exports{};
};

// Whether a frame's rejected draws need a line in the log: only when their number or the last reason
// differs from the line before. A frame without a rejection writes nothing and changes nothing, so a
// draw that is rejected in some frames only can't fill the log.
class RejectionLog {
public:
    // True when this frame's rejections differ from the last logged line.
    bool shouldLog(const Stream& stream) {
        if (stream.counts.rejected == 0 ||
            (stream.counts.rejected == count_ && stream.lastReject == reason_ && stream.lastRejectDetail == detail_))
            return false;
        count_ = stream.counts.rejected;
        reason_ = stream.lastReject;
        detail_ = stream.lastRejectDetail;
        return true;
    }

private:
    std::uint32_t count_ = 0;
    RejectReason reason_ = RejectReason::None;
    std::string detail_{};
};

// Tracks omissions for submitted generic draws for the lifetime of a level,
// including renderer resets within that level.
class ThermalSightOmissions {
public:
    // True once per sight per level when a thermal omission must be logged.
    bool shouldLog(const Stream& stream, bool pupil, std::string_view sight) {
        if (!stream.r4.valid || !stream.exports.valid || pupil || sight.empty() ||
            !(stream.exports.param3.x >= 2.f && stream.exports.markNumber.x < 2.f))
            return false;
        if (generation_ != stream.generation) {
            generation_ = stream.generation;
            sights_.clear();
        }
        if (sights_.size() >= kMaxReticleDraws ||
            std::find(sights_.begin(), sights_.end(), sight) != sights_.end())
            return false;
        sights_.emplace_back(sight);
        return true;
    }

private:
    std::uint32_t generation_ = 0;
    std::vector<std::string> sights_;
};

// Every live export is finite.
inline bool isFiniteShaderExports(const ShaderExports& e) {
    return isFiniteVec4(e.param1) && isFiniteVec4(e.param2) &&
           isFiniteVec4(e.param3) && isFiniteVec4(e.param4) &&
           isFiniteVec4(e.markNumber) && isFiniteVec4(e.markColor) &&
           isFiniteVec4(e.hudParams) && std::isfinite(e.fov);
}

// Elcan uses the generic GA pixel shader with glass dirt and lighting.
// Keep other generic sights on their existing native path.
inline bool usesR4PixelShader(const Draw& d) {
    return d.psVariant == PsVariant::Pso || d.psVariant == PsVariant::Susat ||
        (d.psVariant == PsVariant::Generic && d.gsVariant == Variant::Standard &&
         d.psName == "3dss_reticle" && d.sBase.name == "crosshair\\crosshair_elcan");
}

// True when the exports select the thermal sight path.
inline bool requiresThermal(const ShaderExports& ex) {
    return ex.valid && isFiniteShaderExports(ex) &&
           ex.param3.x >= 2.f && ex.param3.x < 4.f && ex.markNumber.x < 2.f;
}

// True for the PN23/gauss sights on the generic thermal path.
inline bool usesThermalPixelShader(const Draw& d, const ShaderExports& ex) {
    return d.gsVariant == Variant::Standard && d.psVariant == PsVariant::Generic &&
           d.psName == "3dss_reticle" && requiresThermal(ex) &&
           (d.sBase.name == "crosshair\\crosshair_pn23" || d.sBase.name == "crosshair\\crosshair_gauss");
}

// True for a standard-geometry generic-PS draw.
inline bool isGenericDraw(const Draw& d) {
    return d.gsVariant == Variant::Standard && d.psVariant == PsVariant::Generic;
}

// IMAGE_TYPE words skipped by the s_inside wall overlay, plus nonzero FFP.
inline constexpr std::int32_t kReticleTypeAcog = 3;
inline constexpr std::int32_t kReticleTypeSpecter = 4;
inline constexpr std::int32_t kReticleTypeScreen = 6;

// Mirrors R4 3dss_reticle.ps:802 skip condition for s_inside wall overlay.
inline bool insideSkippedByMode(std::int32_t reticleType, std::int32_t ffp) {
    return reticleType == kReticleTypeScreen ||
           reticleType == kReticleTypeSpecter ||
           reticleType == kReticleTypeAcog ||
           ffp != 0;
}

// The texture carries complete immutable pixel data.
inline bool hasValidTexturePayload(const TextureIdentity& tex) {
    return tex.hasData && tex.ownedPixels && !tex.ownedPixels->empty() &&
           tex.ownedPixels->size() == tex.byteSize &&
           tex.width > 0u && tex.height > 0u && tex.mipCount > 0u &&
           tex.hash != 0u;
}

// True when the inside overlay has valid pixels on a generic draw.
inline bool canBindInsideTexture(const Draw& d) {
    return isGenericDraw(d) && hasValidTexturePayload(d.sInside);
}

// True when the stream holds a non-empty generic triangle list.
inline bool hasEligibleGenericDraws(const Stream& s) {
    if (!s.active || s.draws.empty()) {
        return false;
    }
    for (const Draw& d : s.draws) {
        if (isGenericDraw(d) && !d.vertices.empty() && (d.vertices.size() % 3u) == 0u) {
            return true;
        }
    }
    return false;
}

// CPU-side clip/NDC and pixel coverage of the emitted vertices.
inline CoverageEstimate estimateCoverage(const std::vector<Vertex>& verts,
                                         std::uint32_t width,
                                         std::uint32_t height) {
    CoverageEstimate c{};
    const std::size_t triCount = verts.size() / 3u;
    c.totalTriangles = static_cast<std::uint32_t>(triCount);
    bool first = true;
    for (std::size_t t = 0; t < triCount; ++t) {
        bool triValid = true;
        float tMinX = 0.f, tMaxX = 0.f, tMinY = 0.f, tMaxY = 0.f;
        for (std::size_t i = 0; i < 3u; ++i) {
            const Vec4& hp = verts[t * 3u + i].hpos;
            if (!std::isfinite(hp.x) || !std::isfinite(hp.y) || !std::isfinite(hp.w) || hp.w <= 1e-6f) {
                triValid = false;
                break;
            }
            const float nx = hp.x / hp.w;
            const float ny = hp.y / hp.w;
            if (!std::isfinite(nx) || !std::isfinite(ny)) {
                triValid = false;
                break;
            }
            if (i == 0u) {
                tMinX = tMaxX = nx;
                tMinY = tMaxY = ny;
            } else {
                if (nx < tMinX) tMinX = nx;
                if (nx > tMaxX) tMaxX = nx;
                if (ny < tMinY) tMinY = ny;
                if (ny > tMaxY) tMaxY = ny;
            }
        }
        if (!triValid) continue;
        ++c.validTriangles;
        if (first) {
            c.minNdcX = tMinX; c.maxNdcX = tMaxX;
            c.minNdcY = tMinY; c.maxNdcY = tMaxY;
            first = false;
        } else {
            if (tMinX < c.minNdcX) c.minNdcX = tMinX;
            if (tMaxX > c.maxNdcX) c.maxNdcX = tMaxX;
            if (tMinY < c.minNdcY) c.minNdcY = tMinY;
            if (tMaxY > c.maxNdcY) c.maxNdcY = tMaxY;
        }
    }
    if (c.validTriangles > 0u) {
        c.hasCoverage = true;
        if (width > 0u && height > 0u) {
            auto toPxX = [width](float nx) -> std::uint32_t {
                const float u = saturate(nx * 0.5f + 0.5f);
                return static_cast<std::uint32_t>(u * static_cast<float>(width));
            };
            auto toPxY = [height](float ny) -> std::uint32_t {
                const float v = saturate(0.5f - ny * 0.5f);
                return static_cast<std::uint32_t>(v * static_cast<float>(height));
            };
            c.minPxX = toPxX(c.minNdcX);
            c.maxPxX = toPxX(c.maxNdcX);
            c.minPxY = toPxY(c.maxNdcY);
            c.maxPxY = toPxY(c.minNdcY);
        }
    }
    return c;
}

// All sixteen entries are finite.
inline bool isFiniteMat4(const Mat4& mat) {
    for (float v : mat.m) {
        if (!std::isfinite(v)) {
            return false;
        }
    }
    return true;
}

// Lowercase ASCII copy for texture-name matching.
inline std::string toLowerAscii(std::string_view s) {
    std::string out;
    out.reserve(s.size());
    for (char c : s) {
        if (c >= 'A' && c <= 'Z') {
            out.push_back(static_cast<char>(c - 'A' + 'a'));
        } else {
            out.push_back(c);
        }
    }
    return out;
}

// Mirrors 3dss.s models_scope_reticle() verbatim:
//   is_susat = string.find(t_low, "susat") ~= nil
//   is_pso   = string.find(t_low, "3dss_pso") ~= nil
//   gs_name  = is_susat and "3dss_reticle_susat" or "3dss_reticle"
//   ps_name  = is_susat and "3dss_reticle_susat" or (is_pso and "3dss_reticle_pso" or "3dss_reticle")
// Note: "crosshair/crosshair_pso1sn" does NOT contain "3dss_pso", so it selects Generic PS.
inline void classifyShaderByTexture(std::string_view tBase, Variant& gsOut, PsVariant& psOut) {
    const std::string low = toLowerAscii(tBase);
    const bool isSusat = low.find("susat") != std::string::npos;
    const bool isPso = low.find("3dss_pso") != std::string::npos;
    gsOut = isSusat ? Variant::Susat : Variant::Standard;
    psOut = isSusat ? PsVariant::Susat : (isPso ? PsVariant::Pso : PsVariant::Generic);
}

// Geometry shader name for one variant.
inline const char* expectedGsName(Variant v) {
    return v == Variant::Susat ? "3dss_reticle_susat" : "3dss_reticle";
}

// Pixel shader name for one pixel variant.
inline const char* expectedPsName(PsVariant v) {
    switch (v) {
        case PsVariant::Generic: return "3dss_reticle";
        case PsVariant::Pso:     return "3dss_reticle_pso";
        case PsVariant::Susat:   return "3dss_reticle_susat";
        default:                 return "unknown";
    }
}

// Stable log name for one rejection reason.
inline const char* rejectReasonName(RejectReason r) {
    switch (r) {
        case RejectReason::None:                return "none";
        case RejectReason::NullVisual:          return "null_visual";
        case RejectReason::NullShaderElement:   return "null_shader_element";
        case RejectReason::BadPassCount:        return "bad_pass_count";
        case RejectReason::ShaderMismatch:      return "shader_mismatch";
        case RejectReason::UnsupportedSkinMode: return "unsupported_skin_mode";
        case RejectReason::ReplicaMismatch:     return "replica_mismatch";
        case RejectReason::NonFiniteTransform:  return "non_finite_transform";
        case RejectReason::MissingTexture:      return "missing_texture";
        case RejectReason::MissingClamp:        return "missing_clamp";
        case RejectReason::BadGeometry:         return "bad_geometry";
        case RejectReason::Overflow:            return "overflow";
        case RejectReason::FrameMismatch:       return "frame_mismatch";
        case RejectReason::Reentry:             return "reentry";
        default:                                return "unknown";
    }
}

// Actual R4/DX10 VS naming (dx10ResourceManager_Resources.cpp:110-114,
// SkeletonX.cpp:191-209):
//   shader_option_skinning() < 0  (SKIN_NONE)  -> "3dss_reticle"
//   shader_option_skinning() == 0 (RM_SINGLE)  -> "3dss_reticle_0"
//   shader_option_skinning() 1..4 (skinned)    -> "3dss_reticle_1".."_4"
// Skinned vertices are skinned on the CPU (skinReticleVertex), so every skin
// layout is valid; arbitrary suffixes are rejected. The Vulkan rules take only
// the rigid names.
inline bool isReticleVsName(std::string_view vsName) {
    const std::string vs = toLowerAscii(vsName);
    if (level_rules::vulkan())
        return vs == "3dss_reticle" || vs == "3dss_reticle_0";
    return vs == "3dss_reticle" ||
           (vs.size() == 14u && vs.compare(0u, 13u, "3dss_reticle_") == 0 && vs[13] >= '0' && vs[13] <= '4');
}

// The VS suffix must be the layout the geometry was skinned with.
inline bool reticleVsMatches(std::string_view vsName, std::uint32_t influences) {
    if (!isReticleVsName(vsName) || influences > 4u)
        return false;
    if (influences == 0u)
        return vsName.size() == 12u || vsName.back() == '0';
    return vsName.size() == 14u && vsName.back() == static_cast<char>('0' + influences);
}

// A stage with no shader arrives as an empty name or the literal "null"
// (Blender_Recorder_R2.cpp creates _CreateGS("null")).
inline bool isNullStageName(std::string_view name) {
    return shader_stage::absentName(toLowerAscii(name));
}

// Stock 3dss.s uses the same VS and no GS in E[0] and E[1].
inline bool isBaseVsName(std::string_view vsName) {
    const std::string vs = toLowerAscii(vsName);
    if (vs == "3dss_base") {
        return true;
    }
    return vs.size() == 11u &&
           vs.compare(0u, 10u, "3dss_base_") == 0 &&
           vs[10] >= '0' && vs[10] <= '4';
}

// True for a stock base or zwrite pass the collector leaves alone.
inline bool isKnownBaseOrZwritePass(std::string_view vsName,
                                    std::string_view gsName,
                                    std::string_view psName) {
    if (!isBaseVsName(vsName) || !shader_stage::absentName(toLowerAscii(gsName))) {
        return false;
    }
    const std::string ps = toLowerAscii(psName);
    return ps == "3dss_base" || ps == "3dss_zwrite";
}

// Stock E[2]/E[4] bind the same VS/PS pair with no geometry stage.
inline bool isReticlePass(std::string_view vsName,
                          std::string_view gsName,
                          std::string_view psName,
                          Variant& gsOut,
                          PsVariant& psOut) {
    if (!isReticleVsName(vsName) || !shader_stage::absentName(toLowerAscii(gsName)) ||
        toLowerAscii(psName) != "3dss_reticle") {
        return false;
    }
    gsOut = Variant::Standard;
    psOut = PsVariant::Generic;
    return true;
}

// Standard row-major matrix multiply (out = a * b).
// In X-Ray Fmatrix (row-vector convention), Fmatrix::mul(B, A) computes A * B.
inline Mat4 mulMat4(const Mat4& a, const Mat4& b) {
    Mat4 r{};
    for (int row = 0; row < 4; ++row) {
        for (int col = 0; col < 4; ++col) {
            float sum = 0.f;
            for (int k = 0; k < 4; ++k) {
                sum += a.m[row * 4 + k] * b.m[k * 4 + col];
            }
            r.m[row * 4 + col] = sum;
        }
    }
    return r;
}

// Mirrors HLSL mul(m, float4(p, 1)) under X-Ray's row-major / row-vector layout.
// Row-vector point transform with implicit w = 1.
inline Vec4 transformPos4(const Mat4& m, const Vec3& p) {
    return Vec4{
        p.x * m.m[0] + p.y * m.m[4] + p.z * m.m[8]  + m.m[12],
        p.x * m.m[1] + p.y * m.m[5] + p.z * m.m[9]  + m.m[13],
        p.x * m.m[2] + p.y * m.m[6] + p.z * m.m[10] + m.m[14],
        p.x * m.m[3] + p.y * m.m[7] + p.z * m.m[11] + m.m[15],
    };
}

// Row-vector point transform dropping w.
inline Vec3 transformPos3(const Mat4& m, const Vec3& p) {
    return Vec3{
        p.x * m.m[0] + p.y * m.m[4] + p.z * m.m[8]  + m.m[12],
        p.x * m.m[1] + p.y * m.m[5] + p.z * m.m[9]  + m.m[13],
        p.x * m.m[2] + p.y * m.m[6] + p.z * m.m[10] + m.m[14],
    };
}

// Row-vector direction transform (no translation).
inline Vec3 transformDir3(const Mat4& m, const Vec3& d) {
    return Vec3{
        d.x * m.m[0] + d.y * m.m[4] + d.z * m.m[8],
        d.x * m.m[1] + d.y * m.m[5] + d.z * m.m[9],
        d.x * m.m[2] + d.y * m.m[6] + d.z * m.m[10],
    };
}

// Mirrors 3dss_reticle.vs _main(v_model) for rigid single-bone geometry (SKIN_NONE).
inline Vertex buildVertexFromRigid(const Vec3& P,
                                   const Vec3& N,
                                   const Vec3& T,
                                   const Vec3& B,
                                   const Vec2& tc,
                                   const Mat4& world,
                                   const Mat4& wv,
                                   const Mat4& wvp) {
    Vertex o{};
    o.hpos = transformPos4(wvp, P);
    o.tc0 = tc;
    o.w_P = transformPos3(world, P);
    o.w_T = transformDir3(world, T);
    o.w_B = transformDir3(world, B);
    o.w_N = transformDir3(world, N);
    o.v_P = transformPos3(wv, P);
    o.v_T = transformDir3(wv, T);
    o.v_B = transformDir3(wv, B);
    o.v_N = transformDir3(wv, N);
    return o;
}

// R4 skin.h skinning_1..4: the weighted bone matrix applied to the position
// and, without translation, to the normal, tangent and binormal. v carries the
// packed joints and weights (level_skin::Vertex), palette the 3x4 bone rows.
// False on a joint outside the palette.
template <class SkinVertex, class Bone>
inline bool skinReticleVertex(const SkinVertex& v, const Bone* palette, std::size_t bones,
                              Vec3& P, Vec3& N, Vec3& T, Vec3& B) {
    const Vec3 p{v.position[0], v.position[1], v.position[2]};
    const Vec3 in[3] = {Vec3{v.normal[0], v.normal[1], v.normal[2]}, T, B};
    Vec3 outP{}, out[3]{};
    for (unsigned k = 0; k < 4u; ++k) {
        const float w = v.weights[k];
        if (w == 0.f)
            continue;
        if (v.joints[k] >= bones)
            return false;
        const float* r = palette[v.joints[k]].rows;
        outP.x += w * (p.x * r[0] + p.y * r[1] + p.z * r[2] + r[3]);
        outP.y += w * (p.x * r[4] + p.y * r[5] + p.z * r[6] + r[7]);
        outP.z += w * (p.x * r[8] + p.y * r[9] + p.z * r[10] + r[11]);
        for (unsigned i = 0; i < 3u; ++i) {
            out[i].x += w * (in[i].x * r[0] + in[i].y * r[1] + in[i].z * r[2]);
            out[i].y += w * (in[i].x * r[4] + in[i].y * r[5] + in[i].z * r[6]);
            out[i].z += w * (in[i].x * r[8] + in[i].y * r[9] + in[i].z * r[10]);
        }
    }
    P = outP;
    N = out[0];
    T = out[1];
    B = out[2];
    return true;
}

// Validates a published reticle stream for DX12 consumption.
// Inactive streams must be empty. Active streams must have finite uniforms,
// consistent counts, valid textures/geometry, and valid clamp rect if marked active.
inline bool validateStream(const Stream& s, std::string& error) {
    if (!s.active) {
        if (!s.draws.empty()) {
            error = "reticle_inactive_with_draws";
            return false;
        }
        return true;
    }
    if (s.draws.empty()) {
        error = "reticle_active_empty";
        return false;
    }
    if (s.draws.size() > kMaxReticleDraws) {
        error = "reticle_draw_limit";
        return false;
    }
    if (s.sourceMap == SourceMap::None) {
        error = "reticle_bad_source_map";
        return false;
    }
    if (!isFiniteVec4(s.pipParams) || !std::isfinite(s.eyecupCW) || !std::isfinite(s.eyecupFitZ)) {
        error = "reticle_non_finite_stream_params";
        return false;
    }
    if (s.clampActive && !validClampRect(s.clampRect)) {
        error = "reticle_invalid_clamp_rect";
        return false;
    }
    if (s.exports.valid && !isFiniteShaderExports(s.exports)) {
        error = "reticle_non_finite_shader_exports";
        return false;
    }
    std::uint32_t totalInTris = 0;
    std::uint32_t totalDisc = 0;
    std::uint32_t totalPass = 0;
    std::uint32_t totalExp = 0;
    std::uint32_t totalEmitted = 0;
    std::uint32_t totalTextured = 0;
    std::uint32_t totalInside = 0;
    for (std::size_t i = 0; i < s.draws.size(); ++i) {
        const Draw& d = s.draws[i];
        if (d.ordinal != static_cast<std::uint32_t>(i)) {
            error = "reticle_ordinal_mismatch";
            return false;
        }
        if (!std::isfinite(d.sortKey) || !std::isfinite(d.ssa)) {
            error = "reticle_non_finite_sort_key";
            return false;
        }
        if (level_rules::vulkan() ? d.influences != 0u : !reticleVsMatches(d.vsName, d.influences)) {
            error = "reticle_unsupported_influences";
            return false;
        }
        if (!validVariant(d.gsVariant) || d.psVariant == PsVariant::Unknown) {
            error = "reticle_bad_draw_variant";
            return false;
        }
        Variant passGs = Variant::Standard;
        PsVariant passPs = PsVariant::Unknown;
        if (!isReticlePass(d.vsName, d.gsName, d.psName, passGs, passPs) ||
            passGs != d.gsVariant || passPs != d.psVariant) {
            error = "reticle_bad_pass_names";
            return false;
        }
        if (!isFiniteMat4(d.world) || !isFiniteMat4(d.view) || !isFiniteMat4(d.projection) ||
            !isFiniteMat4(d.wv) || !isFiniteMat4(d.wvp)) {
            error = "reticle_non_finite_matrix";
            return false;
        }
        if ((d.inputVertices.size() % 3u) != 0u || (d.vertices.size() % 3u) != 0u) {
            error = "reticle_bad_vertex_count";
            return false;
        }
        if (d.inputVertices.size() > kMaxReticleVerticesPerDraw ||
            d.vertices.size() > kMaxReticleVerticesPerDraw) {
            error = "reticle_vertex_limit";
            return false;
        }
        if (d.stats.emittedVertices != d.vertices.size()) {
            error = "reticle_emitted_count_mismatch";
            return false;
        }
        if (d.stats.inputTriangles != d.inputVertices.size() / 3u) {
            error = "reticle_input_tri_mismatch";
            return false;
        }
        if (d.stats.discarded + d.stats.passed + d.stats.expanded != d.stats.inputTriangles) {
            error = "reticle_tri_sum_mismatch";
            return false;
        }
        if ((d.stats.passed + d.stats.expanded) * 3u != d.stats.emittedVertices) {
            error = "reticle_emitted_tri_mismatch";
            return false;
        }
        if (d.sBase.hasData) {
            if (!hasValidTexturePayload(d.sBase)) {
                error = "reticle_bad_texture_payload";
                return false;
            }
            ++totalTextured;
        }
        if (d.sInside.hasData) {
            if (!hasValidTexturePayload(d.sInside)) {
                error = "reticle_bad_inside_payload";
                return false;
            }
            ++totalInside;
        }
        for (const Vertex& v : d.vertices) {
            if (!isFiniteVertex(v)) {
                error = "reticle_non_finite_emitted_vertex";
                return false;
            }
        }
        totalInTris += static_cast<std::uint32_t>(d.stats.inputTriangles);
        totalDisc += static_cast<std::uint32_t>(d.stats.discarded);
        totalPass += static_cast<std::uint32_t>(d.stats.passed);
        totalExp += static_cast<std::uint32_t>(d.stats.expanded);
        totalEmitted += static_cast<std::uint32_t>(d.stats.emittedVertices);
    }
    if (s.counts.draws != static_cast<std::uint32_t>(s.draws.size()) ||
        s.counts.inputTriangles != totalInTris ||
        s.counts.discardedTriangles != totalDisc ||
        s.counts.passedTriangles != totalPass ||
        s.counts.expandedTriangles != totalExp ||
        s.counts.emittedVertices != totalEmitted ||
        s.counts.texturedDraws != totalTextured ||
        s.counts.insideDraws != totalInside) {
        error = "reticle_counts_mismatch";
        return false;
    }
    return true;
}

// Publishes a harvested stream. A refused item was never appended, so it is
// only counted; the accepted draws stay.
// The caller passes the number selected for the compiled pass. Every other
// visited item must have been classified as a non-reticle pass by harvest.
inline bool completeCompiledStack(const Stream& stream, std::size_t compiledDraws) noexcept {
    const auto& counts = stream.counts;
    return stream.active && stream.r4.valid && compiledDraws != 0 &&
        compiledDraws == stream.draws.size() && compiledDraws == counts.draws &&
        counts.rejected == 0 &&
        counts.visited == std::uint64_t{counts.skippedNonReticle} + counts.draws;
}

// Publishes the accepted draws; on hybrid any refusal clears the stream, the count stays.
inline void publishStream(Stream& s, bool keepAccepted = true) {
    auto drop = [&s](RejectReason reason, const std::string& detail) {
        s.active = false;
        s.draws.clear();
        s.counts.draws = 0u;
        s.counts.inputTriangles = 0u;
        s.counts.discardedTriangles = 0u;
        s.counts.passedTriangles = 0u;
        s.counts.expandedTriangles = 0u;
        s.counts.emittedVertices = 0u;
        s.counts.texturedDraws = 0u;
        s.counts.insideDraws = 0u;
        ++s.counts.rejected;
        s.lastReject = reason;
        s.lastRejectDetail = detail;
    };
    if (!keepAccepted && s.counts.rejected != 0u && !s.draws.empty()) {
        // M1 (hybrid): any refusal clears the stream; the count stays.
        --s.counts.rejected;
        drop(s.lastReject, s.lastRejectDetail);
    } else if (!s.draws.empty()) {
        s.active = true;
        std::string error;
        if (!validateStream(s, error))
            drop(RejectReason::BadGeometry, error);
    } else if (s.counts.rejected == 0u) {
        // Non-empty zoomed scope map yielded no reticle draw (e.g. only E[0]/E[1]).
        drop(RejectReason::ShaderMismatch, "missing_reticle_element");
    }
}

// FNV-1a digest of the stream shape and the emitted vertex positions.
inline std::uint64_t digestStream(const Stream& s) {
    std::uint64_t h = 14695981039346656037ULL;
    auto mixBytes = [&h](const void* data, std::size_t len) {
        const auto* p = static_cast<const std::uint8_t*>(data);
        for (std::size_t i = 0; i < len; ++i) {
            h ^= p[i];
            h *= 1099511628211ULL;
        }
    };
    const std::uint8_t activeByte = s.active ? 1u : 0u;
    const std::uint8_t srcByte = static_cast<std::uint8_t>(s.sourceMap);
    const std::uint8_t clampByte = s.clampActive ? 1u : 0u;
    mixBytes(&activeByte, 1);
    mixBytes(&srcByte, 1);
    mixBytes(&clampByte, 1);
    mixBytes(&s.frame, sizeof(s.frame));
    mixBytes(&s.play, sizeof(s.play));
    mixBytes(&s.generation, sizeof(s.generation));
    mixBytes(&s.clampRect, sizeof(s.clampRect));
    mixBytes(&s.pipParams, sizeof(s.pipParams));
    mixBytes(&s.eyecupCW, sizeof(s.eyecupCW));
    mixBytes(&s.eyecupFitZ, sizeof(s.eyecupFitZ));
    mixBytes(&s.counts.draws, sizeof(s.counts.draws));
    for (const Draw& d : s.draws) {
        const std::uint8_t gsByte = static_cast<std::uint8_t>(d.gsVariant);
        const std::uint8_t psByte = static_cast<std::uint8_t>(d.psVariant);
        mixBytes(&d.ordinal, sizeof(d.ordinal));
        mixBytes(&d.modelHash, sizeof(d.modelHash));
        mixBytes(&gsByte, 1);
        mixBytes(&psByte, 1);
        mixBytes(&d.sBase.hash, sizeof(d.sBase.hash));
        mixBytes(&d.sInside.hash, sizeof(d.sInside.hash));
        mixBytes(&d.stats.emittedVertices, sizeof(d.stats.emittedVertices));
        for (const Vertex& v : d.vertices) {
            mixBytes(&v.hpos, sizeof(v.hpos));
            mixBytes(&v.tc0, sizeof(v.tc0));
        }
    }
    return h;
}

} // namespace level_reticle
