// Needs R5 Vulkan headers or sources (side.h); empty on a tree without them. Gate by claude-sonnet-5-6.
#include "side.h"
#if R5T_VULKAN
// Armed cordon (-level_model_inputs): the startup option, rigid/skin/hands alignment, hemi-face
// checks, direct values, HUD quality selection, per-view plans, diagnostics rows and source
// contracts. Portable CPU tests over real vk_startup::Select; engine-bound producers are pinned
// on their source text (/W4 /WX MSVC clean).

#include "mini_test.h"
#include "test_env.h"

#include "../ogsr_engine/Include/cordon_model_align.h"
#include "../ogsr_engine/Include/level_lighting.h"
#include "../ogsr_engine/Include/level_model_material.h"
#include "../ogsr_engine/Include/level_model_surface.h"
#include "../ogsr_engine/Include/vk_rigid.h"
#include "../ogsr_engine/Include/vk_skin.h"
#include "../ogsr_engine/Include/vk_startup_options.h"

#include <fstream>
#include <initializer_list>
#include <limits>
#include <sstream>
#include <string>
#include <vector>

namespace
{

vk_startup::Options selectArgs(std::initializer_list<const wchar_t*> args)
{
    return vk_startup::Select(args.begin(), static_cast<int>(args.size()));
}

template <size_t N>
vk_startup::Options selectArgs(const wchar_t* const (&args)[N])
{
    return vk_startup::Select(args, static_cast<int>(N));
}

const wchar_t* kVkArmed[] = {
    L"-renderer_r5_vk", L"-start", L"server(escape)",
    L"-vk_live", L"-vk_world", L"-vk_textures", L"-vk_surface", L"-vk_foliage",
    L"-vk_atmosphere", L"-vk_rigid", L"-vk_skin", L"-level_hands",
    L"-level_light_inputs", L"-level_static_inputs",
    L"-immersion_reference", L"-immersion_sim", L"-immersion_replay"
};

const wchar_t* kR4Armed[] = {
    L"-r4", L"-start", L"server(escape)",
    L"-r4_live_world", L"-r4_surface", L"-r4_foliage", L"-r4_atmosphere",
    L"-r4_rigid", L"-r4_rigid_control", L"-r4_skin", L"-level_hands",
    L"-level_light_inputs", L"-level_static_inputs",
    L"-immersion_reference", L"-immersion_sim", L"-immersion_replay"
};

template <size_t N>
vk_startup::Options withExtra(const wchar_t* const (&base)[N],
                              std::initializer_list<const wchar_t*> extra)
{
    std::vector<const wchar_t*> args(base, base + N);
    args.insert(args.end(), extra.begin(), extra.end());
    return vk_startup::Select(args.data(), static_cast<int>(args.size()));
}

struct TestRigidCandidate
{
    cordon_model_align::RigidKey key{};
    uint32_t tag = 0;
};

struct TestSkinCandidate
{
    cordon_model_align::SkinKey key{};
    uint32_t tag = 0;
};

level_rigid::Draw makeRigidDraw(uint32_t obj, uint32_t life, uint64_t model,
                                uint32_t child, uint32_t bone, uint64_t mesh)
{
    level_rigid::Draw d{};
    d.object = obj;
    d.lifetime = life;
    d.model = model;
    d.child = child;
    d.bone = bone;
    d.mesh = mesh;
    return d;
}

level_skin::Draw makeSkinDraw(uint32_t obj, uint32_t life, uint64_t model,
                              uint32_t child, uint64_t mesh)
{
    level_skin::Draw d{};
    d.object = obj;
    d.lifetime = life;
    d.model = model;
    d.child = child;
    d.mesh = mesh;
    return d;
}

} // namespace

// The armed route leaves modelInputs off by default while staticInputs stays on.
TEST(CordonArmedOptions, OffByDefault)
{
    const auto o = selectArgs(kVkArmed);
    CHECK(o.error == nullptr);
    CHECK(!o.modelInputs);
    CHECK(o.staticInputs);
}

// The model switch is accepted on the Vulkan hands route.
TEST(CordonArmedOptions, AcceptedOnVulkanHandsRoute)
{
    const auto o = withExtra(kVkArmed, {L"-level_model_inputs"});
    CHECK(o.error == nullptr);
    CHECK(o.modelInputs);
    CHECK(o.staticInputs);
}

// The model switch is accepted on the matched R4 route.
TEST(CordonArmedOptions, AcceptedOnMatchedR4Route)
{
    const auto o = withExtra(kR4Armed, {L"-level_model_inputs"});
    CHECK(o.error == nullptr);
    CHECK(o.modelInputs);
}

// Model inputs without static inputs fail naming "static".
TEST(CordonArmedOptions, RequiresStaticInputs)
{
    const wchar_t* base[] = {
        L"-renderer_r5_vk", L"-start", L"server(escape)",
        L"-vk_live", L"-vk_world", L"-vk_textures", L"-vk_surface", L"-vk_foliage",
        L"-vk_atmosphere", L"-vk_rigid", L"-vk_skin", L"-level_hands",
        L"-level_light_inputs",
        L"-immersion_reference", L"-immersion_sim", L"-immersion_replay",
        L"-level_model_inputs"
    };
    const auto o = selectArgs(base);
    CHECK(o.error != nullptr);
    CHECK(std::string(o.error).find("static") != std::string::npos);
    CHECK(!o.modelInputs);
}

// The flat UI switch is rejected on the armed route.
TEST(CordonArmedOptions, RejectsFlatUi)
{
    const wchar_t* base[] = {
        L"-renderer_r5_vk", L"-start", L"server(escape)",
        L"-vk_live", L"-vk_world", L"-vk_textures", L"-vk_surface", L"-vk_foliage",
        L"-vk_atmosphere", L"-vk_rigid", L"-vk_skin", L"-level_hands",
        L"-level_light_inputs", L"-level_static_inputs", L"-level_model_inputs",
        L"-level_ui",
        L"-immersion_reference", L"-immersion_sim", L"-immersion_replay"
    };
    const auto o = selectArgs(base);
    CHECK(o.error != nullptr);
    CHECK(!o.modelInputs);
}

// A duplicated model switch fails naming "duplicate".
TEST(CordonArmedOptions, RejectsDuplicate)
{
    const auto o = withExtra(kVkArmed, {L"-level_model_inputs", L"-level_model_inputs"});
    CHECK(o.error != nullptr);
    CHECK(std::string(o.error).find("duplicate") != std::string::npos);
}

