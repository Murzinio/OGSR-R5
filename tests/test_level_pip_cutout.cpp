#include "mini_test.h"

#include "../ogsr_engine/Include/level_pip_cutout.h"

#include <limits>

// CPU tests for the PiP/main tree alpha-ref override: the view threshold wins on a
// deferred foliage cutout tree, every other draw keeps its binding value, and an
// out-of-range captured threshold refuses the override. Parity helpers pin the
// graded enablement matrix for both views.

namespace
{
// Deferred PiP foliage cutout tree fixture: view threshold 0.75, binding value 0.5.
struct CutoutFixture
{
    level_view::View view{};
    level_view::Draw draw{};
    level_view::TreeBatch tree{};
    level_surface::Binding binding{};

    CutoutFixture()
    {
        view.pip = true;
        view.deferred = true;
        view.foliage = true;
        view.pipTreeAlphaRef = 0.75f;
        tree.instances.resize(1);
        binding.kind = level_surface::Kind::Cutout;
        binding.alphaRef = 0.5f;
    }

    // Runs the override on the fixture view; empty when the override is refused.
    std::optional<float> select() const
    {
        return level_pip_cutout::selectAlphaRef(view, draw, &tree, binding);
    }
};
}

// The view threshold wins on a deferred PiP foliage cutout tree, endpoints included; a cleared threshold falls back to the binding.
TEST(LevelPipCutout, SelectsViewThresholdForDeferredPipTree)
{
    CutoutFixture f;
    CHECK(f.select() == 0.75f);

    for (float endpoint : {0.f, 1.f})
    {
        f.view.pipTreeAlphaRef = endpoint;
        CHECK(f.select() == endpoint);
    }

    f.view.pipTreeAlphaRef.reset();
    CHECK(f.select() == f.binding.alphaRef);
}

// Non-PiP, non-deferred, non-foliage, null-tree, moved-ordinal, non-cutout and empty-instance draws all keep the binding value.
TEST(LevelPipCutout, PreservesOtherDraws)
{
    CutoutFixture f;
    f.view.pip = false;
    CHECK(f.select() == f.binding.alphaRef);
    f.view.pip = true;
    f.view.deferred = false;
    CHECK(f.select() == f.binding.alphaRef);
    f.view.deferred = true;
    f.view.foliage = false;
    CHECK(f.select() == f.binding.alphaRef);
    f.view.foliage = true;

    CHECK(level_pip_cutout::selectAlphaRef(f.view, f.draw, nullptr,
        f.binding) == f.binding.alphaRef);
    ++f.tree.ordinal;
    CHECK(f.select() == f.binding.alphaRef);
    --f.tree.ordinal;

    for (auto kind : {level_surface::Kind::Base, level_surface::Kind::Terrain,
             level_surface::Kind::Diagnostic})
    {
        f.binding.kind = kind;
        CHECK(f.select() == f.binding.alphaRef);
    }
    f.binding.kind = level_surface::Kind::Cutout;
    f.tree.instances.clear();
    CHECK(f.select() == f.binding.alphaRef);
}

// Out-of-range, infinite and NaN captured thresholds refuse the override.
TEST(LevelPipCutout, RejectsInvalidCapturedThreshold)
{
    CutoutFixture f;
    using Limits = std::numeric_limits<float>;
    for (float invalid : {-0.01f, 1.01f, Limits::infinity(), Limits::quiet_NaN()})
    {
        f.view.pipTreeAlphaRef = invalid;
        CHECK(!f.select());
    }
}

// The main threshold applies only to the main view on deferred cutout trees; NaN refuses.
TEST(LevelPipCutout, MainThresholdIsIndependentAndLimitedToDeferredTreeCutouts)
{
    CutoutFixture f;
    f.view.pip = false;
    CHECK(f.select() == f.binding.alphaRef);
    f.view.mainWind = true;
    CHECK(f.select() == f.binding.alphaRef);
    f.view.mainWind = false;
    f.view.mainTreeAlphaRef = 0.25f;
    CHECK(f.select() == 0.25f);
    f.view.pip = true;
    CHECK(f.select() == 0.75f);

    f.view.pip = false;
    f.view.deferred = false;
    CHECK(f.select() == f.binding.alphaRef);
    f.view.deferred = true;
    f.view.foliage = false;
    CHECK(f.select() == f.binding.alphaRef);
    f.view.foliage = true;
    ++f.tree.ordinal;
    CHECK(f.select() == f.binding.alphaRef);
    --f.tree.ordinal;
    f.binding.kind = level_surface::Kind::Base;
    CHECK(f.select() == f.binding.alphaRef);
    f.binding.kind = level_surface::Kind::Cutout;
    f.view.mainTreeAlphaRef = std::numeric_limits<float>::quiet_NaN();
    CHECK(!f.select());
}

// Graded parity matrix: main needs the wind flag and a set grade char, PiP only the set flag.
TEST(LevelPipCutout, GradeDefaultsAndExplicitOverrides)
{
    using level_view::mainTreeParityEnabled;
    CHECK(mainTreeParityEnabled(true, true, L'\0'));
    CHECK(mainTreeParityEnabled(true, true, L'1'));
    CHECK(!mainTreeParityEnabled(true, true, L'0'));
    CHECK(!mainTreeParityEnabled(true, false, L'1'));
    CHECK(!mainTreeParityEnabled(false, true, L'1'));
    using level_view::pipTreeParityEnabled;
    CHECK(pipTreeParityEnabled(true, true, L'\0'));
    CHECK(!pipTreeParityEnabled(true, false, L'\0'));
    CHECK(!pipTreeParityEnabled(true, true, L'0'));
    CHECK(pipTreeParityEnabled(true, false, L'1'));
    CHECK(pipTreeParityEnabled(true, true, L'x'));
    CHECK(!pipTreeParityEnabled(true, false, L'x'));
    CHECK(!pipTreeParityEnabled(false, true, L'1'));
}
