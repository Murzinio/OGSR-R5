#pragma once
// R5 DX12 and R5 Vulkan versions combined by Claude Sonnet 5.6 (claude-sonnet-5-6).
// Portable lamp and emissive deferred stream (level_emissive). Standalone
// standard C++20 header (C++ standard library + level_shadow_model.h only): no
// D3D/DXGI/Vulkan/engine types appear here. Every Draw reuses the complete
// level_shadow_model::Draw geometry packet (world, any supplied transform
// including perspective, window, palette, mesh hash and cutout rules are all
// checked by level_shadow_model::validateDraw) plus the base surface image.
//
// The two Tip modes are the cigarette tip (models_light_red and _low, l_special,
// by Claude Sonnet 5.6): VS shadow_direct_model_<influences>, a flat colour, no
// image (base is null). Red is (2,0,0), Low is (2,2,2); affects is not used.
//
// classify() maps the exact deferred VS and PS names to a Mode. The supported
// set is the 2x2 cross product: the VS is selected by the mesh influence
// count (deffer_model_flat_0 for 0 rigid influences, deffer_model_flat_1 for
// 1 bone), and either PS (accum_lamp -> Lamp, accum_emissivel -> Emissive)
// pairs with either VS. Names are matched exactly and case sensitively, with
// no prefix fallback. Only a successful classification writes out.
//
// validate() fail-closes a whole stream. An inactive stream is valid exactly
// when generation is 0, affects is 0 and draws is empty; the transform is not
// read. Under the Vulkan rules the last hudCount draws are checked against
// hudProjection; under DX12's a draw's hud flag picks hudViewProjection.
// An active stream needs a nonzero generation, a finite affects value
// (the live m_affects.x), a non-null finite row-major 16-float viewProjection
// even when draws is empty, and at most kMaxDraws draws (zero draws is legal).
// Every draw needs dense 0-based geometry ordinals, a known mode, a geometry
// with no cutout alpha image and alphaRef exactly 0, a mesh within the
// influence limit of the rules in force (see classify), a type 5 (ST) window that covers the whole mesh (first 0, count
// equal to the IB size, vertices equal to the VB size) or a type 4 (PM)
// window that passes validateDraw, validateDraw(geometry, viewProjection,
// inspect), and a base image that passes level_model_surface::validateImage
// with the same inspect flag. inspect=false keeps the per-draw path O(1) for
// the metadata that validateDraw itself already limits. Sharing meshes and
// images between draws is legal. No allocation, no I/O, no exceptions.
//
// Author: Claude Haiku 5.5 (Anthropic, T3 Code)
// Mode::Detector3 (elite detector screen, models_detector_3.ps) by Claude
// Sonnet 5.6 (Anthropic, T3 Code). It needs a second image (the numbers
// atlas) and the stream's Detector constants.

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string_view>
#include <vector>

#include "level_model_surface.h"
#include "level_rules.h"
#include "level_shadow_model.h"

