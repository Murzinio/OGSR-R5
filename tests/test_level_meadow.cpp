// Cases under R5T_DX12 / R5T_VULKAN (side.h) come from that side's copy. Combined by claude-sonnet-5-6.
#include "side.h"
#include "mini_test.h"

#include "../ogsr_engine/Include/level_meadow.h"
#include "../ogsr_engine/Include/level_checked.h"
#if R5T_VULKAN
#include "../ogsr_engine/Include/level_foliage_bindings.h"
#endif

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <memory>
#include <type_traits>
#include <vector>

// CPU-only tests for the portable meadow grass contract in
// level_meadow.h: exact struct sizes, byte-level FNV-1a hashes, fast and
// inspect mesh validation, inactive exact-zero streams, active positive
// streams and hostile inputs on every clause. No D3D/device/game state.

namespace {

using level_meadow::Grass;
using level_meadow::Image;
using level_meadow::Instance;
using level_meadow::Lod;
using level_meadow::LodVertex;
using level_meadow::Mesh;
using level_meadow::Stream;
using level_meadow::Vertex;

constexpr float kNaN = std::numeric_limits<float>::quiet_NaN();
constexpr float kInf = std::numeric_limits<float>::infinity();

static_assert(std::is_same_v<Image, level_model_surface::Image>);

// 4x4 RGBA8 meadow image with a hashed payload.
std::shared_ptr<const Image> MakeImage(const char* name = "meadow\\grass") {
    auto img = std::make_shared<Image>();
    img->name = name;
    img->width = 4;
    img->height = 4;
    img->levels = 1;
    img->format = level_texture::Format::RGBA8;
    img->bytes.assign(64, 0xAB);
    img->hash = level_model_surface::hashBytes(img->bytes.data(), img->bytes.size());
    return img;
}

// Three-vertex test mesh with a hashed payload.
Mesh MakeMesh() {
    Mesh mesh;
    mesh.vertices.resize(3);
    for (std::size_t i = 0; i < 3; ++i) {
        for (int j = 0; j < 6; ++j)
            mesh.vertices[i].data[j] = 0.25f + static_cast<float>(i * 6 + j) * 0.01f;
    }
    mesh.indices = {0, 1, 2};
    mesh.hash = level_meadow::hashMesh(mesh);
    return mesh;
}

// Test instance row with pinned fields.
Instance MakeInstance() {
    Instance in;
    for (int j = 0; j < 20; ++j)
        in.data[j] = 1.0f + static_cast<float>(j) * 0.1f;
    in.data[13] = 0.5f;
    in.data[14] = 0.0f;
    in.data[15] = 0.0f;
    in.data[19] = 0.0f;
    return in;
}

// LOD quad with base and hemi images.
Lod MakeLod(const std::shared_ptr<const Image>& base, const std::shared_ptr<const Image>& hemi) {
    Lod lod;
    lod.base = base;
    lod.hemi = hemi;
    lod.vertices.resize(4);
    for (std::size_t i = 0; i < 4; ++i) {
        lod.vertices[i].p0[0] = static_cast<float>(i);
        lod.vertices[i].t0[0] = 0.5f;
    }
    return lod;
}

// Valid-by-construction active stream with one batch and one LOD.
Stream MakeValidStream() {
    auto mesh = std::make_shared<Mesh>(MakeMesh());
    auto base = MakeImage("meadow\\grass");
    auto hemi = MakeImage("meadow\\hemi");
    Stream stream;
    stream.active = true;
    stream.generation = 1;
    stream.alphaRef = 0.5f;
    stream.gloss = 0.25f;
    stream.align = 1.0f;
    stream.grass[0] = 1.0f;
    stream.grass[1] = 2.0f;
    stream.setup[3] = 2.0f;
    stream.lods.push_back(MakeLod(base, hemi));
    Grass batch;
    batch.object = 0;
    batch.mesh = mesh;
    batch.base = base;
    batch.instances.push_back(MakeInstance());
    stream.batches.push_back(std::move(batch));
    return stream;
}

// Independent FNV-1a64 reference over explicit little-endian bytes.
std::uint64_t RefHashBytes(const void* data, std::size_t size) {
    constexpr std::uint64_t kBasis = 14695981039346656037ULL;
    constexpr std::uint64_t kPrime = 1099511628211ULL;
    std::uint64_t state = kBasis;
    const auto* bytes = static_cast<const std::uint8_t*>(data);
    for (std::size_t i = 0; i < size; ++i) {
        state ^= static_cast<std::uint64_t>(bytes[i]);
        state *= kPrime;
    }
    return state;
}

// Fold one float as little-endian bytes into the hash state.
void RefHashFloatLE(float value, std::uint64_t& state) {
    std::uint32_t bits = 0;
    std::memcpy(&bits, &value, sizeof(bits));
    for (int b = 0; b < 4; ++b) {
        const std::uint8_t byte = static_cast<std::uint8_t>((bits >> (8 * b)) & 0xFFu);
        state = (state ^ byte) * 1099511628211ULL;
    }
}

} // namespace

