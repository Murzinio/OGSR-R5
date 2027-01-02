// Cases under R5T_DX12 / R5T_VULKAN (side.h) come from that side's copy. Combined by claude-sonnet-5-6.
#include "side.h"
#if R5T_DX12
#include <limits>
#endif
#include "mini_test.h"

#include "../ogsr_engine/Include/level_particles.h"
#include "../ogsr_engine/Include/level_checked.h"
#include "../ogsr_engine/Include/level_preview.h"
#include "../ogsr_engine/Include/level_model_assets.h"
#include "../ogsr_engine/Include/level_texture.h"

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

// CPU-only tests for the portable particle stream API in level_particles.h:
// struct layout, FNV-1a64 vertex hash (independent reference), strict Stream
// validation (phase/blend/ordinal/quad/image/vertex rules), reset phase
// ordering, repeated images permitted, rehash mutation detection.
// No D3D/device/game state, no huge allocations. Synthetic inputs only.

namespace {

using level_particles::Phase;
using level_particles::Blend;
using level_particles::Vertex;
using level_particles::Draw;
using level_particles::Stream;
using level_particles::hashVertices;
using level_particles::validate;
using level_model_surface::Image;
using level_model_surface::hashBytes;
using level_model_surface::validateImage;
using level_texture::Format;

constexpr uint64_t kFnvOffsetBasis = 14695981039346656037ULL; // 0xcbf29ce484222325
constexpr uint64_t kFnvPrime = 1099511628211ULL;

// Independent FNV-1a64 reference over a byte sequence.
uint64_t RefFnv1a64(const uint8_t* data, size_t len) {
    uint64_t h = kFnvOffsetBasis;
    for (size_t i = 0; i < len; ++i) {
        h ^= static_cast<uint64_t>(data[i]);
        h *= kFnvPrime;
    }
    return h;
}

// Build a 24-byte LE vertex stream for the independent reference.
// Field order: position[3] (12B), color (4B LE), uv[2] (8B).
std::vector<uint8_t> VertexStreamLe(const std::vector<Vertex>& verts) {
    std::vector<uint8_t> le;
    le.reserve(verts.size() * 24);
    auto pushFloatLe = [&le](float f) {
        uint32_t bits = 0;
        std::memcpy(&bits, &f, sizeof(bits));
        le.push_back(static_cast<uint8_t>(bits & 0xFFu));
        le.push_back(static_cast<uint8_t>((bits >> 8) & 0xFFu));
        le.push_back(static_cast<uint8_t>((bits >> 16) & 0xFFu));
        le.push_back(static_cast<uint8_t>((bits >> 24) & 0xFFu));
    };
    for (const Vertex& v : verts) {
        for (float f : v.position) pushFloatLe(f);
        // color as 4 LE bytes
        le.push_back(static_cast<uint8_t>(v.color & 0xFFu));
        le.push_back(static_cast<uint8_t>((v.color >> 8) & 0xFFu));
        le.push_back(static_cast<uint8_t>((v.color >> 16) & 0xFFu));
        le.push_back(static_cast<uint8_t>((v.color >> 24) & 0xFFu));
        for (float f : v.uv) pushFloatLe(f);
    }
    return le;
}

// Make a minimal valid Image (1x1 BC1, 1 level).
Image MakeTinyImage(const std::string& name) {
    Image img{};
    img.name = name;
    img.format = Format::BC1;
    img.width = 1;
    img.height = 1;
    img.levels = 1;
    img.bytes.assign(8, 0xAA); // 1x1 BC1 = 8 bytes
    img.hash = hashBytes(img.bytes.data(), img.bytes.size());
    return img;
}

// Make a valid Draw with the given parameters.
Draw MakeDraw(Phase phase, Blend blend, uint32_t ordinal,
              const std::shared_ptr<const Image>& image,
              size_t quadCount) {
    Draw d{};
    d.phase = phase;
    d.blend = blend;
    d.ordinal = ordinal;
    d.image = image;
    d.vertices.resize(quadCount * 4);
    for (size_t i = 0; i < d.vertices.size(); ++i) {
        d.vertices[i].position[0] = 0.0f;
        d.vertices[i].position[1] = 0.0f;
        d.vertices[i].position[2] = 0.0f;
        d.vertices[i].color = 0xFFFFFFFFu;
        d.vertices[i].uv[0] = 0.0f;
        d.vertices[i].uv[1] = 0.0f;
    }
    return d;
}

// Make a valid Stream with the given draws.
Stream MakeStream(const std::vector<Draw>& draws, bool active = true, uint32_t gen = 1) {
    Stream s{};
    s.active = active;
    s.generation = gen;
    s.fogPlane[0] = 1.0f;
    s.fogPlane[1] = 0.0f;
    s.fogPlane[2] = 0.0f;
    s.fogPlane[3] = 100.0f;
    s.draws = draws;
    return s;
}

// N7 interactive preview policy tests by GPT-6.3 Astra (Codex).
// Unsupported draw policies fail.
TEST(LevelParticles, UnsupportedDrawPolicy) {
    using namespace level_preview;
    for (auto issue : {Issue::Shader, Issue::Projection, Issue::RenderState, Issue::PassLayout,
             Issue::DrawInput, Issue::OptionalStream}) {
        CHECK(canOmit(true, issue));
        CHECK(!canOmit(false, issue));
    }
    CHECK(!canOmit(true, static_cast<Issue>(99)));
    Reports reports{};
    for (unsigned int i = 1; i <= 1024; ++i) {
        const auto n = reports.sample("particle", "particle_hud_unsupported", "-", "-");
        CHECK_EQ(n, (i & (i - 1u)) == 0 ? i : 0u);
    }
}

// Only single-texture XADD may omit the unbound distortion pass.
TEST(LevelParticles, OnlySingleTextureXaddCanOmitUnboundDistortion) {
    using level_preview::optionalParticleDistortion;
    constexpr auto shader = "particles\\xadd";
    constexpr auto sprite = "pfx\\pfx_anomaly_2";
    CHECK(optionalParticleDistortion(true, shader, sprite, 1, 0, false));
    CHECK(!optionalParticleDistortion(false, shader, sprite, 1, 0, false));
    CHECK(!optionalParticleDistortion(true, "particles\\xdistort", sprite, 1, 0, false));
    CHECK(!optionalParticleDistortion(true, shader, "", 1, 0, false));
    CHECK(!optionalParticleDistortion(true, shader, "sprite,distortion", 1, 0, false));
    CHECK(!optionalParticleDistortion(true, shader, sprite, 0, 0, false));
    CHECK(!optionalParticleDistortion(true, shader, sprite, 2, 0, false));
    CHECK(!optionalParticleDistortion(true, shader, sprite, 1, 1, false));
    CHECK(!optionalParticleDistortion(true, shader, sprite, 1, 0, true));
}

#if R5T_VULKAN
// Clamp addressing is reported when either axis clamps.
VK_TEST(LevelParticles, ClampAddressingIsReportedOnEitherAxis) {
    using level_preview::particleSpriteClamped;
    CHECK(particleSpriteClamped(3, 3));
    CHECK(particleSpriteClamped(3, 1));
    CHECK(particleSpriteClamped(1, 3));
    CHECK(!particleSpriteClamped(1, 1));
}
#endif
// Distortion gaps keep the sprite and the later mask ordinal.
TEST(LevelParticles, DistortionGapKeepsSpriteAndLaterMaskOrdinal) {
    auto img = std::make_shared<const Image>(MakeTinyImage("particles\\gap"));
    Stream stream = MakeStream({
        MakeDraw(Phase::Additive, Blend::Add, 0, img, 1),
        MakeDraw(Phase::Distortion, Blend::Alpha, 0, img, 1),
        MakeDraw(Phase::Distortion, Blend::Alpha, 2, img, 1)});
    CHECK(validate(stream, true));
    stream.draws.back().image.reset();
    CHECK(!validate(stream, true));
}

// Projection gaps preserve adjacent world draws.
TEST(LevelParticles, ProjectionGapPreservesAdjacentWorldDraws) {
    auto img = std::make_shared<const Image>(MakeTinyImage("particles\\gap"));
    Stream stream = MakeStream({});
    for (uint32_t ordinal = 0; ordinal < 3; ++ordinal) {
        if (ordinal == 1 && level_preview::canOmit(true, level_preview::Issue::Projection))
            continue;
        stream.draws.push_back(MakeDraw(Phase::Additive, Blend::Add, ordinal, img, 1));
    }
    CHECK(validate(stream, true));
    CHECK_EQ(stream.draws.size(), 2u);
    CHECK_EQ(stream.draws.front().ordinal, 0u);
    CHECK_EQ(stream.draws.back().ordinal, 2u);
    stream.draws.back().ordinal = 0;
    CHECK(!validate(stream, true));
}

// Layout and constants are pinned.
TEST(LevelParticles, LayoutAndConstants) {
    static_assert(sizeof(Vertex) == 24u);
    static_assert(offsetof(Vertex, position) == 0u);
    static_assert(offsetof(Vertex, color) == 12u);
    static_assert(offsetof(Vertex, uv) == 16u);
    uint32_t p1 = static_cast<uint32_t>(Phase::Additive);
    uint32_t p2 = static_cast<uint32_t>(Phase::Sorted);
    uint32_t p3 = static_cast<uint32_t>(Phase::Distortion);
    uint32_t b1 = static_cast<uint32_t>(Blend::Add);
    uint32_t b2 = static_cast<uint32_t>(Blend::AlphaAdd);
    uint32_t b3 = static_cast<uint32_t>(Blend::Alpha);
    CHECK(p1 == 1u);
    CHECK(p2 == 2u);
    CHECK(p3 == 3u);
    CHECK(b1 == 1u);
    CHECK(b2 == 2u);
    CHECK(b3 == 3u);
}

// Vertex hashes match known answers.
TEST(LevelParticles, HashVerticesKnownAnswers) {
    // Empty stream hashes to offset basis.
    CHECK_EQ(hashVertices({}), kFnvOffsetBasis);

    // One vertex with all zeros.
    Vertex v0{};
    v0.position[0] = v0.position[1] = v0.position[2] = 0.0f;
    v0.color = 0;
    v0.uv[0] = v0.uv[1] = 0.0f;
    {
        std::vector<uint8_t> le = VertexStreamLe({v0});
        CHECK_EQ(hashVertices({v0}), RefFnv1a64(le.data(), le.size()));
    }

    // One vertex with known pattern.
    Vertex v1{};
    v1.position[0] = 1.0f; v1.position[1] = 2.0f; v1.position[2] = 3.0f;
    v1.color = 0x01020304u;
    v1.uv[0] = 0.5f; v1.uv[1] = 0.25f;
    {
        std::vector<uint8_t> le = VertexStreamLe({v1});
        CHECK_EQ(hashVertices({v1}), RefFnv1a64(le.data(), le.size()));
    }

    // Four vertices (one quad).
    std::vector<Vertex> quad(4);
    for (size_t i = 0; i < 4; ++i) {
        quad[i].position[0] = static_cast<float>(i);
        quad[i].position[1] = 0.0f;
        quad[i].position[2] = 0.0f;
        quad[i].color = 0xFF0000FFu | (static_cast<uint32_t>(i) << 16);
        quad[i].uv[0] = static_cast<float>(i) * 0.25f;
        quad[i].uv[1] = 0.0f;
    }
    {
        std::vector<uint8_t> le = VertexStreamLe(quad);
        CHECK_EQ(hashVertices(quad), RefFnv1a64(le.data(), le.size()));
    }

    // Hash changes when any vertex field changes.
    std::vector<Vertex> vA = {v1};
    std::vector<Vertex> vB = {v1};
    vB[0].position[0] = 99.0f;
    CHECK(hashVertices(vA) != hashVertices(vB));

    // Hash matches independent reference on binary data.
    const uint8_t bin[] = {0x00, 0xFF, 0x80, 0x01, 0x7F, 0x00, 0x00, 0x00,
                           0x00, 0x00, 0x80, 0x3F, 0x00, 0x00, 0x00, 0x00,
                           0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
    Vertex vBin{};
    std::memcpy(vBin.position, bin, 12);
    std::memcpy(&vBin.color, bin + 12, 4);
    std::memcpy(vBin.uv, bin + 16, 8);
    {
        std::vector<uint8_t> le = VertexStreamLe({vBin});
        CHECK_EQ(hashVertices({vBin}), RefFnv1a64(bin, sizeof(bin)));
    }
}

// A valid stream validates.
TEST(LevelParticles, ValidateAcceptsValidStream) {
    auto img = std::make_shared<const Image>(MakeTinyImage("particles\\test01"));
    CHECK(validateImage(*img, true));

    // Single Additive draw, Phase 1, Blend Add, 1 quad.
    Draw d = MakeDraw(Phase::Additive, Blend::Add, 10, img, 1);
    Stream s = MakeStream({d});
    CHECK(validate(s, false));
    CHECK(validate(s, true));
}

// Multi-phase streams validate.
TEST(LevelParticles, ValidateAcceptsMultiPhaseStream) {
    auto img = std::make_shared<const Image>(MakeTinyImage("particles\\multi"));
    CHECK(validateImage(*img, true));

    std::vector<Draw> draws;
    // Phase 1: two draws, ordinals 10, 20 (gaps allowed), blends Add and AlphaAdd.
    draws.push_back(MakeDraw(Phase::Additive, Blend::Add, 10, img, 1));
    draws.push_back(MakeDraw(Phase::Additive, Blend::AlphaAdd, 20, img, 2));
    // Phase 2: one draw, ordinal 5, blend Alpha.
    draws.push_back(MakeDraw(Phase::Sorted, Blend::Alpha, 5, img, 4));
    // Phase 3: one draw, ordinal 100, blend Alpha.
    draws.push_back(MakeDraw(Phase::Distortion, Blend::Alpha, 100, img, 16));

    Stream s = MakeStream(draws);
    CHECK(validate(s, false));
    CHECK(validate(s, true));
}

#if R5T_DX12
// None, back, and front cull modes validate; unknown modes fail.
TEST(LevelParticles, ValidateChecksCullMode) {
    auto img = std::make_shared<const Image>(MakeTinyImage("particles\\cull"));
    Draw d = MakeDraw(Phase::Sorted, Blend::Alpha, 1, img, 1);
    CHECK(d.cull == level_particles::Cull::None);
    d.cull = level_particles::Cull::Back;
    CHECK(validate(MakeStream({d}), false));
    d.cull = level_particles::Cull::Front;
    CHECK(validate(MakeStream({d}), false));
    d.cull = static_cast<level_particles::Cull>(3);
    CHECK(!validate(MakeStream({d}), false));
}
#endif

// Repeated images are permitted.
TEST(LevelParticles, ValidateAcceptsRepeatedImages) {
    auto img = std::make_shared<const Image>(MakeTinyImage("particles\\repeat"));
    CHECK(validateImage(*img, true));

    // Same image shared across multiple draws is permitted.
    std::vector<Draw> draws;
    draws.push_back(MakeDraw(Phase::Additive, Blend::Add, 1, img, 1));
    draws.push_back(MakeDraw(Phase::Additive, Blend::Add, 2, img, 1));
    draws.push_back(MakeDraw(Phase::Sorted, Blend::Alpha, 1, img, 1));
    Stream s = MakeStream(draws);
    CHECK(validate(s, false));
    CHECK(validate(s, true));
}

// Inactive streams fail.
TEST(LevelParticles, ValidateRejectsInactive) {
    auto img = std::make_shared<const Image>(MakeTinyImage("particles\\inactive"));
    Stream s = MakeStream({MakeDraw(Phase::Additive, Blend::Add, 1, img, 1)}, false);
    CHECK(!validate(s, false));
}

// Zero generations fail.
TEST(LevelParticles, ValidateRejectsZeroGeneration) {
    auto img = std::make_shared<const Image>(MakeTinyImage("particles\\zero_gen"));
    Stream s = MakeStream({MakeDraw(Phase::Additive, Blend::Add, 1, img, 1)}, true, 0);
    CHECK(!validate(s, false));
}

// Nonfinite fog planes fail.
TEST(LevelParticles, ValidateRejectsNonFiniteFogPlane) {
    auto img = std::make_shared<const Image>(MakeTinyImage("particles\\fog_nan"));
    Stream s = MakeStream({MakeDraw(Phase::Additive, Blend::Add, 1, img, 1)});
    s.fogPlane[0] = std::numeric_limits<float>::quiet_NaN();
    CHECK(!validate(s, false));
    s.fogPlane[0] = 1.0f;
    s.fogPlane[1] = std::numeric_limits<float>::infinity();
    CHECK(!validate(s, false));
}

// Zero fog-plane xyz fails.
TEST(LevelParticles, ValidateRejectsZeroFogPlaneXyz) {
    auto img = std::make_shared<const Image>(MakeTinyImage("particles\\fog_zero"));
    Stream s = MakeStream({MakeDraw(Phase::Additive, Blend::Add, 1, img, 1)});
    s.fogPlane[0] = s.fogPlane[1] = s.fogPlane[2] = 0.0f;
    s.fogPlane[3] = 1.0f;
    CHECK(!validate(s, false));
}

// More than 4096 draws fail.
TEST(LevelParticles, ValidateRejectsTooManyDraws) {
    auto img = std::make_shared<const Image>(MakeTinyImage("particles\\many"));
    std::vector<Draw> draws;
    for (uint32_t i = 0; i < 4097; ++i) {
        draws.push_back(MakeDraw(Phase::Additive, Blend::Add, i, img, 1));
    }
    Stream s = MakeStream(draws);
    CHECK(!validate(s, false));
}

// Out-of-range phases fail.
TEST(LevelParticles, ValidateRejectsPhaseOutOfRange) {
    auto img = std::make_shared<const Image>(MakeTinyImage("particles\\phase_bad"));
    Draw d = MakeDraw(Phase::Additive, Blend::Add, 1, img, 1);
    d.phase = static_cast<Phase>(0);
    Stream s = MakeStream({d});
    CHECK(!validate(s, false));
    d.phase = static_cast<Phase>(4);
    s.draws = {d};
    CHECK(!validate(s, false));
}

// Non-ascending phases fail.
TEST(LevelParticles, ValidateRejectsPhaseNotAscending) {
    auto img = std::make_shared<const Image>(MakeTinyImage("particles\\phase_order"));
    std::vector<Draw> draws;
    draws.push_back(MakeDraw(Phase::Sorted, Blend::Alpha, 1, img, 1));  // phase 2
    draws.push_back(MakeDraw(Phase::Additive, Blend::Add, 1, img, 1));  // phase 1 after 2
    Stream s = MakeStream(draws);
    CHECK(!validate(s, false));
}

// Overlarge ordinals fail.
TEST(LevelParticles, ValidateRejectsOrdinalTooLarge) {
    auto img = std::make_shared<const Image>(MakeTinyImage("particles\\ord_big"));
    Draw d = MakeDraw(Phase::Additive, Blend::Add, 65536, img, 1);
    Stream s = MakeStream({d});
    CHECK(!validate(s, false));
}

// Non-strict ordinals within a phase fail.
TEST(LevelParticles, ValidateRejectsOrdinalNotStrictWithinPhase) {
    auto img = std::make_shared<const Image>(MakeTinyImage("particles\\ord_not_strict"));
    std::vector<Draw> draws;
    draws.push_back(MakeDraw(Phase::Additive, Blend::Add, 10, img, 1));
    draws.push_back(MakeDraw(Phase::Additive, Blend::Add, 10, img, 1)); // equal, not strictly increasing
    Stream s = MakeStream(draws);
    CHECK(!validate(s, false));
    // Decreasing
    draws[1].ordinal = 5;
    s.draws = draws;
    CHECK(!validate(s, false));
}

// Ordinal resets across phases are allowed.
TEST(LevelParticles, ValidateRejectsOrdinalResetsAcrossPhases) {
    auto img = std::make_shared<const Image>(MakeTinyImage("particles\\ord_reset"));
    // Phase 1 ordinal 100, Phase 2 ordinal 50 is allowed (reset within new phase).
    std::vector<Draw> draws;
    draws.push_back(MakeDraw(Phase::Additive, Blend::Add, 100, img, 1));
    draws.push_back(MakeDraw(Phase::Sorted, Blend::Alpha, 50, img, 1));
    Stream s = MakeStream(draws);
    CHECK(validate(s, false)); // This should PASS - ordinal resets per phase
}

// Phase 1 needs Add or AlphaAdd blending.
TEST(LevelParticles, ValidateRejectsPhase1BlendNotAddOrAlphaAdd) {
    auto img = std::make_shared<const Image>(MakeTinyImage("particles\\p1_blend"));
    Draw d = MakeDraw(Phase::Additive, Blend::Alpha, 1, img, 1); // Alpha not allowed in phase 1
    Stream s = MakeStream({d});
    CHECK(!validate(s, false));
}

// Phase 2 needs Alpha blending.
TEST(LevelParticles, ValidateRejectsPhase2BlendNotAlpha) {
    auto img = std::make_shared<const Image>(MakeTinyImage("particles\\p2_blend"));
    Draw d = MakeDraw(Phase::Sorted, Blend::Add, 1, img, 1); // Add not allowed in phase 2
    Stream s = MakeStream({d});
    CHECK(!validate(s, false));
    d.blend = Blend::AlphaAdd;
    s.draws = {d};
    CHECK(!validate(s, false));
}

// Phase 3 needs Alpha blending.
TEST(LevelParticles, ValidateRejectsPhase3BlendNotAlpha) {
    auto img = std::make_shared<const Image>(MakeTinyImage("particles\\p3_blend"));
    Draw d = MakeDraw(Phase::Distortion, Blend::Add, 1, img, 1);
    Stream s = MakeStream({d});
    CHECK(!validate(s, false));
    d.blend = Blend::AlphaAdd;
    s.draws = {d};
    CHECK(!validate(s, false));
}

// Null images fail.
TEST(LevelParticles, ValidateRejectsNullImage) {
    Draw d = MakeDraw(Phase::Additive, Blend::Add, 1, nullptr, 1);
    Stream s = MakeStream({d});
    CHECK(!validate(s, false));
}

// Invalid images fail.
TEST(LevelParticles, ValidateRejectsInvalidImage) {
    auto img = std::make_shared<Image>(MakeTinyImage("particles\\bad"));
    img->format = Format::Invalid; // invalid format
    Draw d = MakeDraw(Phase::Additive, Blend::Add, 1, img, 1);
    Stream s = MakeStream({d});
    CHECK(!validate(s, false));
}

// Empty vertices fail.
TEST(LevelParticles, ValidateRejectsEmptyVertices) {
    auto img = std::make_shared<const Image>(MakeTinyImage("particles\\empty_vert"));
    Draw d = MakeDraw(Phase::Additive, Blend::Add, 1, img, 0); // 0 quads = empty
    Stream s = MakeStream({d});
    CHECK(!validate(s, false));
}

// Non-quad vertex counts fail.
TEST(LevelParticles, ValidateRejectsVerticesNotMultipleOf4) {
    auto img = std::make_shared<const Image>(MakeTinyImage("particles\\not_mult4"));
    Draw d{};
    d.phase = Phase::Additive;
    d.blend = Blend::Add;
    d.ordinal = 1;
    d.image = img;
    d.vertices.resize(5); // 5 vertices = not multiple of 4
    for (auto& v : d.vertices) {
        v.position[0] = v.position[1] = v.position[2] = 0.0f;
        v.color = 0xFFFFFFFFu;
        v.uv[0] = v.uv[1] = 0.0f;
    }
    Stream s = MakeStream({d});
    CHECK(!validate(s, false));
}

// Overlarge per-draw quad counts fail.
TEST(LevelParticles, ValidateRejectsTooManyQuadsPerDraw) {
    auto img = std::make_shared<const Image>(MakeTinyImage("particles\\quads_big"));
    Draw d = MakeDraw(Phase::Additive, Blend::Add, 1, img, 16385); // > 16384
    Stream s = MakeStream({d});
    CHECK(!validate(s, false));
}

// Overlarge total quad counts fail.
TEST(LevelParticles, ValidateRejectsTooManyTotalQuads) {
    auto img = std::make_shared<const Image>(MakeTinyImage("particles\\total_quads"));
    std::vector<Draw> draws;
    // 4097 draws * 16 quads = 65552 > 65536
    for (uint32_t i = 0; i < 4097; ++i) {
        draws.push_back(MakeDraw(Phase::Additive, Blend::Add, i, img, 16));
    }
    Stream s = MakeStream(draws);
    CHECK(!validate(s, false));
}

// Nonfinite positions fail.
TEST(LevelParticles, ValidateRejectsNonFinitePosition) {
    auto img = std::make_shared<const Image>(MakeTinyImage("particles\\pos_nan"));
    Draw d = MakeDraw(Phase::Additive, Blend::Add, 1, img, 1);
    d.vertices[0].position[0] = std::numeric_limits<float>::quiet_NaN();
    Stream s = MakeStream({d});
    CHECK(!validate(s, false));
    d.vertices[0].position[0] = 0.0f;
    d.vertices[0].position[1] = std::numeric_limits<float>::infinity();
    s.draws = {d};
    CHECK(!validate(s, false));
}

// Nonfinite UVs fail.
TEST(LevelParticles, ValidateRejectsNonFiniteUv) {
    auto img = std::make_shared<const Image>(MakeTinyImage("particles\\uv_nan"));
    Draw d = MakeDraw(Phase::Additive, Blend::Add, 1, img, 1);
    d.vertices[0].uv[0] = std::numeric_limits<float>::quiet_NaN();
    Stream s = MakeStream({d});
    CHECK(!validate(s, false));
}

// Rehash passes through to the image.
TEST(LevelParticles, ValidateRehashPassesThroughToImage) {
    auto img = std::make_shared<const Image>(MakeTinyImage("particles\\rehash"));
    Draw d = MakeDraw(Phase::Additive, Blend::Add, 1, img, 1);
    Stream s = MakeStream({d});
    CHECK(validate(s, false));
    CHECK(validate(s, true));

    // Mutate image bytes -> hash mismatch on rehash (passed through to validateImage).
    Image imgMut = *img;
    imgMut.bytes[0] ^= 0xFFu;
    auto imgMutPtr = std::make_shared<const Image>(std::move(imgMut));
    d.image = imgMutPtr;
    s.draws = {d};
    CHECK(validate(s, false));   // passes without rehash (stale hash nonzero)
    CHECK(!validate(s, true));   // fails with rehash (passed to validateImage)
}

// Rehash catches image hash mismatches.
TEST(LevelParticles, ValidateRejectsImageHashMismatchOnRehash) {
    // Image validation DOES check hash on rehash.
    auto img = std::make_shared<const Image>(MakeTinyImage("particles\\img_rehash"));
    CHECK(validateImage(*img, true));

    Draw d = MakeDraw(Phase::Additive, Blend::Add, 1, img, 1);
    Stream s = MakeStream({d});
    CHECK(validate(s, false));
    CHECK(validate(s, true));

    // Mutate image bytes -> hash mismatch on rehash.
    // Need a mutable copy since Image is const in shared_ptr.
    Image imgMut = *img;
    imgMut.bytes[0] ^= 0xFFu;
    // Hash is now stale.
    auto imgMutPtr = std::make_shared<const Image>(std::move(imgMut));
    d.image = imgMutPtr;
    s.draws = {d};
    CHECK(validate(s, false));   // passes without rehash (stale hash nonzero)
    CHECK(!validate(s, true));   // fails with rehash
}

// Empty draws validate.
TEST(LevelParticles, EmptyDrawsValid) {
    // Empty draws vector is valid per spec.
    Stream s{};
    s.active = true;
    s.generation = 1;
    s.fogPlane[0] = 1.0f;
    s.fogPlane[1] = 0.0f;
    s.fogPlane[2] = 0.0f;
    s.fogPlane[3] = 100.0f;
    // s.draws is empty
    CHECK(validate(s, false));
    CHECK(validate(s, true));
}

} // namespace

#if R5T_VULKAN
// By Claude Sonnet 5.6.
// The particle draw state maps flags to state indices.
VK_TEST(level_particles, DrawState)
{
    using level_particles::drawState;
    CHECK(drawState(false, false, false, false) == 1u);
    CHECK(drawState(false, true, false, false) == 1u);
    CHECK(drawState(true, true, false, false) == 2u);
    CHECK(drawState(true, false, false, false) == 3u);
    CHECK(drawState(false, false, true, false) == 5u);
    CHECK(drawState(true, true, true, true) == 14u);
}
#endif
#if R5T_DX12
// HUD-mode sprites by Claude Sonnet 5.6 (Claude Code).
// HUD draws need exactly one finite HUD matrix; non-HUD streams and cleared draws fail.
TEST(LevelParticles, HudMatrixRequiredExactlyForHudDraws) {
    level_particles::Stream s{};
    CHECK(level_particles::validHudMatrix(s));
    s.draws.emplace_back();
    CHECK(level_particles::validHudMatrix(s));
    s.draws[0].hud = true;
    CHECK(level_particles::hasHud(s));
    CHECK(!level_particles::validHudMatrix(s));
    s.hudViewProjection[0] = 1.0f;
    CHECK(level_particles::validHudMatrix(s));
    s.hudViewProjection[5] = std::numeric_limits<float>::infinity();
    CHECK(!level_particles::validHudMatrix(s));
    s.hudViewProjection[5] = 0.0f;
    s.draws[0].hud = false;
    CHECK(!level_particles::validHudMatrix(s));
    s.draws.clear();
    CHECK(!level_particles::validate(s));
}
#endif

#if R5T_DX12
// Cleared HUD payloads are contained and reported once; matrix and liveness residue still fail.
TEST(LevelParticles, ClearedHudPayloadIsContained) {
    for (const bool hud : {false, true}) {
        level_particles::Stream s{};
        s.active = true;
        s.generation = 1;
        s.fogPlane[0] = 1.0f;
        level_particles::Draw d{}; // no image: invalid payload
        d.hud = hud;
        if (hud)
            s.hudViewProjection[0] = 1.0f;
        s.draws.push_back(d);
        int reported = 0;
        CHECK(level_preview::validateOptional(true,
            [&] { return level_particles::validate(s, false); }, [&] { ++reported; }, s.draws));
        CHECK_EQ(reported, 1);
        CHECK(s.draws.empty());
        CHECK(level_particles::validate(s, false));
    }
    // Cleared draws do not excuse a non-finite matrix or an inactive residue.
    level_particles::Stream s{};
    s.hudViewProjection[3] = 1.0f;
    CHECK(!level_particles::validate(s));
    s.active = true;
    s.generation = 1;
    s.fogPlane[0] = 1.0f;
    CHECK(level_particles::validate(s));
    s.hudViewProjection[3] = std::numeric_limits<float>::quiet_NaN();
    CHECK(!level_particles::validate(s));
}
#endif

#if R5T_DX12
// One broken entry is refused by the collection's check and proves nothing.
TEST(LevelChecked, ParticleBrokenEntryRefused)
{
    const auto img = std::make_shared<const Image>(MakeTinyImage("particles\\checked"));
    Stream s = MakeStream({MakeDraw(Phase::Additive, Blend::Add, 10, img, 1)});
    // The checks run on the view that is handed over.
    const auto handed = std::make_shared<level_view::View>();
    handed->particles = std::move(s);
    auto& list = handed->particles;
    level_checked::Proof proof;
    list.draws[0].vertices[2].position[1] = std::numeric_limits<float>::quiet_NaN();
    CHECK(!proof.particles(list));
    CHECK(!proof.seal(handed).skip(level_checked::List::particles));
    list.draws[0].vertices[2].position[1] = 0.0f;
    CHECK(proof.particles(list));
    CHECK(proof.seal(handed).skip(level_checked::List::particles));
}
#endif

#if R5T_DX12
namespace
{
std::shared_ptr<level_view::View> ViewWithParticles(const std::shared_ptr<const Image>& image)
{
    auto view = std::make_shared<level_view::View>();
    view->particles = MakeStream({MakeDraw(Phase::Additive, Blend::Add, 10, image, 1)});
    return view;
}
} // namespace

// A proof holds only for the list that was checked, a later failure takes it back, and an empty list
// is never skipped.
TEST(LevelChecked, ProofBelongsToTheCheckedList)
{
    using level_checked::List;
    const auto img = std::make_shared<const Image>(MakeTinyImage("particles\\checked"));
    const auto checked = ViewWithParticles(img);
    const auto other = ViewWithParticles(img);
    level_checked::Proof proof;
    CHECK(proof.particles(checked->particles));
    CHECK(proof.seal(checked).skip(List::particles));
    CHECK(!proof.seal(other).skip(List::particles));

    other->particles.draws[0].vertices[0].position[0] = std::numeric_limits<float>::quiet_NaN();
    CHECK(!proof.particles(other->particles));
    CHECK(!proof.seal(checked).skip(List::particles));

    const auto empty = std::make_shared<level_view::View>();
    level_checked::Proof none;
    CHECK(none.particles(empty->particles));
    CHECK(!none.seal(empty).skip(List::particles));
}

// A catalog loaded or unloaded since the check: the list is checked again, at the queue and at recording.
TEST(LevelChecked, CatalogChangeBringsTheChecksBack)
{
    using level_checked::List;
    const auto img = std::make_shared<const Image>(MakeTinyImage("particles\\checked"));
    for (auto* revision : {&level_catalog::revision, &level_texture::revision}) {
        const auto view = ViewWithParticles(img);
        level_checked::Proof proof;
        CHECK(proof.particles(view->particles));
        const level_checked::Sealed sealed = proof.seal(view);
        level_checked::ViewQueue queue;
        queue.push_back(sealed);
        CHECK(sealed.skip(List::particles));
        CHECK(!queue.recheck());
        ++*revision;
        CHECK(!sealed.skip(List::particles));
        CHECK(queue.recheck());
        CHECK(!proof.seal(view).skip(List::particles)); // checked against the old catalog
    }
}

// The switch is read at the hand-over and travels with the view to recording.
TEST(LevelChecked, SwitchTravelsWithTheQueuedView)
{
    const auto img = std::make_shared<const Image>(MakeTinyImage("particles\\checked"));
    const auto view = ViewWithParticles(img);
    level_checked::Proof proof;
    CHECK(proof.particles(view->particles));
    level_checked::forceFull = true;
    const level_checked::Sealed sealed = proof.seal(view);
    level_checked::forceFull = false;
    CHECK(!sealed.skip(level_checked::List::particles));
    level_checked::ViewQueue queue;
    queue.push_back(sealed);
    CHECK(queue.recheck());
    CHECK(&queue.back() != view.get()); // the full checks keep a copy, as before
    const level_checked::RecordScope recording(queue.recheck());
    CHECK(level_checked::recheck());
}
#endif