// Unordered rigid candidates sort back to canonical draw order, tags following their draws.
TEST(CordonArmedAlign, RigidSortsToCanonicalDrawOrder)
{
    const std::vector<level_rigid::Draw> draws = {
        makeRigidDraw(10, 1, 0x100, 0, 2, 0xA1),
        makeRigidDraw(10, 1, 0x100, 1, 3, 0xA2),
        makeRigidDraw(20, 2, 0x200, 0, 0, 0xB1),
    };
    std::vector<TestRigidCandidate> candidates = {
        {cordon_model_align::rigidKeyOf(draws[2]), 2u},
        {cordon_model_align::rigidKeyOf(draws[1]), 1u},
        {cordon_model_align::rigidKeyOf(draws[0]), 0u},
    };
    const char* err = cordon_model_align::alignRigid(draws, candidates);
    CHECK(err == nullptr);
    CHECK_EQ(candidates[0].tag, 0u);
    CHECK_EQ(candidates[1].tag, 1u);
    CHECK_EQ(candidates[2].tag, 2u);
}

// Duplicate keys, unconsumed extras and mesh-hash mismatches each fail with their own token.
TEST(CordonArmedAlign, RigidRejectsDuplicateUnconsumedAndMismatch)
{
    const std::vector<level_rigid::Draw> draws = {
        makeRigidDraw(10, 1, 0x100, 0, 2, 0xA1),
        makeRigidDraw(10, 1, 0x100, 1, 3, 0xA2),
    };
    // Duplicate identity
    std::vector<TestRigidCandidate> dup = {
        {cordon_model_align::rigidKeyOf(draws[0]), 0u},
        {cordon_model_align::rigidKeyOf(draws[0]), 1u},
    };
    CHECK(std::string(cordon_model_align::alignRigid(draws, dup)) == "model_duplicate_rigid_key");

    // Unconsumed extra candidate
    std::vector<TestRigidCandidate> extra = {
        {cordon_model_align::rigidKeyOf(draws[0]), 0u},
        {cordon_model_align::rigidKeyOf(draws[1]), 1u},
        {cordon_model_align::rigidKeyOf(makeRigidDraw(30, 1, 0x300, 0, 0, 0xC1)), 2u},
    };
    CHECK(std::string(cordon_model_align::alignRigid(draws, extra)) == "model_rigid_count_mismatch");

    // Key mismatch (wrong mesh hash)
    std::vector<TestRigidCandidate> mismatch = {
        {cordon_model_align::rigidKeyOf(draws[0]), 0u},
        {cordon_model_align::rigidKeyOf(makeRigidDraw(10, 1, 0x100, 1, 3, 0xFFFF)), 1u},
    };
    CHECK(std::string(cordon_model_align::alignRigid(draws, mismatch)) == "model_rigid_key_mismatch");
}

// Unordered skin candidates sort to draw order; a duplicated key fails closed.
TEST(CordonArmedAlign, SkinSortsAndRejectsMismatch)
{
    const std::vector<level_skin::Draw> draws = {
        makeSkinDraw(5, 1, 0x10, 0, 0x111),
        makeSkinDraw(9, 2, 0x20, 0, 0x222),
    };
    std::vector<TestSkinCandidate> candidates = {
        {cordon_model_align::skinKeyOf(draws[1]), 1u},
        {cordon_model_align::skinKeyOf(draws[0]), 0u},
    };
    CHECK(cordon_model_align::alignSkin(draws, candidates) == nullptr);
    CHECK_EQ(candidates[0].tag, 0u);
    CHECK_EQ(candidates[1].tag, 1u);

    std::vector<TestSkinCandidate> dup = {
        {cordon_model_align::skinKeyOf(draws[0]), 0u},
        {cordon_model_align::skinKeyOf(draws[0]), 1u},
    };
    CHECK(std::string(cordon_model_align::alignSkin(draws, dup)) == "model_duplicate_skin_key");
}

// Hands keep raw traversal order (slot 2 before slot 1); a sorted order fails closed.
TEST(CordonArmedAlign, HandsPreservesRawOrder)
{
    // Hands preserve raw traversal order (slot 2 before slot 1).
    const std::vector<level_skin::Draw> draws = {
        makeSkinDraw(2, 10, 0x55, 0, 0xAA),
        makeSkinDraw(1, 11, 0x66, 0, 0xBB),
    };
    const std::vector<TestSkinCandidate> rawOrder = {
        {cordon_model_align::skinKeyOf(draws[0]), 0u},
        {cordon_model_align::skinKeyOf(draws[1]), 1u},
    };
    CHECK(cordon_model_align::alignHands(draws, rawOrder) == nullptr);

    // Sorted (wrong) order must fail closed.
    const std::vector<TestSkinCandidate> sortedOrder = {
        {cordon_model_align::skinKeyOf(draws[1]), 1u},
        {cordon_model_align::skinKeyOf(draws[0]), 0u},
    };
    CHECK(std::string(cordon_model_align::alignHands(draws, sortedOrder)) == "model_hands_key_mismatch");
}

// An empty stream and a lit stream pass with the active face count; all-black and NaN streams fail.
TEST(CordonArmedHemi, RejectsAllBlackNonEmptyStreamAndAcceptsEmptyOrLit)
{
    uint32_t active = 99u;
    std::vector<level_model_surface::Binding> empty;
    CHECK(cordon_model_align::checkActiveHemiFaces(empty, active));
    CHECK_EQ(active, 0u);

    level_model_surface::Binding black{};
    std::vector<level_model_surface::Binding> blackStream = {black};
    CHECK(!cordon_model_align::checkActiveHemiFaces(blackStream, active));
    CHECK_EQ(active, 0u);

    level_model_surface::Binding lit{};
    lit.positive[1] = 0.25f;
    lit.negative[0] = 0.10f;
    std::vector<level_model_surface::Binding> litStream = {black, lit};
    CHECK(cordon_model_align::checkActiveHemiFaces(litStream, active));
    CHECK_EQ(active, 2u);

    level_model_surface::Binding bad = lit;
    bad.positive[0] = std::numeric_limits<float>::quiet_NaN();
    std::vector<level_model_surface::Binding> nanStream = {bad};
    CHECK(!cordon_model_align::checkActiveHemiFaces(nanStream, active));
}

// fillDirectValues activates the direct record with an unscaled sun (w zero) that validates.
TEST(CordonArmedDirect, FillDirectSetsActiveAndUnscaledSun)
{
    level_lighting::Direct d{};
    cordon_model_align::fillDirectValues(0.5f, 0.25f, 0.8f, 0.4f, 1.2f, 1.1f, 0.9f, d);
    CHECK(d.active);
    CHECK(d.sun[3] == 0.0f);
    CHECK(level_lighting::validateDirect(d));
}