// Structure sizes are pinned.
TEST(LevelMeadowSizes, StructSizes) {
    std::size_t vertexSize = sizeof(Vertex);
    std::size_t instanceSize = sizeof(Instance);
    std::size_t lodSize = sizeof(LodVertex);
    CHECK(vertexSize == 24u);
    CHECK(instanceSize == 80u);
    CHECK(lodSize == 76u);
}

// The empty mesh is the offset basis.
TEST(LevelMeadowHash, EmptyMeshIsOffsetBasis) {
    Mesh mesh;
    CHECK_EQ(level_meadow::hashMesh(mesh), 14695981039346656037ULL);
}

// Hash bytes are tight little-endian.
TEST(LevelMeadowHash, TightLittleEndianBytes) {
    Mesh mesh;
    mesh.vertices.resize(1);
    mesh.vertices[0].data[0] = 1.0f; // 0x3F800000 -> bytes 00 00 80 3F
    mesh.indices = {0x0102u};        // LE bytes 02 01
    std::uint64_t expected = 14695981039346656037ULL;
    RefHashFloatLE(1.0f, expected);
    for (int j = 1; j < 6; ++j)
        RefHashFloatLE(0.0f, expected);
    const std::uint8_t lo = 0x02, hi = 0x01;
    expected = (expected ^ lo) * 1099511628211ULL;
    expected = (expected ^ hi) * 1099511628211ULL;
    CHECK_EQ(level_meadow::hashMesh(mesh), expected);
    // Raw memory cross-check: Vertex is 6 tight floats on little endian,
    // followed by the tight LE index bytes.
    std::uint8_t tight[sizeof(Vertex) + 2];
    std::memcpy(tight, mesh.vertices.data(), sizeof(Vertex));
    tight[sizeof(Vertex)] = 0x02; // index 0x0102, low byte first
    tight[sizeof(Vertex) + 1] = 0x01;
    CHECK_EQ(level_meadow::hashMesh(mesh), RefHashBytes(tight, sizeof(tight)));
}

// Hashes are order- and content-sensitive.
TEST(LevelMeadowHash, OrderAndContentSensitive) {
    Mesh a = MakeMesh();
    Mesh b = a;
    b.indices = {0, 2, 1};
    b.hash = level_meadow::hashMesh(b);
    CHECK(level_meadow::hashMesh(a) != level_meadow::hashMesh(b));
    Mesh c = a;
    c.vertices[2].data[5] += 0.5f;
    CHECK(level_meadow::hashMesh(a) != level_meadow::hashMesh(c));
}

// Positive meshes pass fast and inspect paths.
TEST(LevelMeadowMesh, PositiveFastAndInspect) {
    const Mesh mesh = MakeMesh();
    CHECK(level_meadow::validateMesh(mesh, false));
    CHECK(level_meadow::validateMesh(mesh, true));
}

// Hostile counts fail.
TEST(LevelMeadowMesh, HostileCounts) {
    Mesh mesh = MakeMesh();
    Mesh empty;
    empty.hash = 1;
    CHECK(!level_meadow::validateMesh(empty, false)); // no vertices
    Mesh noIndex = MakeMesh();
    noIndex.indices.clear();
    CHECK(!level_meadow::validateMesh(noIndex, false));
    Mesh odd = MakeMesh();
    odd.indices = {0, 1};
    odd.hash = level_meadow::hashMesh(odd);
    CHECK(!level_meadow::validateMesh(odd, false)); // not a triangle multiple
    Mesh zeroHash = MakeMesh();
    zeroHash.hash = 0;
    CHECK(!level_meadow::validateMesh(zeroHash, false));
    Mesh tooMany = MakeMesh();
    tooMany.vertices.resize(65537);
    tooMany.hash = 1;
    CHECK(!level_meadow::validateMesh(tooMany, false));
    (void)mesh;
}

