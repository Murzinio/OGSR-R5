#pragma once
// The depth array of the shadowed local lights: one D24S8 layer per volume, the
// physical edge LocalShadows::arrayEdge. A volume renders into the top-left
// edge x edge texels of its layer (layerView), the light accumulation samples
// arrayView. Layout and format follow the DX12 host at d1c6ee9f0,
// r5_native_local_targets.h (R24G8, one slice per volume); R4 renders D24S8
// too (xrRenderPC_R4/r4_rendertarget.cpp:345-348). DX12 allocates all 64
// slices, this array only the volumes it is given.
#include <vulkan/vulkan.h>

#include <cstdint>
#include <vector>

namespace gamevk
{
// Depth array of the shadowed local lights; destroyed with the pass.
// Usage: depth attachment, sampled, transfer source and destination.
class LocalShadowArray
{
public:
    // Allocates one D24S8 layer per volume; edge and layers are fixed.
    LocalShadowArray(VkPhysicalDevice physical, VkDevice device, uint32_t edge, uint32_t layers);
    // Releases the image, memory and views.
    ~LocalShadowArray();
    LocalShadowArray(const LocalShadowArray&) = delete;
    LocalShadowArray& operator=(const LocalShadowArray&) = delete;

    VkImage image() const { return image_; }
    VkImageView arrayView() const { return array_; }                     // 2D array, depth aspect
    VkImageView layerView(uint32_t layer) const { return layers_.at(layer); } // attachment, all aspects
    // Fixed array geometry: texel edge and committed layer count.
    uint32_t edge() const { return edge_; }
    uint32_t layers() const { return static_cast<uint32_t>(layers_.size()); }

    // Full barrier over every layer.
    void transition(VkCommandBuffer command, VkImageLayout from, VkImageLayout to) const;

private:
    // Destroys image, memory and views in dependency order.
    void release() noexcept;

    VkDevice device_;
    uint32_t edge_;
    VkImage image_{};
    VkDeviceMemory memory_{};
    VkImageView array_{};
    std::vector<VkImageView> layers_;
};
}