// The HUD flag forces HQ at any distance; without it far is LQ and NaN distance fails closed.
TEST(CordonArmedQuality, HudFlagArgumentSelectsHighQualityAtAnyDistance)
{
    level_model_material::Quality q = level_model_material::Quality::LQ;
    // Far distance, but root->renderable_HUD() == true -> HQ
    CHECK(level_model_material::selectQualityChecked(1000000.0f, 1.0f, 50.0f, true, q));
    CHECK(q == level_model_material::Quality::HQ);

    // Far distance, root->renderable_HUD() == false -> LQ
    CHECK(level_model_material::selectQualityChecked(1000000.0f, 1.0f, 50.0f, false, q));
    CHECK(q == level_model_material::Quality::LQ);

    // Non-finite distance fails closed
    CHECK(!level_model_material::selectQualityChecked(
        std::numeric_limits<float>::quiet_NaN(), 1.0f, 50.0f, false, q));
}

// HUD insertion records: one record per key with a raised flag.
TEST(CordonArmedHudInsert, ExactlyOneRecordWithTheSameKeyAndARaisedFlag)
{
    int a = 0, b = 0;
    const std::vector<cordon_model_align::HudInsert> inserts = {
        {&a, 12.5f, true},
        {&b, 3.0f, true},
    };
    bool hud = false;
    CHECK(cordon_model_align::resolveHudInsert(inserts, false, &a, 12.5f, hud) == nullptr);
    CHECK(hud);
    CHECK(cordon_model_align::resolveHudInsert(inserts, false, &b, 3.0f, hud) == nullptr);

    // Unknown visual (never inserted under a HUD root): missing, flag stays false.
    int other = 0;
    CHECK(std::string(cordon_model_align::resolveHudInsert(inserts, false, &other, 1.0f, hud)) ==
          "model_hands_insert_missing");
    CHECK(!hud);
    // Key bits must match the mapHUD key exactly.
    CHECK(std::string(cordon_model_align::resolveHudInsert(inserts, false, &a, 12.5001f, hud)) ==
          "model_hands_insert_key");
    // Overflowed bookkeeping never guesses.
    CHECK(std::string(cordon_model_align::resolveHudInsert(inserts, true, &a, 12.5f, hud)) ==
          "model_hands_insert_overflow");
}

// Duplicate inserts and lowered flags fail closed with the flag cleared.
TEST(CordonArmedHudInsert, DuplicateOrLoweredFlagFailsClosed)
{
    int a = 0;
    bool hud = true;
    const std::vector<cordon_model_align::HudInsert> dup = {{&a, 1.0f, true}, {&a, 1.0f, true}};
    CHECK(std::string(cordon_model_align::resolveHudInsert(dup, false, &a, 1.0f, hud)) ==
          "model_hands_insert_duplicate");
    CHECK(!hud);
    const std::vector<cordon_model_align::HudInsert> lowered = {{&a, 1.0f, false}};
    CHECK(std::string(cordon_model_align::resolveHudInsert(lowered, false, &a, 1.0f, hud)) ==
          "model_hands_insert_not_hud");
    CHECK(!hud);
}

// The captured insertion-time flag keeps far HUD hands HQ after the root flag clears; bad distances still fail.
TEST(CordonArmedHudInsert, CapturedFlagKeepsFarHandsHighQualityAfterTheFlagIsCleared)
{
    // The root flag is already false when the hand list is traversed. A far HUD
    // item must still be HQ (rimp_select_sh_dynamic received hud == true at
    // insertion), which only the captured flag can reproduce.
    level_model_material::Quality q = level_model_material::Quality::LQ;
    CHECK(level_model_material::selectQualityChecked(1000000.0f, 1.0f, 50.0f, true, q));
    CHECK(q == level_model_material::Quality::HQ);
    CHECK(level_model_material::selectQualityChecked(1000000.0f, 1.0f, 50.0f, false, q));
    CHECK(q == level_model_material::Quality::LQ);
    // A bad distance is never excused by the HUD flag.
    CHECK(!level_model_material::selectQualityChecked(std::numeric_limits<float>::infinity(), 1.0f, 50.0f, true, q));
}

// Boot views prepare nothing; precache validates without rehash/log and sampled non-boot views validate, rehash and log.
TEST(CordonArmedPlan, BootViewPreparesNothingEveryOtherViewPreparesWeatherAndDirect)
{
    using cordon_model_align::planView;
    const auto boot = planView(true, false);
    CHECK(!boot.material && !boot.weather && !boot.direct && !boot.rehash && !boot.log);
    const auto bootSampled = planView(true, true);
    CHECK(!bootSampled.material && !bootSampled.weather && !bootSampled.direct && !bootSampled.log);

    // Precache / unsampled non-boot view: everything validated, nothing rehashed or logged.
    const auto precache = planView(false, false);
    CHECK(precache.material && precache.weather && precache.direct);
    CHECK(!precache.rehash && !precache.log);

    // Sampled non-boot view: validated, rehashed and logged.
    const auto sampled = planView(false, true);
    CHECK(sampled.material && sampled.weather && sampled.direct && sampled.rehash && sampled.log);
}

// The shared validator accepts an all-zero inactive record, but the caller requires explicit activity: zero sun w and finite response.
TEST(CordonArmedPlan, DirectMustBeExplicitlyActive)
{
    level_lighting::Direct inactive{};
    // The shared validator accepts an all-zero inactive object; the caller must not.
    CHECK(level_lighting::validateDirect(inactive));
    CHECK(!cordon_model_align::directExplicitlyActive(inactive));

    level_lighting::Direct d{};
    cordon_model_align::fillDirectValues(0.5f, 0.25f, 0.8f, 0.4f, 1.2f, 1.1f, 0.9f, d);
    CHECK(cordon_model_align::directExplicitlyActive(d));

    level_lighting::Direct adapted = d;
    adapted.sun[3] = 0.5f; // the sun word is the unscaled colour, w is exactly zero
    CHECK(!cordon_model_align::directExplicitlyActive(adapted));
    level_lighting::Direct nan = d;
    nan.response[1] = std::numeric_limits<float>::quiet_NaN();
    CHECK(!cordon_model_align::directExplicitlyActive(nan));
}

// A committed view matches only its own device frame and non-zero generation.
TEST(CordonArmedPlan, CommittedViewIsOnlyConsumedForItsOwnFrameAndGeneration)
{
    using cordon_model_align::committedMatches;
    CHECK(committedMatches(true, 40u, 3u, 40u, 3u));
    CHECK(!committedMatches(false, 40u, 3u, 40u, 3u));
    CHECK(!committedMatches(true, 40u, 3u, 41u, 3u));
    CHECK(!committedMatches(true, 40u, 3u, 40u, 4u));
    CHECK(!committedMatches(true, 40u, 0u, 40u, 0u)); // generation zero is never a view
}

