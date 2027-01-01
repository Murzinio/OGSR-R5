#pragma once
// R5 DX12 and R5 Vulkan versions combined by Claude Sonnet 5.6 (claude-sonnet-5-6).
// Portable first-person equipment validation. Self-contained (C++
// standard library + level_hands.h / level_model_surface.h / level_view.h
// only): no D3D/DXGI/Vulkan/engine types appear here. level_view.h carries
// the two frozen appended View fields - level_skin::Stream equipment{} and
// std::vector<level_model_surface::Binding> equipmentBindings{} - and this
// header validates them; consumers include it separately. Additive
// -level_fx exact opt-in on a valid -level_hands path: no change to any
// earlier mode, the SDR reference, gameplay or the existing static, rigid,
// skin, hands, shadow, wallmark, receiver or modelSurface formats or their bytes.
//
// validate(const level_view::View&) is the frozen seam and fails closed. An
// inactive equipment stream is valid exactly when its generation is zero and it
// carries no draws and no bindings, so every unarmed run and every earlier
// mode keeps its exact previous behavior; nothing else is inspected on that
// path. PiP is always inactive: an active stream on a PiP view fails.
//
// The active path requires, in this order:
//  - equipment.active == (view.wallmarks.active && !view.pip)
//  - deferred, shadows.active, hands.active
//  - equipment.generation equal to hands.generation, shadows.generation,
//    wallmarks.generation and nonzero (the equipment stream shares the level
//    generation with hands/shadows/wallmarks)
//  - level_hands::validate(view)
//  - level_skin::validate(equipment) for the immutable mesh rules
//  - equipment.draws and equipmentBindings have equal lengths
//  - empty active stream is legal (zero draws, zero bindings)
//
// Per-draw active rules (for each index i):
//  - equipment.draws[i].object == 1 (separate namespace, real primary slot)
//  - all draws share one common nonzero lifetime
//  - DX12 rules: every mode uses the validated skin layout, 1..4 influences (R4 skinning_N).
//    Vulkan rules: HUD materials take one influence (two on the collect route, vkHud).
//  - Binding validation follows the actual material even in the HUD viewport.
// OGSR equipment support by GPT-6.3 Astra (Codex).
// No names, counts, hardcoded IDs. No producer/GPU changes.
//
// Equipment fields by Nemotron 3 Ultra (NVIDIA, T3 Code)
//
// Author: Nemotron 3 Ultra (NVIDIA, T3 Code)

#include <cstdint>
#include <string>
#include <vector>

#include "level_hands.h"
#include "level_model_surface.h"
#include "level_rules.h"
#include "level_view.h"

