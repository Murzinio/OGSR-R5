// Cases under R5T_DX12 / R5T_VULKAN (side.h) come from that side's copy. Combined by claude-sonnet-5-6.
#include "side.h"
#include "mini_test.h"

#include "../ogsr_engine/Include/level_lighting.h"
#include "../ogsr_engine/Include/level_local.h"
#include "../ogsr_engine/Include/level_checked.h"
#include "../ogsr_engine/Include/level_view.h"

#include <bit>
#include <cmath>
#include <cstdint>
#include <limits>
#include <memory>
#include <vector>

// CPU-only tests for level_local.h: inactive/active gating, the contiguous
// shadow==1 prefix with ordinal match, edge bounds, the shared spot cookie,
// swapped/malformed receivers, wrong insets, light-frame agreement and the
// view*receiver=graph*texelAdjust forward relation under a translated and
// rotated (noncommuting) view. No D3D/device/game state.

#if R5T_DX12
namespace
{
using level_lighting::Kind;
using level_lighting::Light;
using level_lighting::Stream;
using level_local::Volume;

constexpr double kPi = 3.14159265358979323846;

struct Mat {
    double m[16]{};
};

// Row-vector 4x4 multiply chaining inverse-view, light, projection, and texel matrices.
Mat Mul(const Mat& a, const Mat& b)
{
    Mat c{};
    for (int i = 0; i < 4; ++i)
    {
        for (int j = 0; j < 4; ++j)
        {
            double s = 0.0;
            for (int k = 0; k < 4; ++k)
                s += a.m[i * 4 + k] * b.m[k * 4 + j];
            c.m[i * 4 + j] = s;
        }
    }
    return c;
}

// Rigid row-vector view: Y rotation plus translation (never commuting).
Mat RigidView(double angle, double tx, double ty, double tz)
{
    Mat v{};
    const double c = std::cos(angle), s = std::sin(angle);
    v.m[0] = c;
    v.m[2] = -s;
    v.m[5] = 1.0;
    v.m[8] = s;
    v.m[10] = c;
    v.m[12] = tx;
    v.m[13] = ty;
    v.m[14] = tz;
    v.m[15] = 1.0;
    return v;
}

// Inverse of a rigid row-vector view: transposed rotation with a negated translated origin.
Mat InverseRigid(const Mat& v)
{
    Mat w{};
    for (int i = 0; i < 3; ++i)
    {
        for (int j = 0; j < 3; ++j)
            w.m[i * 4 + j] = v.m[j * 4 + i];
        w.m[i * 4 + 3] = 0.0;
    }
    for (int j = 0; j < 3; ++j)
    {
        double s = 0.0;
        for (int k = 0; k < 3; ++k)
            s += v.m[12 + k] * v.m[j * 4 + k];
        w.m[12 + j] = -s;
    }
    w.m[15] = 1.0;
    return w;
}

// Light view looking along world dir from world pos: the R4
// build_camera_dir shape, basis vectors as columns, translation by
// dot products, so world dir lands on the fourth column xyz.
Mat LightView(double px, double py, double pz, double dx, double dy, double dz)
{
    double kx = dx, ky = dy, kz = dz;
    double ux = 0.0, uy = 1.0, uz = 0.0;
    if (std::fabs(kx * ux + ky * uy + kz * uz) > 0.99)
    {
        ux = 0.0;
        uy = 0.0;
        uz = 1.0;
    }
    double rx = uy * kz - uz * ky, ry = uz * kx - ux * kz, rz = ux * ky - uy * kx;
    const double rl = std::sqrt(rx * rx + ry * ry + rz * rz);
    rx /= rl;
    ry /= rl;
    rz /= rl;
    const double ux2 = ky * rz - kz * ry, uy2 = kz * rx - kx * rz, uz2 = kx * ry - ky * rx;
    Mat v{};
    v.m[0] = rx;
    v.m[1] = ux2;
    v.m[2] = kx;
    v.m[4] = ry;
    v.m[5] = uy2;
    v.m[6] = ky;
    v.m[8] = rz;
    v.m[9] = uz2;
    v.m[10] = kz;
    v.m[12] = -(px * v.m[0] + py * v.m[4] + pz * v.m[8]);
    v.m[13] = -(px * v.m[1] + py * v.m[5] + pz * v.m[9]);
    v.m[14] = -(px * v.m[2] + py * v.m[6] + pz * v.m[10]);
    v.m[15] = 1.0;
    return v;
}

// Perspective projection with the R4 depth layout ([10]=c, [11]=1).
Mat Persp(double fov, double zn, double zf)
{
    const double a = 1.0 / std::tan(fov * 0.5);
    const double c = zf / (zf - zn);
    const double d = -zn * zf / (zf - zn);
    Mat p{};
    p.m[0] = a;
    p.m[5] = a;
    p.m[10] = c;
    p.m[11] = 1.0;
    p.m[14] = d;
    return p;
}

// Standalone-tile texel adjust of the contract.
Mat Texel(uint32_t edge, bool shadow)
{
    double d, dx, dy, tex;
    if (shadow)
    {
        d = static_cast<double>(edge - 2) / static_cast<double>(edge);
        dx = 1.0 / static_cast<double>(edge);
        dy = dx;
        tex = 0.5 / static_cast<double>(edge);
    }
    else
    {
        d = 1.0;
        dx = 0.0;
        dy = 0.0;
        tex = 0.5 / 3072.0;
    }
    Mat t{};
    t.m[0] = 0.5 * d;
    t.m[5] = -0.5 * d;
    t.m[10] = static_cast<double>(std::bit_cast<float>(0x3f800054u));
    t.m[11] = 0.0;
    t.m[12] = 0.5 * d + dx + tex;
    t.m[13] = 0.5 * d + dy + tex;
    t.m[14] = static_cast<double>(std::bit_cast<float>(0xb851b717u));
    t.m[15] = 1.0;
    return t;
}

// Narrow a double test matrix into the float volume rows.
void ToFloat(const Mat& a, float out[16])
{
    for (int i = 0; i < 16; ++i)
        out[i] = static_cast<float>(a.m[i]);
}

// Minimal static vertex layout (position, packed tangent/binormal, short UVs) for the catalog fixture.
level_geometry::VertexLayout StaticLayout(uint32_t verts)
{
    level_geometry::VertexLayout l{};
    l.stride = 32;
    l.vertexCount = verts;
    l.elementCount = 4;
    l.elements[0] = {0, level_geometry::Float3, level_geometry::Position, 0, 0, 0};
    l.elements[1] = {0, level_geometry::Color4x8, level_geometry::Tangent, 0, 0, 16};
    l.elements[2] = {0, level_geometry::Color4x8, level_geometry::Binormal, 0, 0, 20};
    l.elements[3] = {0, level_geometry::Short2, level_geometry::TexCoord, 0, 0, 28};
    return l;
}

// Minimal catalog fixture: one shadow shader, one 8-vertex buffer, one 12-index buffer, one visual.
bool MakeCatalog(level_catalog::Catalog& cat, bool native = true)
{
    const std::vector<unsigned char> vb(8 * 32, 0);
    const std::vector<unsigned char> ib(12 * 2, 0);
    const uint64_t vbHash = level_catalog::Fnv1a64::hashBytes(vb.data(), vb.size());
    const uint64_t ibHash = level_catalog::Fnv1a64::hashBytes(ib.data(), ib.size());
    if (!cat.begin(native) || !cat.beginShaders(1) || !cat.addShader(0, "shadow_direct_base") ||
        !cat.beginVertexBuffers(false, 1) || !cat.beginVertexBuffers(true, 0) ||
        !cat.addVertexBuffer(false, 0, StaticLayout(8), vb.data(), static_cast<uint32_t>(vb.size()),
                             native, native ? vbHash : 0) ||
        !cat.beginIndexBuffers(false, 1) || !cat.beginIndexBuffers(true, 0) ||
        !cat.addIndexBuffer(false, 0, 12, ib.data(), static_cast<uint32_t>(ib.size()), native,
                            native ? ibHash : 0) ||
        !cat.beginGlobalSWIs(0))
        return false;
    level_catalog::VisualEntry v{};
    v.shaderId = 0;
    v.type = 0;
    v.levelIndex = 0;
    v.normal.ref.valid = true;
    v.normal.ref.vbId = 0;
    v.normal.ref.ibId = 0;
    v.normal.ref.vBase = 0;
    v.normal.ref.vCount = 8;
    v.normal.ref.iBase = 0;
    v.normal.ref.iCount = 12;
    if (!cat.addVisual(v, nullptr, 0, nullptr, 0))
        return false;
    return cat.finalize();
}

// First spot-cookie texture fixture: lights\\spotcookie as a 4x4 RGBA8 image.
std::shared_ptr<const level_model_surface::Image> MakeCookie()
{
    auto img = std::make_shared<level_model_surface::Image>();
    img->name = "lights\\spotcookie";
    img->width = 4;
    img->height = 4;
    img->levels = 1;
    img->format = level_texture::Format::RGBA8;
    img->bytes.assign(64, 0xAB);
    img->hash = level_model_surface::hashBytes(img->bytes.data(), img->bytes.size());
    return img;
}

// Second spot-cookie texture fixture: lights\\spotcookie2 with different bytes.
std::shared_ptr<const level_model_surface::Image> MakeCookie2()
{
    auto img = std::make_shared<level_model_surface::Image>();
    img->name = "lights\\spotcookie2";
    img->width = 4;
    img->height = 4;
    img->levels = 1;
    img->format = level_texture::Format::RGBA8;
    img->bytes.assign(64, 0xCD);
    img->hash = level_model_surface::hashBytes(img->bytes.data(), img->bytes.size());
    return img;
}

// Shared lighting fixture: active generation-7 scene with a rotated, translated view and sun from above.
Stream BaseLighting()
{
    Stream s{};
    s.active = true;
    s.generation = 7;
    Mat view = RigidView(kPi / 6.0, 120.0, -40.0, 260.0);
    ToFloat(view, s.view);
    Mat proj = Persp(kPi / 3.0, 0.1, 200.0);
    // Camera projection words, not the light ones.
    float pv[16]{};
    ToFloat(proj, pv);
    pv[10] = 101.0f / 99.0f;
    pv[11] = 1.0f;
    pv[14] = -200.0f / 99.0f;
    pv[15] = 0.0f;
    for (int i = 0; i < 16; ++i)
        s.projection[i] = pv[i];
    for (int i = 0; i < 4; ++i)
    {
        s.ambient[i] = 0.1f;
        s.environment[i] = 0.5f;
        s.sunColor[i] = 1.0f;
        s.fog[i] = 0.0f;
        s.sunDirection[i] = (i == 1) ? -1.0f : 0.0f;
    }
    s.sunActive = 0;
    return s;
}

// Light fixture with a normalized direction, inverse-square falloff, and full-white colour.
Light MakeLight(float px, float py, float pz, float dx, float dy, float dz, float range, float cone,
                Kind kind, uint32_t shadow, float lod)
{
    Light l{};
    l.position[0] = px;
    l.position[1] = py;
    l.position[2] = pz;
    l.range = range;
    l.invRange2 = 1.0f / ((0.95f * range) * (0.95f * range));
    const float len = std::sqrt(dx * dx + dy * dy + dz * dz);
    l.direction[0] = dx / len;
    l.direction[1] = dy / len;
    l.direction[2] = dz / len;
    l.cosHalf = std::cos(cone * 0.5f);
    l.color[0] = l.color[1] = l.color[2] = l.specular = 1.0f;
    l.kind = kind;
    l.shadow = shadow;
    l.lod = lod;
    return l;
}

// Shadow-casting spot fixture (cone 1.047, LOD 0.5).
Light Spot(float px, float py, float pz, float range = 12.0f)
{
    return MakeLight(px, py, pz, 0.2f, -0.1f, -1.0f, range, 1.047f, Kind::Spot, 1u, 0.5f);
}

// Shadow-casting omni-face fixture (cone 2.0, LOD 0.5).
Light Omni(float px, float py, float pz, float range = 10.0f)
{
    return MakeLight(px, py, pz, -0.3f, 0.2f, -1.0f, range, 2.0f, Kind::OmniFace, 1u, 0.5f);
}

// Non-shadow point tail fixture with a zeroed direction.
Light PointTail()
{
    Light l = MakeLight(1.0f, 2.0f, 30.0f, 0.0f, 0.0f, 0.0f, 8.0f, 1.0f, Kind::Point, 0u, 1.0f);
    l.direction[0] = l.direction[1] = l.direction[2] = 0.0f;
    l.cosHalf = 0.0f;
    return l;
}

// One contract-faithful volume for lights[idx] with the given cone.
Volume BuildVolume(const Stream& s, size_t idx, float cone, uint32_t edge, bool withDraw,
                   const level_catalog::Catalog* cat = nullptr)
{
    const Light& li = s.lights[idx];
    Mat v{};
    for (int i = 0; i < 16; ++i)
        v.m[i] = s.view[i];
    const Mat inv = InverseRigid(v);
    const double px = li.position[0] * inv.m[0] + li.position[1] * inv.m[4] + li.position[2] * inv.m[8] +
                      inv.m[12];
    const double py = li.position[0] * inv.m[1] + li.position[1] * inv.m[5] + li.position[2] * inv.m[9] +
                      inv.m[13];
    const double pz = li.position[0] * inv.m[2] + li.position[1] * inv.m[6] + li.position[2] * inv.m[10] +
                      inv.m[14];
    double dx = li.direction[0] * inv.m[0] + li.direction[1] * inv.m[4] + li.direction[2] * inv.m[8];
    double dy = li.direction[0] * inv.m[1] + li.direction[1] * inv.m[5] + li.direction[2] * inv.m[9];
    double dz = li.direction[0] * inv.m[2] + li.direction[1] * inv.m[6] + li.direction[2] * inv.m[10];
    const double dl = std::sqrt(dx * dx + dy * dy + dz * dz);
    dx /= dl;
    dy /= dl;
    dz /= dl;
    const double shift = (li.kind == Kind::OmniFace) ? 0.3 : 0.0610865;
    const Mat lv = LightView(px, py, pz, dx, dy, dz);
    const Mat proj = Persp(cone + shift, 0.1, li.range + 0.001);
    const Mat g = Mul(lv, proj);
    const Mat m1 = Mul(inv, lv);
    const Mat sh = Mul(m1, Mul(proj, Texel(edge, true)));
    const Mat lm = Mul(m1, Mul(proj, Texel(edge, false)));
    Volume vol{};
    vol.ordinal = static_cast<uint32_t>(idx);
    vol.edge = edge;
    ToFloat(g, vol.graph.transform);
    ToFloat(sh, vol.shadow);
    ToFloat(lm, vol.lmap);
    if (withDraw && cat != nullptr)
    {
        level_shadow::Static st{};
        if (level_shadow::select(*cat, 0, 1.0f, level_shadow::Mode::Opaque, UINT32_MAX, 0.0f, 1,
                                 static_cast<uint32_t>(idx), st))
            vol.graph.statics.push_back(st);
    }
    return vol;
}

// Valid-by-construction active stream: one BuildVolume volume per shadow light at the given edge.
level_local::Stream ActiveStream(const Stream& s, const std::vector<float>& cones, uint32_t edge,
                                 bool withDraw = false, const level_catalog::Catalog* cat = nullptr)
{
    level_local::Stream out{};
    out.active = true;
    out.generation = s.generation;
    size_t n = 0;
    while (n < s.lights.size() && s.lights[n].shadow == 1u)
        ++n;
    for (size_t i = 0; i < n; ++i)
        out.volumes.push_back(BuildVolume(s, i, cones[i], edge, withDraw, cat));
    return out;
}

// Validation shorthand: level_local::validate with the shared catalog and diagnosis defaults.
bool Valid(const level_local::Stream& local, const Stream& s, const level_catalog::Catalog& cat,
           bool inspect = true)
{
    return level_local::validate(local, s, cat, 1, inspect);
}

// A face draws nothing only without any caster: statics, trees, moving models.
TEST(LevelLocal, FaceWithoutCasterDrawsNothing)
{
    level_shadow::Cascade graph{};
    CHECK(level_local::drawsNothing(graph));
    graph.statics.emplace_back();
    CHECK(!level_local::drawsNothing(graph));
    graph.statics.clear();
    graph.treeBatches = 1;
    CHECK(!level_local::drawsNothing(graph));
    graph.treeBatches = 0;
    graph.dynamic = 1;
    CHECK(!level_local::drawsNothing(graph));
    graph.dynamic = 0;
    graph.models.emplace_back();
    CHECK(!level_local::drawsNothing(graph));
}

// Two distinct cookies and their aliases share slots; a third different texture has no slot.
// Aliases reuse their cookie slot with a memo update; equal hash with other content is a collision.
TEST(LevelLocal, CookieSlotsAliasesAndThird)
{
    using Slot = level_local::CookieSlot;
    const auto first = MakeCookie(), alias = MakeCookie(), second = MakeCookie2(), alias2 = MakeCookie2();
    auto third = std::make_shared<level_model_surface::Image>(*MakeCookie());
    third->bytes.assign(64, 0x11);
    third->hash = first->hash + second->hash + 1;
    level_local::Stream s{};
    std::shared_ptr<const level_model_surface::Image> memo;
    CHECK(level_local::placeCookie(s, first, 0, &memo) == Slot::first);
    CHECK(level_local::placeCookie(s, alias, 1, &memo) == Slot::first);
    CHECK(memo == alias);
    CHECK(level_local::placeCookie(s, second, 2, &memo) == Slot::second);
    CHECK(level_local::placeCookie(s, alias2, 3, &memo) == Slot::second);
    CHECK(level_local::placeCookie(s, third, 4, &memo) == Slot::third);
    CHECK(s.cookie == first && s.cookie2 == second);
    CHECK(s.cookie2Mask.test(2) && s.cookie2Mask.test(3) && !s.cookie2Mask.test(4) && !s.cookie2Mask.test(0));
    CHECK(level_local::placeCookie(s, second, 5, &memo) == Slot::second); // later lights keep their slot
    // Equal hash, other content: a collision, never a third cookie.
    auto forged = std::make_shared<level_model_surface::Image>(*third);
    forged->hash = first->hash;
    CHECK(level_local::placeCookie(s, forged, 6, &memo) == Slot::collision);
}

// An inactive stream with a spot light still validates.
TEST(LevelLocal, InactiveValid)
{
    level_catalog::Catalog cat;
    CHECK(MakeCatalog(cat));
    level_local::Stream local{};
    Stream s = BaseLighting();
    s.lights.push_back(Spot(5.0f, -3.0f, 20.0f));
    CHECK(Valid(local, s, cat));
    Stream off{};
    CHECK(Valid(local, off, cat));
}

// An inactive stream carrying a generation fails validation.
TEST(LevelLocal, InactiveInvalid)
{
    level_catalog::Catalog cat;
    CHECK(MakeCatalog(cat));
    Stream s = BaseLighting();
    {
        level_local::Stream local{};
        local.generation = 1;
        CHECK(!Valid(local, s, cat));
    }
    {
        level_local::Stream local{};
        s.lights.push_back(Spot(5.0f, -3.0f, 20.0f));
        local.volumes.push_back(BuildVolume(s, 0, 1.047f, 1024, false));
        CHECK(!Valid(local, s, cat));
    }
    {
        level_local::Stream local{};
        local.cookie = MakeCookie();
        CHECK(!Valid(local, s, cat));
    }
    {
        level_local::Stream local{};
        local.cookie2 = MakeCookie2();
        CHECK(!Valid(local, s, cat));
    }
    {
        level_local::Stream local{};
        local.cookie2Mask = 1u;
        CHECK(!Valid(local, s, cat));
    }
}

// An active stream with only a non-shadow tail light validates empty.
TEST(LevelLocal, ActiveEmptyValid)
{
    level_catalog::Catalog cat;
    CHECK(MakeCatalog(cat));
    Stream s = BaseLighting();
    s.lights.push_back(PointTail());
    level_local::Stream local{};
    local.active = true;
    local.generation = s.generation;
    CHECK(Valid(local, s, cat));
    CHECK(Valid(local, s, cat, false));
}

// An active spot plus tail validates with a contract-faithful volume.
TEST(LevelLocal, ActiveSpotValid)
{
    level_catalog::Catalog cat;
    CHECK(MakeCatalog(cat));
    Stream s = BaseLighting();
    s.lights.push_back(Spot(5.0f, -3.0f, 20.0f));
    s.lights.push_back(PointTail());
    level_local::Stream local = ActiveStream(s, {1.047f}, 1024);
    local.cookie = MakeCookie();
    CHECK(Valid(local, s, cat));
    CHECK(Valid(local, s, cat, false));
}

// A fresh view trails an inactive local stream with generation zero and no volumes.
TEST(LevelLocal, ViewTrailing)
{
    level_catalog::Catalog cat;
    CHECK(MakeCatalog(cat));
    level_view::View v{};
    CHECK(!v.local.active);
    CHECK_EQ(v.local.generation, 0u);
    CHECK(v.local.volumes.empty());
    CHECK(v.local.cookie == nullptr);
    CHECK(v.local.cookie2 == nullptr);
    CHECK_EQ(v.local.cookie2Mask, 0u);
    Stream off{};
    CHECK(level_local::validate(v.local, off, cat, 1, true));
}

// An omni-only active stream validates.
TEST(LevelLocal, ActiveOmniOnly)
{
    level_catalog::Catalog cat;
    CHECK(MakeCatalog(cat));
    Stream s = BaseLighting();
    s.lights.push_back(Omni(-4.0f, 2.0f, 18.0f));
    level_local::Stream local = ActiveStream(s, {2.0f}, 1280);
    CHECK(Valid(local, s, cat));
    local.cookie = MakeCookie();
    CHECK(!Valid(local, s, cat));
}

// Shadow-casting spots form a contiguous shadow==1 prefix with matching ordinals.
TEST(LevelLocal, PrefixAndOrdinal)
{
    level_catalog::Catalog cat;
    CHECK(MakeCatalog(cat));
    Stream s = BaseLighting();
    s.lights.push_back(Spot(5.0f, -3.0f, 20.0f));
    s.lights.push_back(Omni(-4.0f, 2.0f, 18.0f));
    s.lights.push_back(PointTail());
    const std::vector<float> cones{1.047f, 2.0f};
    level_local::Stream good = ActiveStream(s, cones, 1024);
    good.cookie = MakeCookie();
    CHECK(Valid(good, s, cat));
    {
        level_local::Stream local = good;
        local.volumes.pop_back();
        CHECK(!Valid(local, s, cat));
    }
    {
        level_local::Stream local = good;
        local.volumes.push_back(local.volumes.back());
        local.volumes.back().ordinal = 2;
        CHECK(!Valid(local, s, cat));
    }
    {
        level_local::Stream local = good;
        local.volumes[1].ordinal = 0;
        CHECK(!Valid(local, s, cat));
    }
    {
        // Shadow flag past an unshadowed light is not a prefix.
        Stream split = BaseLighting();
        split.lights.push_back(Spot(5.0f, -3.0f, 20.0f));
        split.lights.push_back(PointTail());
        split.lights.push_back(Spot(1.0f, 1.0f, 10.0f));
        level_local::Stream local = ActiveStream(split, {1.047f}, 1024);
        local.cookie = MakeCookie();
        CHECK(!Valid(local, split, cat));
    }
    {
        // A shadowed Point is an illegal prefix kind.
        Stream bad = BaseLighting();
        Light p = PointTail();
        p.shadow = 1u;
        bad.lights.push_back(p);
        level_local::Stream local = ActiveStream(bad, {1.047f}, 1024);
        CHECK(!Valid(local, bad, cat));
    }
    {
        // A flag outside 0/1 is illegal anywhere.
        Stream bad = BaseLighting();
        bad.lights.push_back(Spot(5.0f, -3.0f, 20.0f));
        bad.lights.push_back(PointTail());
        bad.lights.back().shadow = 2u;
        level_local::Stream local = ActiveStream(bad, {1.047f}, 1024);
        local.cookie = MakeCookie();
        CHECK(!Valid(local, bad, cat));
    }
}

// Tile edges 1024 and 1536 validate.
TEST(LevelLocal, EdgeBounds)
{
    level_catalog::Catalog cat;
    CHECK(MakeCatalog(cat));
    Stream s = BaseLighting();
    s.lights.push_back(Spot(5.0f, -3.0f, 20.0f));
    for (uint32_t edge : {1024u, 1536u})
    {
        level_local::Stream local = ActiveStream(s, {1.047f}, edge);
        local.cookie = MakeCookie();
        CHECK(Valid(local, s, cat));
    }
    for (uint32_t edge : {0u, 512u, 1023u, 1537u, 4000u})
    {
        level_local::Stream local = ActiveStream(s, {1.047f}, 1024);
        local.cookie = MakeCookie();
        local.volumes[0].edge = edge;
        CHECK(!Valid(local, s, cat));
    }
}

// Interactive preset coverage by GPT-6.3 Astra (Codex).
// Preview tiles 256, 512, and 2048 validate.
TEST(LevelLocal, PreviewTileBounds)
{
    level_catalog::Catalog cat;
    CHECK(MakeCatalog(cat));
    Stream s = BaseLighting();
    s.lights.push_back(Spot(5.0f, -3.0f, 20.0f));
    for (uint32_t edge : {256u, 512u, 2048u})
    {
        auto local = ActiveStream(s, {1.047f}, edge);
        local.cookie = MakeCookie();
        CHECK(!Valid(local, s, cat));
        local.sizes = {3072, 2048, 256};
        CHECK(Valid(local, s, cat));
        local.sizes = {3072, 1536, 256};
        CHECK(Valid(local, s, cat) == (edge <= 1536));
        local.sizes.array = 4096;
        CHECK(!Valid(local, s, cat));
        local.sizes = {0, 2048, 256};
        CHECK(!Valid(local, s, cat));
    }
    level_local::Stream empty{};
    empty.sizes = {2048, 1536, 256};
    CHECK(!Valid(empty, s, cat));
}

// Configured edges and sizes match the upstream allocation grid; atlas limits and inverted ranges clamp.
TEST(LevelLocal, ConfiguredTileBoundsMatchUpstreamAllocation)
{
    using level_local::configuredEdges;
    using level_local::optionSizes;
    for (uint32_t atlas : {2048u, 2560u, 3072u, 4096u})
        for (uint32_t low : {128u, 256u, 512u})
            for (uint32_t high : {512u, 1280u, 1536u, 2048u})
            {
                const auto edges = configuredEdges(atlas, low, high);
                const auto sizes = optionSizes(atlas, low, high);
                CHECK_EQ(sizes.atlas, atlas);
                CHECK_EQ(sizes.array, high > 1536u ? 2048u : 1536u);
                CHECK(sizes.valid());
                CHECK(sizes.accepts(edges.minimum) && sizes.accepts(edges.maximum));
                CHECK(!sizes.accepts(edges.minimum - 1));
                CHECK(!sizes.accepts(edges.maximum + 1));
            }
    const auto atlasLimited = configuredEdges(2048, 128, 3072);
    CHECK_EQ(atlasLimited.maximum, 2048u);
    const auto inverted = configuredEdges(3072, 512, 384);
    CHECK_EQ(inverted.minimum, 384u);
    CHECK_EQ(inverted.maximum, 384u);

    level_catalog::Catalog cat;
    CHECK(MakeCatalog(cat));
    Stream lighting = BaseLighting();
    lighting.lights.push_back(Spot(5.0f, -3.0f, 20.0f));
    for (uint32_t edge : {127u, 128u, 384u, 1280u, 1281u})
    {
        auto local = ActiveStream(lighting, {1.047f}, edge);
        local.cookie = MakeCookie();
        local.sizes = optionSizes(3072, 128, 1280);
        CHECK(Valid(local, lighting, cat) == (128 <= edge && edge <= 1280));
    }
}

// A stream with an invalid cookie fails validation.
TEST(LevelLocal, CookieInvalid)
{
    level_catalog::Catalog cat;
    CHECK(MakeCatalog(cat));
    Stream s = BaseLighting();
    s.lights.push_back(Spot(5.0f, -3.0f, 20.0f));
    {
        level_local::Stream local = ActiveStream(s, {1.047f}, 1024);
        CHECK(!Valid(local, s, cat));
    }
    {
        level_local::Stream local = ActiveStream(s, {1.047f}, 1024);
        auto bad = std::make_shared<level_model_surface::Image>(*MakeCookie());
        bad->bytes.push_back(0x00);
        local.cookie = bad;
        CHECK(!Valid(local, s, cat));
    }
    {
        level_local::Stream local = ActiveStream(s, {1.047f}, 1024);
        auto bad = std::make_shared<level_model_surface::Image>(*MakeCookie());
        bad->hash = 0;
        local.cookie = bad;
        CHECK(!Valid(local, s, cat));
    }
}

// A swapped receiver matrix fails validation.
TEST(LevelLocal, ReceiverSwapped)
{
    level_catalog::Catalog cat;
    CHECK(MakeCatalog(cat));
    Stream s = BaseLighting();
    s.lights.push_back(Spot(5.0f, -3.0f, 20.0f));
    level_local::Stream local = ActiveStream(s, {1.047f}, 1024);
    local.cookie = MakeCookie();
    CHECK(Valid(local, s, cat));
    for (int i = 0; i < 16; ++i)
    {
        const float t = local.volumes[0].shadow[i];
        local.volumes[0].shadow[i] = local.volumes[0].lmap[i];
        local.volumes[0].lmap[i] = t;
    }
    CHECK(!Valid(local, s, cat));
}

// NaN shadow rows, zeroed light maps, and degenerate graph transforms fail validation.
TEST(LevelLocal, ReceiverMalformed)
{
    level_catalog::Catalog cat;
    CHECK(MakeCatalog(cat));
    Stream s = BaseLighting();
    s.lights.push_back(Spot(5.0f, -3.0f, 20.0f));
    const float nan = std::numeric_limits<float>::quiet_NaN();
    {
        level_local::Stream local = ActiveStream(s, {1.047f}, 1024);
        local.cookie = MakeCookie();
        local.volumes[0].shadow[0] = nan;
        CHECK(!Valid(local, s, cat));
    }
    {
        level_local::Stream local = ActiveStream(s, {1.047f}, 1024);
        local.cookie = MakeCookie();
        for (int i = 0; i < 16; ++i)
            local.volumes[0].lmap[i] = 0.0f;
        CHECK(!Valid(local, s, cat));
    }
    {
        // Affine/orthographic graph: unit column shape gone.
        level_local::Stream local = ActiveStream(s, {1.047f}, 1024);
        local.cookie = MakeCookie();
        for (int i = 0; i < 16; ++i)
            local.volumes[0].graph.transform[i] = (i % 5 == 0) ? 1.0f : 0.0f;
        CHECK(!Valid(local, s, cat));
    }
    {
        level_local::Stream local = ActiveStream(s, {1.047f}, 1024);
        local.cookie = MakeCookie();
        local.volumes[0].graph.transform[3] = nan;
        CHECK(!Valid(local, s, cat));
    }
}

// A texel matrix missing the half-texel offset or tile placement fails validation.
TEST(LevelLocal, WrongInset)
{
    level_catalog::Catalog cat;
    CHECK(MakeCatalog(cat));
    Stream s = BaseLighting();
    s.lights.push_back(Spot(5.0f, -3.0f, 20.0f));
    auto rebuild = [&](Mat texel) {
        level_local::Stream local = ActiveStream(s, {1.047f}, 1024);
        local.cookie = MakeCookie();
        Mat v{};
        for (int i = 0; i < 16; ++i)
            v.m[i] = s.view[i];
        const Light& li = s.lights[0];
        const Mat inv = InverseRigid(v);
        const double px = li.position[0] * inv.m[0] + li.position[1] * inv.m[4] +
                          li.position[2] * inv.m[8] + inv.m[12];
        const double py = li.position[0] * inv.m[1] + li.position[1] * inv.m[5] +
                          li.position[2] * inv.m[9] + inv.m[13];
        const double pz = li.position[0] * inv.m[2] + li.position[1] * inv.m[6] +
                          li.position[2] * inv.m[10] + inv.m[14];
        double dx = li.direction[0] * inv.m[0] + li.direction[1] * inv.m[4] + li.direction[2] * inv.m[8];
        double dy = li.direction[0] * inv.m[1] + li.direction[1] * inv.m[5] + li.direction[2] * inv.m[9];
        double dz = li.direction[0] * inv.m[2] + li.direction[1] * inv.m[6] + li.direction[2] * inv.m[10];
        const double dl = std::sqrt(dx * dx + dy * dy + dz * dz);
        const Mat lv = LightView(px, py, pz, dx / dl, dy / dl, dz / dl);
        const Mat proj = Persp(1.047 + 0.0610865, 0.1, li.range + 0.001);
        const Mat m1 = Mul(inv, lv);
        ToFloat(Mul(m1, Mul(proj, texel)), local.volumes[0].shadow);
        return local;
    };
    {
        // No .5 texel offset on the tile.
        Mat t = Texel(1024, true);
        t.m[12] -= 0.5 / 1024.0;
        t.m[13] -= 0.5 / 1024.0;
        CHECK(!Valid(rebuild(t), s, cat));
    }
    {
        // No 1px placement on the tile.
        Mat t = Texel(1024, true);
        t.m[12] -= 1.0 / 1024.0;
        t.m[13] -= 1.0 / 1024.0;
        CHECK(!Valid(rebuild(t), s, cat));
    }
    {
        // Full-size (d=1) tile without the 1px inset.
        Mat t = Texel(1024, true);
        t.m[0] = 0.5;
        t.m[5] = -0.5;
        CHECK(!Valid(rebuild(t), s, cat));
    }
    {
        level_local::Stream local = ActiveStream(s, {1.047f}, 1024);
        local.cookie = MakeCookie();
        Mat v{};
        for (int i = 0; i < 16; ++i)
            v.m[i] = s.view[i];
        const Light& li = s.lights[0];
        const Mat inv = InverseRigid(v);
        const double px = li.position[0] * inv.m[0] + li.position[1] * inv.m[4] +
                          li.position[2] * inv.m[8] + inv.m[12];
        const double py = li.position[0] * inv.m[1] + li.position[1] * inv.m[5] +
                          li.position[2] * inv.m[9] + inv.m[13];
        const double pz = li.position[0] * inv.m[2] + li.position[1] * inv.m[6] +
                          li.position[2] * inv.m[10] + inv.m[14];
        double dx = li.direction[0] * inv.m[0] + li.direction[1] * inv.m[4] + li.direction[2] * inv.m[8];
        double dy = li.direction[0] * inv.m[1] + li.direction[1] * inv.m[5] + li.direction[2] * inv.m[9];
        double dz = li.direction[0] * inv.m[2] + li.direction[1] * inv.m[6] + li.direction[2] * inv.m[10];
        const double dl = std::sqrt(dx * dx + dy * dy + dz * dz);
        const Mat lv = LightView(px, py, pz, dx / dl, dy / dl, dz / dl);
        const Mat proj = Persp(1.047 + 0.0610865, 0.1, li.range + 0.001);
        const Mat m1 = Mul(inv, lv);
        Mat t = Texel(1024, false);
        t.m[12] = 0.5 + 0.5 / 1024.0;
        t.m[13] = 0.5 + 0.5 / 1024.0;
        ToFloat(Mul(m1, Mul(proj, t)), local.volumes[0].lmap);
        CHECK(!Valid(local, s, cat));
    }
}

TEST(LevelLocal, WrongFourthColumn)
{
    level_catalog::Catalog cat;
    CHECK(MakeCatalog(cat));
    Stream s = BaseLighting();
    s.lights.push_back(Spot(5.0f, -3.0f, 20.0f));
    // Prior wrong texel adjust used t[11]=1 in the depth row. Both
    // r4_rendertarget_accum_spot.cpp and the live level_local_bridge.h carry
    // 0 in that slot; only the perspective projection itself has [11]=1.
    // Rebuilding each receiver independently with the wrong fourth column
    // must fail validation, so each receiver alone is checked.
    auto wrong = [&](bool shadow) {
        level_local::Stream local = ActiveStream(s, {1.047f}, 1024);
        local.cookie = MakeCookie();
        Mat v{};
        for (int i = 0; i < 16; ++i)
            v.m[i] = s.view[i];
        const Light& li = s.lights[0];
        const Mat inv = InverseRigid(v);
        const double px = li.position[0] * inv.m[0] + li.position[1] * inv.m[4] +
                          li.position[2] * inv.m[8] + inv.m[12];
        const double py = li.position[0] * inv.m[1] + li.position[1] * inv.m[5] +
                          li.position[2] * inv.m[9] + inv.m[13];
        const double pz = li.position[0] * inv.m[2] + li.position[1] * inv.m[6] +
                          li.position[2] * inv.m[10] + inv.m[14];
        double dx = li.direction[0] * inv.m[0] + li.direction[1] * inv.m[4] + li.direction[2] * inv.m[8];
        double dy = li.direction[0] * inv.m[1] + li.direction[1] * inv.m[5] + li.direction[2] * inv.m[9];
        double dz = li.direction[0] * inv.m[2] + li.direction[1] * inv.m[6] + li.direction[2] * inv.m[10];
        const double dl = std::sqrt(dx * dx + dy * dy + dz * dz);
        const Mat lv = LightView(px, py, pz, dx / dl, dy / dl, dz / dl);
        const Mat proj = Persp(1.047 + 0.0610865, 0.1, li.range + 0.001);
        const Mat m1 = Mul(inv, lv);
        Mat t = Texel(1024, shadow);
        t.m[11] = 1.0;
        if (shadow)
            ToFloat(Mul(m1, Mul(proj, t)), local.volumes[0].shadow);
        else
            ToFloat(Mul(m1, Mul(proj, t)), local.volumes[0].lmap);
        return local;
    };
    CHECK(!Valid(wrong(true), s, cat));
    CHECK(!Valid(wrong(false), s, cat));
}

// A negated graph basis or a moved light fails validation against the recorded frame.
TEST(LevelLocal, LightFrameMismatch)
{
    level_catalog::Catalog cat;
    CHECK(MakeCatalog(cat));
    Stream s = BaseLighting();
    s.lights.push_back(Spot(5.0f, -3.0f, 20.0f));
    {
        level_local::Stream local = ActiveStream(s, {1.047f}, 1024);
        local.cookie = MakeCookie();
        local.volumes[0].graph.transform[3] = -local.volumes[0].graph.transform[3];
        local.volumes[0].graph.transform[7] = -local.volumes[0].graph.transform[7];
        local.volumes[0].graph.transform[11] = -local.volumes[0].graph.transform[11];
        CHECK(!Valid(local, s, cat));
    }
    {
        Stream moved = s;
        moved.lights[0].position[0] += 5.0f;
        level_local::Stream local = ActiveStream(s, {1.047f}, 1024);
        local.cookie = MakeCookie();
        CHECK(!Valid(local, moved, cat));
    }
}

// Volumes with catalog draws validate; the draw caps still bound them.
TEST(LevelLocal, DrawsAndCaps)
{
    level_catalog::Catalog cat;
    CHECK(MakeCatalog(cat));
    Stream s = BaseLighting();
    s.lights.push_back(Spot(5.0f, -3.0f, 20.0f));
    {
        level_local::Stream local = ActiveStream(s, {1.047f}, 1024, true, &cat);
        local.cookie = MakeCookie();
        CHECK_EQ(local.volumes[0].graph.statics.size(), 1u);
        CHECK(Valid(local, s, cat));
    }
    {
        level_local::Stream local = ActiveStream(s, {1.047f}, 1024, true, &cat);
        local.cookie = MakeCookie();
        local.volumes[0].graph.statics[0].ordinal = 7;
        CHECK(!Valid(local, s, cat));
    }
    {
        // 64 max-count volumes with 1025 statics each exceed the draw sum.
        Stream many = BaseLighting();
        for (int i = 0; i < 64; ++i)
            many.lights.push_back(Spot(1.0f + static_cast<float>(i), -3.0f, 20.0f));
        std::vector<float> cones(64, 1.047f);
        level_local::Stream local = ActiveStream(many, cones, 1024, true, &cat);
        for (auto& vol : local.volumes)
        {
            vol.graph.statics.reserve(1025);
            while (vol.graph.statics.size() < 1025)
                vol.graph.statics.push_back(vol.graph.statics.front());
            for (size_t k = 0; k < vol.graph.statics.size(); ++k)
                vol.graph.statics[k].ordinal = static_cast<uint32_t>(k);
        }
        local.cookie = MakeCookie();
        CHECK(!Valid(local, many, cat));
    }
}

// Validation tracks liveness: deactivated scenes, moved generations, zeroed generations, and unready catalogs fail.
TEST(LevelLocal, Arming)
{
    level_catalog::Catalog cat;
    CHECK(MakeCatalog(cat));
    Stream s = BaseLighting();
    s.lights.push_back(Spot(5.0f, -3.0f, 20.0f));
    level_local::Stream good = ActiveStream(s, {1.047f}, 1024);
    good.cookie = MakeCookie();
    CHECK(Valid(good, s, cat));
    {
        Stream off = s;
        off.active = false;
        CHECK(!Valid(good, off, cat));
    }
    {
        Stream gen = s;
        gen.generation = 8;
        CHECK(!Valid(good, gen, cat));
    }
    {
        level_local::Stream local = good;
        local.generation = 0;
        CHECK(!Valid(local, s, cat));
    }
    {
        level_catalog::Catalog unready;
        CHECK(!Valid(good, s, unready, true));
    }
}

// Native and plain catalogs report their own mode.
TEST(LevelLocal, NativeCatalog)
{
    level_catalog::Catalog ready;
    CHECK(MakeCatalog(ready, true));
    level_catalog::Catalog plain;
    CHECK(MakeCatalog(plain, false));
    CHECK(ready.nativeMode);
    CHECK(!plain.nativeMode);
    Stream s = BaseLighting();
    s.lights.push_back(Spot(5.0f, -3.0f, 20.0f));
    {
        level_local::Stream local = ActiveStream(s, {1.047f}, 1024);
        local.cookie = MakeCookie();
        CHECK(Valid(local, s, ready));
        CHECK(!Valid(local, s, plain));
    }
    {
        // The native gate holds even for an empty active prefix.
        Stream empty = BaseLighting();
        level_local::Stream local{};
        local.active = true;
        local.generation = empty.generation;
        CHECK(Valid(local, empty, ready));
        CHECK(!Valid(local, empty, plain));
    }
}

// Two spots with two distinct cookies validate.
TEST(LevelLocal, TwoCookiesValid)
{
    level_catalog::Catalog cat;
    CHECK(MakeCatalog(cat));
    Stream s = BaseLighting();
    s.lights.push_back(Spot(5.0f, -3.0f, 20.0f));
    s.lights.push_back(Spot(6.0f, -2.0f, 21.0f));
    s.lights.push_back(PointTail());
    level_local::Stream local = ActiveStream(s, {1.047f, 1.047f}, 1024);
    local.cookie = MakeCookie();
    local.cookie2 = MakeCookie2();
    local.cookie2Mask = 2u;
    CHECK(Valid(local, s, cat));
    CHECK(Valid(local, s, cat, false));
}

// A repeated second cookie reuses its slot without reopening it.
TEST(LevelLocal, TwoCookiesReuse)
{
    level_catalog::Catalog cat;
    CHECK(MakeCatalog(cat));
    Stream s = BaseLighting();
    s.lights.push_back(Spot(5.0f, -3.0f, 20.0f));
    s.lights.push_back(Spot(6.0f, -2.0f, 21.0f));
    s.lights.push_back(Spot(7.0f, -1.0f, 22.0f));
    s.lights.push_back(PointTail());
    // A,B,A reuse: only the B volume carries the mask bit.
    level_local::Stream local = ActiveStream(s, {1.047f, 1.047f, 1.047f}, 1024);
    local.cookie = MakeCookie();
    local.cookie2 = MakeCookie2();
    local.cookie2Mask = 2u;
    CHECK(Valid(local, s, cat));
}

// An omni-led prefix still separates the two cookies.
TEST(LevelLocal, TwoCookiesMixedPrefix)
{
    level_catalog::Catalog cat;
    CHECK(MakeCatalog(cat));
    Stream s = BaseLighting();
    s.lights.push_back(Omni(-4.0f, 2.0f, 18.0f));
    s.lights.push_back(Spot(5.0f, -3.0f, 20.0f));
    s.lights.push_back(Spot(6.0f, -2.0f, 21.0f));
    s.lights.push_back(PointTail());
    level_local::Stream local = ActiveStream(s, {2.0f, 1.047f, 1.047f}, 1024);
    local.cookie = MakeCookie();
    local.cookie2 = MakeCookie2();
    local.cookie2Mask = 4u;
    CHECK(Valid(local, s, cat));
    // A mask bit on the OmniFace volume fails.
    {
        level_local::Stream bad = local;
        bad.cookie2Mask = 1u;
        CHECK(!Valid(bad, s, cat));
    }
    // A mask bit on the first Spot fails.
    {
        level_local::Stream bad = local;
        bad.cookie2Mask = 2u;
        CHECK(!Valid(bad, s, cat));
    }
}

// Malformed second-cookie setups fail validation.
TEST(LevelLocal, TwoCookiesMalformed)
{
    level_catalog::Catalog cat;
    CHECK(MakeCatalog(cat));
    Stream s = BaseLighting();
    s.lights.push_back(Spot(5.0f, -3.0f, 20.0f));
    s.lights.push_back(Spot(6.0f, -2.0f, 21.0f));
    s.lights.push_back(PointTail());
    level_local::Stream good = ActiveStream(s, {1.047f, 1.047f}, 1024);
    good.cookie = MakeCookie();
    good.cookie2 = MakeCookie2();
    good.cookie2Mask = 2u;
    CHECK(Valid(good, s, cat));
    // Mask without cookie2 fails.
    {
        level_local::Stream bad = good;
        bad.cookie2 = nullptr;
        CHECK(!Valid(bad, s, cat));
    }
    // Zero mask with cookie2 fails.
    {
        level_local::Stream bad = good;
        bad.cookie2Mask = 0u;
        CHECK(!Valid(bad, s, cat));
    }
    // Same identity fails.
    {
        level_local::Stream bad = good;
        bad.cookie2 = bad.cookie;
        CHECK(!Valid(bad, s, cat));
    }
    // Same hash with distinct identity fails.
    {
        level_local::Stream bad = good;
        auto twin = std::make_shared<level_model_surface::Image>(*bad.cookie);
        twin->name = "lights\\other";
        bad.cookie2 = twin;
        CHECK(bad.cookie2 != bad.cookie);
        CHECK_EQ(bad.cookie2->hash, bad.cookie->hash);
        CHECK(!Valid(bad, s, cat));
    }
    // Invalid cookie2 image fails (bad payload and zero hash).
    {
        level_local::Stream bad = good;
        auto broken = std::make_shared<level_model_surface::Image>(*bad.cookie2);
        broken->bytes.push_back(0x00);
        bad.cookie2 = broken;
        CHECK(!Valid(bad, s, cat));
    }
    {
        level_local::Stream bad = good;
        auto broken = std::make_shared<level_model_surface::Image>(*bad.cookie2);
        broken->hash = 0;
        bad.cookie2 = broken;
        CHECK(!Valid(bad, s, cat));
    }
    // Out-of-range bit fails (bit 2 past the 2-volume prefix).
    {
        level_local::Stream bad = good;
        bad.cookie2Mask = 4u;
        CHECK(!Valid(bad, s, cat));
    }
    // Single Spot prefix cannot carry cookie2.
    {
        Stream one = BaseLighting();
        one.lights.push_back(Spot(5.0f, -3.0f, 20.0f));
        one.lights.push_back(PointTail());
        level_local::Stream bad = ActiveStream(one, {1.047f}, 1024);
        bad.cookie = MakeCookie();
        bad.cookie2 = MakeCookie2();
        bad.cookie2Mask = 0u;
        CHECK(!Valid(bad, one, cat));
    }
    // OmniFace-only prefix cannot carry cookie2 or mask.
    {
        Stream omni = BaseLighting();
        omni.lights.push_back(Omni(-4.0f, 2.0f, 18.0f));
        level_local::Stream bad = ActiveStream(omni, {2.0f}, 1024);
        bad.cookie2 = MakeCookie2();
        bad.cookie2Mask = 0u;
        CHECK(!Valid(bad, omni, cat));
    }
}

// Bit 63 is the highest legal cookie bit, probed with a right shift; wider masks fail.
TEST(LevelLocal, TwoCookiesBit63)
{
    level_catalog::Catalog cat;
    CHECK(MakeCatalog(cat));
    Stream many = BaseLighting();
    for (int i = 0; i < 64; ++i)
        many.lights.push_back(Spot(1.0f + static_cast<float>(i), -3.0f, 20.0f));
    std::vector<float> cones(64, 1.047f);
    level_local::Stream local = ActiveStream(many, cones, 1024);
    local.cookie = MakeCookie();
    local.cookie2 = MakeCookie2();
    local.cookie2Mask = (1ULL << 63);
    CHECK(Valid(local, many, cat));
    CHECK(Valid(local, many, cat, false));
    // First-Spot bit still fails on a full 64-wide prefix.
    {
        level_local::Stream bad = local;
        bad.cookie2Mask = 1u;
        CHECK(!Valid(bad, many, cat));
    }
    // No shift by 64: setting bit 63 is the highest legal bit and the
    // validator probes it with a right shift, never (1ULL << 64).
    {
        level_local::Stream bad = local;
        bad.cookie2Mask = (1ULL << 63) | 1u;
        CHECK(!Valid(bad, many, cat));
    }
}

// Diagnosis reports the failure reason and resets with the stream.
TEST(LevelLocal, DiagnosisTokensAndReset)
{
    level_catalog::Catalog cat;
    CHECK(MakeCatalog(cat));
    Stream s = BaseLighting();
    s.lights.push_back(Spot(5.0f, -3.0f, 20.0f));
    s.lights.push_back(PointTail());
    level_local::Stream good = ActiveStream(s, {1.047f}, 1024);
    good.cookie = MakeCookie();
    // Both overloads stay noexcept: allocation-free string_view tokens.
    CHECK((noexcept(level_local::validate(good, s, cat, 1, true))));
    level_local::Diagnosis diag;
    CHECK((noexcept(level_local::validate(good, s, cat, 1, true, diag))));
    CHECK(level_local::validate(good, s, cat, 1, true, diag));
    CHECK(diag.reason == "ok");
    CHECK_EQ(diag.index, level_local::kNoIndex);
    {
        level_local::Stream bad = good;
        bad.generation = 0;
        CHECK(!level_local::validate(bad, s, cat, 1, true, diag));
        CHECK(diag.reason == "zero_generation");
        CHECK_EQ(diag.index, level_local::kNoIndex);
    }
    {
        level_local::Stream bad = good;
        bad.cookie = nullptr;
        CHECK(!level_local::validate(bad, s, cat, 1, true, diag));
        CHECK(diag.reason == "cookie_missing");
        CHECK_EQ(diag.index, level_local::kNoIndex);
    }
    {
        level_local::Stream bad = good;
        bad.volumes[0].ordinal = 7;
        CHECK(!level_local::validate(bad, s, cat, 1, true, diag));
        CHECK(diag.reason == "ordinal_mismatch");
        CHECK_EQ(diag.index, 0u);
    }
    // Success resets the previous failure token and index.
    CHECK(level_local::validate(good, s, cat, 1, true, diag));
    CHECK(diag.reason == "ok");
    CHECK_EQ(diag.index, level_local::kNoIndex);
}

// Same bytes under another name are identical content; publishing the alias as cookie2 is a duplicate.
TEST(LevelLocal, CookieContentCanonicalization)
{
    level_catalog::Catalog cat;
    CHECK(MakeCatalog(cat));
    auto cookie = MakeCookie();
    // Same bytes under a different name are identical content.
    auto alias = std::make_shared<level_model_surface::Image>(*cookie);
    alias->name = "lights\\lights_bspot01";
    CHECK(level_local::sameImageContent(*cookie, *alias));
    CHECK(level_local::sameImageContent(*alias, *cookie));
    // A genuinely different texture is not identical content.
    CHECK(!level_local::sameImageContent(*cookie, *MakeCookie2()));
    // Publishing the alias as cookie2 is still a duplicate: the harvest must
    // canonicalize it onto cookie, never open cookie2 for it.
    Stream s = BaseLighting();
    s.lights.push_back(Spot(5.0f, -3.0f, 20.0f));
    s.lights.push_back(Spot(6.0f, -2.0f, 21.0f));
    s.lights.push_back(PointTail());
    level_local::Stream dup = ActiveStream(s, {1.047f, 1.047f}, 1024);
    dup.cookie = cookie;
    dup.cookie2 = alias;
    dup.cookie2Mask = 2u;
    level_local::Diagnosis diag;
    CHECK(!level_local::validate(dup, s, cat, 1, true, diag));
    CHECK(diag.reason == "cookie2_hash_duplicate");
    CHECK_EQ(diag.index, level_local::kNoIndex);
}

// Tampered bytes or metadata under a trusted hash fail closed as a hash collision.
TEST(LevelLocal, CookieHashCollisionFailsClosed)
{
    level_catalog::Catalog cat;
    CHECK(MakeCatalog(cat));
    Stream s = BaseLighting();
    s.lights.push_back(Spot(5.0f, -3.0f, 20.0f));
    s.lights.push_back(Spot(6.0f, -2.0f, 21.0f));
    s.lights.push_back(PointTail());
    // Metadata-path validation trusts the stored hash, so equal stored hash
    // with changed bytes reaches the collision gate, not the rehash gate.
    {
        level_local::Stream bad = ActiveStream(s, {1.047f, 1.047f}, 1024);
        bad.cookie = MakeCookie();
        auto tampered = std::make_shared<level_model_surface::Image>(*bad.cookie);
        tampered->name = "lights\\other";
        tampered->bytes[0] ^= 0xFF;
        CHECK(!level_local::sameImageContent(*bad.cookie, *tampered));
        bad.cookie2 = tampered;
        bad.cookie2Mask = 2u;
        level_local::Diagnosis diag;
        CHECK(!level_local::validate(bad, s, cat, 1, false, diag));
        CHECK(diag.reason == "cookie_hash_collision");
    }
    // Equal stored hash with changed metadata (same tight size) also fails.
    {
        level_local::Stream bad = ActiveStream(s, {1.047f, 1.047f}, 1024);
        bad.cookie = MakeCookie();
        auto relabeled = std::make_shared<level_model_surface::Image>(*bad.cookie);
        relabeled->name = "lights\\other";
        relabeled->format = level_texture::Format::BGRA8;
        CHECK(!level_local::sameImageContent(*bad.cookie, *relabeled));
        bad.cookie2 = relabeled;
        bad.cookie2Mask = 2u;
        level_local::Diagnosis diag;
        CHECK(!level_local::validate(bad, s, cat, 1, false, diag));
        CHECK(diag.reason == "cookie_hash_collision");
    }
    // Separate contents still ride the distinct-cookie scheme.
    {
        level_local::Stream good = ActiveStream(s, {1.047f, 1.047f}, 1024);
        good.cookie = MakeCookie();
        good.cookie2 = MakeCookie2();
        CHECK(!level_local::sameImageContent(*good.cookie, *good.cookie2));
        good.cookie2Mask = 2u;
        level_local::Diagnosis diag;
        CHECK(level_local::validate(good, s, cat, 1, false, diag));
        CHECK(diag.reason == "ok");
    }
}

} // namespace
#else
namespace
{
using level_lighting::Kind;
using level_lighting::Light;
using level_lighting::Stream;
using level_local::Volume;

constexpr double kPi = 3.14159265358979323846;

struct Mat {
    double m[16]{};
};

// Row-vector 4x4 multiply chaining inverse-view, light, projection, and texel matrices.
Mat Mul(const Mat& a, const Mat& b)
{
    Mat c{};
    for (int i = 0; i < 4; ++i)
    {
        for (int j = 0; j < 4; ++j)
        {
            double s = 0.0;
            for (int k = 0; k < 4; ++k)
                s += a.m[i * 4 + k] * b.m[k * 4 + j];
            c.m[i * 4 + j] = s;
        }
    }
    return c;
}

// Rigid row-vector view: Y rotation plus translation (never commuting).
Mat RigidView(double angle, double tx, double ty, double tz)
{
    Mat v{};
    const double c = std::cos(angle), s = std::sin(angle);
    v.m[0] = c;
    v.m[2] = -s;
    v.m[5] = 1.0;
    v.m[8] = s;
    v.m[10] = c;
    v.m[12] = tx;
    v.m[13] = ty;
    v.m[14] = tz;
    v.m[15] = 1.0;
    return v;
}

// Inverse of a rigid row-vector view: transposed rotation with a negated translated origin.
Mat InverseRigid(const Mat& v)
{
    Mat w{};
    for (int i = 0; i < 3; ++i)
    {
        for (int j = 0; j < 3; ++j)
            w.m[i * 4 + j] = v.m[j * 4 + i];
        w.m[i * 4 + 3] = 0.0;
    }
    for (int j = 0; j < 3; ++j)
    {
        double s = 0.0;
        for (int k = 0; k < 3; ++k)
            s += v.m[12 + k] * v.m[j * 4 + k];
        w.m[12 + j] = -s;
    }
    w.m[15] = 1.0;
    return w;
}

// Light view looking along world dir from world pos: the R4
// build_camera_dir shape, basis vectors as columns, translation by
// dot products, so world dir lands on the fourth column xyz.
Mat LightView(double px, double py, double pz, double dx, double dy, double dz)
{
    double kx = dx, ky = dy, kz = dz;
    double ux = 0.0, uy = 1.0, uz = 0.0;
    if (std::fabs(kx * ux + ky * uy + kz * uz) > 0.99)
    {
        ux = 0.0;
        uy = 0.0;
        uz = 1.0;
    }
    double rx = uy * kz - uz * ky, ry = uz * kx - ux * kz, rz = ux * ky - uy * kx;
    const double rl = std::sqrt(rx * rx + ry * ry + rz * rz);
    rx /= rl;
    ry /= rl;
    rz /= rl;
    const double ux2 = ky * rz - kz * ry, uy2 = kz * rx - kx * rz, uz2 = kx * ry - ky * rx;
    Mat v{};
    v.m[0] = rx;
    v.m[1] = ux2;
    v.m[2] = kx;
    v.m[4] = ry;
    v.m[5] = uy2;
    v.m[6] = ky;
    v.m[8] = rz;
    v.m[9] = uz2;
    v.m[10] = kz;
    v.m[12] = -(px * v.m[0] + py * v.m[4] + pz * v.m[8]);
    v.m[13] = -(px * v.m[1] + py * v.m[5] + pz * v.m[9]);
    v.m[14] = -(px * v.m[2] + py * v.m[6] + pz * v.m[10]);
    v.m[15] = 1.0;
    return v;
}

// Perspective projection with the R4 depth layout ([10]=c, [11]=1).
Mat Persp(double fov, double zn, double zf)
{
    const double a = 1.0 / std::tan(fov * 0.5);
    const double c = zf / (zf - zn);
    const double d = -zn * zf / (zf - zn);
    Mat p{};
    p.m[0] = a;
    p.m[5] = a;
    p.m[10] = c;
    p.m[11] = 1.0;
    p.m[14] = d;
    return p;
}

// Standalone-tile texel adjust of the contract.
Mat Texel(uint32_t edge, bool shadow)
{
    double d, dx, dy, tex;
    if (shadow)
    {
        d = static_cast<double>(edge - 2) / static_cast<double>(edge);
        dx = 1.0 / static_cast<double>(edge);
        dy = dx;
        tex = 0.5 / static_cast<double>(edge);
    }
    else
    {
        d = 1.0;
        dx = 0.0;
        dy = 0.0;
        tex = 0.5 / 3072.0;
    }
    Mat t{};
    t.m[0] = 0.5 * d;
    t.m[5] = -0.5 * d;
    t.m[10] = static_cast<double>(std::bit_cast<float>(0x3f800054u));
    t.m[11] = 0.0;
    t.m[12] = 0.5 * d + dx + tex;
    t.m[13] = 0.5 * d + dy + tex;
    t.m[14] = static_cast<double>(std::bit_cast<float>(0xb851b717u));
    t.m[15] = 1.0;
    return t;
}

// Narrow a double test matrix into the float volume rows.
void ToFloat(const Mat& a, float out[16])
{
    for (int i = 0; i < 16; ++i)
        out[i] = static_cast<float>(a.m[i]);
}

// Minimal static vertex layout (position, packed tangent/binormal, short UVs) for the catalog fixture.
level_geometry::VertexLayout StaticLayout(uint32_t verts)
{
    level_geometry::VertexLayout l{};
    l.stride = 32;
    l.vertexCount = verts;
    l.elementCount = 4;
    l.elements[0] = {0, level_geometry::Float3, level_geometry::Position, 0, 0, 0};
    l.elements[1] = {0, level_geometry::Color4x8, level_geometry::Tangent, 0, 0, 16};
    l.elements[2] = {0, level_geometry::Color4x8, level_geometry::Binormal, 0, 0, 20};
    l.elements[3] = {0, level_geometry::Short2, level_geometry::TexCoord, 0, 0, 28};
    return l;
}

// Minimal catalog fixture: one shadow shader, one 8-vertex buffer, one 12-index buffer, one visual.
bool MakeCatalog(level_catalog::Catalog& cat, bool native = true)
{
    const std::vector<unsigned char> vb(8 * 32, 0);
    const std::vector<unsigned char> ib(12 * 2, 0);
    const uint64_t vbHash = level_catalog::Fnv1a64::hashBytes(vb.data(), vb.size());
    const uint64_t ibHash = level_catalog::Fnv1a64::hashBytes(ib.data(), ib.size());
    if (!cat.begin(native) || !cat.beginShaders(1) || !cat.addShader(0, "shadow_direct_base") ||
        !cat.beginVertexBuffers(false, 1) || !cat.beginVertexBuffers(true, 0) ||
        !cat.addVertexBuffer(false, 0, StaticLayout(8), vb.data(), static_cast<uint32_t>(vb.size()),
                             native, native ? vbHash : 0) ||
        !cat.beginIndexBuffers(false, 1) || !cat.beginIndexBuffers(true, 0) ||
        !cat.addIndexBuffer(false, 0, 12, ib.data(), static_cast<uint32_t>(ib.size()), native,
                            native ? ibHash : 0) ||
        !cat.beginGlobalSWIs(0))
        return false;
    level_catalog::VisualEntry v{};
    v.shaderId = 0;
    v.type = 0;
    v.levelIndex = 0;
    v.normal.ref.valid = true;
    v.normal.ref.vbId = 0;
    v.normal.ref.ibId = 0;
    v.normal.ref.vBase = 0;
    v.normal.ref.vCount = 8;
    v.normal.ref.iBase = 0;
    v.normal.ref.iCount = 12;
    if (!cat.addVisual(v, nullptr, 0, nullptr, 0))
        return false;
    return cat.finalize();
}

// First spot-cookie texture fixture: lights\\spotcookie as a 4x4 RGBA8 image.
std::shared_ptr<const level_model_surface::Image> MakeCookie()
{
    auto img = std::make_shared<level_model_surface::Image>();
    img->name = "lights\\spotcookie";
    img->width = 4;
    img->height = 4;
    img->levels = 1;
    img->format = level_texture::Format::RGBA8;
    img->bytes.assign(64, 0xAB);
    img->hash = level_model_surface::hashBytes(img->bytes.data(), img->bytes.size());
    return img;
}

// Second spot-cookie texture fixture: lights\\spotcookie2 with different bytes.
std::shared_ptr<const level_model_surface::Image> MakeCookie2()
{
    auto img = std::make_shared<level_model_surface::Image>();
    img->name = "lights\\spotcookie2";
    img->width = 4;
    img->height = 4;
    img->levels = 1;
    img->format = level_texture::Format::RGBA8;
    img->bytes.assign(64, 0xCD);
    img->hash = level_model_surface::hashBytes(img->bytes.data(), img->bytes.size());
    return img;
}

// Shared lighting fixture: active generation-7 scene with a rotated, translated view and sun from above.
Stream BaseLighting()
{
    Stream s{};
    s.active = true;
    s.generation = 7;
    Mat view = RigidView(kPi / 6.0, 120.0, -40.0, 260.0);
    ToFloat(view, s.view);
    Mat proj = Persp(kPi / 3.0, 0.1, 200.0);
    // Camera projection words, not the light ones.
    float pv[16]{};
    ToFloat(proj, pv);
    pv[10] = 101.0f / 99.0f;
    pv[11] = 1.0f;
    pv[14] = -200.0f / 99.0f;
    pv[15] = 0.0f;
    for (int i = 0; i < 16; ++i)
        s.projection[i] = pv[i];
    for (int i = 0; i < 4; ++i)
    {
        s.ambient[i] = 0.1f;
        s.environment[i] = 0.5f;
        s.sunColor[i] = 1.0f;
        s.fog[i] = 0.0f;
        s.sunDirection[i] = (i == 1) ? -1.0f : 0.0f;
    }
    s.sunActive = 0;
    return s;
}

// Light fixture with a normalized direction, inverse-square falloff, and full-white colour.
Light MakeLight(float px, float py, float pz, float dx, float dy, float dz, float range, float cone,
                Kind kind, uint32_t shadow, float lod)
{
    Light l{};
    l.position[0] = px;
    l.position[1] = py;
    l.position[2] = pz;
    l.range = range;
    l.invRange2 = 1.0f / ((0.95f * range) * (0.95f * range));
    const float len = std::sqrt(dx * dx + dy * dy + dz * dz);
    l.direction[0] = dx / len;
    l.direction[1] = dy / len;
    l.direction[2] = dz / len;
    l.cosHalf = std::cos(cone * 0.5f);
    l.color[0] = l.color[1] = l.color[2] = l.specular = 1.0f;
    l.kind = kind;
    l.shadow = shadow;
    l.lod = lod;
    return l;
}

// Shadow-casting spot fixture (cone 1.047, LOD 0.5).
Light Spot(float px, float py, float pz, float range = 12.0f)
{
    return MakeLight(px, py, pz, 0.2f, -0.1f, -1.0f, range, 1.047f, Kind::Spot, 1u, 0.5f);
}

// Shadow-casting omni-face fixture (cone 2.0, LOD 0.5).
Light Omni(float px, float py, float pz, float range = 10.0f)
{
    return MakeLight(px, py, pz, -0.3f, 0.2f, -1.0f, range, 2.0f, Kind::OmniFace, 1u, 0.5f);
}

// Non-shadow point tail fixture with a zeroed direction.
Light PointTail()
{
    Light l = MakeLight(1.0f, 2.0f, 30.0f, 0.0f, 0.0f, 0.0f, 8.0f, 1.0f, Kind::Point, 0u, 1.0f);
    l.direction[0] = l.direction[1] = l.direction[2] = 0.0f;
    l.cosHalf = 0.0f;
    return l;
}

// One contract-faithful volume for lights[idx] with the given cone.
Volume BuildVolume(const Stream& s, size_t idx, float cone, uint32_t edge, bool withDraw,
                   const level_catalog::Catalog* cat = nullptr)
{
    const Light& li = s.lights[idx];
    Mat v{};
    for (int i = 0; i < 16; ++i)
        v.m[i] = s.view[i];
    const Mat inv = InverseRigid(v);
    const double px = li.position[0] * inv.m[0] + li.position[1] * inv.m[4] + li.position[2] * inv.m[8] +
                      inv.m[12];
    const double py = li.position[0] * inv.m[1] + li.position[1] * inv.m[5] + li.position[2] * inv.m[9] +
                      inv.m[13];
    const double pz = li.position[0] * inv.m[2] + li.position[1] * inv.m[6] + li.position[2] * inv.m[10] +
                      inv.m[14];
    double dx = li.direction[0] * inv.m[0] + li.direction[1] * inv.m[4] + li.direction[2] * inv.m[8];
    double dy = li.direction[0] * inv.m[1] + li.direction[1] * inv.m[5] + li.direction[2] * inv.m[9];
    double dz = li.direction[0] * inv.m[2] + li.direction[1] * inv.m[6] + li.direction[2] * inv.m[10];
    const double dl = std::sqrt(dx * dx + dy * dy + dz * dz);
    dx /= dl;
    dy /= dl;
    dz /= dl;
    const double shift = (li.kind == Kind::OmniFace) ? 0.3 : 0.0610865;
    const Mat lv = LightView(px, py, pz, dx, dy, dz);
    const Mat proj = Persp(cone + shift, 0.1, li.range + 0.001);
    const Mat g = Mul(lv, proj);
    const Mat m1 = Mul(inv, lv);
    const Mat sh = Mul(m1, Mul(proj, Texel(edge, true)));
    const Mat lm = Mul(m1, Mul(proj, Texel(edge, false)));
    Volume vol{};
    vol.ordinal = static_cast<uint32_t>(idx);
    vol.edge = edge;
    ToFloat(g, vol.graph.transform);
    ToFloat(sh, vol.shadow);
    ToFloat(lm, vol.lmap);
    if (withDraw && cat != nullptr)
    {
        level_shadow::Static st{};
        if (level_shadow::select(*cat, 0, 1.0f, level_shadow::Mode::Opaque, UINT32_MAX, 0.0f, 1,
                                 static_cast<uint32_t>(idx), st))
            vol.graph.statics.push_back(st);
    }
    return vol;
}

// Valid-by-construction active stream: one BuildVolume volume per shadow light at the given edge.
level_local::Stream ActiveStream(const Stream& s, const std::vector<float>& cones, uint32_t edge,
                                 bool withDraw = false, const level_catalog::Catalog* cat = nullptr)
{
    level_local::Stream out{};
    out.active = true;
    out.generation = s.generation;
    size_t n = 0;
    while (n < s.lights.size() && s.lights[n].shadow == 1u)
        ++n;
    for (size_t i = 0; i < n; ++i)
        out.volumes.push_back(BuildVolume(s, i, cones[i], edge, withDraw, cat));
    return out;
}

// Validation shorthand: level_local::validate with the shared catalog and diagnosis defaults.
bool Valid(const level_local::Stream& local, const Stream& s, const level_catalog::Catalog& cat,
           bool inspect = true)
{
    return level_local::validate(local, s, cat, 1, inspect);
}

// An inactive stream with a spot light still validates.
TEST(LevelLocal, InactiveValid)
{
    level_catalog::Catalog cat;
    CHECK(MakeCatalog(cat));
    level_local::Stream local{};
    Stream s = BaseLighting();
    s.lights.push_back(Spot(5.0f, -3.0f, 20.0f));
    CHECK(Valid(local, s, cat));
    Stream off{};
    CHECK(Valid(local, off, cat));
}

// An inactive stream carrying a generation fails validation.
TEST(LevelLocal, InactiveInvalid)
{
    level_catalog::Catalog cat;
    CHECK(MakeCatalog(cat));
    Stream s = BaseLighting();
    {
        level_local::Stream local{};
        local.generation = 1;
        CHECK(!Valid(local, s, cat));
    }
    {
        level_local::Stream local{};
        s.lights.push_back(Spot(5.0f, -3.0f, 20.0f));
        local.volumes.push_back(BuildVolume(s, 0, 1.047f, 1024, false));
        CHECK(!Valid(local, s, cat));
    }
    {
        level_local::Stream local{};
        local.cookie = MakeCookie();
        CHECK(!Valid(local, s, cat));
    }
    {
        level_local::Stream local{};
        local.cookie2 = MakeCookie2();
        CHECK(!Valid(local, s, cat));
    }
    {
        level_local::Stream local{};
        local.cookie2Mask = 1u;
        CHECK(!Valid(local, s, cat));
    }
}

// An active stream with only a non-shadow tail light validates empty.
TEST(LevelLocal, ActiveEmptyValid)
{
    level_catalog::Catalog cat;
    CHECK(MakeCatalog(cat));
    Stream s = BaseLighting();
    s.lights.push_back(PointTail());
    level_local::Stream local{};
    local.active = true;
    local.generation = s.generation;
    CHECK(Valid(local, s, cat));
    CHECK(Valid(local, s, cat, false));
}

// An active spot plus tail validates with a contract-faithful volume.
TEST(LevelLocal, ActiveSpotValid)
{
    level_catalog::Catalog cat;
    CHECK(MakeCatalog(cat));
    Stream s = BaseLighting();
    s.lights.push_back(Spot(5.0f, -3.0f, 20.0f));
    s.lights.push_back(PointTail());
    level_local::Stream local = ActiveStream(s, {1.047f}, 1024);
    local.cookie = MakeCookie();
    CHECK(Valid(local, s, cat));
    CHECK(Valid(local, s, cat, false));
}

// A fresh view trails an inactive local stream with generation zero and no volumes.
TEST(LevelLocal, ViewTrailing)
{
    level_catalog::Catalog cat;
    CHECK(MakeCatalog(cat));
    level_view::View v{};
    CHECK(!v.local.active);
    CHECK_EQ(v.local.generation, 0u);
    CHECK(v.local.volumes.empty());
    CHECK(v.local.cookie == nullptr);
    CHECK(v.local.cookie2 == nullptr);
    CHECK_EQ(v.local.cookie2Mask, 0u);
    Stream off{};
    CHECK(level_local::validate(v.local, off, cat, 1, true));
}

// An omni-only active stream validates.
TEST(LevelLocal, ActiveOmniOnly)
{
    level_catalog::Catalog cat;
    CHECK(MakeCatalog(cat));
    Stream s = BaseLighting();
    s.lights.push_back(Omni(-4.0f, 2.0f, 18.0f));
    level_local::Stream local = ActiveStream(s, {2.0f}, 1280);
    CHECK(Valid(local, s, cat));
    local.cookie = MakeCookie();
    CHECK(!Valid(local, s, cat));
}

// Shadow-casting spots form a contiguous shadow==1 prefix with matching ordinals.
TEST(LevelLocal, PrefixAndOrdinal)
{
    level_catalog::Catalog cat;
    CHECK(MakeCatalog(cat));
    Stream s = BaseLighting();
    s.lights.push_back(Spot(5.0f, -3.0f, 20.0f));
    s.lights.push_back(Omni(-4.0f, 2.0f, 18.0f));
    s.lights.push_back(PointTail());
    const std::vector<float> cones{1.047f, 2.0f};
    level_local::Stream good = ActiveStream(s, cones, 1024);
    good.cookie = MakeCookie();
    CHECK(Valid(good, s, cat));
    {
        level_local::Stream local = good;
        local.volumes.pop_back();
        CHECK(!Valid(local, s, cat));
    }
    {
        level_local::Stream local = good;
        local.volumes.push_back(local.volumes.back());
        local.volumes.back().ordinal = 2;
        CHECK(!Valid(local, s, cat));
    }
    {
        level_local::Stream local = good;
        local.volumes[1].ordinal = 0;
        CHECK(!Valid(local, s, cat));
    }
    {
        // Shadow flag past an unshadowed light is not a prefix.
        Stream split = BaseLighting();
        split.lights.push_back(Spot(5.0f, -3.0f, 20.0f));
        split.lights.push_back(PointTail());
        split.lights.push_back(Spot(1.0f, 1.0f, 10.0f));
        level_local::Stream local = ActiveStream(split, {1.047f}, 1024);
        local.cookie = MakeCookie();
        CHECK(!Valid(local, split, cat));
    }
    {
        // A shadowed Point is an illegal prefix kind.
        Stream bad = BaseLighting();
        Light p = PointTail();
        p.shadow = 1u;
        bad.lights.push_back(p);
        level_local::Stream local = ActiveStream(bad, {1.047f}, 1024);
        CHECK(!Valid(local, bad, cat));
    }
    {
        // A flag outside 0/1 is illegal anywhere.
        Stream bad = BaseLighting();
        bad.lights.push_back(Spot(5.0f, -3.0f, 20.0f));
        bad.lights.push_back(PointTail());
        bad.lights.back().shadow = 2u;
        level_local::Stream local = ActiveStream(bad, {1.047f}, 1024);
        local.cookie = MakeCookie();
        CHECK(!Valid(local, bad, cat));
    }
}

// Tile edges 1024 and 1536 validate.
TEST(LevelLocal, EdgeBounds)
{
    level_catalog::Catalog cat;
    CHECK(MakeCatalog(cat));
    Stream s = BaseLighting();
    s.lights.push_back(Spot(5.0f, -3.0f, 20.0f));
    for (uint32_t edge : {1024u, 1536u})
    {
        level_local::Stream local = ActiveStream(s, {1.047f}, edge);
        local.cookie = MakeCookie();
        CHECK(Valid(local, s, cat));
    }
    for (uint32_t edge : {0u, 512u, 1023u, 1537u, 4000u})
    {
        level_local::Stream local = ActiveStream(s, {1.047f}, 1024);
        local.cookie = MakeCookie();
        local.volumes[0].edge = edge;
        CHECK(!Valid(local, s, cat));
    }
}

// Interactive preset coverage by GPT-6.3 Astra (Codex).
// Preview tiles 256, 512, and 2048 validate.
TEST(LevelLocal, PreviewTileBounds)
{
    level_catalog::Catalog cat;
    CHECK(MakeCatalog(cat));
    Stream s = BaseLighting();
    s.lights.push_back(Spot(5.0f, -3.0f, 20.0f));
    for (uint32_t edge : {256u, 512u, 2048u})
    {
        auto local = ActiveStream(s, {1.047f}, edge);
        local.cookie = MakeCookie();
        CHECK(!Valid(local, s, cat));
        local.sizes = {3072, 2048, 256};
        CHECK(Valid(local, s, cat));
        local.sizes.array = 1536;
        CHECK(Valid(local, s, cat) == (edge <= 1536));
        local.sizes.array = 4096;
        CHECK(!Valid(local, s, cat));
        local.sizes = {0, 2048, 256};
        CHECK(!Valid(local, s, cat));
    }
    level_local::Stream empty{};
    empty.sizes = {2048, 1536, 256};
    CHECK(!Valid(empty, s, cat));
}

// OGSR tile bounds accept the cordon edge range and reject out-of-range tiles; bad option sets are invalid.
TEST(LevelLocal, OgsrTileBoundsAcceptCordonEdgeAndRejectOutOfRangeTiles)
{
    level_catalog::Catalog cat;
    CHECK(MakeCatalog(cat));
    Stream s = BaseLighting();
    s.lights.push_back(Spot(5.0f, -3.0f, 20.0f));
    const auto sizes = level_local::Sizes::fromOgsr(3072, 128, 1280);
    CHECK(sizes.valid());
    CHECK_EQ(sizes.atlas, 3072u);
    CHECK_EQ(sizes.array, 1280u);
    CHECK_EQ(sizes.minimum, 128u);

    for (uint32_t edge : {127u, 128u, 384u, 1280u, 1281u})
    {
        auto local = ActiveStream(s, {1.047f}, edge);
        local.cookie = MakeCookie();
        local.sizes = sizes;
        CHECK(Valid(local, s, cat) == (edge >= 128u && edge <= 1280u));
    }

    const auto changed = level_local::Sizes::fromOgsr(2560, 400, 1800);
    CHECK(changed.valid());
    CHECK(!changed.accepts(384));
    CHECK(changed.accepts(1800));
    CHECK(!changed.accepts(1801));
    CHECK(!level_local::Sizes::fromOgsr(2560, 128, 2049).valid());
    CHECK(!level_local::Sizes::fromOgsr(2560, 127, 1280).valid());
}

// A stream with an invalid cookie fails validation.
TEST(LevelLocal, CookieInvalid)
{
    level_catalog::Catalog cat;
    CHECK(MakeCatalog(cat));
    Stream s = BaseLighting();
    s.lights.push_back(Spot(5.0f, -3.0f, 20.0f));
    {
        level_local::Stream local = ActiveStream(s, {1.047f}, 1024);
        CHECK(!Valid(local, s, cat));
    }
    {
        level_local::Stream local = ActiveStream(s, {1.047f}, 1024);
        auto bad = std::make_shared<level_model_surface::Image>(*MakeCookie());
        bad->bytes.push_back(0x00);
        local.cookie = bad;
        CHECK(!Valid(local, s, cat));
    }
    {
        level_local::Stream local = ActiveStream(s, {1.047f}, 1024);
        auto bad = std::make_shared<level_model_surface::Image>(*MakeCookie());
        bad->hash = 0;
        local.cookie = bad;
        CHECK(!Valid(local, s, cat));
    }
}

// A swapped receiver matrix fails validation.
TEST(LevelLocal, ReceiverSwapped)
{
    level_catalog::Catalog cat;
    CHECK(MakeCatalog(cat));
    Stream s = BaseLighting();
    s.lights.push_back(Spot(5.0f, -3.0f, 20.0f));
    level_local::Stream local = ActiveStream(s, {1.047f}, 1024);
    local.cookie = MakeCookie();
    CHECK(Valid(local, s, cat));
    for (int i = 0; i < 16; ++i)
    {
        const float t = local.volumes[0].shadow[i];
        local.volumes[0].shadow[i] = local.volumes[0].lmap[i];
        local.volumes[0].lmap[i] = t;
    }
    CHECK(!Valid(local, s, cat));
}

// NaN shadow rows, zeroed light maps, and degenerate graph transforms fail validation.
TEST(LevelLocal, ReceiverMalformed)
{
    level_catalog::Catalog cat;
    CHECK(MakeCatalog(cat));
    Stream s = BaseLighting();
    s.lights.push_back(Spot(5.0f, -3.0f, 20.0f));
    const float nan = std::numeric_limits<float>::quiet_NaN();
    {
        level_local::Stream local = ActiveStream(s, {1.047f}, 1024);
        local.cookie = MakeCookie();
        local.volumes[0].shadow[0] = nan;
        CHECK(!Valid(local, s, cat));
    }
    {
        level_local::Stream local = ActiveStream(s, {1.047f}, 1024);
        local.cookie = MakeCookie();
        for (int i = 0; i < 16; ++i)
            local.volumes[0].lmap[i] = 0.0f;
        CHECK(!Valid(local, s, cat));
    }
    {
        // Affine/orthographic graph: unit column shape gone.
        level_local::Stream local = ActiveStream(s, {1.047f}, 1024);
        local.cookie = MakeCookie();
        for (int i = 0; i < 16; ++i)
            local.volumes[0].graph.transform[i] = (i % 5 == 0) ? 1.0f : 0.0f;
        CHECK(!Valid(local, s, cat));
    }
    {
        level_local::Stream local = ActiveStream(s, {1.047f}, 1024);
        local.cookie = MakeCookie();
        local.volumes[0].graph.transform[3] = nan;
        CHECK(!Valid(local, s, cat));
    }
}

// A texel matrix missing the half-texel offset or tile placement fails validation.
TEST(LevelLocal, WrongInset)
{
    level_catalog::Catalog cat;
    CHECK(MakeCatalog(cat));
    Stream s = BaseLighting();
    s.lights.push_back(Spot(5.0f, -3.0f, 20.0f));
    auto rebuild = [&](Mat texel) {
        level_local::Stream local = ActiveStream(s, {1.047f}, 1024);
        local.cookie = MakeCookie();
        Mat v{};
        for (int i = 0; i < 16; ++i)
            v.m[i] = s.view[i];
        const Light& li = s.lights[0];
        const Mat inv = InverseRigid(v);
        const double px = li.position[0] * inv.m[0] + li.position[1] * inv.m[4] +
                          li.position[2] * inv.m[8] + inv.m[12];
        const double py = li.position[0] * inv.m[1] + li.position[1] * inv.m[5] +
                          li.position[2] * inv.m[9] + inv.m[13];
        const double pz = li.position[0] * inv.m[2] + li.position[1] * inv.m[6] +
                          li.position[2] * inv.m[10] + inv.m[14];
        double dx = li.direction[0] * inv.m[0] + li.direction[1] * inv.m[4] + li.direction[2] * inv.m[8];
        double dy = li.direction[0] * inv.m[1] + li.direction[1] * inv.m[5] + li.direction[2] * inv.m[9];
        double dz = li.direction[0] * inv.m[2] + li.direction[1] * inv.m[6] + li.direction[2] * inv.m[10];
        const double dl = std::sqrt(dx * dx + dy * dy + dz * dz);
        const Mat lv = LightView(px, py, pz, dx / dl, dy / dl, dz / dl);
        const Mat proj = Persp(1.047 + 0.0610865, 0.1, li.range + 0.001);
        const Mat m1 = Mul(inv, lv);
        ToFloat(Mul(m1, Mul(proj, texel)), local.volumes[0].shadow);
        return local;
    };
    {
        // No .5 texel offset on the tile.
        Mat t = Texel(1024, true);
        t.m[12] -= 0.5 / 1024.0;
        t.m[13] -= 0.5 / 1024.0;
        CHECK(!Valid(rebuild(t), s, cat));
    }
    {
        // No 1px placement on the tile.
        Mat t = Texel(1024, true);
        t.m[12] -= 1.0 / 1024.0;
        t.m[13] -= 1.0 / 1024.0;
        CHECK(!Valid(rebuild(t), s, cat));
    }
    {
        // Full-size (d=1) tile without the 1px inset.
        Mat t = Texel(1024, true);
        t.m[0] = 0.5;
        t.m[5] = -0.5;
        CHECK(!Valid(rebuild(t), s, cat));
    }
    {
        level_local::Stream local = ActiveStream(s, {1.047f}, 1024);
        local.cookie = MakeCookie();
        Mat v{};
        for (int i = 0; i < 16; ++i)
            v.m[i] = s.view[i];
        const Light& li = s.lights[0];
        const Mat inv = InverseRigid(v);
        const double px = li.position[0] * inv.m[0] + li.position[1] * inv.m[4] +
                          li.position[2] * inv.m[8] + inv.m[12];
        const double py = li.position[0] * inv.m[1] + li.position[1] * inv.m[5] +
                          li.position[2] * inv.m[9] + inv.m[13];
        const double pz = li.position[0] * inv.m[2] + li.position[1] * inv.m[6] +
                          li.position[2] * inv.m[10] + inv.m[14];
        double dx = li.direction[0] * inv.m[0] + li.direction[1] * inv.m[4] + li.direction[2] * inv.m[8];
        double dy = li.direction[0] * inv.m[1] + li.direction[1] * inv.m[5] + li.direction[2] * inv.m[9];
        double dz = li.direction[0] * inv.m[2] + li.direction[1] * inv.m[6] + li.direction[2] * inv.m[10];
        const double dl = std::sqrt(dx * dx + dy * dy + dz * dz);
        const Mat lv = LightView(px, py, pz, dx / dl, dy / dl, dz / dl);
        const Mat proj = Persp(1.047 + 0.0610865, 0.1, li.range + 0.001);
        const Mat m1 = Mul(inv, lv);
        Mat t = Texel(1024, false);
        t.m[12] = 0.5 + 0.5 / 1024.0;
        t.m[13] = 0.5 + 0.5 / 1024.0;
        ToFloat(Mul(m1, Mul(proj, t)), local.volumes[0].lmap);
        CHECK(!Valid(local, s, cat));
    }
}

TEST(LevelLocal, WrongFourthColumn)
{
    level_catalog::Catalog cat;
    CHECK(MakeCatalog(cat));
    Stream s = BaseLighting();
    s.lights.push_back(Spot(5.0f, -3.0f, 20.0f));
    // Prior wrong texel adjust used t[11]=1 in the depth row. Both
    // r4_rendertarget_accum_spot.cpp and the live level_local_bridge.h carry
    // 0 in that slot; only the perspective projection itself has [11]=1.
    // Rebuilding each receiver independently with the wrong fourth column
    // must fail validation, so each receiver alone is checked.
    auto wrong = [&](bool shadow) {
        level_local::Stream local = ActiveStream(s, {1.047f}, 1024);
        local.cookie = MakeCookie();
        Mat v{};
        for (int i = 0; i < 16; ++i)
            v.m[i] = s.view[i];
        const Light& li = s.lights[0];
        const Mat inv = InverseRigid(v);
        const double px = li.position[0] * inv.m[0] + li.position[1] * inv.m[4] +
                          li.position[2] * inv.m[8] + inv.m[12];
        const double py = li.position[0] * inv.m[1] + li.position[1] * inv.m[5] +
                          li.position[2] * inv.m[9] + inv.m[13];
        const double pz = li.position[0] * inv.m[2] + li.position[1] * inv.m[6] +
                          li.position[2] * inv.m[10] + inv.m[14];
        double dx = li.direction[0] * inv.m[0] + li.direction[1] * inv.m[4] + li.direction[2] * inv.m[8];
        double dy = li.direction[0] * inv.m[1] + li.direction[1] * inv.m[5] + li.direction[2] * inv.m[9];
        double dz = li.direction[0] * inv.m[2] + li.direction[1] * inv.m[6] + li.direction[2] * inv.m[10];
        const double dl = std::sqrt(dx * dx + dy * dy + dz * dz);
        const Mat lv = LightView(px, py, pz, dx / dl, dy / dl, dz / dl);
        const Mat proj = Persp(1.047 + 0.0610865, 0.1, li.range + 0.001);
        const Mat m1 = Mul(inv, lv);
        Mat t = Texel(1024, shadow);
        t.m[11] = 1.0;
        if (shadow)
            ToFloat(Mul(m1, Mul(proj, t)), local.volumes[0].shadow);
        else
            ToFloat(Mul(m1, Mul(proj, t)), local.volumes[0].lmap);
        return local;
    };
    CHECK(!Valid(wrong(true), s, cat));
    CHECK(!Valid(wrong(false), s, cat));
}

// A negated graph basis or a moved light fails validation against the recorded frame.
TEST(LevelLocal, LightFrameMismatch)
{
    level_catalog::Catalog cat;
    CHECK(MakeCatalog(cat));
    Stream s = BaseLighting();
    s.lights.push_back(Spot(5.0f, -3.0f, 20.0f));
    {
        level_local::Stream local = ActiveStream(s, {1.047f}, 1024);
        local.cookie = MakeCookie();
        local.volumes[0].graph.transform[3] = -local.volumes[0].graph.transform[3];
        local.volumes[0].graph.transform[7] = -local.volumes[0].graph.transform[7];
        local.volumes[0].graph.transform[11] = -local.volumes[0].graph.transform[11];
        CHECK(!Valid(local, s, cat));
    }
    {
        Stream moved = s;
        moved.lights[0].position[0] += 5.0f;
        level_local::Stream local = ActiveStream(s, {1.047f}, 1024);
        local.cookie = MakeCookie();
        CHECK(!Valid(local, moved, cat));
    }
}

// Volumes with catalog draws validate; the draw caps still bound them.
TEST(LevelLocal, DrawsAndCaps)
{
    level_catalog::Catalog cat;
    CHECK(MakeCatalog(cat));
    Stream s = BaseLighting();
    s.lights.push_back(Spot(5.0f, -3.0f, 20.0f));
    {
        level_local::Stream local = ActiveStream(s, {1.047f}, 1024, true, &cat);
        local.cookie = MakeCookie();
        CHECK_EQ(local.volumes[0].graph.statics.size(), 1u);
        CHECK(Valid(local, s, cat));
    }
    {
        level_local::Stream local = ActiveStream(s, {1.047f}, 1024, true, &cat);
        local.cookie = MakeCookie();
        local.volumes[0].graph.statics[0].ordinal = 7;
        CHECK(!Valid(local, s, cat));
    }
    {
        // 64 max-count volumes with 1025 statics each exceed the draw sum.
        Stream many = BaseLighting();
        for (int i = 0; i < 64; ++i)
            many.lights.push_back(Spot(1.0f + static_cast<float>(i), -3.0f, 20.0f));
        std::vector<float> cones(64, 1.047f);
        level_local::Stream local = ActiveStream(many, cones, 1024, true, &cat);
        for (auto& vol : local.volumes)
        {
            vol.graph.statics.reserve(1025);
            while (vol.graph.statics.size() < 1025)
                vol.graph.statics.push_back(vol.graph.statics.front());
            for (size_t k = 0; k < vol.graph.statics.size(); ++k)
                vol.graph.statics[k].ordinal = static_cast<uint32_t>(k);
        }
        local.cookie = MakeCookie();
        CHECK(!Valid(local, many, cat));
    }
}

// Validation tracks liveness: deactivated scenes, moved generations, zeroed generations, and unready catalogs fail.
TEST(LevelLocal, Arming)
{
    level_catalog::Catalog cat;
    CHECK(MakeCatalog(cat));
    Stream s = BaseLighting();
    s.lights.push_back(Spot(5.0f, -3.0f, 20.0f));
    level_local::Stream good = ActiveStream(s, {1.047f}, 1024);
    good.cookie = MakeCookie();
    CHECK(Valid(good, s, cat));
    {
        Stream off = s;
        off.active = false;
        CHECK(!Valid(good, off, cat));
    }
    {
        Stream gen = s;
        gen.generation = 8;
        CHECK(!Valid(good, gen, cat));
    }
    {
        level_local::Stream local = good;
        local.generation = 0;
        CHECK(!Valid(local, s, cat));
    }
    {
        level_catalog::Catalog unready;
        CHECK(!Valid(good, s, unready, true));
    }
}

// Native and plain catalogs report their own mode.
TEST(LevelLocal, NativeCatalog)
{
    level_catalog::Catalog ready;
    CHECK(MakeCatalog(ready, true));
    level_catalog::Catalog plain;
    CHECK(MakeCatalog(plain, false));
    CHECK(ready.nativeMode);
    CHECK(!plain.nativeMode);
    Stream s = BaseLighting();
    s.lights.push_back(Spot(5.0f, -3.0f, 20.0f));
    {
        level_local::Stream local = ActiveStream(s, {1.047f}, 1024);
        local.cookie = MakeCookie();
        CHECK(Valid(local, s, ready));
        CHECK(!Valid(local, s, plain));
    }
    {
        // The native gate holds even for an empty active prefix.
        Stream empty = BaseLighting();
        level_local::Stream local{};
        local.active = true;
        local.generation = empty.generation;
        CHECK(Valid(local, empty, ready));
        CHECK(!Valid(local, empty, plain));
    }
}

// Two spots with two distinct cookies validate.
TEST(LevelLocal, TwoCookiesValid)
{
    level_catalog::Catalog cat;
    CHECK(MakeCatalog(cat));
    Stream s = BaseLighting();
    s.lights.push_back(Spot(5.0f, -3.0f, 20.0f));
    s.lights.push_back(Spot(6.0f, -2.0f, 21.0f));
    s.lights.push_back(PointTail());
    level_local::Stream local = ActiveStream(s, {1.047f, 1.047f}, 1024);
    local.cookie = MakeCookie();
    local.cookie2 = MakeCookie2();
    local.cookie2Mask = 2u;
    CHECK(Valid(local, s, cat));
    CHECK(Valid(local, s, cat, false));
}

// A repeated second cookie reuses its slot without reopening it.
TEST(LevelLocal, TwoCookiesReuse)
{
    level_catalog::Catalog cat;
    CHECK(MakeCatalog(cat));
    Stream s = BaseLighting();
    s.lights.push_back(Spot(5.0f, -3.0f, 20.0f));
    s.lights.push_back(Spot(6.0f, -2.0f, 21.0f));
    s.lights.push_back(Spot(7.0f, -1.0f, 22.0f));
    s.lights.push_back(PointTail());
    // A,B,A reuse: only the B volume carries the mask bit.
    level_local::Stream local = ActiveStream(s, {1.047f, 1.047f, 1.047f}, 1024);
    local.cookie = MakeCookie();
    local.cookie2 = MakeCookie2();
    local.cookie2Mask = 2u;
    CHECK(Valid(local, s, cat));
}

// An omni-led prefix still separates the two cookies.
TEST(LevelLocal, TwoCookiesMixedPrefix)
{
    level_catalog::Catalog cat;
    CHECK(MakeCatalog(cat));
    Stream s = BaseLighting();
    s.lights.push_back(Omni(-4.0f, 2.0f, 18.0f));
    s.lights.push_back(Spot(5.0f, -3.0f, 20.0f));
    s.lights.push_back(Spot(6.0f, -2.0f, 21.0f));
    s.lights.push_back(PointTail());
    level_local::Stream local = ActiveStream(s, {2.0f, 1.047f, 1.047f}, 1024);
    local.cookie = MakeCookie();
    local.cookie2 = MakeCookie2();
    local.cookie2Mask = 4u;
    CHECK(Valid(local, s, cat));
    // A mask bit on the OmniFace volume fails.
    {
        level_local::Stream bad = local;
        bad.cookie2Mask = 1u;
        CHECK(!Valid(bad, s, cat));
    }
    // A mask bit on the first Spot fails.
    {
        level_local::Stream bad = local;
        bad.cookie2Mask = 2u;
        CHECK(!Valid(bad, s, cat));
    }
}

// Malformed second-cookie setups fail validation.
TEST(LevelLocal, TwoCookiesMalformed)
{
    level_catalog::Catalog cat;
    CHECK(MakeCatalog(cat));
    Stream s = BaseLighting();
    s.lights.push_back(Spot(5.0f, -3.0f, 20.0f));
    s.lights.push_back(Spot(6.0f, -2.0f, 21.0f));
    s.lights.push_back(PointTail());
    level_local::Stream good = ActiveStream(s, {1.047f, 1.047f}, 1024);
    good.cookie = MakeCookie();
    good.cookie2 = MakeCookie2();
    good.cookie2Mask = 2u;
    CHECK(Valid(good, s, cat));
    // Mask without cookie2 fails.
    {
        level_local::Stream bad = good;
        bad.cookie2 = nullptr;
        CHECK(!Valid(bad, s, cat));
    }
    // Zero mask with cookie2 fails.
    {
        level_local::Stream bad = good;
        bad.cookie2Mask = 0u;
        CHECK(!Valid(bad, s, cat));
    }
    // Same identity fails.
    {
        level_local::Stream bad = good;
        bad.cookie2 = bad.cookie;
        CHECK(!Valid(bad, s, cat));
    }
    // Same hash with distinct identity fails.
    {
        level_local::Stream bad = good;
        auto twin = std::make_shared<level_model_surface::Image>(*bad.cookie);
        twin->name = "lights\\other";
        bad.cookie2 = twin;
        CHECK(bad.cookie2 != bad.cookie);
        CHECK_EQ(bad.cookie2->hash, bad.cookie->hash);
        CHECK(!Valid(bad, s, cat));
    }
    // Invalid cookie2 image fails (bad payload and zero hash).
    {
        level_local::Stream bad = good;
        auto broken = std::make_shared<level_model_surface::Image>(*bad.cookie2);
        broken->bytes.push_back(0x00);
        bad.cookie2 = broken;
        CHECK(!Valid(bad, s, cat));
    }
    {
        level_local::Stream bad = good;
        auto broken = std::make_shared<level_model_surface::Image>(*bad.cookie2);
        broken->hash = 0;
        bad.cookie2 = broken;
        CHECK(!Valid(bad, s, cat));
    }
    // Out-of-range bit fails (bit 2 past the 2-volume prefix).
    {
        level_local::Stream bad = good;
        bad.cookie2Mask = 4u;
        CHECK(!Valid(bad, s, cat));
    }
    // Single Spot prefix cannot carry cookie2.
    {
        Stream one = BaseLighting();
        one.lights.push_back(Spot(5.0f, -3.0f, 20.0f));
        one.lights.push_back(PointTail());
        level_local::Stream bad = ActiveStream(one, {1.047f}, 1024);
        bad.cookie = MakeCookie();
        bad.cookie2 = MakeCookie2();
        bad.cookie2Mask = 0u;
        CHECK(!Valid(bad, one, cat));
    }
    // OmniFace-only prefix cannot carry cookie2 or mask.
    {
        Stream omni = BaseLighting();
        omni.lights.push_back(Omni(-4.0f, 2.0f, 18.0f));
        level_local::Stream bad = ActiveStream(omni, {2.0f}, 1024);
        bad.cookie2 = MakeCookie2();
        bad.cookie2Mask = 0u;
        CHECK(!Valid(bad, omni, cat));
    }
}

// Bit 63 is the highest legal cookie bit, probed with a right shift; wider masks fail.
TEST(LevelLocal, TwoCookiesBit63)
{
    level_catalog::Catalog cat;
    CHECK(MakeCatalog(cat));
    Stream many = BaseLighting();
    for (int i = 0; i < 64; ++i)
        many.lights.push_back(Spot(1.0f + static_cast<float>(i), -3.0f, 20.0f));
    std::vector<float> cones(64, 1.047f);
    level_local::Stream local = ActiveStream(many, cones, 1024);
    local.cookie = MakeCookie();
    local.cookie2 = MakeCookie2();
    local.cookie2Mask = (1ULL << 63);
    CHECK(Valid(local, many, cat));
    CHECK(Valid(local, many, cat, false));
    // First-Spot bit still fails on a full 64-wide prefix.
    {
        level_local::Stream bad = local;
        bad.cookie2Mask = 1u;
        CHECK(!Valid(bad, many, cat));
    }
    // No shift by 64: setting bit 63 is the highest legal bit and the
    // validator probes it with a right shift, never (1ULL << 64).
    {
        level_local::Stream bad = local;
        bad.cookie2Mask = (1ULL << 63) | 1u;
        CHECK(!Valid(bad, many, cat));
    }
}

// The cap is 80 volumes; the cookie mask follows it.
// Eighty volumes validate with bit 70 set; neighbouring bits and an 81st volume fail.
TEST(LevelLocal, EightyVolumesCookieBit70)
{
    level_catalog::Catalog cat;
    CHECK(MakeCatalog(cat));
    Stream many = BaseLighting();
    for (int i = 0; i < 80; ++i)
        many.lights.push_back(Spot(1.0f + static_cast<float>(i), -3.0f, 20.0f));
    std::vector<float> cones(80, 1.047f);
    level_local::Stream local = ActiveStream(many, cones, 1024);
    local.cookie = MakeCookie();
    local.cookie2 = MakeCookie2();
    local.cookie2Mask.set(70);
    CHECK_EQ(local.volumes.size(), static_cast<size_t>(80));
    CHECK(Valid(local, many, cat));
    CHECK(level_local::secondCookie(local.cookie2Mask, 70));
    CHECK(!level_local::secondCookie(local.cookie2Mask, 6));
    CHECK(!level_local::secondCookie(local.cookie2Mask, 80));
    CHECK_EQ(level_local::maskLow(local.cookie2Mask), 0ULL);
    CHECK_EQ(level_local::maskHigh(local.cookie2Mask), 1ULL << 6);
    local.volumes.push_back(local.volumes.back());
    CHECK(!Valid(local, many, cat));
}

// Diagnosis reports the failure reason and resets with the stream.
TEST(LevelLocal, DiagnosisTokensAndReset)
{
    level_catalog::Catalog cat;
    CHECK(MakeCatalog(cat));
    Stream s = BaseLighting();
    s.lights.push_back(Spot(5.0f, -3.0f, 20.0f));
    s.lights.push_back(PointTail());
    level_local::Stream good = ActiveStream(s, {1.047f}, 1024);
    good.cookie = MakeCookie();
    // Both overloads stay noexcept: allocation-free string_view tokens.
    CHECK((noexcept(level_local::validate(good, s, cat, 1, true))));
    level_local::Diagnosis diag;
    CHECK((noexcept(level_local::validate(good, s, cat, 1, true, diag))));
    CHECK(level_local::validate(good, s, cat, 1, true, diag));
    CHECK(diag.reason == "ok");
    CHECK_EQ(diag.index, level_local::kNoIndex);
    {
        level_local::Stream bad = good;
        bad.generation = 0;
        CHECK(!level_local::validate(bad, s, cat, 1, true, diag));
        CHECK(diag.reason == "zero_generation");
        CHECK_EQ(diag.index, level_local::kNoIndex);
    }
    {
        level_local::Stream bad = good;
        bad.cookie = nullptr;
        CHECK(!level_local::validate(bad, s, cat, 1, true, diag));
        CHECK(diag.reason == "cookie_missing");
        CHECK_EQ(diag.index, level_local::kNoIndex);
    }
    {
        level_local::Stream bad = good;
        bad.volumes[0].ordinal = 7;
        CHECK(!level_local::validate(bad, s, cat, 1, true, diag));
        CHECK(diag.reason == "ordinal_mismatch");
        CHECK_EQ(diag.index, 0u);
    }
    // Success resets the previous failure token and index.
    CHECK(level_local::validate(good, s, cat, 1, true, diag));
    CHECK(diag.reason == "ok");
    CHECK_EQ(diag.index, level_local::kNoIndex);
}

// Same bytes under another name are identical content; publishing the alias as cookie2 is a duplicate.
TEST(LevelLocal, CookieContentCanonicalization)
{
    level_catalog::Catalog cat;
    CHECK(MakeCatalog(cat));
    auto cookie = MakeCookie();
    // Same bytes under a different name are identical content.
    auto alias = std::make_shared<level_model_surface::Image>(*cookie);
    alias->name = "lights\\lights_bspot01";
    CHECK(level_local::sameImageContent(*cookie, *alias));
    CHECK(level_local::sameImageContent(*alias, *cookie));
    // A genuinely different texture is not identical content.
    CHECK(!level_local::sameImageContent(*cookie, *MakeCookie2()));
    // Publishing the alias as cookie2 is still a duplicate: the harvest must
    // canonicalize it onto cookie, never open cookie2 for it.
    Stream s = BaseLighting();
    s.lights.push_back(Spot(5.0f, -3.0f, 20.0f));
    s.lights.push_back(Spot(6.0f, -2.0f, 21.0f));
    s.lights.push_back(PointTail());
    level_local::Stream dup = ActiveStream(s, {1.047f, 1.047f}, 1024);
    dup.cookie = cookie;
    dup.cookie2 = alias;
    dup.cookie2Mask = 2u;
    level_local::Diagnosis diag;
    CHECK(!level_local::validate(dup, s, cat, 1, true, diag));
    CHECK(diag.reason == "cookie2_hash_duplicate");
    CHECK_EQ(diag.index, level_local::kNoIndex);
}

// Tampered bytes or metadata under a trusted hash fail closed as a hash collision.
TEST(LevelLocal, CookieHashCollisionFailsClosed)
{
    level_catalog::Catalog cat;
    CHECK(MakeCatalog(cat));
    Stream s = BaseLighting();
    s.lights.push_back(Spot(5.0f, -3.0f, 20.0f));
    s.lights.push_back(Spot(6.0f, -2.0f, 21.0f));
    s.lights.push_back(PointTail());
    // Metadata-path validation trusts the stored hash, so equal stored hash
    // with changed bytes reaches the collision gate, not the rehash gate.
    {
        level_local::Stream bad = ActiveStream(s, {1.047f, 1.047f}, 1024);
        bad.cookie = MakeCookie();
        auto tampered = std::make_shared<level_model_surface::Image>(*bad.cookie);
        tampered->name = "lights\\other";
        tampered->bytes[0] ^= 0xFF;
        CHECK(!level_local::sameImageContent(*bad.cookie, *tampered));
        bad.cookie2 = tampered;
        bad.cookie2Mask = 2u;
        level_local::Diagnosis diag;
        CHECK(!level_local::validate(bad, s, cat, 1, false, diag));
        CHECK(diag.reason == "cookie_hash_collision");
    }
    // Equal stored hash with changed metadata (same tight size) also fails.
    {
        level_local::Stream bad = ActiveStream(s, {1.047f, 1.047f}, 1024);
        bad.cookie = MakeCookie();
        auto relabeled = std::make_shared<level_model_surface::Image>(*bad.cookie);
        relabeled->name = "lights\\other";
        relabeled->format = level_texture::Format::BGRA8;
        CHECK(!level_local::sameImageContent(*bad.cookie, *relabeled));
        bad.cookie2 = relabeled;
        bad.cookie2Mask = 2u;
        level_local::Diagnosis diag;
        CHECK(!level_local::validate(bad, s, cat, 1, false, diag));
        CHECK(diag.reason == "cookie_hash_collision");
    }
    // Separate contents still ride the distinct-cookie scheme.
    {
        level_local::Stream good = ActiveStream(s, {1.047f, 1.047f}, 1024);
        good.cookie = MakeCookie();
        good.cookie2 = MakeCookie2();
        CHECK(!level_local::sameImageContent(*good.cookie, *good.cookie2));
        good.cookie2Mask = 2u;
        level_local::Diagnosis diag;
        CHECK(level_local::validate(good, s, cat, 1, false, diag));
        CHECK(diag.reason == "ok");
    }
}

} // namespace
#endif