// The fast path skips deep checks.
TEST(LevelMeadowMesh, FastSkipsDeepChecks) {
    Mesh mesh = MakeMesh();
    mesh.vertices[0].data[0] = kNaN;
    mesh.indices[2] = 99; // out of bounds
    mesh.hash = 0x12345678u; // wrong but nonzero
    CHECK(level_meadow::validateMesh(mesh, false));  // fast: sizes + nonzero hash only
    CHECK(!level_meadow::validateMesh(mesh, true));  // inspect catches it
}

// Inspect catches each deep fault.
TEST(LevelMeadowMesh, InspectCatchesEachDeepFault) {
    Mesh badVert = MakeMesh();
    badVert.vertices[1].data[3] = kInf;
    CHECK(!level_meadow::validateMesh(badVert, true));
    Mesh badIndex = MakeMesh();
    badIndex.indices[0] = 3;
    CHECK(!level_meadow::validateMesh(badIndex, true));
    Mesh badHash = MakeMesh();
    badHash.vertices[0].data[0] += 1.0f; // stale hash
    CHECK(!level_meadow::validateMesh(badHash, true));
}

// Inactive defaults validate.
TEST(LevelMeadowStream, InactiveDefaultValid) {
    Stream stream;
    CHECK(level_meadow::validate(stream, false));
    CHECK(level_meadow::validate(stream, true));
}

// Inactive streams reject any residue.
TEST(LevelMeadowStream, InactiveRejectsAnyResidue) {
    Stream gen;
    gen.generation = 1;
    CHECK(!level_meadow::validate(gen, false));
    Stream alpha;
    alpha.alphaRef = 0.5f;
    CHECK(!level_meadow::validate(alpha, false));
    Stream bend;
    bend.benders[31][3] = 1e-6f;
    CHECK(!level_meadow::validate(bend, false));
    Stream grass;
    grass.grass[0] = -0.0f; // -0 compares equal to 0, still exact zero
    CHECK(level_meadow::validate(grass, false));
    Stream nan;
    nan.gloss = kNaN;
    CHECK(!level_meadow::validate(nan, false));
    Stream lists = MakeValidStream();
    lists.active = false; // stale payloads on an inactive stream
    CHECK(!level_meadow::validate(lists, false));
}

// Active positives validate.
TEST(LevelMeadowStream, ActivePositive) {
    const Stream stream = MakeValidStream();
    CHECK(level_meadow::validate(stream, false));
    CHECK(level_meadow::validate(stream, true));
}

// Active empty lists are legal.
TEST(LevelMeadowStream, ActiveEmptyListsLegal) {
    Stream stream;
    stream.active = true;
    stream.generation = 7;
    CHECK(level_meadow::validate(stream, false));
    CHECK(level_meadow::validate(stream, true));
}

// Hostile scalars fail.
TEST(LevelMeadowStream, HostileScalars) {
    Stream noGen = MakeValidStream();
    noGen.generation = 0;
    CHECK(!level_meadow::validate(noGen, false));
    for (float bad : {kNaN, kInf, -0.5f, 1.5f}) {
        Stream s = MakeValidStream();
        s.alphaRef = bad;
        CHECK(!level_meadow::validate(s, false));
        s = MakeValidStream();
        s.gloss = bad;
        CHECK(!level_meadow::validate(s, false));
    }
    Stream align = MakeValidStream();
    align.align = 0.5f;
    CHECK(!level_meadow::validate(align, false));
    align.align = 0.0f;
    CHECK(level_meadow::validate(align, false));
    for (float bad : {2.5f, 17.0f, kNaN, kInf, -1.0f}) {
        Stream s = MakeValidStream();
        s.setup[3] = bad;
        CHECK(!level_meadow::validate(s, false));
    }
    Stream bound = MakeValidStream();
    bound.setup[3] = 16.0f;
    CHECK(level_meadow::validate(bound, false));
    Stream bend = MakeValidStream();
    bend.benders[0][0] = kInf;
    CHECK(!level_meadow::validate(bend, false));
    Stream gr = MakeValidStream();
    gr.grass[2] = kNaN;
    CHECK(!level_meadow::validate(gr, false));
}