namespace level_equipment {
// A PM part's slide window: a non-empty range inside the mesh.
inline bool windowValid(std::uint32_t vertices, std::uint32_t first, std::uint32_t triangles,
    std::uint32_t meshVertices, std::uint32_t meshIndices) noexcept
{
    return vertices != 0u && vertices <= meshVertices && triangles != 0u &&
        static_cast<std::uint64_t>(first) + static_cast<std::uint64_t>(triangles) * 3u <= meshIndices;
}

// Equipment draw-id range base for the skin harvest.
inline constexpr uint32_t kIdBase = 0xf0000000u;

// Bridge policy for main-view history. A restart still resolves the current
// draw set, so a valid native frame can use it as its next predecessor.
enum class HistoryAction { Skip, Cancel, Restart, Resolve };

// Picks the bridge history action for one frame.
inline constexpr HistoryAction historyAction(bool pip, bool canceled, bool native = false,
    bool legacyN7 = false, bool historyValid = false) noexcept
{
    if (pip)
        return HistoryAction::Skip;
    if (canceled)
        return HistoryAction::Cancel;
    return native && !legacyN7 && historyValid ? HistoryAction::Resolve : HistoryAction::Restart;
}

// True for the surface modes equipment draws accept. Under the Vulkan rules vkHud
// is the collect route, which adds HudFlat and Aref; the other route takes neither.
inline bool supports(level_model_surface::Mode mode, bool vkHud = false) noexcept {
    using level_model_surface::Mode;
    if (level_rules::vulkan())
        return mode == Mode::Hud || mode == Mode::Classic || mode == Mode::Flat ||
            (vkHud && (mode == Mode::HudFlat || mode == Mode::Aref));
    return mode == Mode::Hud || mode == Mode::Classic || mode == Mode::Flat || mode == Mode::Aref ||
        mode == Mode::HudFlat || mode == Mode::HudAref || mode == Mode::ScreenFlat || level_model_surface::hudParticle(mode);
}

// Validates the equipment stream of one view and records the failure name.
inline bool validate(const level_view::View& view, std::string& error, bool vkHud = false) {
    const level_skin::Stream& equipment = view.equipment;
    const auto& bindings = view.equipmentBindings;

    // equipment.active must equal (wallmarks.active && !pip)
    const bool expectedActive = view.wallmarks.active && !view.pip;
    if (equipment.active != expectedActive) {
        error = "equipment_active_mismatch";
        return false;
    }

    // Inactive path: generation == 0, draws empty, bindings empty
    if (!equipment.active) {
        if (equipment.generation != 0u) {
            error = "equipment_inactive_generation";
            return false;
        }
        if (!equipment.draws.empty()) {
            error = "equipment_inactive_draws";
            return false;
        }
        if (!bindings.empty()) {
            error = "equipment_inactive_bindings";
            return false;
        }
        return true;
    }

    // Active path requirements
    if (!view.deferred) {
        error = "equipment_without_deferred";
        return false;
    }
    if (!view.shadows.active) {
        error = "equipment_without_active_shadows";
        return false;
    }
    if (!view.hands.active) {
        error = "equipment_without_active_hands";
        return false;
    }
    if (equipment.generation == 0u) {
        error = "equipment_zero_generation";
        return false;
    }
    if (equipment.generation != view.hands.generation) {
        error = "equipment_generation_mismatch_hands";
        return false;
    }
    if (equipment.generation != view.shadows.generation) {
        error = "equipment_generation_mismatch_shadows";
        return false;
    }
    if (equipment.generation != view.wallmarks.generation) {
        error = "equipment_generation_mismatch_wallmarks";
        return false;
    }

    // Validate hands stream
    if (!level_hands::validate(view, error)) {
        return false;
    }

    // Validate equipment skin stream (immutable mesh rules)
    if (!level_skin::validate(equipment)) {
        error = "equipment_stream_invalid";
        return false;
    }

    // Equal lengths for draws and bindings
    if (equipment.draws.size() != bindings.size()) {
        error = "equipment_draws_bindings_length_mismatch";
        return false;
    }

    // Empty active is legal
    if (equipment.draws.empty()) {
        return true;
    }

    // Per-draw validation
    uint32_t commonLifetime = 0u;
    for (size_t i = 0; i < equipment.draws.size(); ++i) {
        const level_skin::Draw& draw = equipment.draws[i];
        const level_model_surface::Binding& binding = bindings[i];

        // object == 1 (separate namespace, real primary slot)
        if (draw.object != 1u) {
            error = "equipment_object_invalid";
            return false;
        }

        // Shared nonzero lifetime
        if (commonLifetime == 0u) {
            commonLifetime = draw.lifetime;
            if (commonLifetime == 0u) {
                error = "equipment_zero_lifetime";
                return false;
            }
        } else if (draw.lifetime != commonLifetime) {
            error = "equipment_lifetime_mismatch";
            return false;
        }

        // Rigid parts use a one-entry palette and joint zero.
        if (!draw.geometry) {
            error = "equipment_null_geometry";
            return false;
        }
        const bool vk = level_rules::vulkan();
        const bool hud = binding.mode == level_model_surface::Mode::Hud ||
            (vk && vkHud && binding.mode == level_model_surface::Mode::HudFlat);
        if (vk) {
            const bool hudMaterial = hud || (vkHud && binding.mode == level_model_surface::Mode::Aref);
            const uint32_t influences = draw.geometry->influences;
            if (hudMaterial && influences != 1u && !(vkHud && influences == 2u)) {
                error = "equipment_influences_not_one";
                return false;
            }
        }

        if (!supports(binding.mode, vkHud)) {
            error = "equipment_binding_mode_unsupported";
            return false;
        }

        if (level_model_surface::hudParticle(binding.mode)) {
            const unsigned expected = binding.mode == level_model_surface::Mode::HudParticleHard ? 1u : 2u;
            if (draw.geometry->influences != expected) {
                error = "equipment_particle_layout";
                return false;
            }
            if (!std::isfinite(binding.hotness) || !std::isfinite(binding.transparency)) {
                error = "equipment_particle_hotness";
                return false;
            }
            for (float v : binding.hudFogPlane)
                if (!std::isfinite(v)) {
                    error = "equipment_particle_fog";
                    return false;
                }
        }
        const size_t replicaRows = draw.geometry->vb.size();
        if (!level_model_surface::validateBinding(binding, hud, replicaRows, false, vk && vkHud)) {
            error = "equipment_binding_invalid";
            return false;
        }
    }

    return true;
}

// Validates the equipment stream without reporting the failure name.
inline bool validate(const level_view::View& view, bool vkHud = false) {
    std::string error;
    return validate(view, error, vkHud);
}

} // namespace level_equipment