#if R5T_VULKAN
// Content equality folds names; only a third different texture has no slot.
// Equal bytes under two names share the first slot with a torch second; a third texture has no slot.
VK_TEST(LevelLocalCookie, TwoNamesWithEqualBytesPlusATorchAreTwoCookies)
{
    const auto lamp = MakeCookie();
    auto copy = std::make_shared<level_model_surface::Image>(*lamp);
    copy->name = "lights\\same_bytes_other_name";
    const std::shared_ptr<const level_model_surface::Image> alias = copy;
    const auto torch = MakeCookie2();
    std::shared_ptr<const level_model_surface::Image> cookie, cookie2, memo;
    using level_local::CookieSlot;
    CHECK(level_local::placeCookie(cookie, cookie2, lamp, &memo) == CookieSlot::first);
    CHECK(level_local::placeCookie(cookie, cookie2, alias, &memo) == CookieSlot::first);
    CHECK(level_local::placeCookie(cookie, cookie2, torch, &memo) == CookieSlot::second);
    CHECK(level_local::placeCookie(cookie, cookie2, alias, &memo) == CookieSlot::first);
    CHECK(cookie == lamp);
    CHECK(cookie2 == torch);

    auto third = std::make_shared<level_model_surface::Image>(*MakeCookie2());
    third->bytes[0] ^= 1;
    third->hash ^= 1;
    CHECK(level_local::placeCookie(cookie, cookie2, third, &memo) == CookieSlot::third);
    CHECK(cookie == lamp);
    CHECK(cookie2 == torch);
}
#endif
#if R5T_DX12
// The cap is 80 volumes: higher mask bits, stale bits, second batches, and over-ceiling counts fail.
// Bits above 63 ride the high mask word; stale bits and volumes past the ceiling fail.
TEST(LevelLocal, CookieBitsAbove63AndVolumeCap)
{
    level_catalog::Catalog cat;
    CHECK(MakeCatalog(cat));
    auto build = [&](int count, Stream& lights) {
        lights = BaseLighting();
        for (int i = 0; i < count; ++i)
            lights.lights.push_back(Spot(1.0f + static_cast<float>(i), -3.0f, 20.0f));
        std::vector<float> cones(static_cast<size_t>(count), 1.047f);
        level_local::Stream local = ActiveStream(lights, cones, 1024);
        local.cookie = MakeCookie();
        local.cookie2 = MakeCookie2();
        return local;
    };
    Stream lights;
    level_local::Stream local = build(80, lights);
    for (const size_t bit : {63u, 64u, 79u}) {
        local.cookie2Mask.reset();
        local.cookie2Mask.set(bit);
        CHECK(Valid(local, lights, cat));
        CHECK_EQ(level_local::maskLow(local.cookie2Mask), bit < 64 ? (1ULL << bit) : 0ULL);
        CHECK_EQ(level_local::maskHigh(local.cookie2Mask), bit < 64 ? 0ULL : (1ULL << (bit - 64)));
    }
    // A stale bit past the last row.
    Stream shorter;
    level_local::Stream stale = build(70, shorter);
    stale.cookie2Mask.set(69);
    CHECK(Valid(stale, shorter, cat));
    stale.cookie2Mask.set(70);
    CHECK(!Valid(stale, shorter, cat));
    // Past one batch: 81 volumes are two batches, the ceiling still refuses.
    Stream two;
    level_local::Stream batched = build(81, two);
    batched.cookie2Mask.set(80);
    CHECK(Valid(batched, two, cat));
    Stream over;
    level_local::Stream tooMany = build(static_cast<int>(level_local::kMaxTotalVolumes) + 1, over);
    tooMany.cookie2Mask.set(1);
    CHECK(!Valid(tooMany, over, cat));
}
#endif

