// Needs R5 DX12 headers or sources (side.h); empty on a tree without them. Gate by claude-sonnet-5-6.
#include "side.h"
#if R5T_DX12

#include "mini_test.h"
#include "../ogsr_engine/Include/level_preview_lights.h"
#include "../ogsr_engine/Include/level_local.h"
#include <deque>
#include <limits>

namespace
{
using level_lighting::Kind;
constexpr uint32_t omni = 4, spot = 2;

// Supply the light fields read by the generic preview budget helper.
struct Candidate
{
    // Expose the default shadowed spot type and shadow flag.
    struct { uint32_t type = spot; bool bShadow = true; } flags;
    // Represent the input position or direction of a fixture light.
    struct Vec { float x, y, z; } position{}, direction{0, 0, 1};
    // Supply the default white light color for validation.
    struct { float r, g, b; } color{1, 1, 1};
    float range = 10;
};

// Own stable light candidates and their pointer list for planning and overflow checks.
struct BudgetFixture
{
    std::deque<Candidate> storage;
    std::vector<Candidate*> list;
    size_t keep = 0;

    // Append the requested number of shadow-casting spot candidates.
    void spots(size_t n, float range = 10)
    {
        for (size_t i = 0; i < n; ++i)
        {
            auto& light = storage.emplace_back();
            light.range = range;
            list.push_back(&light);
        }
    }

    // Append the six faces of one omni candidate.
    void cube(float range = 10)
    {
        for (auto axis : {Candidate::Vec{1,0,0}, {-1,0,0}, {0,1,0}, {0,-1,0}, {0,0,1}, {0,0,-1}})
        {
            spots(1, range);
            list.back()->flags.type = omni;
            list.back()->direction = axis;
        }
    }

    // Build the candidate list and retain the prefix count chosen by the shadow budget.
    bool plan(bool preview = true)
    {
        return level_preview_lights::shadowPrefix(list, preview, level_local::kMaxVolumes, omni, spot, keep);
    }
};

// Build the emitted light row for the requested kind, shadow flag and range.
level_lighting::Light makeRow(Kind kind, uint32_t shadow, float range)
{
    level_lighting::Light row{};
    row.kind = kind;
    row.shadow = shadow;
    row.range = range;
    row.lod = 1;
    const float r = range * .95f;
    row.invRange2 = 1.f / (r * r);
    if (kind != Kind::Point)
        row.direction[2] = 1;
    return row;
}
}

// Keep the original shadow allocation at capacity and leave an over-capacity replay untouched.
TEST(N7LightBudget, NoChangeAtCapacityOrInReplay)
{
    BudgetFixture f;
    f.spots(74);
    f.cube();
    CHECK(f.plan() && f.keep == 80);
    f.spots(1);
    CHECK(f.plan(false) && f.keep == 81);
    CHECK(f.plan() && f.keep == 80);
}

// When an omni group cannot fit, keep the prefix whole and emit the overflow omni as one unshadowed point light.
TEST(N7LightBudget, NeverSplitsAnOmniLight)
{
    BudgetFixture f;
    for (int i = 0; i < 14; ++i)
        f.cube();
    CHECK(f.plan() && f.keep == 78);
    level_lighting::Stream s{};
    s.lights.resize(78);
    CHECK(level_preview_lights::appendOverflow(f.list, f.keep, omni, s,
        [&](Candidate* light, Kind kind, uint32_t shadow, bool fromCube) {
            CHECK(light == f.list[78] && fromCube && kind == Kind::Point && shadow == 0);
            s.lights.push_back(makeRow(kind, shadow, light->range));
        }));
    CHECK(s.lights.size() == 79);
    CHECK(f.list.size() == 84 && f.plan() && f.keep == 78);
}

// Convert a mixed shadow tail to unshadowed rows accepted by the lighting stream validator.
TEST(N7LightBudget, MixedTailMatchesLightingValidator)
{
    BudgetFixture f;
    f.spots(75, 20);
    f.cube(15);
    f.spots(1, 12);
    f.cube(8);
    CHECK(f.plan() && f.keep == 75);
    level_lighting::Stream s{};
    s.active = true;
    s.generation = 1;
    s.view[0] = s.view[5] = s.view[10] = s.view[15] = 1;
    s.projection[0] = s.projection[5] = s.projection[11] = 1;
    s.projection[14] = -1;
    s.lights.assign(75, makeRow(Kind::Spot, 1, 20));
    s.lights.push_back(makeRow(Kind::Point, 0, 9));
    s.lights.push_back(makeRow(Kind::Spot, 0, 5));
    CHECK(level_preview_lights::appendOverflow(f.list, f.keep, omni, s,
        [&](Candidate* light, Kind kind, uint32_t shadow, bool fromCube) {
            CHECK(fromCube == (light->flags.type == omni));
            s.lights.push_back(makeRow(kind, shadow, light->range));
        }));
    CHECK(s.lights.size() == 80 && level_lighting::validate(s));
    CHECK(s.lights.at(74).shadow == 1 && s.lights.at(75).shadow == 0);
    CHECK(s.lights.at(75).range == 15 && s.lights.at(76).range == 9 && s.lights.at(77).range == 8);
    CHECK(s.lights.at(78).kind == Kind::Spot && s.lights.at(78).range == 12);
}

// View culling removes cube faces (lead 408), so a face with another source or
// order starts its own group instead of failing the view.
// Check exact-fit paths and refuse overflow tails with missing candidates or unsupported shadow and light types.
TEST(N7LightBudget, RejectUnshadowedMissingAndWrongTypes)
{
    BudgetFixture f;
    f.spots(80);
    f.cube();
    Candidate* last = f.list.back();
    const auto original = *last;
    f.list.pop_back();
    CHECK(f.plan() && f.keep == 80);
    f.list.push_back(last);
    last->position.y += 1;
    CHECK(f.plan() && f.keep == 80);
    *last = original;
    last->flags.bShadow = false;
    CHECK(!f.plan());
    *last = original;
    f.list.back() = nullptr;
    CHECK(!f.plan());
    f.list.back() = last;
    last->flags.type = 99;
    CHECK(!f.plan());
}
#endif
