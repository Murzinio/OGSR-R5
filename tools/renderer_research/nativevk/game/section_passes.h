#pragma once
// The ABI 13 section passes of one frame slot, recorded into World's targets.
// They live apart from world.cpp, whose own Target and Shader types clash with
// gpu_pass.h.

#include <vulkan/vulkan.h>

#include <memory>

#include "world.h"

namespace gamevk
{
class EmissivePass;
class EquipmentPass;
class GrassPass;
class LevelGpu;
class Target;
class WallmarkPass;

// Borrowed attachment views of one frame slot; the caller owns the images.
// colours in COLOR_ATTACHMENT, depth in DEPTH_STENCIL_ATTACHMENT layout
struct SectionViews
{
    VkImageView id{}, albedo{}, position{}, depth{};
    VkExtent2D extent{};
};

// Lazily created grass, equipment, emissive and wallmark passes of one slot.
class SectionPasses
{
public:
    // Stores the devices; subpasses are created on first use.
    SectionPasses(VkPhysicalDevice physical, VkDevice device);
    // Releases the created subpasses.
    ~SectionPasses();

    // Loads and stores every view; barriers around the call are the caller's.
    // sections.meadow must not be null. The slot's previous recording must
    // have finished.
    // Every call returns the draws it recorded (meadow: grass, and LODs in lodDraws).
    uint32_t meadow(VkCommandBuffer command, const FrameSections& sections, const float* view, const float* projection,
        const float* viewProjection, const Textures& levelTextures, const SectionViews& views, uint32_t* lodDraws);
    // sections.equipment must not be null.
    uint32_t equipment(VkCommandBuffer command, const FrameSections& sections, const float* view,
        const float* handsProjection, const Textures& levelTextures, const SectionViews& views);
    // sections.emissive must not be null. accum: RGBA16F in
    // COLOR_ATTACHMENT_OPTIMAL; depth is tested, DEPTH_STENCIL_ATTACHMENT layout.
    uint32_t emissive(VkCommandBuffer command, const FrameSections& sections, const float* viewProjection,
        const Textures& levelTextures, const Target& accum, VkImageView depth);
    // sections.wallmarks must not be null. views.id must be in
    // SHADER_READ_ONLY_OPTIMAL; only albedo is written, depth is tested.
    uint32_t wallmarks(VkCommandBuffer command, const FrameSections& sections, const LevelGpu& level,
        const Textures& levelTextures, const SectionViews& views);

private:
    VkPhysicalDevice physical_;
    VkDevice device_;
    std::unique_ptr<GrassPass> grass_;
    std::unique_ptr<EquipmentPass> equipment_;
    std::unique_ptr<EmissivePass> emissive_;
#ifdef R5VK_PLANTED
    std::unique_ptr<EmissivePass> addedEmissive_;
#endif
    std::unique_ptr<WallmarkPass> wallmarks_;
};
}