#if R5T_DX12
// Lamp batching fixtures.
namespace
{
// Volumes as the harvest marks them: spots, then point lights of `faces` faces each.
std::vector<level_local::Volume> Lamps(size_t spots, size_t cubes, size_t faces = 6)
{
    std::vector<level_local::Volume> volumes;
    for (size_t i = 0; i < spots; ++i)
        volumes.emplace_back();
    for (size_t c = 0; c < cubes; ++c) {
        const size_t first = volumes.size();
        for (size_t f = 0; f < faces; ++f) {
            volumes.emplace_back();
            level_local::joinFace(volumes, first);
        }
    }
    return volumes;
}
}
#endif

#if R5T_DX12
// Volumes split at the 80-per-batch budget with capped batch ends.
TEST(LevelLocal, BatchesSplitAtTheBudget)
{
    level_local::Batches b;
    for (const size_t n : {size_t(0), size_t(80), size_t(81), size_t(160), size_t(161)}) {
        CHECK(level_local::planBatches(Lamps(n, 0), b));
        CHECK_EQ(b.count, n <= 80 ? 1u : static_cast<uint32_t>((n + 79) / 80));
        CHECK_EQ(b.end[b.count - 1], static_cast<uint32_t>(n));
        for (uint32_t k = 0; k < b.count; ++k)
            CHECK(b.end[k] - b.first(k) <= level_local::kMaxVolumes);
    }
}
#endif

