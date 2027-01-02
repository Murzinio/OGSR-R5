#include "mini_test.h"
#include "side.h"

#include "../ogsr_engine/Include/level_rigid.h"
#include "../ogsr_engine/Include/level_rigid_store.h"

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <memory>
#include <new>
#include <utility>
#include <vector>

// CPU-only tests for the portable rigid draw stream (ogsr_engine/Include/level_rigid.h):
// modelHash, meshHash, validate, the 46-word receipt/digest and the History
// continuity rules (first frame, consecutive device frames, key changes per
// field (lifetime, bone, mesh), window-only switches with unchanged geometry,
// gaps, non-increasing frames, generation regression, PiP isolation, occlusion
// by an active empty stream, clear and rejected frames). No engine, D3D, device
// or game state involved. Hashes and receipts are recomputed independently here.

namespace
{
using level_rigid::Draw;
using level_rigid::History;
using level_rigid::Mesh;
using level_rigid::Stream;
using level_rigid::Vertex;

// --- independent FNV-1a 64 / float-bit reference ---

constexpr uint64_t kRefOffsetBasis = 14695981039346656037ULL;
constexpr uint64_t kRefPrime = 1099511628211ULL;

// Independent FNV-1a 64 reference over raw bytes.
uint64_t RefFnv1a64(const void* data, size_t size)
{
    uint64_t state = kRefOffsetBasis;
    if (size == 0 || data == nullptr)
        return state;
    const auto* bytes = static_cast<const uint8_t*>(data);
    for (size_t i = 0; i < size; ++i)
    {
        state ^= static_cast<uint64_t>(bytes[i]);
        state *= kRefPrime;
    }
    return state;
}

// Independent FNV-1a 64 reference folding in one little-endian word.
void RefFnv1a64Word(uint64_t& state, uint32_t v)
{
    for (int i = 0; i < 4; ++i)
    {
        state ^= static_cast<uint64_t>((v >> (8 * i)) & 0xFFu);
        state *= kRefPrime;
    }
}

// Independent digest reference over receipt words.
uint64_t RefDigest(const std::vector<uint32_t>& words)
{
    uint64_t state = kRefOffsetBasis;
    for (uint32_t word : words)
        RefFnv1a64Word(state, word);
    return state;
}

// Independent mesh hash reference over vertex positions, normals and indices.
uint64_t RefMeshHash(const Draw& d)
{
    uint64_t state = kRefOffsetBasis;
    auto mixFloat = [&state](float v) {
        uint32_t bits = 0;
        std::memcpy(&bits, &v, sizeof(bits));
        for (int i = 0; i < 4; ++i)
        {
            state ^= static_cast<uint64_t>((bits >> (8 * i)) & 0xFFu);
            state *= kRefPrime;
        }
    };
    for (const Vertex& v : d.geometry->vb)
    {
        for (uint32_t i = 0; i < 3u; ++i)
            mixFloat(v.position[i]);
        for (uint32_t i = 0; i < 3u; ++i)
            mixFloat(v.normal[i]);
    }
    for (const uint16_t index : d.geometry->ib)
    {
        for (uint32_t i = 0; i < 2u; ++i)
        {
            state ^= static_cast<uint64_t>((index >> (8 * i)) & 0xFFu);
            state *= kRefPrime;
        }
    }
    return state;
}

// Test helper: bit pattern of a float.
uint32_t FloatBits(float v)
{
    uint32_t bits = 0;
    std::memcpy(&bits, &v, sizeof(bits));
    return bits;
}

// Test helper: exact bitwise equality of two matrices.
bool SameMatrix(const float a[16], const float b[16])
{
    return std::memcmp(a, b, 16 * sizeof(float)) == 0;
}

// Test helper: matrix with all entries set to x.
void MakeMatrix(float m[16], float x)
{
    for (uint32_t i = 0; i < 16u; ++i)
        m[i] = 0.0f;
    m[0] = x;
    m[15] = 1.0f;
}

// Test helper: vertex with fixed position, normal and zero padding.
void FillVertex(Vertex& v)
{
    v.position[0] = 1.0f;
    v.position[1] = 2.0f;
    v.position[2] = 3.0f;
    v.normal[0] = 0.0f;
    v.normal[1] = 0.0f;
    v.normal[2] = 1.0f;
}

// A draw's mesh is never changed once published: clones it, edits the clone and gives it to the draw.
template <class Edit>
void EditMesh(Draw& d, Edit edit)
{
    auto mesh = std::make_shared<Mesh>(*d.geometry);
    edit(*mesh);
    d.geometry = std::move(mesh);
}

// Builds a draw with the identity fields, count indices below vertices and an
// affine row-major world/previous matrix; mesh is computed last.
Draw MakeDraw(uint32_t object, uint32_t lifetime, const char* model, uint32_t child, uint32_t bone,
              uint32_t first, uint32_t count, uint32_t vertices, float worldX, float prevX, bool history)
{
    Draw d{};
    d.object = object;
    d.lifetime = lifetime;
    d.model = level_rigid::modelHash(model);
    d.child = child;
    d.bone = bone;
    d.first = first;
    d.count = count;
    d.vertices = vertices;
    auto mesh = std::make_shared<Mesh>();
    mesh->vb.resize(vertices);
    for (uint32_t i = 0; i < vertices; ++i)
        FillVertex(mesh->vb[i]);
    mesh->ib.resize(count);
    for (uint32_t i = 0; i < count; ++i)
        mesh->ib[i] = static_cast<uint16_t>(vertices == 0 ? 0u : (i % vertices));
    d.geometry = std::move(mesh);
    MakeMatrix(d.world, worldX);
    MakeMatrix(d.previous, prevX);
    d.history = history;
    d.mesh = level_rigid::meshHash(d);
    return d;
}

// Test helper: stream with the given generation, draws and active flag.
Stream MakeStream(uint32_t generation, std::vector<Draw> draws, bool active)
{
    Stream s;
    s.active = active;
    s.generation = generation;
    s.draws = std::move(draws);
    return s;
}

// Independent 46-word receipt layout: ordinal, object, lifetime, modelLo,
// modelHi, child, bone, meshLo, meshHi, first, count, vertices, history,
// generation, world[16], previous[16] float bits.
std::vector<uint32_t> ExpectedReceipt(const Stream& s)
{
    std::vector<uint32_t> words;
    uint32_t ordinal = 0;
    for (const Draw& d : s.draws)
    {
        words.push_back(ordinal);
        ++ordinal;
        words.push_back(d.object);
        words.push_back(d.lifetime);
        words.push_back(static_cast<uint32_t>(d.model & 0xFFFFFFFFull));
        words.push_back(static_cast<uint32_t>(d.model >> 32));
        words.push_back(d.child);
        words.push_back(d.bone);
        words.push_back(static_cast<uint32_t>(d.mesh & 0xFFFFFFFFull));
        words.push_back(static_cast<uint32_t>(d.mesh >> 32));
        words.push_back(d.first);
        words.push_back(d.count);
        words.push_back(d.vertices);
        words.push_back(d.history ? 1u : 0u);
        words.push_back(s.generation);
        for (uint32_t i = 0; i < 16u; ++i)
            words.push_back(FloatBits(d.world[i]));
        for (uint32_t i = 0; i < 16u; ++i)
            words.push_back(FloatBits(d.previous[i]));
    }
    return words;
}

// A tweaked base draw must fail validate (one bad range/data rule each).
template <class Tweak>
void ExpectInvalidDraw(Tweak tweak)
{
    Draw d = MakeDraw(1, 2, "mat", 3, 4, 0, 3, 1, 1.0f, 1.0f, false);
    tweak(d);
    Stream s = MakeStream(1, {d}, true);
    CHECK(!level_rigid::validate(s));
}

// Model hashes combine key, lifetime, bone, mesh and draw bytes deterministically.
TEST(LevelRigid, ModelHashRules)
{
    CHECK_EQ(level_rigid::modelHash(nullptr), 0ull);
    CHECK_EQ(level_rigid::modelHash(""), 0ull);
    CHECK_EQ(level_rigid::modelHash("mat"), RefFnv1a64("mat", 3));
    CHECK_EQ(level_rigid::modelHash("a:b"), RefFnv1a64("a:b", 3));
    CHECK_EQ(level_rigid::modelHash("ab"), RefFnv1a64("ab", 2));
    CHECK(level_rigid::modelHash("ab") != level_rigid::modelHash("abc"));
}

// Mesh hashes match the independent FNV reference.
TEST(LevelRigid, MeshHashMatchesIndependentFnv)
{
    Draw d = MakeDraw(1, 2, "mat", 3, 4, 0, 3, 2, 1.0f, 1.0f, false);
    CHECK_EQ(level_rigid::meshHash(d), RefMeshHash(d));
    CHECK_EQ(d.mesh, RefMeshHash(d));
    // Buffers beyond the selected window are hashed too.
    Draw e = MakeDraw(1, 2, "mat", 3, 4, 0, 3, 1, 1.0f, 1.0f, false);
    EditMesh(e, [](Mesh& m) { m.vb.resize(2); m.ib.resize(5); });
    e.mesh = level_rigid::meshHash(e);
    CHECK_EQ(level_rigid::meshHash(e), RefMeshHash(e));
    Draw empty{};
    CHECK_EQ(level_rigid::meshHash(empty), kRefOffsetBasis);
    CHECK_EQ(level_rigid::meshHash(Mesh{}), kRefOffsetBasis);
}

// A draw without a mesh is refused, whatever its hash says.
TEST(LevelRigid, ValidateNullGeometryRefused)
{
    ExpectInvalidDraw([](Draw& d) { d.geometry.reset(); });
    ExpectInvalidDraw([](Draw& d) { d.geometry.reset(); d.mesh = level_rigid::meshHash(d); });
}

// Copies of a stream share the immutable mesh instead of copying it.
TEST(LevelRigid, CopiedStreamSharesTheMesh)
{
    const Stream s = MakeStream(1, {MakeDraw(1, 2, "mat", 3, 4, 0, 3, 1, 1.0f, 1.0f, false)}, true);
    const Stream copy = s;
    CHECK(copy.draws[0].geometry.get() == s.draws[0].geometry.get());
    CHECK(level_rigid::validate(copy));
}

// Active streams validate; inactive streams fail with a named error.
TEST(LevelRigid, ValidateStreamActiveAndInactive)
{
    Stream s{};
    CHECK(level_rigid::validate(s));
    Stream inactiveGen{};
    inactiveGen.generation = 1;
    CHECK(!level_rigid::validate(inactiveGen));
    Stream inactiveDraws{};
    inactiveDraws.draws.push_back(MakeDraw(1, 1, "mat", 0, 0, 0, 3, 1, 1.0f, 1.0f, false));
    CHECK(!level_rigid::validate(inactiveDraws));
    Stream activeEmpty{};
    activeEmpty.active = true;
    activeEmpty.generation = 1;
    CHECK(level_rigid::validate(activeEmpty));
    Stream activeGen0{};
    activeGen0.active = true;
    CHECK(!level_rigid::validate(activeGen0));
    Stream activeGood{};
    activeGood.active = true;
    activeGood.generation = 1;
    activeGood.draws.push_back(MakeDraw(1, 1, "mat", 0, 0, 0, 3, 1, 1.0f, 1.0f, false));
    CHECK(level_rigid::validate(activeGood));
}

// Draw ranges must stay inside the vertex and index streams.
TEST(LevelRigid, ValidateDrawRangeRules)
{
    ExpectInvalidDraw([](Draw& d) { d.object = 65535u; });
    ExpectInvalidDraw([](Draw& d) { d.child = 65535u; });
    ExpectInvalidDraw([](Draw& d) { d.bone = 65535u; });
    ExpectInvalidDraw([](Draw& d) { d.lifetime = 0u; });
    ExpectInvalidDraw([](Draw& d) { d.model = 0ull; });
    ExpectInvalidDraw([](Draw& d) { d.mesh = d.mesh + 1ull; });
    ExpectInvalidDraw([](Draw& d) { d.vertices = 0u; });
    ExpectInvalidDraw([](Draw& d) { d.vertices = static_cast<uint32_t>(d.geometry->vb.size()) + 1u; });
    ExpectInvalidDraw([](Draw& d) { d.count = 0u; });
    ExpectInvalidDraw([](Draw& d) { d.count = 2u; });
    ExpectInvalidDraw([](Draw& d) { d.first = 1u; });
    ExpectInvalidDraw([](Draw& d) {
        EditMesh(d, [&d](Mesh& m) { m.ib[0] = static_cast<uint16_t>(d.vertices); });
        d.mesh = level_rigid::meshHash(d);
    });
    Draw d = MakeDraw(1, 2, "mat", 3, 4, 0, 3, 1, 1.0f, 1.0f, false);
    Stream s = MakeStream(1, {d}, true);
    CHECK(level_rigid::validate(s));
}

// Vertex data needs the position element and a matching stride.
TEST(LevelRigid, ValidateVertexDataRules)
{
    Draw d = MakeDraw(1, 2, "mat", 3, 4, 0, 3, 1, 1.0f, 1.0f, false);
    EditMesh(d, [](Mesh& m) { m.vb[0].position[0] = std::numeric_limits<float>::quiet_NaN(); });
    d.mesh = level_rigid::meshHash(d);
    Stream s = MakeStream(1, {d}, true);
    CHECK(!level_rigid::validate(s));
    Draw e = MakeDraw(1, 2, "mat", 3, 4, 0, 3, 1, 1.0f, 1.0f, false);
    EditMesh(e, [](Mesh& m) { m.vb[0].normal[1] = std::numeric_limits<float>::infinity(); });
    e.mesh = level_rigid::meshHash(e);
    Stream s2 = MakeStream(1, {e}, true);
    CHECK(!level_rigid::validate(s2));
}

// World matrices must be finite; NaN and infinity fail.
TEST(LevelRigid, ValidateMatrixRules)
{
    Draw d = MakeDraw(1, 2, "mat", 3, 4, 0, 3, 1, 1.0f, 1.0f, false);
    d.world[0] = std::numeric_limits<float>::quiet_NaN();
    Stream s = MakeStream(1, {d}, true);
    CHECK(!level_rigid::validate(s));
    Draw e = MakeDraw(1, 2, "mat", 3, 4, 0, 3, 1, 1.0f, 1.0f, false);
    e.world[3] = 1.0f;
    Stream s2 = MakeStream(1, {e}, true);
    CHECK(!level_rigid::validate(s2));
    Draw f = MakeDraw(1, 2, "mat", 3, 4, 0, 3, 1, 1.0f, 1.0f, false);
    f.world[15] = 0.0f;
    Stream s3 = MakeStream(1, {f}, true);
    CHECK(!level_rigid::validate(s3));
    Draw g = MakeDraw(1, 2, "mat", 3, 4, 0, 3, 1, 1.0f, 1.0f, false);
    g.previous[0] = std::numeric_limits<float>::infinity();
    Stream s4 = MakeStream(1, {g}, true);
    CHECK(!level_rigid::validate(s4));
    Draw h = MakeDraw(1, 2, "mat", 3, 4, 0, 3, 1, 1.0f, 1.0f, false);
    h.previous[5] = 5.0f;
    Stream s5 = MakeStream(1, {h}, true);
    CHECK(!level_rigid::validate(s5));
    // history=true allows previous != world (still finite and affine)
    Draw k = MakeDraw(1, 2, "mat", 3, 4, 0, 3, 1, 1.0f, 5.0f, true);
    Stream s6 = MakeStream(1, {k}, true);
    CHECK(level_rigid::validate(s6));
}

// Duplicate gameplay ids with different keys fail; recycled ids need distinct keys.
TEST(LevelRigid, ValidateDuplicateKeyRules)
{
    Draw a = MakeDraw(1, 2, "mat", 3, 4, 0, 3, 1, 1.0f, 1.0f, false);
    // same (object,lifetime,model,child), different bone: still a duplicate
    // tuple and must be rejected (bone is not part of the tuple)
    Draw b = MakeDraw(1, 2, "mat", 3, 5, 0, 3, 1, 1.0f, 1.0f, false);
    Stream s = MakeStream(1, {a, b}, true);
    CHECK(!level_rigid::validate(s));
    // different model: allowed
    Draw c = MakeDraw(1, 2, "mat2", 3, 4, 0, 3, 1, 1.0f, 1.0f, false);
    Stream s2 = MakeStream(1, {a, c}, true);
    CHECK(level_rigid::validate(s2));
    // different child: allowed
    Draw d = MakeDraw(1, 2, "mat", 9, 4, 0, 3, 1, 1.0f, 1.0f, false);
    Stream s3 = MakeStream(1, {a, d}, true);
    CHECK(level_rigid::validate(s3));
    // true duplicate: same object,lifetime,model,child
    Draw e = MakeDraw(1, 2, "mat", 3, 4, 0, 3, 1, 9.0f, 9.0f, false);
    Stream s4 = MakeStream(1, {a, e}, true);
    CHECK(!level_rigid::validate(s4));
}

// Draws past the maximum are refused.
TEST(LevelRigid, ValidateMaxDraws)
{
    std::vector<Draw> draws;
    for (uint32_t i = 0; i < 4096u; ++i)
        draws.push_back(MakeDraw(i, 1, "mat", i, 0, 0, 3, 1, 1.0f, 1.0f, false));
    Stream s = MakeStream(1, draws, true);
    CHECK(level_rigid::validate(s));
    std::vector<Draw> big;
    for (uint32_t i = 0; i < 4097u; ++i)
        big.push_back(MakeDraw(i, 1, "mat", i, 0, 0, 3, 1, 1.0f, 1.0f, false));
    Stream sbig = MakeStream(1, big, true);
    CHECK(!level_rigid::validate(sbig));
}

// Each draw contributes exactly 46 receipt words in the pinned layout.
TEST(LevelRigid, ReceiptLayout46WordsPerDraw)
{
    Draw d0 = MakeDraw(7, 9, "mat", 4, 5, 0, 3, 2, 1.0f, 1.0f, false);
    Draw d1 = MakeDraw(8, 10, "mat2", 6, 7, 0, 3, 2, 2.0f, 3.0f, true);
    Stream s = MakeStream(4, {d0, d1}, true);
    CHECK(level_rigid::validate(s));
    const std::vector<uint32_t> rec = level_rigid::receipt(s);
    const std::vector<uint32_t> exp = ExpectedReceipt(s);
    CHECK_EQ(rec.size(), exp.size());
    CHECK_EQ(exp.size(), static_cast<size_t>(2u * 46u));
    for (size_t i = 0; i < exp.size(); ++i)
        CHECK_EQ(rec[i], exp[i]);
    // First row: ordinal, object, lifetime, modelLo/Hi, child, bone, meshLo/Hi,
    // first, count, vertices, history, generation, world[16], previous[16].
    CHECK_EQ(rec[0], 0u);
    CHECK_EQ(rec[1], 7u);
    CHECK_EQ(rec[2], 9u);
    CHECK_EQ(rec[5], 4u);
    CHECK_EQ(rec[6], 5u);
    CHECK_EQ(rec[9], 0u);
    CHECK_EQ(rec[10], 3u);
    CHECK_EQ(rec[11], 2u);
    CHECK_EQ(rec[12], 0u);
    CHECK_EQ(rec[13], 4u);
    CHECK_EQ(rec[14], FloatBits(d0.world[0]));
    CHECK_EQ(rec[45], FloatBits(d0.previous[15]));
    // Second row: ordinal 1, history 1 (previous differs from world).
    CHECK_EQ(rec[46], 1u);
    CHECK_EQ(rec[58], 1u);
}

// The receipt digest matches the independent FNV reference.
TEST(LevelRigid, ReceiptDigestMatchesIndependentFnv)
{
    Draw d0 = MakeDraw(7, 9, "mat", 4, 5, 0, 3, 2, 1.0f, 1.0f, false);
    Stream s = MakeStream(4, {d0}, true);
    const std::vector<uint32_t> rec = level_rigid::receipt(s);
    CHECK_EQ(level_rigid::digest(s), RefDigest(rec));
    const std::vector<uint32_t> exp = ExpectedReceipt(s);
    CHECK_EQ(level_rigid::digest(s), RefDigest(exp));
    Stream empty = MakeStream(9, {}, true);
    CHECK_EQ(level_rigid::digest(empty), kRefOffsetBasis);
    CHECK_EQ(level_rigid::receipt(empty).size(), 0u);
}

// On the first frame the previous matrix equals the world matrix.
TEST(LevelRigid, HistoryFirstFramePreviousEqualsWorld)
{
    level_rigid::History h;
    Draw d1 = MakeDraw(1, 10, "mat", 2, 3, 0, 3, 1, 1.0f, 1.0f, false);
    Stream s1 = MakeStream(5, {d1}, true);
    CHECK(h.resolve(s1, false, 100));
    CHECK(!s1.draws[0].history);
    CHECK(SameMatrix(s1.draws[0].previous, s1.draws[0].world));
}

// Consecutive frames reuse the previous world matrix.
TEST(LevelRigid, HistoryContinuityReusesPreviousWorld)
{
    level_rigid::History h;
    Draw d1 = MakeDraw(1, 10, "mat", 2, 3, 0, 3, 1, 1.0f, 1.0f, false);
    Stream s1 = MakeStream(5, {d1}, true);
    CHECK(h.resolve(s1, false, 100));
    Draw d2 = MakeDraw(1, 10, "mat", 2, 3, 0, 3, 1, 2.0f, 2.0f, false);
    Stream s2 = MakeStream(5, {d2}, true);
    CHECK(h.resolve(s2, false, 101));
    CHECK(s2.draws[0].history);
    CHECK(SameMatrix(s2.draws[0].previous, d1.world));
}

// A key change resets the previous matrix.
TEST(LevelRigid, HistoryKeyChangeResetsPrevious)
{
    level_rigid::History h;
    Draw d1 = MakeDraw(1, 10, "mat", 2, 3, 0, 3, 1, 1.0f, 1.0f, false);
    Stream s1 = MakeStream(5, {d1}, true);
    CHECK(h.resolve(s1, false, 100));
    // same object/lifetime, changed child -> different key
    Draw d2 = MakeDraw(1, 10, "mat", 9, 3, 0, 3, 1, 2.0f, 2.0f, false);
    Stream s2 = MakeStream(5, {d2}, true);
    CHECK(h.resolve(s2, false, 101));
    CHECK(!s2.draws[0].history);
    CHECK(SameMatrix(s2.draws[0].previous, s2.draws[0].world));
}

// A lifetime change resets the previous matrix.
TEST(LevelRigid, HistoryLifetimeChangeResetsPrevious)
{
    level_rigid::History h;
    Draw d1 = MakeDraw(1, 10, "mat", 2, 3, 0, 3, 1, 1.0f, 1.0f, false);
    Stream s1 = MakeStream(5, {d1}, true);
    CHECK(h.resolve(s1, false, 100));
    // only lifetime changes -> different key, previous does not carry over
    Draw d2 = MakeDraw(1, 11, "mat", 2, 3, 0, 3, 1, 2.0f, 2.0f, false);
    Stream s2 = MakeStream(5, {d2}, true);
    CHECK(h.resolve(s2, false, 101));
    CHECK(!s2.draws[0].history);
    CHECK(SameMatrix(s2.draws[0].previous, s2.draws[0].world));
}

// A bone change resets the previous matrix.
TEST(LevelRigid, HistoryBoneChangeResetsPrevious)
{
    level_rigid::History h;
    Draw d1 = MakeDraw(1, 10, "mat", 2, 3, 0, 3, 1, 1.0f, 1.0f, false);
    Stream s1 = MakeStream(5, {d1}, true);
    CHECK(h.resolve(s1, false, 100));
    // only bone changes -> different key, previous does not carry over
    Draw d2 = MakeDraw(1, 10, "mat", 2, 4, 0, 3, 1, 2.0f, 2.0f, false);
    Stream s2 = MakeStream(5, {d2}, true);
    CHECK(h.resolve(s2, false, 101));
    CHECK(!s2.draws[0].history);
    CHECK(SameMatrix(s2.draws[0].previous, s2.draws[0].world));
}

// A mesh change resets the previous matrix.
TEST(LevelRigid, HistoryMeshChangeResetsPrevious)
{
    level_rigid::History h;
    Draw d1 = MakeDraw(1, 10, "mat", 2, 3, 0, 3, 2, 1.0f, 1.0f, false);
    Stream s1 = MakeStream(5, {d1}, true);
    CHECK(h.resolve(s1, false, 100));
    // same object/lifetime/model/child/bone, vertex data moved and the mesh
    // re-hashed -> different mesh key, previous does not carry over
    Draw d2 = MakeDraw(1, 10, "mat", 2, 3, 0, 3, 2, 2.0f, 2.0f, false);
    EditMesh(d2, [](Mesh& m) { m.vb[1].position[1] = 7.0f; });
    d2.mesh = level_rigid::meshHash(d2);
    CHECK(d2.mesh != d1.mesh);
    Stream s2 = MakeStream(5, {d2}, true);
    CHECK(h.resolve(s2, false, 101));
    CHECK(!s2.draws[0].history);
    CHECK(SameMatrix(s2.draws[0].previous, s2.draws[0].world));
}

// A window switch with unchanged geometry keeps continuity.
TEST(LevelRigid, HistoryWindowSwitchWithUnchangedGeometryKeepsContinuity)
{
    level_rigid::History h;
    // One whole-geometry mesh, three selected windows. The window is not part
    // of the key, so a progressive switch keeps the previous world.
    Draw base = MakeDraw(1, 10, "mat", 2, 3, 0, 6, 6, 1.0f, 1.0f, false);
    Draw d1 = base;
    d1.first = 0;
    d1.count = 3;
    Draw d2 = base;
    d2.first = 0;
    d2.count = 6;
    MakeMatrix(d2.world, 2.0f);
    MakeMatrix(d2.previous, 2.0f);
    Draw d3 = base;
    d3.first = 3;
    d3.count = 3;
    MakeMatrix(d3.world, 3.0f);
    MakeMatrix(d3.previous, 3.0f);

    CHECK_EQ(d1.mesh, d2.mesh);
    CHECK_EQ(d1.mesh, d3.mesh);

    Stream s1 = MakeStream(5, {d1}, true);
    CHECK(h.resolve(s1, false, 100));
    CHECK(!s1.draws[0].history);
    Stream s2 = MakeStream(5, {d2}, true);
    CHECK(h.resolve(s2, false, 101));
    CHECK(s2.draws[0].history);
    CHECK(SameMatrix(s2.draws[0].previous, d1.world));
    Stream s3 = MakeStream(5, {d3}, true);
    CHECK(h.resolve(s3, false, 102));
    CHECK(s3.draws[0].history);
    CHECK(SameMatrix(s3.draws[0].previous, d2.world));
}

// A frame gap resets continuity.
TEST(LevelRigid, HistoryGapResetsContinuity)
{
    level_rigid::History h;
    Draw d1 = MakeDraw(1, 10, "mat", 2, 3, 0, 3, 1, 1.0f, 1.0f, false);
    Stream s1 = MakeStream(5, {d1}, true);
    CHECK(h.resolve(s1, false, 100));
    // frame 102: frame 101 is missing -> not consecutive
    Draw d2 = MakeDraw(1, 10, "mat", 2, 3, 0, 3, 1, 2.0f, 2.0f, false);
    Stream s2 = MakeStream(5, {d2}, true);
    CHECK(h.resolve(s2, false, 102));
    CHECK(!s2.draws[0].history);
    CHECK(SameMatrix(s2.draws[0].previous, s2.draws[0].world));
}

// A non-increasing frame number is rejected.
TEST(LevelRigid, HistoryNonIncreasingFrameRejected)
{
    level_rigid::History h;
    Draw d1 = MakeDraw(1, 10, "mat", 2, 3, 0, 3, 1, 1.0f, 1.0f, false);
    Stream s1 = MakeStream(5, {d1}, true);
    CHECK(h.resolve(s1, false, 100));
    Draw d2 = MakeDraw(1, 10, "mat", 2, 3, 0, 3, 1, 2.0f, 2.0f, false);
    Stream s2 = MakeStream(5, {d2}, true);
    CHECK(!h.resolve(s2, false, 100));
    CHECK(!s2.draws[0].history);
    CHECK(SameMatrix(s2.draws[0].previous, s2.draws[0].world));
    // the rejected frame did not advance: frame 101 is still consecutive to 100
    Draw d3 = MakeDraw(1, 10, "mat", 2, 3, 0, 3, 1, 3.0f, 3.0f, false);
    Stream s3 = MakeStream(5, {d3}, true);
    CHECK(h.resolve(s3, false, 101));
    CHECK(s3.draws[0].history);
    CHECK(SameMatrix(s3.draws[0].previous, d1.world));
}

// A generation regression is rejected.
TEST(LevelRigid, HistoryGenerationRegressionRejected)
{
    level_rigid::History h;
    Draw d1 = MakeDraw(1, 10, "mat", 2, 3, 0, 3, 1, 1.0f, 1.0f, false);
    Stream s1 = MakeStream(5, {d1}, true);
    CHECK(h.resolve(s1, false, 100));
    Draw d2 = MakeDraw(1, 10, "mat", 2, 3, 0, 3, 1, 2.0f, 2.0f, false);
    Stream s2 = MakeStream(4, {d2}, true);
    CHECK(!h.resolve(s2, false, 101));
    CHECK(!s2.draws[0].history);
    // a new generation is accepted but is not continuous
    Draw d3 = MakeDraw(1, 10, "mat", 2, 3, 0, 3, 1, 3.0f, 3.0f, false);
    Stream s3 = MakeStream(6, {d3}, true);
    CHECK(h.resolve(s3, false, 100));
    CHECK(!s3.draws[0].history);
    CHECK(SameMatrix(s3.draws[0].previous, s3.draws[0].world));
}

// PiP views keep independent history from the main view.
TEST(LevelRigid, HistoryPipViewsIndependent)
{
    level_rigid::History h;
    Draw a = MakeDraw(1, 10, "mat", 2, 3, 0, 3, 1, 1.0f, 1.0f, false);
    Stream sa = MakeStream(5, {a}, true);
    CHECK(h.resolve(sa, false, 100));
    Draw b = MakeDraw(1, 10, "mat", 2, 3, 0, 3, 1, 2.0f, 2.0f, false);
    Stream sb = MakeStream(5, {b}, true);
    CHECK(h.resolve(sb, false, 101));
    CHECK(sb.draws[0].history);
    CHECK(SameMatrix(sb.draws[0].previous, a.world));
    // pip has its own frames: 100 then 101 consecutive
    Draw pa = MakeDraw(1, 10, "mat", 2, 3, 0, 3, 1, 5.0f, 5.0f, false);
    Stream spa = MakeStream(5, {pa}, true);
    CHECK(h.resolve(spa, true, 100));
    CHECK(!spa.draws[0].history);
    Draw pb = MakeDraw(1, 10, "mat", 2, 3, 0, 3, 1, 6.0f, 6.0f, false);
    Stream spb = MakeStream(5, {pb}, true);
    CHECK(h.resolve(spb, true, 101));
    CHECK(spb.draws[0].history);
    CHECK(SameMatrix(spb.draws[0].previous, pa.world));
}

// --- whole-mesh checks: once per published mesh object ---

// Holds the forced full check at one value for a scope and restores it.
struct FullCheck
{
    const bool previous = level_mesh_check::forceFull.load();
    explicit FullCheck(bool on) { level_mesh_check::forceFull = on; }
    ~FullCheck() { level_mesh_check::forceFull = previous; }
};

// One draw over a caller-owned mesh, so a test can change it in place.
Stream MutableStream(const std::shared_ptr<Mesh>& mesh)
{
    Draw d = MakeDraw(1, 2, "mat", 3, 4, 0, 3, 1, 1.0f, 1.0f, false);
    d.geometry = mesh;
    d.mesh = level_rigid::meshHash(*mesh);
    return MakeStream(1, {d}, true);
}

std::shared_ptr<Mesh> OneTriangle()
{
    auto mesh = std::make_shared<Mesh>();
    mesh->vb.resize(1);
    FillVertex(mesh->vb[0]);
    mesh->ib = {0, 0, 0};
    return mesh;
}

// Bytes hashed by one call.
template <class Call>
uint64_t HashedBy(Call call)
{
    const uint64_t before = level_rigid::meshBytesHashed.load();
    call();
    return level_rigid::meshBytesHashed.load() - before;
}

// The frame's mesh_reuse switch off, as the main thread takes it before a frame.
struct ReuseOff
{
    const r5_fix_switches::Mask previous = r5_fix_switches::requested();
    ReuseOff()
    {
        r5_fix_switches::request(previous | r5_fix_switches::bit(r5_fix_switches::Fix::mesh_reuse));
        r5_fix_switches::takeFrame();
    }
    ~ReuseOff()
    {
        r5_fix_switches::request(previous);
        r5_fix_switches::takeFrame();
    }
};

// A run of the R4 control.
struct UnsharedRun
{
    const bool previous = level_rigid::unsharedRun.load();
    UnsharedRun() { level_rigid::unsharedRun = true; }
    ~UnsharedRun() { level_rigid::unsharedRun = previous; }
};

// A frame of two draws of one mesh: every pass hashes both, nothing is remembered.
void CheckEveryDrawIsChecked()
{
    const auto mesh = OneTriangle();
    Stream s = MutableStream(mesh);
    s.draws.push_back(s.draws[0]);
    s.draws[1].object = 9;
    const uint64_t bytes = sizeof(Vertex) + 3 * sizeof(uint16_t);
    level_rigid::History history;
    // The producer's checks and the submit check of one DX12 frame.
    CHECK_EQ(HashedBy([&] {
        CHECK(level_rigid::validate(s));
        CHECK(history.resolve(s, false, 1));
        CHECK(level_rigid::validate(s));
        CHECK(level_rigid::validate(s));
    }), 8 * bytes);
    CHECK(level_rigid::validate(s));
    mesh->vb[0].position[0] += 1.0f;
    CHECK(!level_rigid::validate(s));
}

TEST(LevelRigid, SwitchOffChecksEveryDraw)
{
    const FullCheck cached(false);
    const ReuseOff off;
    CheckEveryDrawIsChecked();
}

TEST(LevelRigid, ControlRunChecksEveryDraw)
{
    const FullCheck cached(false);
    const UnsharedRun control;
    CheckEveryDrawIsChecked();
}

// A published mesh is hashed once, however many draws, copies and passes use it.
TEST(LevelRigid, MeshIsCheckedOncePerObject)
{
    const FullCheck cached(false);
    const auto mesh = OneTriangle();
    Stream s = MutableStream(mesh);
    s.draws.push_back(s.draws[0]);
    s.draws[1].object = 9;
    const uint64_t bytes = sizeof(Vertex) + 3 * sizeof(uint16_t);
    CHECK_EQ(HashedBy([&] { CHECK(level_rigid::validate(s)); }), bytes);
    const Stream copy = s;
    level_rigid::History history;
    CHECK_EQ(HashedBy([&] {
        CHECK(level_rigid::validate(s));
        CHECK(level_rigid::validate(copy));
        CHECK(history.resolve(s, false, 1));
    }), 0u);
    // Equal bytes in another object are another mesh.
    const Stream other = MutableStream(std::make_shared<Mesh>(*mesh));
    CHECK_EQ(HashedBy([&] { CHECK(level_rigid::validate(other)); }), bytes);
}

// A published mesh is never changed; DX12's cached check relies on that.
TEST(LevelRigid, CachedCheckDoesNotSeeAChangeInPlace)
{
    const FullCheck cached(false);
    const auto mesh = OneTriangle();
    const Stream s = MutableStream(mesh);
    CHECK(level_rigid::validate(s));
    mesh->vb[0].position[0] = 5.0f;
    CHECK(level_rigid::validate(s));
}

// With the forced full check a change in place is refused on the next call.
TEST(LevelRigid, FullCheckRefusesAChangeInPlace)
{
    const FullCheck full(true);
    const auto mesh = OneTriangle();
    const Stream s = MutableStream(mesh);
    CHECK(level_rigid::validate(s));
    mesh->vb[0].position[0] = 5.0f;
    CHECK(!level_rigid::validate(s));
    mesh->vb[0].position[0] = 1.0f;
    mesh->ib[0] = 1;
    CHECK(!level_rigid::validate(s));
}

// Vulkan's rules check everything on every call.
VK_TEST(LevelRigid, VulkanRefusesAChangeInPlaceOnTheNextCall)
{
    const FullCheck cached(false);
    const auto mesh = OneTriangle();
    const Stream s = MutableStream(mesh);
    const uint64_t bytes = sizeof(Vertex) + 3 * sizeof(uint16_t);
    CHECK_EQ(HashedBy([&] { CHECK(level_rigid::validate(s)); }), bytes);
    CHECK_EQ(HashedBy([&] { CHECK(level_rigid::validate(s)); }), bytes);
    mesh->vb[0].position[0] = 5.0f;
    CHECK(!level_rigid::validate(s));
}

// A proved index window does not excuse another one of the same mesh.
TEST(LevelRigid, GoodWindowDoesNotExcuseABadOne)
{
    const FullCheck cached(false);
    const auto mesh = OneTriangle();
    mesh->ib = {0, 0, 0, 0, 0, 1};
    const Stream good = MutableStream(mesh);
    CHECK(level_rigid::validate(good));
    Stream bad = good;
    bad.draws[0].first = 3;
    CHECK(!level_rigid::validate(bad));
    CHECK(!level_rigid::validate(bad));
    Stream both = good;
    both.draws.push_back(bad.draws[0]);
    both.draws[1].object = 9;
    CHECK(!level_rigid::validate(both));
}

// A new mesh where a checked one was is checked again.
TEST(LevelRigid, NewMeshAtAnOldAddressIsCheckedAgain)
{
    const FullCheck cached(false);
    alignas(Mesh) static unsigned char storage[sizeof(Mesh)];
    const auto publish = [](float x) {
        Mesh* mesh = new (storage) Mesh(*OneTriangle());
        mesh->vb[0].position[0] = x;
        return std::shared_ptr<Mesh>(mesh, [](Mesh* m) { m->~Mesh(); });
    };
    uint64_t first = 0;
    {
        const Stream s = MutableStream(publish(1.0f));
        first = s.draws[0].mesh;
        CHECK(level_rigid::validate(s));
    }
    Stream s = MutableStream(publish(2.0f));
    CHECK(s.draws[0].mesh != first);
    CHECK(level_rigid::validate(s));
    s.draws[0].mesh = first;
    CHECK(!level_rigid::validate(s));
}

// The per-draw rules still run after the mesh was accepted.
TEST(LevelRigid, PerDrawRulesRefuseAfterACachedSuccess)
{
    const FullCheck cached(false);
    const auto mesh = OneTriangle();
    const Stream s = MutableStream(mesh);
    CHECK(level_rigid::validate(s));
    const auto refused = [&s](auto tweak) {
        Stream bad = s;
        tweak(bad.draws[0]);
        return !level_rigid::validate(bad);
    };
    CHECK(refused([](Draw& d) { d.object = 65535u; }));
    CHECK(refused([](Draw& d) { d.mesh += 1ull; }));
    CHECK(refused([](Draw& d) { d.vertices = 2u; }));
    CHECK(refused([](Draw& d) { d.count = 6u; }));
    CHECK(refused([](Draw& d) { d.first = 1u; }));
    CHECK(refused([](Draw& d) { d.world[15] = 0.0f; }));
    CHECK(refused([](Draw& d) { d.geometry.reset(); }));
}

// --- producer mesh store (level_rigid_store.h) ---

// Stands for the reference-counted handle of a source block.
using FakeHold = std::shared_ptr<int>;
using Store = level_rigid_store::Store<FakeHold, FakeHold>;

std::shared_ptr<const Mesh> StoredMesh() { return OneTriangle(); }

// The same source gives back the same mesh object with its hash.
TEST(LevelRigidStore, HitReturnsTheSameMesh)
{
    Store store;
    const FakeHold v = std::make_shared<int>(0), i = std::make_shared<int>(0);
    const level_rigid_store::Key key{v.get(), i.get(), 1, 3};
    CHECK(store.find(key) == nullptr);
    const auto mesh = StoredMesh();
    CHECK_EQ(store.insert(key, mesh, 77, v, i).entries, 0u);
    const Store::Entry* found = store.find(key);
    CHECK(found != nullptr);
    CHECK(found->mesh.get() == mesh.get());
    CHECK_EQ(found->hash, 77ull);
    CHECK_EQ(store.size(), 1u);
    CHECK_EQ(store.bytes(), static_cast<uint64_t>(sizeof(Vertex) + 3 * sizeof(uint16_t)));
    CHECK_EQ(v.use_count(), 2);
    CHECK_EQ(i.use_count(), 2);
}

// Any differing part of the key is another mesh.
TEST(LevelRigidStore, AnyKeyPartDiffersIsAMiss)
{
    Store store;
    const FakeHold v = std::make_shared<int>(0), i = std::make_shared<int>(0), other = std::make_shared<int>(0);
    store.insert({v.get(), i.get(), 1, 3}, StoredMesh(), 1, v, i);
    CHECK(store.find({other.get(), i.get(), 1, 3}) == nullptr);
    CHECK(store.find({v.get(), other.get(), 1, 3}) == nullptr);
    CHECK(store.find({v.get(), i.get(), 2, 3}) == nullptr);
    CHECK(store.find({v.get(), i.get(), 1, 6}) == nullptr);
    CHECK(store.find({v.get(), i.get(), 1, 3}) != nullptr);
}

// Clear releases meshes and handles; a stream keeps its mesh.
TEST(LevelRigidStore, ClearReleasesHandlesAndStreamsStayValid)
{
    const FullCheck cached(false);
    Store store;
    const FakeHold v = std::make_shared<int>(0), i = std::make_shared<int>(0);
    const level_rigid_store::Key key{v.get(), i.get(), 1, 3};
    Stream s;
    {
        const auto mesh = OneTriangle();
        store.insert(key, mesh, level_rigid::meshHash(*mesh), v, i);
        s = MutableStream(mesh);
    }
    const level_rigid_store::Dropped dropped = store.clear();
    CHECK_EQ(dropped.entries, 1u);
    CHECK_EQ(dropped.bytes, static_cast<uint64_t>(sizeof(Vertex) + 3 * sizeof(uint16_t)));
    CHECK_EQ(store.size(), 0u);
    CHECK_EQ(store.bytes(), 0ull);
    CHECK_EQ(v.use_count(), 1);
    CHECK_EQ(i.use_count(), 1);
    CHECK(store.find(key) == nullptr);
    CHECK(level_rigid::validate(s));
    CHECK_EQ(store.clear().entries, 0u);
}

// A full store is cleared before the next insert, by entries and by bytes.
TEST(LevelRigidStore, CapReleasesTheHandles)
{
    const FakeHold a = std::make_shared<int>(0), b = std::make_shared<int>(0), c = std::make_shared<int>(0);
    const uint64_t one = sizeof(Vertex) + 3 * sizeof(uint16_t);
    Store byEntries(2, 1000);
    CHECK_EQ(byEntries.insert({a.get(), a.get(), 1, 3}, StoredMesh(), 1, a, a).entries, 0u);
    CHECK_EQ(byEntries.insert({b.get(), b.get(), 1, 3}, StoredMesh(), 2, b, b).entries, 0u);
    CHECK_EQ(byEntries.insert({c.get(), c.get(), 1, 3}, StoredMesh(), 3, c, c).entries, 2u);
    CHECK_EQ(byEntries.size(), 1u);
    CHECK_EQ(a.use_count(), 1);
    CHECK_EQ(b.use_count(), 1);
    CHECK_EQ(c.use_count(), 3);
    byEntries.clear();

    Store byBytes(16, 2 * one - 1);
    byBytes.insert({a.get(), a.get(), 1, 3}, StoredMesh(), 1, a, a);
    CHECK_EQ(byBytes.insert({b.get(), b.get(), 1, 3}, StoredMesh(), 2, b, b).bytes, one);
    CHECK_EQ(byBytes.size(), 1u);
    CHECK_EQ(byBytes.bytes(), one);
    CHECK_EQ(a.use_count(), 1);
}

// The producer's build of one part from a source the test can change.
struct Source
{
    Mesh mesh = *OneTriangle();
    int builds = 0;
    level_rigid_store::Built operator()()
    {
        ++builds;
        auto copy = std::make_shared<const Mesh>(mesh);
        const uint64_t hash = level_rigid::meshHash(*copy);
        return {std::move(copy), hash};
    }
};

TEST(LevelRigidStore, TakeReusesTheKeptMesh)
{
    Store store;
    Source source;
    const FakeHold v = std::make_shared<int>(0), i = std::make_shared<int>(0);
    const level_rigid_store::Key key{v.get(), i.get(), 1, 3};
    const level_rigid_store::Mode mode{true, true, false};
    const level_rigid_store::Taken first = store.take(key, mode, v, i, source);
    const level_rigid_store::Taken second = store.take(key, mode, v, i, source);
    CHECK_EQ(source.builds, 1);
    CHECK(first.part.mesh.get() == second.part.mesh.get());
    CHECK_EQ(first.part.hash, second.part.hash);
    CHECK_EQ(store.hits(), 1ull);
    CHECK_EQ(store.compared(), 0ull);
}

// Vulkan and the R4 control share nothing; without reuse and full check a DX12 run keeps nothing either.
TEST(LevelRigidStore, TakeKeepsNothingWhenNotShared)
{
    Store store;
    Source source;
    const FakeHold v = std::make_shared<int>(0), i = std::make_shared<int>(0);
    const level_rigid_store::Key key{v.get(), i.get(), 1, 3};
    for (const level_rigid_store::Mode mode : {level_rigid_store::Mode{false, true, false},
             level_rigid_store::Mode{false, true, true}, level_rigid_store::Mode{true, false, false}})
    {
        const auto a = store.take(key, mode, v, i, source);
        const auto b = store.take(key, mode, v, i, source);
        CHECK(a.part.mesh.get() != b.part.mesh.get());
        CHECK_EQ(store.size(), 0u);
    }
    CHECK_EQ(source.builds, 6);
    CHECK_EQ(v.use_count(), 1);
}

// The full check compares with or without reuse, so a source changed between two draws is seen.
TEST(LevelRigidStore, FullCheckComparesWithAndWithoutReuse)
{
    for (const bool reuse : {false, true})
    {
        Store store;
        Source source;
        const FakeHold v = std::make_shared<int>(0), i = std::make_shared<int>(0);
        const level_rigid_store::Key key{v.get(), i.get(), 1, 3};
        const level_rigid_store::Mode mode{true, reuse, true};
        CHECK(!store.take(key, mode, v, i, source).changed);
        CHECK(!store.take(key, mode, v, i, source).changed);
        CHECK_EQ(store.compared(), 1ull);
        source.mesh.vb[0].position[1] += 1.0f;
        CHECK(store.take(key, mode, v, i, source).changed);
        CHECK_EQ(store.compared(), 2ull);
        CHECK_EQ(source.builds, 3);
        CHECK_EQ(store.clear().compared, 2ull);
        CHECK_EQ(store.compared(), 0ull);
    }
}

// A rejected binding loses the view; a valid rigid item after it fills nothing.
TEST(LevelRigidStore, LostViewKeepsNothingUntilReopened)
{
    Store store;
    Source source;
    const FakeHold v = std::make_shared<int>(0), i = std::make_shared<int>(0);
    const level_rigid_store::Key key{v.get(), i.get(), 1, 3};
    const level_rigid_store::Mode mode{true, true, false};
    store.take(key, mode, v, i, source);
    CHECK_EQ(store.lose().entries, 1u);
    CHECK_EQ(v.use_count(), 1);
    CHECK(store.take(key, mode, v, i, source).part.mesh != nullptr);
    CHECK_EQ(store.size(), 0u);
    CHECK_EQ(v.use_count(), 1);
    store.reopen();
    store.take(key, mode, v, i, source);
    CHECK_EQ(store.size(), 1u);
}

// A mesh over the whole budget is drawn but not kept, and drops nothing.
TEST(LevelRigidStore, OversizedMeshIsDrawnButNotKept)
{
    const FakeHold v = std::make_shared<int>(0), i = std::make_shared<int>(0), w = std::make_shared<int>(0);
    const level_rigid_store::Mode mode{true, true, false};
    Store store(16, 29);
    auto small = std::make_shared<Mesh>(*OneTriangle());
    small->ib = {0}; // 26 bytes
    store.insert({w.get(), w.get(), 1, 1}, small, 1, w, w);
    Source source; // the 30-byte triangle
    const level_rigid_store::Taken taken = store.take({v.get(), i.get(), 1, 3}, mode, v, i, source);
    CHECK(taken.part.mesh != nullptr);
    CHECK_EQ(taken.part.hash, level_rigid::meshHash(source.mesh));
    CHECK_EQ(taken.dropped.entries, 0u);
    CHECK_EQ(store.size(), 1u);
    CHECK_EQ(store.bytes(), 26ull);
    CHECK_EQ(v.use_count(), 1);
    Store none(0, 1000);
    none.take({v.get(), i.get(), 1, 3}, mode, v, i, source);
    CHECK_EQ(none.size(), 0u);
}

// The full check's byte comparison sees any difference.
TEST(LevelRigidStore, SameBytesSeesAnyDifference)
{
    const Mesh a = *OneTriangle();
    CHECK(level_rigid_store::sameBytes(a, a));
    Mesh b = a;
    b.vb[0].normal[2] = -1.0f;
    CHECK(!level_rigid_store::sameBytes(a, b));
    b = a;
    b.ib[2] = 1;
    CHECK(!level_rigid_store::sameBytes(a, b));
    b = a;
    b.ib.push_back(0);
    CHECK(!level_rigid_store::sameBytes(a, b));
    b = a;
    b.vb.push_back(b.vb[0]);
    CHECK(!level_rigid_store::sameBytes(a, b));
    CHECK(level_rigid_store::sameBytes(Mesh{}, Mesh{}));
}

// An active empty stream resets continuity as occlusion.
TEST(LevelRigid, HistoryOcclusionEmptyStreamResetsContinuity)
{
    level_rigid::History h;
    Draw a = MakeDraw(1, 10, "mat", 2, 3, 0, 3, 1, 1.0f, 1.0f, false);
    Stream s1 = MakeStream(5, {a}, true);
    CHECK(h.resolve(s1, false, 100));
    // main frame 101: active stream with zero draws (occlusion)
    Stream sEmpty = MakeStream(5, {}, true);
    CHECK(h.resolve(sEmpty, false, 101));
    // main frame 102: same key as frame 100, but the empty frame broke continuity
    Draw b = MakeDraw(1, 10, "mat", 2, 3, 0, 3, 1, 2.0f, 2.0f, false);
    Stream s2 = MakeStream(5, {b}, true);
    CHECK(h.resolve(s2, false, 102));
    CHECK(!s2.draws[0].history);
    CHECK(SameMatrix(s2.draws[0].previous, s2.draws[0].world));
    // pip is unaffected: its frames 100 and 101 are consecutive with the same key
    Draw pa = MakeDraw(1, 10, "mat", 2, 3, 0, 3, 1, 5.0f, 5.0f, false);
    Stream spa = MakeStream(5, {pa}, true);
    CHECK(h.resolve(spa, true, 100));
    Draw pb = MakeDraw(1, 10, "mat", 2, 3, 0, 3, 1, 6.0f, 6.0f, false);
    Stream spb = MakeStream(5, {pb}, true);
    CHECK(h.resolve(spb, true, 101));
    CHECK(spb.draws[0].history);
    CHECK(SameMatrix(spb.draws[0].previous, pa.world));
}

// Clearing drops continuity.
TEST(LevelRigid, HistoryClearDropsContinuity)
{
    level_rigid::History h;
    Draw d1 = MakeDraw(1, 10, "mat", 2, 3, 0, 3, 1, 1.0f, 1.0f, false);
    Stream s1 = MakeStream(5, {d1}, true);
    CHECK(h.resolve(s1, false, 100));
    Draw d2 = MakeDraw(1, 10, "mat", 2, 3, 0, 3, 1, 2.0f, 2.0f, false);
    Stream s2 = MakeStream(5, {d2}, true);
    CHECK(h.resolve(s2, false, 101));
    CHECK(s2.draws[0].history);
    CHECK(SameMatrix(s2.draws[0].previous, d1.world));
    h.clear();
    Draw d3 = MakeDraw(1, 10, "mat", 2, 3, 0, 3, 1, 3.0f, 3.0f, false);
    Stream s3 = MakeStream(5, {d3}, true);
    CHECK(h.resolve(s3, false, 102));
    CHECK(!s3.draws[0].history);
    CHECK(SameMatrix(s3.draws[0].previous, s3.draws[0].world));
}

// A rejected frame does not advance history.
TEST(LevelRigid, HistoryRejectedFrameDoesNotAdvance)
{
    level_rigid::History h;
    Draw d1 = MakeDraw(1, 10, "mat", 2, 3, 0, 3, 1, 1.0f, 1.0f, false);
    Stream s1 = MakeStream(5, {d1}, true);
    CHECK(h.resolve(s1, false, 100));
    // invalid frame: mesh mismatch
    Draw bad = MakeDraw(1, 10, "mat", 2, 3, 0, 3, 1, 2.0f, 2.0f, false);
    bad.mesh = bad.mesh + 1ull;
    Stream sbad = MakeStream(5, {bad}, true);
    CHECK(!h.resolve(sbad, false, 101));
    CHECK(!sbad.draws[0].history);
    CHECK(SameMatrix(sbad.draws[0].previous, sbad.draws[0].world));
    // inactive stream
    Stream sinactive{};
    CHECK(!h.resolve(sinactive, false, 101));
    // the rejected frames did not advance: frame 101 is still consecutive to 100
    Draw d2 = MakeDraw(1, 10, "mat", 2, 3, 0, 3, 1, 2.0f, 2.0f, false);
    Stream s2 = MakeStream(5, {d2}, true);
    CHECK(h.resolve(s2, false, 101));
    CHECK(s2.draws[0].history);
    CHECK(SameMatrix(s2.draws[0].previous, d1.world));
}

// Reordered draws still match by key, not by position.
TEST(LevelRigid, HistoryReorderedDraws)
{
    level_rigid::History h;
    Draw a1 = MakeDraw(1, 1, "m1", 0, 0, 0, 3, 1, 1.0f, 1.0f, false);
    Draw b1 = MakeDraw(2, 1, "m2", 0, 0, 0, 3, 1, 2.0f, 2.0f, false);
    Stream s1 = MakeStream(5, {a1, b1}, true);
    CHECK(h.resolve(s1, false, 100));
    // same keys, reordered
    Draw b2 = MakeDraw(2, 1, "m2", 0, 0, 0, 3, 1, 3.0f, 3.0f, false);
    Draw a2 = MakeDraw(1, 1, "m1", 0, 0, 0, 3, 1, 4.0f, 4.0f, false);
    Stream s2 = MakeStream(5, {b2, a2}, true);
    CHECK(h.resolve(s2, false, 101));
    CHECK(s2.draws[0].history);
    CHECK(SameMatrix(s2.draws[0].previous, b1.world));
    CHECK(s2.draws[1].history);
    CHECK(SameMatrix(s2.draws[1].previous, a1.world));
}

// Recycled gameplay ids form distinct history keys.
TEST(LevelRigid, RecycledGameplayIdsAreDistinctKeys)
{
    level_rigid::History h;
    Draw a1 = MakeDraw(1, 2, "m1", 3, 4, 0, 3, 1, 1.0f, 1.0f, false);
    Stream s1 = MakeStream(5, {a1}, true);
    CHECK(h.resolve(s1, false, 100));
    // recycled object/lifetime, different model -> different key
    Draw a2 = MakeDraw(1, 2, "m2", 3, 4, 0, 3, 1, 2.0f, 2.0f, false);
    Stream s2 = MakeStream(5, {a2}, true);
    CHECK(h.resolve(s2, false, 101));
    CHECK(!s2.draws[0].history);
    CHECK(SameMatrix(s2.draws[0].previous, s2.draws[0].world));
    // both keys coexist in one stream (duplicate tuple is object,lifetime,model,child)
    Stream s3 = MakeStream(5, {a1, a2}, true);
    CHECK(level_rigid::validate(s3));
}
} // namespace