// Per-stream tokens name the black stream (rigid/skin/hands); one lit face passes, a negative value names the invalid stream.
TEST(CordonArmedHemi, PerStreamTokensDistinguishBlackFromInvalid)
{
    using cordon_model_align::StreamKind;
    uint32_t faces = 7u;
    std::vector<level_model_surface::Binding> none;
    CHECK(cordon_model_align::checkStreamHemi(StreamKind::Rigid, none, faces) == nullptr);
    CHECK_EQ(faces, 0u);

    std::vector<level_model_surface::Binding> black(2);
    CHECK(std::string(cordon_model_align::checkStreamHemi(StreamKind::Rigid, black, faces)) == "model_hemi_black_rigid");
    CHECK(std::string(cordon_model_align::checkStreamHemi(StreamKind::Skin, black, faces)) == "model_hemi_black_skin");
    CHECK(std::string(cordon_model_align::checkStreamHemi(StreamKind::Hands, black, faces)) == "model_hemi_black_hands");

    black[1].negative[2] = 0.05f;
    CHECK(cordon_model_align::checkStreamHemi(StreamKind::Skin, black, faces) == nullptr);
    CHECK_EQ(faces, 1u);

    black[0].positive[0] = -0.1f;
    CHECK(std::string(cordon_model_align::checkStreamHemi(StreamKind::Hands, black, faces)) == "model_hemi_invalid_hands");
}

// Tokens are lowercased, separator-masked and length-capped; null becomes unknown.
TEST(CordonArmedDiagnostics, TokenIsBoundedAndPathless)
{
    using cordon_model_align::sanitizeToken;
    CHECK(sanitizeToken(nullptr) == "unknown");
    CHECK(sanitizeToken("") == "unknown");
    CHECK(sanitizeToken("model_stage_name stage=3") == "model_stage_name_stage_3");
    // A path or a file name cannot survive: separators, drive colon and dots are masked.
    const std::string masked = sanitizeToken("D:\\Build\\GA\\gamedata\\textures\\wpn\\wpn_hand.dds");
    CHECK(masked.find('\\') == std::string::npos);
    CHECK(masked.find(':') == std::string::npos);
    CHECK(masked.find('.') == std::string::npos);
    CHECK(sanitizeToken("UPPER_Case") == "upper_case");
    const std::string longToken(300, 'a');
    CHECK_EQ(sanitizeToken(longToken.c_str()).size(), cordon_model_align::kMaxTokenChars);
}

// LEVELMODELFAIL rows carry stream, dev, presence, ordinal, token, shader and mode; unknowns and out-of-range modes print '-'.
TEST(CordonArmedDiagnostics, FailureRowNamesStreamDevOrdinalErrorShaderAndMode)
{
    using cordon_model_align::StreamKind;
    using cordon_model_align::formatFailure;
    CHECK(formatFailure(StreamKind::Hands, 412u, true, 1u, "model_image_missing", 77u, 9u) ==
          "LEVELMODELFAIL hands 412 1 model_image_missing 77 9");
    // Unknown ordinal, replaced-name shader (id 0) and unresolved mode print '-'.
    CHECK(formatFailure(StreamKind::Rigid, 5u, false, 0u, "model_rigid_count_mismatch", 0u, 0u) ==
          "LEVELMODELFAIL rigid 5 - model_rigid_count_mismatch - -");
    CHECK(formatFailure(StreamKind::Weather, 6u, false, 0u, "weather_prepare_failed", 0u, 0u) ==
          "LEVELMODELFAIL weather 6 - weather_prepare_failed - -");
    // A mode word outside the real 1..9 range is never printed as a mode.
    CHECK(formatFailure(StreamKind::Skin, 1u, true, 0u, "x", 3u, 42u) == "LEVELMODELFAIL skin 1 0 x 3 -");
}

// ---------------------------------------------------------------------------
// Source-contract tests. The engine-bound producers cannot be compiled into the
// CPU unit build, so the rules this branch repaired are pinned on their source
// text (comments stripped), read from the tree under --root.
namespace
{

std::string readSource(const std::string& relative)
{
    std::ifstream in(g_repoRoot + "/" + relative, std::ios::binary);
    std::ostringstream text;
    text << in.rdbuf();
    std::string out;
    for (const char c : text.str())
        if (c != '\r')
            out.push_back(c);
    return out;
}

std::string stripLineComments(const std::string& text)
{
    std::string out;
    size_t pos = 0;
    while (pos < text.size())
    {
        size_t end = text.find('\n', pos);
        if (end == std::string::npos)
            end = text.size();
        std::string line = text.substr(pos, end - pos);
        const size_t slashes = line.find("//");
        if (slashes != std::string::npos)
            line.erase(slashes);
        out += line;
        out.push_back('\n');
        pos = end + 1;
    }
    return out;
}

// From `signature` to the matching closing brace of its body. Empty if absent.
std::string functionBody(const std::string& code, const std::string& signature)
{
    const size_t at = code.find(signature);
    if (at == std::string::npos)
        return std::string();
    const size_t open = code.find('{', at);
    if (open == std::string::npos)
        return std::string();
    int depth = 0;
    for (size_t i = open; i < code.size(); ++i)
    {
        if (code[i] == '{')
            ++depth;
        else if (code[i] == '}' && --depth == 0)
            return code.substr(open, i - open + 1);
    }
    return std::string();
}

size_t countOf(const std::string& text, const std::string& what)
{
    size_t n = 0;
    for (size_t at = text.find(what); at != std::string::npos; at = text.find(what, at + what.size()))
        ++n;
    return n;
}

const char* const kHands = "ogsr_engine/Layers/xrRenderPC_R4/cordon_hands.h";
const char* const kModel = "ogsr_engine/Layers/xrRenderPC_R4/cordon_model.h";
const char* const kRigid = "ogsr_engine/Layers/xrRenderPC_R4/cordon_rigid.h";
const char* const kSkin = "ogsr_engine/Layers/xrRenderPC_R4/cordon_skin.h";
const char* const kBuild = "ogsr_engine/Layers/xrRender/r__dsgraph_build.cpp";
const char* const kRender = "ogsr_engine/Layers/xrRender/r__dsgraph_render.cpp";
const char* const kModelMat = "ogsr_engine/Layers/xrRenderPC_R4/vk_model_material.h";
const char* const kLightTrackH = "ogsr_engine/Layers/xrRender/LightTrack.h";
const char* const kLightTrackCpp = "ogsr_engine/Layers/xrRender/LightTrack.cpp";

} // namespace

