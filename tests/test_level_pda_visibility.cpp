#include "mini_test.h"

#include "../ogsr_engine/Include/level_pda_visibility.h"

#include <cmath>
#include <cstdint>
#include <limits>
#include <string_view>

// CPU-only tests for the portable PDA zero-alpha skip contract in
// level_pda_visibility.h: the exact models_pda_screen pair, the explicit
// rigid-skeleton proof (zero influences alone never passes), influences,
// hull/domain, param finiteness, vision == 0, the loading branch, drops,
// alpha-to-coverage, the exact RGB SRC_ALPHA/INV_SRC_ALPHA/ADD blend, the
// dest-alpha-preserving alpha path (exact factors or masked channel), the
// zero depth write and the non-mutating stencil. One positive and one
// negative test per gate. No D3D/device/game state.


namespace {

using namespace level_pda_visibility;

constexpr float kNaN = std::numeric_limits<float>::quiet_NaN();
constexpr float kInf = std::numeric_limits<float>::infinity();

// Supply finite stock PDA values with optional effect branches disabled.
Params GoodParams() {
    Params p{};
    p.pdaX = 0.5f;
    p.pdaY = 0.25f;
    p.pdaZ = 0.f;
    p.vision = 0.f;
    p.dropsY = 0.f;
    return p;
}

// Supply the stock RGB blend and destination-alpha preservation state.
BlendProof GoodBlend() {
    BlendProof b{};
    b.blendEnable = true;
    b.src = BlendArg::kSrcAlpha;
    b.dst = BlendArg::kInvSrcAlpha;
    b.op = BlendOp::kAdd;
    b.srcAlpha = BlendArg::kSrcAlpha;
    b.dstAlpha = BlendArg::kInvSrcAlpha;
    b.opAlpha = BlendOp::kAdd;
    b.alphaToCoverage = false;
    b.writeMask = kWriteAll;
    return b;
}

// Supply read-only depth and a stencil state that leaves stencil values unchanged.
DepthProof GoodDepth() {
    DepthProof d{};
    d.writeZero = true;
    d.stencilMutates = false;
    return d;
}

// Call the visibility proof with stock defaults for every gate the fixture does not override.
bool Proven(const Params& p, const BlendProof& b, const DepthProof& d, Reason& out,
    std::string_view vs = kVsName, std::string_view ps = kPsName,
    Skeleton skeleton = Skeleton::kRigidSingle, std::uint32_t influences = 0u,
    bool hsds = false) {
    return provenZero(vs, ps, skeleton, influences, hsds, p, b, d, out);
}

} // namespace

using namespace level_pda_visibility;

// The exact stock PDA vertex and pixel shader names qualify for native visibility.
TEST(LevelPda, PairExactPasses) {
    Reason r = Reason::kNotPdaPair;
    CHECK(Proven(GoodParams(), GoodBlend(), GoodDepth(), r));
    CHECK(r == Reason::kOk);
}

// Replacing either stage reports kNotPdaPair even when the remaining state qualifies.
TEST(LevelPda, PairWrongFails) {
    Reason r = Reason::kOk;
    CHECK(!Proven(GoodParams(), GoodBlend(), GoodDepth(), r, "model_def_lq_0", kPsName));
    CHECK(r == Reason::kNotPdaPair);
    CHECK(!Proven(GoodParams(), GoodBlend(), GoodDepth(), r, kVsName, "model_def_lq"));
    CHECK(r == Reason::kNotPdaPair);
    CHECK(!Proven(GoodParams(), GoodBlend(), GoodDepth(), r, "MODELS_PDA_SCREEN_0", kPsName));
    CHECK(r == Reason::kNotPdaPair);
    CHECK(!Proven(GoodParams(), GoodBlend(), GoodDepth(), r, "", ""));
    CHECK(r == Reason::kNotPdaPair);
    CHECK(!isPdaPair("models_pda_screen_1", kPsName));
    CHECK(isPdaPair(kVsName, kPsName));
}