// Batch ordering and owners are enforced.
TEST(LevelMeadowStream, BatchOrderingAndOwners) {
    auto meshA = std::make_shared<Mesh>(MakeMesh());
    auto meshB = std::make_shared<Mesh>(MakeMesh());
    auto base = MakeImage();
    Stream unordered = MakeValidStream();
    Grass extra;
    extra.object = 0; // equal is fine, lower after higher is not
    extra.mesh = unordered.batches[0].mesh;
    extra.base = base;
    extra.instances.push_back(MakeInstance());
    unordered.batches.insert(unordered.batches.begin(), std::move(extra));
    unordered.batches[1].object = 0;
    // batches[0].object == 0, batches[1].object == 0: repeated object needs identical owners
    CHECK(!level_meadow::validate(unordered, false)); // different base owner
    Stream repeat = MakeValidStream();
    Grass twin;
    twin.object = 0;
    twin.mesh = repeat.batches[0].mesh;
    twin.base = repeat.batches[0].base;
    twin.instances.push_back(MakeInstance());
    repeat.batches.push_back(std::move(twin));
    CHECK(level_meadow::validate(repeat, true)); // identical owners legal
    Stream decreasing = MakeValidStream();
    Grass hi;
    hi.object = 5;
    hi.mesh = meshA;
    hi.base = base;
    hi.instances.push_back(MakeInstance());
    decreasing.batches.push_back(std::move(hi));
    decreasing.batches[0].object = 9;
    CHECK(!level_meadow::validate(decreasing, false));
    Stream badObject = MakeValidStream();
    badObject.batches[0].object = 64;
    CHECK(!level_meadow::validate(badObject, false));
    Stream diffMesh = MakeValidStream();
    Grass other;
    other.object = 0;
    other.mesh = meshB; // same content, different owner
    other.base = diffMesh.batches[0].base;
    other.instances.push_back(MakeInstance());
    diffMesh.batches.push_back(std::move(other));
    CHECK(!level_meadow::validate(diffMesh, false));
    (void)meshA;
}

// Batch counts are bounded.
TEST(LevelMeadowStream, BatchCountsBounded) {
    Stream empty = MakeValidStream();
    empty.batches[0].instances.clear();
    CHECK(!level_meadow::validate(empty, false));
    Stream many;
    many.active = true;
    many.generation = 1;
    auto mesh = std::make_shared<Mesh>(MakeMesh());
    auto base = MakeImage();
    many.batches.resize(1025);
    for (auto& batch : many.batches) {
        batch.mesh = mesh;
        batch.base = base;
        batch.instances.push_back(MakeInstance());
    }
    CHECK(!level_meadow::validate(many, false)); // > 1024 batches
    Stream total;
    total.active = true;
    total.generation = 1;
    total.batches.resize(65);
    for (auto& batch : total.batches) {
        batch.instances.resize(8192); // 65 * 8192 > 524288, bounds fail before payload scan
    }
    CHECK(!level_meadow::validate(total, false));
}

// Instance words are always checked.
TEST(LevelMeadowStream, InstanceWordsAlwaysChecked) {
    for (int word = 0; word < 20; ++word) {
        if (word == 13 || word == 14 || word == 15 || word == 19)
            continue;
        Stream s = MakeValidStream();
        s.batches[0].instances[0].data[word] = kNaN;
        CHECK(!level_meadow::validate(s, false));
        CHECK(!level_meadow::validate(s, true));
    }
    for (float bad : {0.0f, -0.5f, 1.5f, kNaN, kInf}) {
        Stream s = MakeValidStream();
        s.batches[0].instances[0].data[13] = bad;
        CHECK(!level_meadow::validate(s, false));
    }
    Stream edge = MakeValidStream();
    edge.batches[0].instances[0].data[13] = 1.0f;
    CHECK(level_meadow::validate(edge, false));
    Stream wave = MakeValidStream();
    wave.batches[0].instances[0].data[14] = 1.0f;
    CHECK(level_meadow::validate(wave, false));
    wave.batches[0].instances[0].data[14] = 2.0f;
    CHECK(!level_meadow::validate(wave, false));
    Stream r15 = MakeValidStream();
    r15.batches[0].instances[0].data[15] = 1e-6f;
    CHECK(!level_meadow::validate(r15, false));
    Stream r19 = MakeValidStream();
    r19.batches[0].instances[0].data[19] = -1e-6f;
    CHECK(!level_meadow::validate(r19, false));
    Stream nullMesh = MakeValidStream();
    nullMesh.batches[0].mesh.reset();
    CHECK(!level_meadow::validate(nullMesh, false));
    Stream nullBase = MakeValidStream();
    nullBase.batches[0].base.reset();
    CHECK(!level_meadow::validate(nullBase, false));
}