#if R5T_DX12
// The faces of one lamp differ in LOD colour, and identical neighbouring lamps are two lamps.
// Only the source grouping counts.
// Batch boundaries never split one lamp: wraps fall between lamps, oversized lamps fail.
TEST(LevelLocal, BatchesKeepEveryLightWhole)
{
    level_local::Batches b;
    CHECK(level_local::planBatches(Lamps(79, 1, 2), b));
    CHECK_EQ(b.count, 2u);
    CHECK_EQ(b.end[0], 79u);
    for (size_t faces = 1; faces <= 6; ++faces) {
        const size_t spots = 80 - faces + 1;
        CHECK(level_local::planBatches(Lamps(spots, 1, faces), b));
        CHECK_EQ(b.end[0], static_cast<uint32_t>(spots));
    }
    // 27 identical three-face lamps: the boundary falls between lamps, at 78.
    CHECK(level_local::planBatches(Lamps(0, 27, 3), b));
    CHECK_EQ(b.end[0], 78u);
    CHECK(!level_local::planBatches(Lamps(75, 1, 7), b));
}
#endif

#if R5T_DX12
// The ceiling admits exactly kMaxTotalVolumes across kBatchSlots batches and refuses one more.
TEST(LevelLocal, BatchesStopAtTheCeiling)
{
    level_local::Batches b;
    const size_t max = level_local::kMaxTotalVolumes;
    CHECK(level_local::planBatches(Lamps(max, 0), b));
    CHECK_EQ(b.count, level_local::kBatchSlots);
    CHECK(!level_local::planBatches(Lamps(max + 1, 0), b));
}
#endif

