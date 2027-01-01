#pragma once
// The Sun and Local sections of one frame slot: the sun cascades
// (sun_shadow.h), the local shadow maps (local_shadows.h) and the light
// accumulation (local_lights.h) that replaces the unshadowed PSAccum of
// deferred_lighting.cpp. One instance per frame in flight.
// Author: Claude Sonnet 5.6 (claude-sonnet-5-6, Claude Code).

#include <vulkan/vulkan.h>

#include <memory>

#include "local_lights.h"
#include "local_shadows.h"
#include "sun_shadow.h"

#include <functional>

namespace gamevk
{
// Owns the shadow and light accumulation passes for a single frame slot.
class LightStage
{
public:
    // Initializes the slot's caster and accumulation passes on the supplied device.
    LightStage(VkPhysicalDevice physical, VkDevice device);
    // Releases the owned resources after the caller has retired their GPU use.
    ~LightStage();
    // Keep a single owner for this object's Vulkan resources.
    LightStage(const LightStage&) = delete;
    LightStage& operator=(const LightStage&) = delete;

    // accumulation.sun and .local choose what is drawn; their depth maps are
    // filled here from casters. The returned RGBA16F image holds the
    // accumulated light in TRANSFER_SRC_OPTIMAL. The same command buffer
    // lifetime rules as the three passes. Throws on failure.
    // With emissive, the sun is accumulated first, then emissive draws over
    // it (no blend), then the local lights are added: R4's order
    // (accum_direct_blend r4_R_render.cpp:716, emissive :736, lights :786).
    // emissive gets accum in COLOR_ATTACHMENT_OPTIMAL and must leave it so.
    VkImage record(VkCommandBuffer command, const CasterInputs& casters, LocalLightInputs accumulation,
        VkExtent2D extent, const std::function<void(VkCommandBuffer, const Target&)>& emissive = {});

private:
    VkPhysicalDevice physical_;
    VkDevice device_;
    SunShadowPass sun_;
    LocalShadowPass local_;
    LocalLightPass lights_;
    std::unique_ptr<LocalLightPass> added_; // local lights over the emissive draws
    std::unique_ptr<LocalShadowArray> array_;
    std::unique_ptr<Target> accum_;
};
}