// The stock single rigid draw satisfies the geometry proof.
TEST(LevelPda, RigidSinglePasses) {
    Reason r = Reason::kOk;
    CHECK(Proven(GoodParams(), GoodBlend(), GoodDepth(), r));
    CHECK(r == Reason::kOk);
}

// A nonskeleton or non-rigid visual reports kNotRigid even with zero skin influences.
TEST(LevelPda, NonRigidFails) {
    // Zero influences alone (any non-skeleton visual) must not pass.
    Reason r = Reason::kOk;
    CHECK(!Proven(GoodParams(), GoodBlend(), GoodDepth(), r, kVsName, kPsName,
        Skeleton::kOther, 0u));
    CHECK(r == Reason::kNotRigid);
    CHECK(!Proven(GoodParams(), GoodBlend(), GoodDepth(), r, kVsName, kPsName,
        Skeleton::kOther, 1u));
    CHECK(r == Reason::kNotRigid);
}

// A rigid draw without skin influences satisfies the geometry proof.
TEST(LevelPda, InfluencesZeroPasses) {
    Reason r = Reason::kOk;
    CHECK(Proven(GoodParams(), GoodBlend(), GoodDepth(), r, kVsName, kPsName,
        Skeleton::kRigidSingle, 0u));
    CHECK(r == Reason::kOk);
}

// One or four skin influences report kInfluences even for a rigid visual.
TEST(LevelPda, InfluencesNonzeroFails) {
    Reason r = Reason::kOk;
    CHECK(!Proven(GoodParams(), GoodBlend(), GoodDepth(), r, kVsName, kPsName,
        Skeleton::kRigidSingle, 1u));
    CHECK(r == Reason::kInfluences);
    CHECK(!Proven(GoodParams(), GoodBlend(), GoodDepth(), r, kVsName, kPsName,
        Skeleton::kRigidSingle, 4u));
    CHECK(r == Reason::kInfluences);
}

// A pass without hull or domain stages satisfies the stock-pair proof.
TEST(LevelPda, HullDomainAbsentPasses) {
    Reason r = Reason::kOk;
    CHECK(Proven(GoodParams(), GoodBlend(), GoodDepth(), r, kVsName, kPsName,
        Skeleton::kRigidSingle, 0u, false));
    CHECK(r == Reason::kOk);
}

// A tessellated pass reports kHullDomain even with the stock shader names.
TEST(LevelPda, HullDomainPresentFails) {
    Reason r = Reason::kOk;
    CHECK(!Proven(GoodParams(), GoodBlend(), GoodDepth(), r, kVsName, kPsName,
        Skeleton::kRigidSingle, 0u, true));
    CHECK(r == Reason::kHullDomain);
}

// Finite PDA parameters satisfy the parameter proof.
TEST(LevelPda, FiniteParamsPass) {
    Reason r = Reason::kOk;
    Params p = GoodParams();
    p.pdaX = -3.f;
    p.pdaY = 1e10f;
    p.dropsY = -1.f;
    CHECK(Proven(p, GoodBlend(), GoodDepth(), r));
    CHECK(r == Reason::kOk);
}

// Nonfinite material parameters report kParamsNotFinite before branch evaluation.
TEST(LevelPda, NonFiniteParamsFail) {
    Reason r = Reason::kOk;
    Params p = GoodParams();
    p.vision = kNaN;
    CHECK(!Proven(p, GoodBlend(), GoodDepth(), r));
    CHECK(r == Reason::kParamsNotFinite);
    p = GoodParams();
    p.pdaX = kNaN;
    CHECK(!Proven(p, GoodBlend(), GoodDepth(), r));
    CHECK(r == Reason::kParamsNotFinite);
    p = GoodParams();
    p.dropsY = kInf;
    CHECK(!Proven(p, GoodBlend(), GoodDepth(), r));
    CHECK(r == Reason::kParamsNotFinite);
    p = GoodParams();
    p.pdaZ = kInf;
    CHECK(!Proven(p, GoodBlend(), GoodDepth(), r));
    CHECK(r == Reason::kParamsNotFinite);
}