#if R5T_DX12
// Third-cookie substitution is native-only interactive play, checked at compile time.
TEST(LevelLocal, ThirdCookieSubstitutionNeedsNativeOnlyInteractivePlay)
{
    static_assert(level_local::substituteThirdCookie(true, true));
    static_assert(!level_local::substituteThirdCookie(true, false));
    static_assert(!level_local::substituteThirdCookie(false, true));
    static_assert(!level_local::substituteThirdCookie(false, false));
}
#endif

// Vulkan's form of the cases above that expect other values under its rules (combine-vulkan).
#if R5T_VULKAN
// Interactive preset coverage by GPT-6.3 Astra (Codex).
// Preview tiles 256, 512, and 2048 validate.
VK_TEST(LevelLocal, PreviewTileBoundsVulkan)
{
    level_catalog::Catalog cat;
    CHECK(MakeCatalog(cat));
    Stream s = BaseLighting();
    s.lights.push_back(Spot(5.0f, -3.0f, 20.0f));
    for (uint32_t edge : {256u, 512u, 2048u})
    {
        auto local = ActiveStream(s, {1.047f}, edge);
        local.cookie = MakeCookie();
        CHECK(!Valid(local, s, cat));
        local.sizes = {3072, 2048, 256};
        CHECK(Valid(local, s, cat));
        local.sizes.array = 1536;
        CHECK(Valid(local, s, cat) == (edge <= 1536));
        local.sizes.array = 4096;
        CHECK(!Valid(local, s, cat));
        local.sizes = {0, 2048, 256};
        CHECK(!Valid(local, s, cat));
    }
    level_local::Stream empty{};
    empty.sizes = {2048, 1536, 256};
    CHECK(!Valid(empty, s, cat));
}

