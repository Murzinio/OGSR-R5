#pragma once
// R4's bullet tracers (ABI 14 Display::tracers), over the final image before the
// UI: blend one/one, no culling, no depth buffer; the shader clips against the
// G-buffer position. One per frame slot.
// Author: Claude Sonnet 5.6 (claude-sonnet-5-6, Claude Code).

#include <vulkan/vulkan.h>

#include <memory>

#include "vk_frame.h"

namespace gamevk
{
class Textures;

// Borrows the tracer vertices, camera transforms and attachments consumed during recording.
struct TracerInputs
{
    const vk_frame::TracerBatch* batch = nullptr;
    const Textures* frameImages = nullptr; // by Frame::images index; its sampler is smp_base
    VkImageView position = VK_NULL_HANDLE; // SHADER_READ_ONLY_OPTIMAL
    const float* viewProjection = nullptr; // the packet's, row vectors, not shifted
    const float* view = nullptr;           // the packet's view matrix
    VkImageView output = VK_NULL_HANDLE;   // BGRA8, COLOR_ATTACHMENT_OPTIMAL, loaded
    VkExtent2D extent{};
};

// Records additive tracers over the final image before UI using this slot's upload.
class TracerPass
{
public:
    // Creates the pipeline and upload owner for one slot.
    TracerPass(VkPhysicalDevice physical, VkDevice device);
    // Releases tracer resources after the slot's submission retires.
    ~TracerPass();
    // Keep one owner for the pipeline and upload storage.
    TracerPass(const TracerPass&) = delete;
    TracerPass& operator=(const TracerPass&) = delete;

    // Outside rendering; the previous recording must have finished.
    void record(VkCommandBuffer command, const TracerInputs& inputs);

private:
    struct State;
    std::unique_ptr<State> state_;
};
}
