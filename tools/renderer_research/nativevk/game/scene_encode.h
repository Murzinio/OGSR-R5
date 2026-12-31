#pragma once
// ABI 14 "Scene encoding": pow(max(c, 0), 1/2.2) on the scene, in place, once
// per view with a display section, after sky and fog and before the first
// forward or blended draw (also when both are empty). One per frame slot.
// Author: Claude Sonnet 5.6 (claude-sonnet-5-6, Claude Code).
#include <vulkan/vulkan.h>

#include <memory>

#include "gpu_pass.h"

namespace gamevk
{
// Copies the linear scene to scratch before drawing the encoded image back into the original target.
class SceneEncode
{
public:
    // Creates the encoder for the scene attachment format.
    SceneEncode(VkPhysicalDevice physical, VkDevice device, VkFormat scene);
    // Releases the encoder and scratch target after recorded work has retired.
    ~SceneEncode();
    // Keep one owner for the encoder's Vulkan resources.
    SceneEncode(const SceneEncode&) = delete;
    SceneEncode& operator=(const SceneEncode&) = delete;

    // scene: transfer source usage, COLOR_ATTACHMENT_OPTIMAL before and after.
    // The slot's previous recording must have finished.
    void record(VkCommandBuffer command, VkImage scene, VkImageView view, VkExtent2D extent);

private:
    struct State;
    std::unique_ptr<State> state_;
};
}