// OGSR tile bounds accept the cordon edge range and reject out-of-range tiles; bad option sets are invalid.
VK_TEST(LevelLocal, OgsrTileBoundsAcceptCordonEdgeAndRejectOutOfRangeTiles)
{
    level_catalog::Catalog cat;
    CHECK(MakeCatalog(cat));
    Stream s = BaseLighting();
    s.lights.push_back(Spot(5.0f, -3.0f, 20.0f));
    const auto sizes = level_local::Sizes::fromOgsr(3072, 128, 1280);
    CHECK(sizes.valid());
    CHECK_EQ(sizes.atlas, 3072u);
    CHECK_EQ(sizes.array, 1280u);
    CHECK_EQ(sizes.minimum, 128u);

    for (uint32_t edge : {127u, 128u, 384u, 1280u, 1281u})
    {
        auto local = ActiveStream(s, {1.047f}, edge);
        local.cookie = MakeCookie();
        local.sizes = sizes;
        CHECK(Valid(local, s, cat) == (edge >= 128u && edge <= 1280u));
    }

    const auto changed = level_local::Sizes::fromOgsr(2560, 400, 1800);
    CHECK(changed.valid());
    CHECK(!changed.accepts(384));
    CHECK(changed.accepts(1800));
    CHECK(!changed.accepts(1801));
    CHECK(!level_local::Sizes::fromOgsr(2560, 128, 2049).valid());
    CHECK(!level_local::Sizes::fromOgsr(2560, 127, 1280).valid());
}