// cordon_hands acceptItem: N6 parameters first, armed extras trailing; handSlot before the malformed check before observeHands; root used once behind the armed filter; silent exit for slot 0/lifetime 0.
TEST(CordonArmedSource, HandsAcceptorIsTheRegisteredHandFilterFirstAndNeverReadsTheRootFlag)
{
    const std::string code = stripLineComments(readSource(kHands));
    CHECK(!code.empty());
    // The rejected admission rule is gone for good.
    CHECK(code.find("hands_not_hud_root") == std::string::npos);

    const size_t sigAt = code.find("inline bool acceptItem(");
    CHECK(sigAt != std::string::npos);
    const size_t open = code.find('{', sigAt);
    const std::string signature = code.substr(sigAt, open - sigAt);
    // N6 parameters first and unchanged, the armed-only extras trail with defaults.
    CHECK(signature.find("float key, dxRender_Visual* visual, const Fmatrix& xform") != std::string::npos);
    CHECK(signature.find("IRenderable* root = nullptr") != std::string::npos);
    CHECK(signature.find("SPass* r4Pass = nullptr") != std::string::npos);

    const std::string body = functionBody(code, "inline bool acceptItem(");
    CHECK(!body.empty());
    CHECK(body.find("renderable_HUD") == std::string::npos);
    CHECK(body.find("IsHudVisual") == std::string::npos);
    const size_t slotAt = body.find("handSlot(");
    const size_t malformedAt = body.find("hands_identity_malformed");
    const size_t observeAt = body.find("observeHands(");
    CHECK(slotAt != std::string::npos && malformedAt != std::string::npos && observeAt != std::string::npos);
    CHECK(slotAt < malformedAt);
    CHECK(malformedAt < observeAt);
    // `root` is only used by the armed model hook, behind the registered filter.
    CHECK_EQ(countOf(body, "root"), 1u);
    const size_t armedAt = body.rfind("cordon_model::armed()", observeAt);
    CHECK(armedAt != std::string::npos);
    CHECK(observeAt - armedAt < 400u);
    // The unregistered-hand exit is silent, exactly like N6.
    const size_t silentAt = body.find("slot == 0 && lifetime == 0");
    CHECK(silentAt != std::string::npos);
    CHECK(silentAt < observeAt);
}

// The HUD flag is captured at insertion (never the shader flag): UI tiles sort before the real HUD branch, and commit() reads the captured flag, never the root.
TEST(CordonArmedSource, HudFlagIsCapturedBeforeSelectionAndKeepsUiSeparate)
{
    const std::string model = stripLineComments(readSource(kModel));
    CHECK(!model.empty());
    CHECK_EQ(countOf(model, "renderable_HUD"), 1u);
    const std::string note = functionBody(model, "inline void noteHudInsert(");
    CHECK(!note.empty());
    // A tile can use the HUD-quality shader without becoming a recorded HUD root.
    CHECK(note.find("const bool hudRoot = root ? root->renderable_HUD() : false;") != std::string::npos);
    CHECK(note.find("renderable_UI") == std::string::npos);
    const size_t rejectNonHudAt = note.find("if (!hudRoot)");
    const size_t recordAt = note.find("g.open.hudInserts.push_back(");
    CHECK(rejectNonHudAt != std::string::npos && recordAt != std::string::npos);
    CHECK(rejectNonHudAt < recordAt);
    // Never the visual's shader flag, in either adapter.
    CHECK(model.find("IsHudVisual") == std::string::npos);
    CHECK(stripLineComments(readSource(kModelMat)).find("IsHudVisual") == std::string::npos);

    const std::string build = stripLineComments(readSource(kBuild));
    const std::string insert = functionBody(build, "void R_dsgraph_structure::r_dsgraph_insert_dynamic(");
    CHECK(!insert.empty());
    const size_t uiFlagAt = insert.find("const bool is_ui = root && root->renderable_UI();");
    const size_t blockAt = insert.find("if (cordon_rigid::collecting)");
    const size_t selectAt = insert.find(
        "rimp_select_sh_dynamic(pVisual, dist_sqr, is_ui || (root ? root->renderable_HUD() : false), phase)");
    CHECK(uiFlagAt != std::string::npos && blockAt != std::string::npos && selectAt != std::string::npos);
    CHECK(uiFlagAt < blockAt && blockAt < selectAt);

    const std::string collect = functionBody(insert, "if (cordon_rigid::collecting)");
    const size_t observeAt = collect.find("cordon_rigid::observe(");
    const size_t noteAt = collect.find("cordon_model::noteHudInsert(root, pVisual, dist_sqr)");
    const char* const vkExit = "if (vk_game::live && !level_backend::collecting())";
    const size_t vkExitAt = collect.find(vkExit);
    CHECK(observeAt != std::string::npos && noteAt != std::string::npos && vkExitAt != std::string::npos);
    CHECK(observeAt < noteAt && noteAt < vkExitAt);
    CHECK(collect.find("rimp_select_sh_dynamic(") == std::string::npos);
    const std::string vkRoute = functionBody(collect, vkExit);
    CHECK(vkRoute.find("if (root && root->renderable_HUD() &&") != std::string::npos);
    const size_t handsAt = vkRoute.find("cordon_hands::insertHud(");
    const size_t returnAt = vkRoute.find("return;");
    CHECK(handsAt != std::string::npos && returnAt != std::string::npos);
    CHECK(handsAt < returnAt);

    // Upstream routes tile visuals into UI lists before the real HUD branch.
    const size_t uiAt = insert.find("if (is_ui)", selectAt);
    const size_t hudAt = insert.find("if (root && root->renderable_HUD())", selectAt);
    CHECK(uiAt != std::string::npos && hudAt != std::string::npos && uiAt < hudAt);
    const std::string uiRoute = functionBody(insert, "if (is_ui)");
    const size_t sortedAt = uiRoute.find("mapUISorted.insert_anyway(");
    const size_t opaqueAt = uiRoute.find("mapUI[");
    CHECK(sortedAt != std::string::npos && opaqueAt != std::string::npos);
    CHECK(uiRoute.find("return;", sortedAt) < opaqueAt);
    CHECK(uiRoute.find("return;", opaqueAt) != std::string::npos);

    // The quality of a hand leaf uses the captured flag, never the root at commit.
    const std::string commit = functionBody(model, "inline bool commit(");
    CHECK(commit.find("renderable_HUD") == std::string::npos);
    CHECK(commit.find("c.hudRoot") != std::string::npos);
}