// A zero vision mode leaves the stock visibility path eligible.
TEST(LevelPda, VisionZeroPasses) {
    Reason r = Reason::kOk;
    Params p = GoodParams();
    p.vision = -0.0f;
    CHECK(Proven(p, GoodBlend(), GoodDepth(), r));
    CHECK(r == Reason::kOk);
}

// Active vision values report kVisionActive instead of using the stock path.
TEST(LevelPda, VisionActiveFails) {
    Reason r = Reason::kOk;
    Params p = GoodParams();
    p.vision = 1.0f;
    CHECK(!Proven(p, GoodBlend(), GoodDepth(), r));
    CHECK(r == Reason::kVisionActive);
    p.vision = 1e-7f;
    CHECK(!Proven(p, GoodBlend(), GoodDepth(), r));
    CHECK(r == Reason::kVisionActive);
}

// Inactive loading-branch inputs leave both tested parameter sets eligible.
TEST(LevelPda, LoadingBranchOffPasses) {
    Reason r = Reason::kOk;
    Params p = GoodParams();
    p.pdaZ = 1.f;
    p.pdaX = 0.07f;
    CHECK(Proven(p, GoodBlend(), GoodDepth(), r));
    CHECK(r == Reason::kOk);
    p.pdaZ = -1.f;
    p.pdaX = 1.f;
    CHECK(Proven(p, GoodBlend(), GoodDepth(), r));
    CHECK(r == Reason::kOk);
}

// Inputs that select the loading branch report kLoadingBranch.
TEST(LevelPda, LoadingBranchOnFails) {
    Reason r = Reason::kOk;
    Params p = GoodParams();
    p.pdaZ = 0.5f;
    p.pdaX = kLoadingThreshold;
    CHECK(!Proven(p, GoodBlend(), GoodDepth(), r));
    CHECK(r == Reason::kLoadingBranch);
    p.pdaZ = 1.f;
    p.pdaX = 1.f;
    CHECK(!Proven(p, GoodBlend(), GoodDepth(), r));
    CHECK(r == Reason::kLoadingBranch);
}

// Disabled drop effects leave the stock path eligible.
TEST(LevelPda, DropsOffPasses) {
    Reason r = Reason::kOk;
    Params p = GoodParams();
    p.dropsY = -2.f;
    CHECK(Proven(p, GoodBlend(), GoodDepth(), r));
    CHECK(r == Reason::kOk);
}

// Active drop effects report kDropsActive.
TEST(LevelPda, DropsOnFails) {
    Reason r = Reason::kOk;
    Params p = GoodParams();
    p.dropsY = 0.5f;
    CHECK(!Proven(p, GoodBlend(), GoodDepth(), r));
    CHECK(r == Reason::kDropsActive);
}

// With alpha-to-coverage disabled, the stock blend state qualifies.
TEST(LevelPda, CoverageOffPasses) {
    Reason r = Reason::kOk;
    CHECK(Proven(GoodParams(), GoodBlend(), GoodDepth(), r));
    CHECK(r == Reason::kOk);
}

// Enabling alpha-to-coverage reports kCoverage.
TEST(LevelPda, CoverageOnFails) {
    Reason r = Reason::kOk;
    BlendProof b = GoodBlend();
    b.alphaToCoverage = true;
    CHECK(!Proven(GoodParams(), b, GoodDepth(), r));
    CHECK(r == Reason::kCoverage);
}

// The stock RGB blend equation qualifies together with the other state proofs.
TEST(LevelPda, RgbBlendExactPasses) {
    Reason r = Reason::kOk;
    CHECK(Proven(GoodParams(), GoodBlend(), GoodDepth(), r));
    CHECK(r == Reason::kOk);
}

// Changing the RGB factors or operation reports kRgbBlend.
TEST(LevelPda, RgbBlendWrongFails) {
    Reason r = Reason::kOk;
    BlendProof b = GoodBlend();
    b.blendEnable = false;
    CHECK(!Proven(GoodParams(), b, GoodDepth(), r));
    CHECK(r == Reason::kRgbBlend);
    b = GoodBlend();
    b.src = BlendArg::kOne;
    CHECK(!Proven(GoodParams(), b, GoodDepth(), r));
    CHECK(r == Reason::kRgbBlend);
    b = GoodBlend();
    b.dst = BlendArg::kOne;
    CHECK(!Proven(GoodParams(), b, GoodDepth(), r));
    CHECK(r == Reason::kRgbBlend);
    b = GoodBlend();
    b.op = BlendOp::kOther;
    CHECK(!Proven(GoodParams(), b, GoodDepth(), r));
    CHECK(r == Reason::kRgbBlend);
}

