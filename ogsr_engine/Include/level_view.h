#pragma once
// R5 DX12 and R5 Vulkan versions combined by Claude Sonnet 5.6 (claude-sonnet-5-6).
// Portable, API-independent per-view draw list and selection helpers.
// Self-contained (C++ standard library + level_catalog.h / level_geometry.h only).
// No D3D/DXGI/Vulkan/engine types appear here.
// A View carries one presented frame: the draw list, the environment sample,
// one stream per enabled subsystem, and the frame record. Members are only
// ever appended, so every earlier mode keeps its exact previous bytes.
// Validation lives in the standalone header each stream comes from.

#include <cmath>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "level_display.h"
#include "r5_fix_switches.h"
#include "level_catalog.h"
#include "level_emissive.h"
#include "level_exposure.h"
#include "level_frame.h"
#include "level_motion.h"
#include "level_pip.h"
#include "level_pip_wind.h"
#include "level_post_bloom.h"
#include "level_post_dof.h"
#include "level_post_shafts.h"
#include "level_flare.h"
#include "level_storm.h"
#include "level_post_pp.h"
#include "level_forward.h"
#include "level_gloss.h"
#include "level_lighting.h"
#include "level_local.h"
#include "level_meadow.h"
#include "level_model_surface.h"
#include "level_particles.h"
#include "level_receiver.h"
#include "level_reticle.h"
#include "level_rigid.h"
#include "level_shadow.h"
#include "level_skin.h"
#include "level_transparent.h"
#include "level_wallmark.h"
#include "level_weather.h"
#include "level_wind_motion.h"