// The R4 render site keeps the N6 acceptItem call and takes passes[0] only when armed; the Vulkan list passes its own root with a null pass.
TEST(CordonArmedSource, RenderSiteKeepsTheN6CallAndTakesTheHudPassOnlyWhenArmed)
{
    const std::string render = stripLineComments(readSource(kRender));
    const std::string body = functionBody(render, "void __fastcall levelHandsItemDraw(");
    CHECK(!body.empty());
    CHECK(body.find("cordon_hands::acceptItem(item.first, V, item.second.Matrix, item.second.pObject, r4Pass)") !=
          std::string::npos);
    const size_t armedAt = body.find("cordon_model::armed()");
    const size_t passAt = body.find("passes[0]");
    const size_t callAt = body.find("cordon_hands::acceptItem(");
    CHECK(armedAt != std::string::npos && passAt != std::string::npos);
    CHECK(armedAt < passAt);
    CHECK(passAt < callAt);
    // HUD element only (item.second.se), never the world pass.
    CHECK(body.find("item.second.se") != std::string::npos);
    // The Vulkan list offers the leaf with its own root and no pass.
    CHECK(stripLineComments(readSource(kHands))
              .find("acceptItem(item.first, item.second.pVisual, item.second.Matrix, item.second.pObject, nullptr)") !=
          std::string::npos);
}

// update_smooth_* live only in cordon_model: the commit aligns hands before validateAndUpdateRos, and the boot view is discarded before commit runs.
TEST(CordonArmedSource, RosIsUpdatedOnlyInsideTheModelCommit)
{
    for (const char* file : {kHands, kRigid, kSkin, kBuild, kRender})
        CHECK(stripLineComments(readSource(file)).find("update_smooth") == std::string::npos);
    const std::string model = stripLineComments(readSource(kModel));
    CHECK_EQ(countOf(model, "update_smooth"), 1u);
    CHECK(functionBody(model, "inline CROS_impl* validateAndUpdateRos(").find("update_smooth") != std::string::npos);
    // Only accepted candidates reach it: the loops run over the keyed, aligned lists.
    const std::string commit = functionBody(model, "inline bool commit(");
    const size_t alignAt = commit.find("alignHands(");
    const size_t rosAt = commit.find("validateAndUpdateRos(");
    CHECK(alignAt != std::string::npos && rosAt != std::string::npos);
    CHECK(alignAt < rosAt);
}

// Every non-boot commit prepares weather/direct with an explicit active direct and a generation check; logging needs the committed sampled flag.
TEST(CordonArmedSource, WeatherAndDirectArePreparedOnEveryNonBootViewAndRehashOnlySampled)
{
    const std::string model = stripLineComments(readSource(kModel));
    const std::string commit = functionBody(model, "inline bool commit(");
    CHECK(!commit.empty());
    CHECK(commit.find("planView(false, sampled)") != std::string::npos);
    CHECK(commit.find("if (sampled)") == std::string::npos);
    CHECK(commit.find("vk_weather_bridge::prepare(generation, plan.rehash, weather, direct, weatherErr)") !=
          std::string::npos);
    CHECK(commit.find("directExplicitlyActive(direct)") != std::string::npos);
    CHECK(commit.find("weather.generation != generation") != std::string::npos);
    // Logging is gated by the committed sampled flag only.
    const std::string log = functionBody(model, "inline void logSample(");
    CHECK(log.find("!view->sampled") != std::string::npos);
    // The boot view is discarded before commit() runs.
    const std::string rigid = stripLineComments(readSource(kRigid));
    CHECK(rigid.find("cordon_model::discardBootView()") != std::string::npos);
}

// The committed view holds no raw pointers (no SPass/IRenderable/dxRender_Visual/CSkeletonX/CROS_impl/void); every commit exit clears the open view.
TEST(CordonArmedSource, CommittedViewHoldsNoRawPointers)
{
    const std::string model = stripLineComments(readSource(kModel));
    const std::string committed = functionBody(model, "struct Committed");
    CHECK(!committed.empty());
    CHECK(committed.find('*') == std::string::npos);
    for (const char* forbidden : {"SPass", "IRenderable", "dxRender_Visual", "CSkeletonX", "CROS_impl", "void"})
        CHECK(committed.find(forbidden) == std::string::npos);
    // Every exit of commit() empties the open view.
    const std::string commit = functionBody(model, "inline bool commit(");
    CHECK(commit.find("~OpenGuard() { clearOpen(); }") != std::string::npos);
}

// Every fail path cancels the lighting bridge and requests stop; a producer failure still closes the R4-opened lighting view; disconnect precedes quit, once.
TEST(CordonArmedSource, FailedStreamClosesLightingAndStopsDisconnectBeforeQuit)
{
    const std::string rigid = stripLineComments(readSource(kRigid));
    for (const char* signature : {"inline void fail(const char* token)", "inline void failFromSkin()",
                                  "inline void failFromHands()", "inline void failFromModel()"})
    {
        const std::string body = functionBody(rigid, signature);
        CHECK(!body.empty());
        CHECK(body.find("vk_lighting_bridge::cancel()") != std::string::npos);
        CHECK(body.find("cordon_model::requestStop()") != std::string::npos);
    }
    // A frame whose producer failed earlier still closes the lighting view the
    // matched R4 render site opened afterwards (no duplicate_light_view cascade).
    const std::string commit = functionBody(rigid, "inline Commit commit()");
    const size_t emptyAt = commit.find("if (!g.frameOpen)");
    CHECK(emptyAt != std::string::npos);
    const size_t cancelAt = commit.find("vk_lighting_bridge::cancel()", emptyAt);
    const size_t noneAt = commit.find("return Commit::None", emptyAt);
    CHECK(cancelAt != std::string::npos && noneAt != std::string::npos);
    CHECK(cancelAt < noneAt);

    const std::string model = stripLineComments(readSource(kModel));
    const std::string stop = functionBody(model, "inline void requestStop()");
    const size_t disconnectAt = stop.find("KERNEL:disconnect");
    const size_t quitAt = stop.find("KERNEL:quit");
    CHECK(disconnectAt != std::string::npos && quitAt != std::string::npos);
    CHECK(disconnectAt < quitAt);
    CHECK(stop.find("g.stopRequested") != std::string::npos); // once
    // The failure row is bounded and pathless by construction.
    const std::string failAt = functionBody(model, "inline void failAt(");
    CHECK(failAt.find("formatFailure(") != std::string::npos);
    CHECK(failAt.find("sanitizeToken(") != std::string::npos);
}