// The stock alpha blend factors preserve destination alpha and qualify.
TEST(LevelPda, AlphaFactorsPass) {
    Reason r = Reason::kOk;
    CHECK(Proven(GoodParams(), GoodBlend(), GoodDepth(), r));
    CHECK(r == Reason::kOk);
}

// With alpha writes masked, the tested alpha factors do not prevent qualification.
TEST(LevelPda, AlphaMaskedPasses) {
    Reason r = Reason::kOk;
    BlendProof b = GoodBlend();
    b.writeMask = kWriteRgb;
    b.srcAlpha = BlendArg::kOne;
    b.dstAlpha = BlendArg::kZero;
    b.opAlpha = BlendOp::kOther;
    CHECK(Proven(GoodParams(), b, GoodDepth(), r));
    CHECK(r == Reason::kOk);
}

// An alpha-writing blend that cannot preserve destination alpha reports kAlphaPreserve.
TEST(LevelPda, AlphaWrongFails) {
    Reason r = Reason::kOk;
    BlendProof b = GoodBlend();
    b.srcAlpha = BlendArg::kOne;
    CHECK(!Proven(GoodParams(), b, GoodDepth(), r));
    CHECK(r == Reason::kAlphaPreserve);
    b = GoodBlend();
    b.dstAlpha = BlendArg::kZero;
    CHECK(!Proven(GoodParams(), b, GoodDepth(), r));
    CHECK(r == Reason::kAlphaPreserve);
    b = GoodBlend();
    b.opAlpha = BlendOp::kOther;
    CHECK(!Proven(GoodParams(), b, GoodDepth(), r));
    CHECK(r == Reason::kAlphaPreserve);
}

// The stock depth state qualifies while depth writes are disabled.
TEST(LevelPda, DepthNoWritePasses) {
    Reason r = Reason::kOk;
    CHECK(Proven(GoodParams(), GoodBlend(), GoodDepth(), r));
    CHECK(r == Reason::kOk);
}

// Enabling depth writes reports kDepthWrite.
TEST(LevelPda, DepthWriteFails) {
    Reason r = Reason::kOk;
    DepthProof d = GoodDepth();
    d.writeZero = false;
    CHECK(!Proven(GoodParams(), GoodBlend(), d, r));
    CHECK(r == Reason::kDepthWrite);
}

// A stencil state that leaves stencil values unchanged qualifies.
TEST(LevelPda, StencilCleanPasses) {
    Reason r = Reason::kOk;
    CHECK(Proven(GoodParams(), GoodBlend(), GoodDepth(), r));
    CHECK(r == Reason::kOk);
}

// A stencil operation that can change the stored value reports kStencilMutates.
TEST(LevelPda, StencilMutatingFails) {
    Reason r = Reason::kOk;
    DepthProof d = GoodDepth();
    d.stencilMutates = true;
    CHECK(!Proven(GoodParams(), GoodBlend(), d, r));
    CHECK(r == Reason::kStencilMutates);
}

// Check that diagnostic text is available for every result of the visibility proof.
TEST(LevelPda, ReasonNamesCoverAll) {
    CHECK(std::string_view(reasonName(Reason::kOk)) == "ok");
    CHECK(std::string_view(reasonName(Reason::kNotRigid)) == "not_rigid");
    CHECK(std::string_view(reasonName(Reason::kVisionActive)) == "vision_active");
    CHECK(std::string_view(reasonName(Reason::kLoadingBranch)) == "loading_branch");
    CHECK(std::string_view(reasonName(Reason::kStencilMutates)) == "stencil_mutates");
    CHECK(std::string_view(reasonName(static_cast<Reason>(999u))) == "unknown");
}
