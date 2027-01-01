#pragma once
// Sun shadow depth: three cascades drawn by caster_recorder.h. Cascade
// transforms and model wvp matrices are used as given: no fit, bias or texel
// adjustment. State follows R4 and the DX12 host at d1c6ee9f0
// (E:/Programming Projects/OGSR-dx12-native-level,
// ogsr_engine/Layers/xrRenderDX10); citations are in caster_recorder.cpp.

#include <vulkan/vulkan.h>

#include <cstdint>
#include <memory>

#include "caster_recorder.h"

namespace gamevk
{
class Target;

// Borrowed inputs for one sun shadow recording; the caller keeps them alive.
struct SunCasters
{
    const vk_frame::SunShadows* sun = nullptr;
    const vk_frame::Wind* wind = nullptr; // required when a cascade has trees
    const vk_frame::Mesh* meshes = nullptr; // Frame::meshes
    uint32_t meshCount = 0;
    const LevelGpu* level = nullptr;
    const Textures* levelTextures = nullptr; // by level texture ID
    const Textures* frameImages = nullptr;   // by Frame::images index; may be null
    // R4's r_smap_2side (on by default): opaque level casters cull nothing.
    // The frame has no field for it; the caller passes R4's flag.
    bool twoSidedStatic = true;
};

// Owns the three cascade depth targets and records them through a shared recorder.
class SunShadowPass
{
public:
    // Creates empty cascade slots; targets are allocated on first record.
    SunShadowPass(VkPhysicalDevice physical, VkDevice device);
    // Releases the cascade targets.
    ~SunShadowPass();
    SunShadowPass(const SunShadowPass&) = delete;
    SunShadowPass& operator=(const SunShadowPass&) = delete;

    // The frame must have passed vk_frame::validate against this level and
    // these textures. The command buffer must have finished executing before
    // the next record and before destruction. Throws on Vulkan failure.
    void record(VkCommandBuffer command, const SunCasters& casters);

    // D24S8, in DEPTH_STENCIL_READ_ONLY_OPTIMAL after the recorded commands.
    const Target& cascade(uint32_t index) const;

private:
    struct State;
    std::unique_ptr<State> state_;
};
}