namespace level_emissive {

// The numeric values are the deferred emissive/lamp mode words, so they must
// never change.
enum class Mode : std::uint32_t {
    Lamp = 1,
    Emissive = 2,
    Red = 3,    // models_light_red.ps: float4(1, 0, 0, 1) * 2, colour write mask rgb
    TipRed = 3, // Vulkan name of the same mode: flat (2,0,0)
    TipLow = 4, // Vulkan rules only: flat (2,2,2), models_light_low
    Detector3 = 4, // DX12 rules only: models_detector_3.ps, elite detector screen
};

// Artefact and anomaly slot count in one detector bank.
inline constexpr std::uint32_t kDetectorPoints = 24u;

// The exact bytes of the detector pixel constant buffer (b2). Points are the
// R4 artefact/anomaly slots (view x, z); order does not matter to the shader.
struct Detector {
    float artefacts[kDetectorPoints][2]{};
    float anomalies[kDetectorPoints][2]{};
    float numbersOn = 0.f; // ogse_c_detector.x
    float number = 0.f;    // ogse_c_detector.y
    float time = 0.f;      // timers.z = fTimeGlobal / 10
    float reserved = 0.f;
};
static_assert(sizeof(Detector) == 400, "level_emissive::Detector must be 400 bytes");

// True when every detector word is finite with a zero reserved word.
inline bool validDetector(const Detector& d) {
    for (std::uint32_t i = 0; i < kDetectorPoints; ++i) {
        for (std::uint32_t k = 0; k < 2u; ++k) {
            if (!std::isfinite(d.artefacts[i][k]) || !std::isfinite(d.anomalies[i][k]))
                return false;
        }
    }
    return std::isfinite(d.numbersOn) && std::isfinite(d.number) && std::isfinite(d.time) && d.reserved == 0.f;
}

// True for the flat tip modes, which take no image. Only meaningful under the
// Vulkan rules: under DX12's the value of TipLow is Detector3.
inline constexpr bool flat(Mode mode) noexcept { return mode == Mode::TipRed || mode == Mode::TipLow; }

// One classified draw with its geometry and surface images.
struct Draw {
    Mode mode{};
    level_shadow_model::Draw geometry{};
    std::shared_ptr<const level_model_surface::Image> base{};
    bool hud = false; // mapHUDEmissive: HUD matrices, depth range [0, kHudMaxDepth]
    std::shared_ptr<const level_model_surface::Image> numbers{}; // Detector3 only
};

// Active flag, generation, affects and draws for one view.
struct Stream {
    bool active = false;
    std::uint32_t generation = 0;
    float affects = 0.f;
    std::vector<Draw> draws{};
    float hudViewProjection[16]{}; // used by the hud draws only
    Detector detector{}; // used by the Detector3 draws only
    // Vulkan route: the last hudCount draws are HUD draws (R4 order), under the HUD transform.
    std::uint32_t hudCount = 0;
};

inline constexpr float kHudMaxDepth = 0.02f; // R4 rmNear

// Maximum draws validated in one stream.
inline constexpr std::uint32_t kMaxDraws = 4096u;

// Exact-name classification of one deferred VS/PS pairing for a mesh with
// the given influence count. Writes out only on success. DX12 takes up to four
// influences and the detector; Vulkan takes one (two on its collect route,
// vkHud), the low tip mode and no detector.
inline bool classify(std::string_view vs, std::string_view ps, std::uint32_t influences, Mode& out, bool vkHud = false) {
    const bool vk = level_rules::vulkan();
    if (influences > (vk ? (vkHud ? 2u : 1u) : 4u))
        return false;
    Mode mode{};
    std::string_view prefix = "deffer_model_flat_";
    if (ps == "accum_lamp")
        mode = Mode::Lamp;
    else if (ps == "accum_emissivel")
        mode = Mode::Emissive;
    else if (ps == "models_detector_3" && !vk)
        mode = Mode::Detector3;
    else if (ps == "models_light_red") {
        mode = Mode::Red;
        prefix = "shadow_direct_model_";
    } else if (ps == "models_light_low" && vk) {
        mode = Mode::TipLow;
        prefix = "shadow_direct_model_";
    } else
        return false;
    if (vs.size() != prefix.size() + 1u || !vs.starts_with(prefix) ||
        vs.back() != static_cast<char>('0' + influences))
        return false;
    out = mode;
    return true;
}

// Fail-closed validation of a whole stream. Under the DX12 rules a draw's own
// hud flag picks Stream::hudViewProjection and hudCount must be 0. Under the
// Vulkan rules the last hudCount draws use hudProjection, tip modes take no
// image and meshes take one bone (two with vkHud).
inline bool validate(const Stream& stream, const float viewProjection[16], bool inspect = true,
    const float* hudProjection = nullptr, bool vkHud = false) {
    const bool vk = level_rules::vulkan();
    if (!stream.active)
        return stream.generation == 0u && stream.affects == 0.f && stream.draws.empty() && stream.hudCount == 0u;
    if (stream.generation == 0u || !std::isfinite(stream.affects))
        return false;
    if (viewProjection == nullptr)
        return false;
    for (std::uint32_t i = 0; i < 16u; ++i) {
        if (!std::isfinite(viewProjection[i]))
            return false;
    }
    if (stream.draws.size() > kMaxDraws)
        return false;
    if (vk ? stream.hudCount > stream.draws.size() || (stream.hudCount != 0u && hudProjection == nullptr)
           : stream.hudCount != 0u)
        return false;
    const std::size_t worldCount = stream.draws.size() - stream.hudCount;
    for (std::size_t i = 0; i < stream.draws.size(); ++i) {
        const Draw& d = stream.draws[i];
        const level_shadow_model::Draw& g = d.geometry;
        if (g.ordinal != static_cast<std::uint32_t>(i))
            return false;
        if (d.mode != Mode::Lamp && d.mode != Mode::Emissive && d.mode != Mode::Red &&
            d.mode != (vk ? Mode::TipLow : Mode::Detector3))
            return false;
        if (!vk && d.mode == Mode::Detector3) {
            if (!d.numbers || !level_model_surface::validateImage(*d.numbers, inspect) || !validDetector(stream.detector))
                return false;
        } else if (d.numbers) {
            return false;
        }
        if (g.alpha || g.alphaRef != 0.f)
            return false;
        if (!g.mesh || g.mesh->influences > (vk ? (vkHud ? 2u : 1u) : 4u))
            return false;
        if (g.type == 5u) {
            // ST draws cover the whole mesh: no partial window is legal.
            if (g.first != 0u ||
                static_cast<std::uint64_t>(g.count) != static_cast<std::uint64_t>(g.mesh->ib.size()) ||
                static_cast<std::uint64_t>(g.vertices) != static_cast<std::uint64_t>(g.mesh->vb.size()))
                return false;
        } else if (g.type != 4u) {
            return false;
        }
        const float* projection = vk ? (i < worldCount ? viewProjection : hudProjection)
                                     : (d.hud ? stream.hudViewProjection : viewProjection);
        if (!level_shadow_model::validateDraw(g, projection, inspect))
            return false;
        if (vk && flat(d.mode) ? d.base != nullptr : !d.base || !level_model_surface::validateImage(*d.base, inspect))
            return false;
    }
    return true;
}

} // namespace level_emissive