// Every N71Armed addition in the shared producers sits behind the exact armed opt-in; hands_not_hud_root is gone for good.
TEST(CordonArmedSource, UnarmedPathsKeepTheirGuards)
{
    // Every N71Armed addition in the shared producers sits behind the exact opt-in.
    const std::string rigid = stripLineComments(readSource(kRigid));
    CHECK(rigid.find("if (cordon_model::armed())\n        cordon_model::cancel();") != std::string::npos);
    const std::string model = stripLineComments(readSource(kModel));
    CHECK(functionBody(model, "inline void requestStop()").find("!armed()") != std::string::npos);
    CHECK(functionBody(model, "inline void noteHudInsert(").find("!healthy()") != std::string::npos);
    const std::string render = stripLineComments(readSource(kRender));
    CHECK(render.find("hands_not_hud_root") == std::string::npos);
}

// The excluded-leaf digest is order-independent but distinguishes counts and skip totals.
TEST(CordonArmedExclude, DigestIsOrderIndependentAndDistinguishesCounts)
{
    using cordon_model_align::SkippedLeafKey;
    using cordon_model_align::computeExcludedDigest;

    const SkippedLeafKey a{true, 0x1111ULL, 0xaaaaULL, 32u, 1u, 0x100ULL, 0u};
    const SkippedLeafKey b{false, 0x2222ULL, 0xbbbbULL, 45u, 2u, 0x200ULL, 1u};
    const SkippedLeafKey c{true, 0x3333ULL, 0xaaaaULL, 50u, 1u, 0x300ULL, 2u};

    const uint64_t d1 = computeExcludedDigest({a, b, c}, 2u, 1u);
    const uint64_t d2 = computeExcludedDigest({c, a, b}, 2u, 1u);
    const uint64_t d3 = computeExcludedDigest({b, c, a}, 2u, 1u);
    CHECK_EQ(d1, d2);
    CHECK_EQ(d1, d3);

    CHECK(computeExcludedDigest({a, b, c}, 3u, 0u) != d1);
    CHECK(computeExcludedDigest({a, b}, 1u, 1u) != d1);
    CHECK_EQ(computeExcludedDigest({}, 0u, 0u), computeExcludedDigest({}, 0u, 0u));
}

// World-leaf classification runs before the collector in observe(); the R4 pass attaches before pmask; static/excluded/sample rows log in order.
TEST(CordonArmedSource, WorldForwardExclusionIsBeforeCollectorAndVerifiedOnR4)
{
    const std::string rigid = stripLineComments(readSource(kRigid));
    const std::string observe = functionBody(rigid, "inline void observe(");
    CHECK(!observe.empty());
    const size_t skelCheckAt = observe.find("if (!skeleton)");
    const size_t armedAt = observe.find("if (cordon_model::armed())", skelCheckAt);
    const size_t classifyAt = observe.find("cordon_model::classifyWorldLeaf(", armedAt);
    const size_t considerAt = observe.find("g.collector.consider(candidate)", armedAt);
    const size_t skinAt = observe.find("cordon_skin::observe(", armedAt);
    CHECK(skelCheckAt != std::string::npos && armedAt != std::string::npos);
    CHECK(classifyAt != std::string::npos && considerAt != std::string::npos && skinAt != std::string::npos);
    CHECK(skelCheckAt < armedAt);
    CHECK(armedAt < classifyAt);
    CHECK(classifyAt < considerAt);
    CHECK(classifyAt < skinAt);

    const std::string build = stripLineComments(readSource(kBuild));
    const size_t attachAt = build.find("cordon_model::attachR4WorldPass(");
    const size_t pmaskAt = build.find("if (!pmask[sh->flags.iPriority / 2])");
    CHECK(attachAt != std::string::npos && pmaskAt != std::string::npos);
    CHECK(attachAt < pmaskAt);

    const std::string model = stripLineComments(readSource(kModel));
    const std::string attachBody = functionBody(model, "inline void attachR4WorldPass(");
    CHECK(attachBody.find("skippedWorld") != std::string::npos);
    CHECK(attachBody.find("model_skip_r4_pass_missing") != std::string::npos);
    CHECK(attachBody.find("model_skip_r4_disagreed") != std::string::npos);
    const std::string commitBody = functionBody(model, "inline bool commit(");
    CHECK(commitBody.find("model_skip_r4_unmatched") != std::string::npos);
    CHECK(commitBody.find("computeExcludedDigest") != std::string::npos);
    CHECK(model.find("LEVELMODELSKIP ") != std::string::npos);
    CHECK(model.find("LEVELMODELSKIPCOUNT ") != std::string::npos);

    const std::string rigidCommit = functionBody(rigid, "inline Commit commit()");
    const size_t staticAt = rigidCommit.find("levelStaticLine");
    const size_t exclAt = rigidCommit.find("cordon_model::logExcluded(");
    const size_t sampleAt = rigidCommit.find("cordon_model::logSample(");
    CHECK(staticAt != std::string::npos && exclAt != std::string::npos && sampleAt != std::string::npos);
    CHECK(staticAt < exclAt);
    CHECK(exclAt < sampleAt);
}

// Hands prepare/harvest guard on model health; the material classifier inits only from script VFS and never touches FS.
TEST(CordonArmedSource, HandsGuardOnModelFailureAndInitOnlyScriptVfs)
{
    const std::string hands = stripLineComments(readSource(kHands));
    const std::string prep = functionBody(hands, "inline bool prepare()");
    const std::string harv = functionBody(hands, "inline bool harvestList()");
    CHECK(prep.find("cordon_model::armed() && !cordon_model::healthy()") != std::string::npos);
    CHECK(prep.find("fail(\"hands_view_not_open\")") != std::string::npos);
    CHECK(harv.find("cordon_model::armed() && !cordon_model::healthy()") != std::string::npos);

    const std::string mat = stripLineComments(readSource(kModelMat));
    const std::string initBody = functionBody(mat, "inline bool init(");
    const std::string classifyBody = functionBody(mat, "inline bool classifyWorldVisual(");
    CHECK(initBody.find("VfsScriptSource") != std::string::npos);
    CHECK(initBody.find("verifyAllowlistedScripts") != std::string::npos);
    CHECK(classifyBody.find("FS.") == std::string::npos);
    CHECK(classifyBody.find("VfsScriptSource") == std::string::npos);
}