// LOD groups validate.
TEST(LevelMeadowStream, LodGroups) {
    auto base = MakeImage();
    auto hemi = MakeImage("meadow\\hemi");
    Stream empty = MakeValidStream();
    empty.lods[0].vertices.clear();
    CHECK(!level_meadow::validate(empty, false)); // groups must be nonempty
    Stream odd = MakeValidStream();
    odd.lods[0].vertices.resize(3);
    CHECK(!level_meadow::validate(odd, false)); // multiple of 4
    Stream nan = MakeValidStream();
    nan.lods[0].vertices[2].n1[1] = kNaN;
    CHECK(!level_meadow::validate(nan, false));
    CHECK(!level_meadow::validate(nan, true));
    Stream nullHemi = MakeValidStream();
    nullHemi.lods[0].hemi.reset();
    CHECK(!level_meadow::validate(nullHemi, false));
    Stream tooMany;
    tooMany.active = true;
    tooMany.generation = 1;
    tooMany.lods.resize(4097);
    CHECK(!level_meadow::validate(tooMany, false));
    Stream tooBig;
    tooBig.active = true;
    tooBig.generation = 1;
    tooBig.lods.resize(1);
    tooBig.lods[0].base = base;
    tooBig.lods[0].hemi = hemi;
    tooBig.lods[0].vertices.resize(4 * 16385u); // > 16384 quads in one group
    CHECK(!level_meadow::validate(tooBig, false));
    Stream tooMuch;
    tooMuch.active = true;
    tooMuch.generation = 1;
    tooMuch.lods.resize(5);
    for (auto& lod : tooMuch.lods) {
        lod.base = base;
        lod.hemi = hemi;
        lod.vertices.resize(4 * 16384u); // 5 * 16384 > 65536 total
    }
    CHECK(!level_meadow::validate(tooMuch, false));
}

#if R5T_VULKAN
// Foliage textures require the exact reflected bindings: order-free but stage- and name-exact.
VK_TEST(LevelMeadow, FoliageTexturesRequireTheExactReflectedBindings)
{
    using level_foliage_bindings::Binding;
    using level_foliage_bindings::matches;
    const Binding waves{260, "fx\\wind_wave"};
    const Binding current{257, "$user$benders"};
    const Binding aux{258, "$user$benders_aux"};
    const Binding previous{259, "$user$benders_old"};
    const Binding auxPrevious{261, "$user$benders_aux_old"};

    const Binding grass[]{waves, current, aux, previous, auxPrevious};
    const Binding reordered[]{aux, current, waves, auxPrevious, previous};
    const Binding wrongStage[]{aux, current, {264, waves.texture}, auxPrevious, previous};
    const Binding wrongTexture[]{aux, current, waves, {261, "$user$other"}, previous};
    const Binding duplicate[]{aux, current, waves, auxPrevious, auxPrevious};
    const Binding extra[]{aux, current, waves, auxPrevious, previous, {262, "$user$other"}};

    CHECK(matches(grass, reordered));
    CHECK(!matches(grass, wrongStage));
    CHECK(!matches(grass, wrongTexture));
    CHECK(!matches(grass, duplicate));
    CHECK(!matches(grass, extra));

    const Binding branch[]{waves, current, aux};
    const Binding withoutBendMap[]{waves};
    CHECK(matches(branch, branch));
    CHECK(matches(withoutBendMap, withoutBendMap));
    CHECK(!matches(grass, branch));
}
#endif
#if R5T_DX12
// The bender count matches the R4 visit loop, clamped at 16.
TEST(LevelMeadowStream, BenderCountIsTheNumberOfBendersR4sLoopVisits) {
    for (float y : {0.0f, 0.5f, 1.0f, 8.0f, 8.5f, 15.999f, 16.0f}) {
        int visited = 0;
        for (int b = 0; static_cast<float>(b) < y; ++b)
            ++visited;
        CHECK_EQ(level_meadow::benderCount(y), static_cast<float>(visited));
    }
}
#endif

#if R5T_DX12
// Nonfinite screen sizes draw nothing.
TEST(LevelMeadow, LodWithNonFiniteScreenSizeDrawsNothing)
{
    CHECK(level_meadow::lodDraws(0.f));
    CHECK(level_meadow::lodDraws(0.25f));
    CHECK(!level_meadow::lodDraws(std::numeric_limits<float>::quiet_NaN()));
    CHECK(!level_meadow::lodDraws(std::numeric_limits<float>::infinity()));
    CHECK(!level_meadow::lodDraws(-std::numeric_limits<float>::infinity()));
}
#endif