// The cap is 80 volumes; the cookie mask follows it.
// Eighty volumes validate with bit 70 set; neighbouring bits and an 81st volume fail.
VK_TEST(LevelLocal, EightyVolumesCookieBit70)
{
    level_catalog::Catalog cat;
    CHECK(MakeCatalog(cat));
    Stream many = BaseLighting();
    for (int i = 0; i < 80; ++i)
        many.lights.push_back(Spot(1.0f + static_cast<float>(i), -3.0f, 20.0f));
    std::vector<float> cones(80, 1.047f);
    level_local::Stream local = ActiveStream(many, cones, 1024);
    local.cookie = MakeCookie();
    local.cookie2 = MakeCookie2();
    local.cookie2Mask.set(70);
    CHECK_EQ(local.volumes.size(), static_cast<size_t>(80));
    CHECK(Valid(local, many, cat));
    CHECK(level_local::secondCookie(local.cookie2Mask, 70));
    CHECK(!level_local::secondCookie(local.cookie2Mask, 6));
    CHECK(!level_local::secondCookie(local.cookie2Mask, 80));
    CHECK_EQ(level_local::maskLow(local.cookie2Mask), 0ULL);
    CHECK_EQ(level_local::maskHigh(local.cookie2Mask), 1ULL << 6);
    local.volumes.push_back(local.volumes.back());
    CHECK(!Valid(local, many, cat));
}