namespace level_view {

// One static draw submitted for this view.
struct Draw { uint32_t ordinal, visual, material, vb, ib, stride, baseVertex, vertexCount, firstIndex, indexCount; };
// Foliage: one batch per nonempty static-tree draw, appended right after
// the draw it names. data holds the first 16 FloraVertData floats in order, no
// padding; lod is -1 for a ST tree or the selected PM slide-window index;
// ordinal is the dense per-view draw ordinal of the tree draw (view.draws).
// Sixteen FloraVertData floats in order, no padding.
struct TreeInstance { float data[16]; };
// One foliage batch with its instance list and wind binding.
struct TreeBatch { uint32_t ordinal; int32_t lod; std::vector<TreeInstance> instances; level_pip_wind::Binding wind{}; };
// Atmosphere: the live environment sample of one lit view. direction is
// the incoming actual sun_dir, copied as is; nothing is clamped or rescaled.
// The pads are explicit, always zero from the producer, and excluded from the
// LEVELSKY row, whose 17 words keep this exact non-pad order: sky[3] fogNear
// fog[3] fogFar sun[3] direction[3] ambient[3].
struct Atmosphere { float sky[3]{}; float fogNear=0; float fog[3]{}; float fogFar=0; float sun[3]{}; float padSun=0; float direction[3]{}; float padDirection=0; float ambient[3]{}; float padAmbient=0; };
static_assert(sizeof(Atmosphere) == 80, "level_view::Atmosphere must be 80 bytes");
// Only populated on an enabled native deferred main view. Nonempty slots
// point to canonical PS names from the static gloss inventory.
struct StaticAref {
    float threshold = 0.f;
    std::vector<std::string_view> pixelShaders;
};

// Live R4 inputs for a graded native deferred MAIN view, sampled independently of SSFX bloom.
struct MainParity {
    bool heightFog = false;
    level_post_bloom::ColorGrade grade{};
};

// R4 stores view depth moved off the surface (def_virtualh; terrain_high moves it
// along the eye ray by its POM height). Native deferred only; off keeps the old depth.
struct VirtualHeight {
    bool on = false;
    bool terrainParallax = false; // r_terrain_parallax_enable: mode 6 is terrain_high, else deffer_impl_flat_d
    bool shiftUv = true;          // terrain_high colour, normals and gloss at the POM coordinates
    float terrainPom[4]{};    // ps_ssfx_terrain_pom xyz; w = terrain POM refine
    float terrainOffset[4]{}; // ps_ssfx_terrain_offset
};

// SSFX_PUDDLES terrain inputs (deffer_impl_flat_d.ps). Image ids ~0u: off.
struct TerrainPuddles { uint32_t perlin = ~0u; uint32_t normal = ~0u; float rain = 0.f; float time = 0.f; uint32_t splash = ~0u; };
// R4 screen-space reflections (r_sslr_enable and wetness != 0), R4's constants.
struct Ssr { bool active = false; float setup[4]{}; float ssr2[4]{}; float skyColor[4]{}; float skyWeight = 0.f;
    float rain = 0.f; float underground = 0.f; float fogScale = 0.f; float fogBias = 0.f;
    void (*log)(const char*) = nullptr; }; // engine log line

// One presented view: draws, environment and per-subsystem streams.
struct View { bool pip; uint32_t frame, play, width, height; float viewProjection[16]; std::vector<Draw> draws; std::wstring directory; std::vector<TreeBatch> trees; bool foliage = false; Atmosphere atmosphere{}; bool lit=false; level_rigid::Stream rigid{}; level_skin::Stream skin{}; level_skin::Stream hands{}; float handsProjection[16]{}; level_lighting::Stream lighting{}; bool deferred=false; std::vector<float> staticMaterial{}; std::vector<level_gloss::Binding> staticGloss{}; level_weather::Stream weather{}; level_lighting::Direct direct{}; level_model_surface::Stream modelSurface{}; level_shadow::Stream shadows{}; level_receiver::Stream receiver{}; level_wallmark::Stream wallmarks{}; level_skin::Stream equipment{}; std::vector<level_model_surface::Binding> equipmentBindings{}; level_particles::Stream particles{}; level_forward::Stream forward{}; level_emissive::Stream emissive{}; level_transparent::Stream transparent{}; level_meadow::Stream meadow{}; level_local::Stream local{}; level_frame::Record frameRecord{}; level_motion::ViewMotion motion{}; level_pip::Sampling pipSampling{}; float prevHandsProjection[16]{}; float hudJitterNdc[2]{}; level_reticle::Stream reticle{}; level_post_bloom::Settings postBloom{}; level_post_dof::Inputs postDof{}; bool pipWind = false; level_post_bloom::CombineGates postBloomGates{}; std::optional<float> pipTreeAlphaRef{}; std::optional<level_post_bloom::ImageCorrections> imageCorrections{}; std::optional<level_post_pp::Settings> postPp{}; std::optional<level_flare::Quad> flare{}; std::optional<level_flare::Lens> lensFlare{}; std::optional<level_flare::Quad> sunDisc{}; std::shared_ptr<const level_storm::Frame> storm{}; float cas = 0.f; level_post_shafts::Inputs postShafts{}; bool mainWind = false; std::optional<float> mainTreeAlphaRef{}; level_exposure::LiveInputs exposureInputs{}; std::optional<StaticAref> staticAref{}; std::optional<MainParity> mainParity{}; VirtualHeight virtualHeight{}; TerrainPuddles terrainPuddles{}; std::optional<level_wind_motion::Previous> windMotion{}; Ssr ssr{}; std::optional<level_shadow::Wind> inactiveSunWind{}; std::optional<bool> heightFog{}; /* Vulkan: ssfx_height_fog; unset until read */ std::optional<level_display::Source> display{}; /* Vulkan: ABI 14 display section */ r5_fix_switches::Mask fixOff{}; /* N9: fixes off for this frame */ bool zeroLamps = false; /* N9: r5_zero_lamps at collection */ bool temporalDirect = false; /* N9: r5_temporal_direct at collection */ };

// The wind of this view. With the sun inactive (night) there is no shadow stream
// to carry it, but trees, grass and local lights still need it.
inline const level_shadow::Wind& frameWind(const View& view) noexcept
{
    return view.inactiveSunWind ? *view.inactiveSunWind : view.shadows.wind;
}

// Wind for this view: PiP source or main source.
inline bool treeWindEnabled(const View& view) noexcept
{
    return view.pip ? view.pipWind : view.mainWind;
}

// True only when requested, configured and available.
inline constexpr bool mainTreeWindEnabled(bool requested, bool producerConfigured, bool playbackAvailable) noexcept
{
    return requested && producerConfigured && playbackAvailable;
}

// Tree alpha override for this view, when set.
inline const std::optional<float>& treeAlphaRef(const View& view) noexcept
{
    return view.pip ? view.pipTreeAlphaRef : view.mainTreeAlphaRef;
}

// Outside the live default route an exact one retains the diagnostic opt-in.
inline constexpr bool mainParityRequested(wchar_t overrideValue, bool liveDefault) noexcept
{
    return overrideValue != L'0' && (liveDefault || overrideValue == L'1');
}

// Which scope views carry the sun disc, rain, bolt, wet and puddle words.
inline constexpr bool sceneEffectsCapturedForPip(bool pip, bool nativeOnly, bool graded, bool legacy) noexcept
{
    return pip && nativeOnly && graded && !legacy;
}

// Which captured views carry MainParity. The scope view needs its heightFog in
// native-only; the other MainParity readers exclude it (mainParityFor).
inline constexpr bool parityCapturedForView(bool pip, bool nativeOnly, bool graded, bool legacy) noexcept
{
    return graded && !legacy && (!pip || nativeOnly);
}

// MAIN parity defaults on for eligible graded runs; only exact zero disables it.
inline constexpr bool mainTreeParityEnabled(bool eligible, bool gradePresent,
    wchar_t overrideValue) noexcept
{
    return eligible && gradePresent && overrideValue != L'0';
}

// Exact environment overrides support independent wind and cutoff A/B runs.
inline constexpr bool pipTreeParityEnabled(bool eligible, bool gradePresent,
    wchar_t overrideValue) noexcept
{
    return eligible && overrideValue != L'0' && (gradePresent || overrideValue == L'1');
}

// Exact case-sensitive PS resource names whose original shaders override the
// L_material word apply_lmaterial derives from the sbase texture:
// deffer_base_aref_bump-hq pins 0.15f and the six deffer terrain variants pin
// 0.95f, verified from the original r3 shader sources - deffer_impl_flat.ps
// and deffer_terrain_high_flat.ps write 0.95f into pack_gbuffer's pos.w (the
// SM material word) and the other four include one of these two. Every other
// observed deffer_base_* draw keeps the texture formula; there is no fuzzy
// family inference (an aref name never implies flora here, a terrain
// near-miss never gets the pinned word) and no private shader text. Names
// shorter than the prefix never match it.
constexpr char kStaticMaterialArefBumpHq[] = "deffer_base_aref_bump-hq";
constexpr const char* kStaticMaterialTerrain[] = {
    "deffer_impl_flat",
    "deffer_impl_flat_d",
    "deffer_impl_lmh_flat",
    "deffer_impl_lmh_flat_d",
    "deffer_terrain_high_flat",
    "deffer_terrain_high_flat_d",
};
constexpr size_t kStaticMaterialTerrainCount =
    sizeof(kStaticMaterialTerrain) / sizeof(kStaticMaterialTerrain[0]);
constexpr char kStaticMaterialPrefix[] = "deffer_base_";
constexpr float kStaticMaterialMin = 0.f;
constexpr float kStaticMaterialMax = 4.f / 3.f;

// The index of the exact terrain PS name in kStaticMaterialTerrain, or -1
// when the name is not one of them: exact case-sensitive equality only, so a
// near-miss name never selects the pinned terrain word.
inline int staticMaterialTerrainIndex(std::string_view name) {
    for (size_t i = 0; i < kStaticMaterialTerrainCount; ++i)
        if (name == kStaticMaterialTerrain[i])
            return static_cast<int>(i);
    return -1;
}

// One deferred static material word: the level_live_bridge producer passes
// the group's real PS resource name and the m_material of its exactly one
// stage-0 sbase texture, and this rule returns the word apply_lmaterial would
// feed for the draw: the texture formula for every other deffer_base_* name,
// 0.15f for deffer_base_aref_bump-hq and 0.95f for the six terrain variants,
// the pinned overrides ignoring textureMaterial entirely. Unsupported shader
// families, missing names and words that are nonfinite or outside [0, 4/3]
// are errors, never clamped and never guessed. The name is borrowed as a
// string_view: one call per static group allocates nothing.
inline bool selectStaticMaterial(std::string_view name, float textureMaterial, float& out, std::string& error) {
    if (name.empty()) {
        error = "static_material_ps_missing";
        return false;
    }
    if (name == kStaticMaterialArefBumpHq) {
        out = 0.15f;
    } else if (staticMaterialTerrainIndex(name) >= 0) {
        out = 0.95f;
    } else if (name.compare(0, sizeof(kStaticMaterialPrefix) - 1, kStaticMaterialPrefix) == 0) {
        out = (textureMaterial + 0.5f) / 4.f;
    } else {
        error = "static_material_family_unsupported";
        return false;
    }
    if (!std::isfinite(out) || out < kStaticMaterialMin || out > kStaticMaterialMax) {
        error = "static_material_value_range";
        return false;
    }
    return true;
}

// Largest accepted render dimensions.
constexpr uint32_t kMaxRenderWidth = 16384u;
constexpr uint32_t kMaxRenderHeight = 16384u;
// Visual type of static normal draws.
constexpr uint32_t kStaticNormalType = 0u;
// Shader prefix of selectable static draws.
constexpr char kDefaultShaderPrefix[] = "default/";

// One static-draw candidate with its capture and geometry evidence.
struct CandidateInput {
    uint32_t ordinal = 0;
    bool hasCaptureRecord = false;
    bool visualMatches = false;
    bool hasVisualMeta = false;
    level_geometry::VisualMeta visualMeta{};
    level_geometry::Selection selection{};
    uint32_t recordPassIndex = 0;
    uint32_t invPassIndex = 0;
    uint32_t stride = 0;
    bool triangleList = false;
    uint32_t baseVertex = 0;
    uint32_t firstIndex = 0;
    uint32_t indexCount = 0;
    uint32_t invBaseVertex = 0;
    uint32_t invFirstIndex = 0;
    uint32_t invIndexCount = 0;
};

// Candidate verdict: selected, excluded or error.
enum class SelectOutcome : uint8_t {
    Selected,
    Excluded,
    Error
};

// Per-reason exclusion tallies.
struct ExclusionCounts {
    uint32_t total = 0;
    uint32_t selected = 0;
    uint32_t captureReason = 0;
    uint32_t notInLevel = 0;
    uint32_t nonNormalType = 0;
    uint32_t nonNormalSet = 0;
    uint32_t progressiveLod = 0;
    uint32_t nonZeroPass = 0;
    uint32_t nonDefaultShader = 0;
};

// Fail-closed view header check.
inline bool validateViewHeader(const View& view, std::string& error) {
    if (view.width == 0 || view.height == 0) {
        error = "non_positive_dimensions";
        return false;
    }
    if (view.width > kMaxRenderWidth || view.height > kMaxRenderHeight) {
        error = "dimensions_exceed_limit";
        return false;
    }
    if (view.directory.empty()) {
        error = "empty_directory";
        return false;
    }
    for (float v : view.viewProjection) {
        if (!std::isfinite(v)) {
            error = "non_finite_view_projection";
            return false;
        }
    }
    return true;
}

// True when position float3 sits at stream 0 offset 0.
inline bool hasPositionFloat3Stream0Offset0(const level_geometry::VertexLayout& layout) {
    if (layout.truncated || layout.elementCount > level_geometry::maxElements) {
        return false;
    }
    for (uint32_t i = 0; i < layout.elementCount; ++i) {
        const level_geometry::Element& e = layout.elements[i];
        if (e.stream == 0 &&
            e.offset == 0 &&
            e.type == level_geometry::Float3 &&
            e.usage == level_geometry::Position &&
            e.usageIndex == 0 &&
            e.method == 0) {
            return true;
        }
    }
    return false;
}

// True when two geometry refs name the same range.
inline bool geometryRefsMatch(const level_geometry::GeometryRef& a, const level_geometry::GeometryRef& b) {
    return a.valid == b.valid &&
           a.vbId == b.vbId &&
           a.ibId == b.ibId &&
           a.vBase == b.vBase &&
           a.vCount == b.vCount &&
           a.iBase == b.iBase &&
           a.iCount == b.iCount &&
           a.lodCount == b.lodCount;
}

// Selects one static draw for the view, or excludes it with a tally.
inline SelectOutcome selectStaticDraw(
    const level_catalog::Catalog& catalog,
    const CandidateInput& in,
    Draw& outDraw,
    ExclusionCounts& stats,
    std::string& error) {
    ++stats.total;

    if (!in.hasCaptureRecord) {
        ++stats.captureReason;
        return SelectOutcome::Excluded;
    }
    if (!in.visualMatches) {
        error = "visual_mismatch";
        return SelectOutcome::Error;
    }
    if (!in.hasVisualMeta || in.visualMeta.levelIndex == level_geometry::unknown) {
        ++stats.notInLevel;
        return SelectOutcome::Excluded;
    }
    if (in.visualMeta.type != kStaticNormalType) {
        ++stats.nonNormalType;
        return SelectOutcome::Excluded;
    }
    if (!in.selection.valid || in.selection.set != level_geometry::GeomSet::normal) {
        ++stats.nonNormalSet;
        return SelectOutcome::Excluded;
    }
    if (in.selection.lodId >= 0) {
        ++stats.progressiveLod;
        return SelectOutcome::Excluded;
    }
    if (in.recordPassIndex != in.invPassIndex) {
        error = "pass_index_mismatch";
        return SelectOutcome::Error;
    }
    if (in.recordPassIndex != 0) {
        ++stats.nonZeroPass;
        return SelectOutcome::Excluded;
    }

    if (!catalog.ready) {
        error = "catalog_not_ready";
        return SelectOutcome::Error;
    }

    const level_catalog::VisualEntry* entry = catalog.findVisual(in.visualMeta.levelIndex);
    if (!entry) {
        error = "visual_not_in_catalog";
        return SelectOutcome::Error;
    }
    if (entry->levelIndex != in.visualMeta.levelIndex ||
        entry->type != in.visualMeta.type ||
        entry->shaderId != in.visualMeta.shaderId) {
        error = "visual_meta_mismatch";
        return SelectOutcome::Error;
    }

    const std::string* shaderName = catalog.getShader(entry->shaderId);
    if (!shaderName) {
        error = "shader_not_in_catalog";
        return SelectOutcome::Error;
    }
    constexpr size_t kPrefixLen = sizeof(kDefaultShaderPrefix) - 1;
    if (shaderName->compare(0, kPrefixLen, kDefaultShaderPrefix) != 0) {
        ++stats.nonDefaultShader;
        return SelectOutcome::Excluded;
    }

    // Selected candidate: every remaining property must cross-check cleanly.
    if (in.selection.lodId != -1) {
        error = "invalid_non_lod_id";
        return SelectOutcome::Error;
    }
    if (in.baseVertex != in.invBaseVertex ||
        in.firstIndex != in.invFirstIndex ||
        in.indexCount != in.invIndexCount) {
        error = "record_inv_range_mismatch";
        return SelectOutcome::Error;
    }
    if (!in.triangleList) {
        error = "unsupported_topology";
        return SelectOutcome::Error;
    }
    if (in.indexCount == 0 || (in.indexCount % 3u) != 0u) {
        error = "invalid_triangle_index_count";
        return SelectOutcome::Error;
    }
    if (!entry->normal.ref.valid || !in.visualMeta.normal.valid) {
        error = "invalid_normal_geometry_ref";
        return SelectOutcome::Error;
    }
    if (!geometryRefsMatch(entry->normal.ref, in.visualMeta.normal)) {
        error = "normal_geometry_ref_mismatch";
        return SelectOutcome::Error;
    }
    if (entry->normal.ref.lodCount != 0) {
        error = "unexpected_lod_count_on_non_lod";
        return SelectOutcome::Error;
    }
    if (entry->normal.ref.vbId == level_geometry::unknown ||
        entry->normal.ref.ibId == level_geometry::unknown ||
        entry->normal.ref.vCount == 0) {
        error = "incomplete_geometry_ids_or_verts";
        return SelectOutcome::Error;
    }

    if (in.baseVertex != entry->normal.ref.vBase ||
        in.firstIndex != entry->normal.ref.iBase ||
        in.indexCount != entry->normal.ref.iCount) {
        error = "draw_range_mismatch_catalog_ref";
        return SelectOutcome::Error;
    }
    const uint64_t drawEndIndex = static_cast<uint64_t>(in.firstIndex) + static_cast<uint64_t>(in.indexCount);

    const level_catalog::VertexBufferMeta* vbMeta = catalog.getVertexBuffer(false, entry->normal.ref.vbId);
    if (!vbMeta) {
        error = "vb_not_in_catalog";
        return SelectOutcome::Error;
    }
    if (vbMeta->layout.stride < 12u || in.stride != vbMeta->layout.stride) {
        error = "vb_stride_mismatch";
        return SelectOutcome::Error;
    }
    const uint64_t refEndVertex = static_cast<uint64_t>(entry->normal.ref.vBase) + static_cast<uint64_t>(entry->normal.ref.vCount);
    if (refEndVertex > static_cast<uint64_t>(vbMeta->layout.vertexCount) ||
        static_cast<uint64_t>(vbMeta->layout.vertexCount) * static_cast<uint64_t>(vbMeta->layout.stride) > static_cast<uint64_t>(vbMeta->byteSize)) {
        error = "vb_vertex_bounds_exceeded";
        return SelectOutcome::Error;
    }
    if (!hasPositionFloat3Stream0Offset0(vbMeta->layout)) {
        error = "vb_missing_f3_pos0_stream0_offset0";
        return SelectOutcome::Error;
    }

    const level_catalog::IndexBufferMeta* ibMeta = catalog.getIndexBuffer(false, entry->normal.ref.ibId);
    if (!ibMeta) {
        error = "ib_not_in_catalog";
        return SelectOutcome::Error;
    }
    if (drawEndIndex > static_cast<uint64_t>(ibMeta->indexCount) ||
        static_cast<uint64_t>(ibMeta->indexCount) * sizeof(uint16_t) > static_cast<uint64_t>(ibMeta->byteSize)) {
        error = "ib_index_bounds_exceeded";
        return SelectOutcome::Error;
    }

    outDraw.ordinal = in.ordinal;
    outDraw.visual = entry->levelIndex;
    outDraw.material = entry->shaderId;
    outDraw.vb = entry->normal.ref.vbId;
    outDraw.ib = entry->normal.ref.ibId;
    outDraw.stride = in.stride;
    outDraw.baseVertex = in.baseVertex;
    outDraw.vertexCount = entry->normal.ref.vCount;
    outDraw.firstIndex = in.firstIndex;
    outDraw.indexCount = in.indexCount;
    ++stats.selected;
    return SelectOutcome::Selected;
}

} // namespace level_view