#if R5T_DX12
// LOD skips report growth and reloads after a level load.
TEST(LevelMeadow, LodSkipsReportOnGrowthAndAgainAfterALevelLoad)
{
    level_meadow::LodSkips skips;
    CHECK(!skips.note(1, 0));
    CHECK(skips.note(1, 1));
    CHECK(!skips.note(1, 1));
    CHECK(skips.note(1, 2));
    CHECK(!skips.note(1, 1));
    CHECK(skips.note(2, 1));
}
#endif

#if R5T_DX12
// One broken entry is refused by the collection's check and proves nothing.
TEST(LevelChecked, MeadowBrokenEntryRefused)
{
    level_meadow::Stream s = MakeValidStream();
    // The checks run on the view that is handed over.
    const auto handed = std::make_shared<level_view::View>();
    handed->meadow = std::move(s);
    auto& list = handed->meadow;
    level_checked::Proof proof;
    float& value = list.batches[0].instances[0].data[3];
    const float good = value;
    value = kNaN;
    CHECK(!proof.meadow(list));
    CHECK(!proof.seal(handed).skip(level_checked::List::meadow));
    value = good;
    CHECK(proof.meadow(list));
    CHECK(proof.seal(handed).skip(level_checked::List::meadow));

    // The queue's call for a proven list still reads the stream's own values.
    CHECK(level_meadow::validate(list, false, false));
    list.gloss = 2.f;
    CHECK(!level_meadow::validate(list, false, false));
}

namespace {
std::shared_ptr<level_view::View> ViewWithMeadow() {
    auto view = std::make_shared<level_view::View>();
    view->meadow = MakeValidStream();
    return view;
}
} // namespace

// A proof holds only for the list that was checked, a later failure takes it back, and an empty list
// is never skipped.
TEST(LevelChecked, ProofBelongsToTheCheckedList)
{
    using level_checked::List;
    const auto checked = ViewWithMeadow();
    const auto other = ViewWithMeadow();
    level_checked::Proof proof;
    CHECK(proof.meadow(checked->meadow));
    CHECK(proof.seal(checked).skip(List::meadow));
    CHECK(!proof.seal(other).skip(List::meadow));

    other->meadow.batches[0].instances[0].data[3] = kNaN;
    CHECK(!proof.meadow(other->meadow));
    CHECK(!proof.seal(checked).skip(List::meadow));

    const auto empty = std::make_shared<level_view::View>();
    level_checked::Proof none;
    CHECK(none.meadow(empty->meadow));
    CHECK(!none.seal(empty).skip(List::meadow));
}

// A catalog loaded or unloaded since the check: the list is checked again, at the queue and at recording.
TEST(LevelChecked, CatalogChangeBringsTheChecksBack)
{
    using level_checked::List;
    for (auto* revision : {&level_catalog::revision, &level_texture::revision}) {
        const auto view = ViewWithMeadow();
        level_checked::Proof proof;
        CHECK(proof.meadow(view->meadow));
        const level_checked::Sealed sealed = proof.seal(view);
        level_checked::ViewQueue queue;
        queue.push_back(sealed);
        CHECK(sealed.skip(List::meadow));
        CHECK(!queue.recheck());
        ++*revision;
        CHECK(!sealed.skip(List::meadow));
        CHECK(queue.recheck());
        CHECK(!proof.seal(view).skip(List::meadow)); // checked against the old catalog
    }
}

// The switch is read at the hand-over and travels with the view to recording.
TEST(LevelChecked, SwitchTravelsWithTheQueuedView)
{
    const auto view = ViewWithMeadow();
    level_checked::Proof proof;
    CHECK(proof.meadow(view->meadow));
    r5_fix_switches::force(r5_fix_switches::bit(r5_fix_switches::Fix::list_checks));
    const level_checked::Sealed sealed = proof.seal(view);
    r5_fix_switches::force(0);
    r5_fix_switches::takeFrame();
    CHECK(!sealed.skip(level_checked::List::meadow));
    level_checked::ViewQueue queue;
    queue.push_back(sealed);
    CHECK(queue.recheck());
    CHECK(&queue.back() != view.get()); // the full checks keep a copy, as before
    const level_checked::RecordScope recording(queue.recheck());
    CHECK(level_checked::recheck());
}
#endif