// One broken caster of one lamp face is refused by the collection's check and proves nothing.
TEST(LevelChecked, LampCasterBrokenEntryRefused)
{
    level_catalog::Catalog cat;
    CHECK(MakeCatalog(cat));
    Stream s = BaseLighting();
    s.lights.push_back(Spot(5.0f, -3.0f, 20.0f));
    level_local::Stream local = ActiveStream(s, {1.047f}, 1024, true, &cat);
    local.cookie = MakeCookie();
    // The checks run on the view that is handed over.
    const auto handed = std::make_shared<level_view::View>();
    handed->local = std::move(local);
    auto& list = handed->local;
    level_checked::Proof proof;
    level_local::Diagnosis diag;
    list.volumes[0].graph.statics[0].indexCount += 3;
    CHECK(!proof.lampCasters(list, s, cat, 1, diag));
    CHECK(diag.reason == "draws_invalid");
    CHECK(!proof.seal(handed).skip(level_checked::List::lampCasters));
    list.volumes[0].graph.statics[0].indexCount -= 3;
    CHECK(proof.lampCasters(list, s, cat, 1, diag));

    // The view handed over has other lighting (here none) than the check saw. Only the casters are skipped:
    // the lights and receivers are checked again and the queue answers as the original check does.
    const level_checked::Sealed dark = proof.seal(handed);
    CHECK(dark.skip(level_checked::List::lampCasters));
    const bool original = level_local::validate(handed->local, handed->lighting, cat, 1, false);
    CHECK(!original);
    CHECK_EQ(level_local::validate(handed->local, handed->lighting, cat, 1, false,
                 !dark.skip(level_checked::List::lampCasters)),
        original);
    handed->lighting = s;
    CHECK(level_local::validate(handed->local, handed->lighting, cat, 1, false, false));
    handed->lighting.lights[0].position[0] += 1.f; // another light than the volume was built for
    CHECK(!level_local::validate(handed->local, handed->lighting, cat, 1, false));
    CHECK(!level_local::validate(handed->local, handed->lighting, cat, 1, false, false));
}
#endif