// The model collector calls update_smooth_hemi; sky/hemi/light traces stay static-only while calc_sun_value keeps rqtBoth for ordinary callers.
TEST(CordonArmedSource, ModelCollectorUsesScopedHemiUpdateWithoutDynamicSunTrace)
{
    const std::string lth = stripLineComments(readSource(kLightTrackH));
    CHECK(!lth.empty());
    CHECK(lth.find("void update(IRenderable* O, bool trace_sun = true);") != std::string::npos);
    CHECK(lth.find("void update_smooth(IRenderable* O = nullptr, bool trace_sun = true);") != std::string::npos);
    CHECK(lth.find("void update_smooth_hemi(IRenderable* O)") != std::string::npos);
    CHECK(lth.find("update_smooth(O, false)") != std::string::npos);
    CHECK(lth.find("void smart_update(IRenderable* O, bool trace_sun = true);") != std::string::npos);

    const std::string ltcpp = stripLineComments(readSource(kLightTrackCpp));
    CHECK(!ltcpp.empty());

    const std::string upd = functionBody(ltcpp, "void CROS_impl::update(");
    CHECK(!upd.empty());
    CHECK(upd.find("dwFrame.compare_exchange_strong") != std::string::npos);
    CHECK(upd.find("if (trace_sun)") != std::string::npos);
    CHECK(upd.find("calc_sun_value(position, _object);") != std::string::npos);
    CHECK(upd.find("calc_sky_hemi_value(position, _object);") != std::string::npos);
    CHECK(upd.find("prepare_lights(position, O);") != std::string::npos);
    CHECK(upd.find("update_smooth();") != std::string::npos);

    const std::string smart = functionBody(ltcpp, "void CROS_impl::smart_update(");
    CHECK(!smart.empty());
    CHECK_EQ(countOf(smart, "update(O, trace_sun);"), 2u);

    const std::string smooth = functionBody(ltcpp, "void CROS_impl::update_smooth(");
    CHECK(!smooth.empty());
    CHECK(smooth.find("dwFrameSmooth.compare_exchange_strong") != std::string::npos);
    CHECK(smooth.find("smart_update(O, trace_sun);") != std::string::npos);
    CHECK(smooth.find("hemi_cube_smooth[i]") != std::string::npos);

    // Real hemisphere & local light traces remain static-only; calc_sun_value keeps rqtBoth for ordinary callers.
    const std::string sky = functionBody(ltcpp, "void CROS_impl::calc_sky_hemi_value(");
    CHECK(sky.find("collide::rqtStatic") != std::string::npos);
    CHECK(sky.find("collide::rqtBoth") == std::string::npos);
    const std::string lights = functionBody(ltcpp, "void CROS_impl::prepare_lights(");
    CHECK(lights.find("collide::rqtStatic") != std::string::npos);
    CHECK(lights.find("collide::rqtBoth") == std::string::npos);
    const std::string sun = functionBody(ltcpp, "void CROS_impl::calc_sun_value(");
    CHECK(sun.find("collide::rqtBoth") != std::string::npos);

    // Only validateAndUpdateRos in cordon_model.h calls update_smooth_hemi; no other mirrored files touch it.
    const std::string model = stripLineComments(readSource(kModel));
    CHECK(functionBody(model, "inline CROS_impl* validateAndUpdateRos(").find("ros->update_smooth_hemi(root);") !=
          std::string::npos);
    for (const char* file : {kHands, kRigid, kSkin, kBuild, kRender})
        CHECK(stripLineComments(readSource(file)).find("update_smooth_hemi") == std::string::npos);
}

// LOD preparation joins before graph reuse and the native harvest (wait_static, wait_lods, submit order; sync before collect; ref count waits before the meadow harvest).
TEST(CordonArmedSource, LodPreparationJoinsBeforeGraphReuseAndNativeHarvest)
{
    const std::string calculate = stripLineComments(readSource("ogsr_engine/Layers/xrRenderPC_R4/r2_R_calculate.cpp"));
    const std::string dispatch = functionBody(calculate, "void render_main::calculate_static()");
    const size_t staticAt = dispatch.find("wait_static();");
    const size_t lodAt = dispatch.find("wait_lods();");
    const size_t queueAt = dispatch.find("static_waiter = TTAPI->submit(");
    CHECK(staticAt != std::string::npos && lodAt != std::string::npos && queueAt != std::string::npos);
    CHECK(staticAt < lodAt && lodAt < queueAt);
    CHECK_EQ(countOf(dispatch, "wait_lods();"), 1u);

    const std::string sync = functionBody(calculate, "void render_main::sync() const");
    const size_t syncStatic = sync.find("wait_static();");
    const size_t syncLods = sync.find("wait_lods();");
    CHECK(syncStatic != std::string::npos && syncLods != std::string::npos && syncStatic < syncLods);

    const std::string collect = stripLineComments(readSource("ogsr_engine/Layers/xrRenderPC_R4/level_collect_render.cpp"));
    const std::string render = functionBody(collect, "void CRender::RenderCollect()");
    const std::string skip = functionBody(render, "if (skip || m_bFirstFrameAfterReset)");
    const size_t skipSync = skip.find("r_main.sync();");
    const size_t skipReturn = skip.find("return;");
    CHECK(skipSync != std::string::npos && skipReturn != std::string::npos && skipSync < skipReturn);
    const size_t renderStatic = render.find("r_main.wait_static();");
    const size_t renderLods = render.find("r_main.wait_lods();");
    const size_t refuse = render.find("if (vk_refused::terrainHighLoaded)");
    const size_t harvest = render.find("level_meadow_bridge::harvest(");
    CHECK(renderStatic != std::string::npos && renderLods != std::string::npos);
    CHECK(refuse != std::string::npos && harvest != std::string::npos);
    CHECK(renderStatic < renderLods && renderLods < refuse && renderLods < harvest);
}

// vk_ui applies UIApplyAlphaMul exactly once per pushed point; font fragments use the queued colour and GameFont premultiplies it.
TEST(CordonArmedSource, VulkanGeometryAppliesUiFadeOnceAndFontsUseTheirQueuedColor)
{
    const std::string ui = stripLineComments(readSource("ogsr_engine/Layers/xrRenderPC_R4/vk_ui.cpp"));
    const std::string points = functionBody(ui, "void PushPoint(");
    const size_t alpha = points.find("color = UIApplyAlphaMul(color);");
    const size_t batch = points.find("if (collectingBatch)");
    const size_t capture = points.find("push_ui_vertex(x, y, color, u, v)");
    const size_t direct = points.find("ToRgba(color)");
    CHECK(alpha != std::string::npos && batch != std::string::npos);
    CHECK(capture != std::string::npos && direct != std::string::npos);
    CHECK(alpha < batch && batch < capture && capture < direct);
    CHECK_EQ(countOf(ui, "UIApplyAlphaMul("), 1u);

    for (const char* fragment : {"void CollectFragment(", "void DrawFragment("})
    {
        const std::string font = functionBody(ui, fragment);
        CHECK(font.find("topColor = text.color;") != std::string::npos);
        CHECK(font.find("PushPoint(") == std::string::npos);
    }

    const std::string gameFont = stripLineComments(readSource("ogsr_engine/xr_3da/GameFont.cpp"));
    CHECK(gameFont.find("rs.color = UIApplyAlphaMul(dwCurrentColor);") != std::string::npos);
}
#endif
