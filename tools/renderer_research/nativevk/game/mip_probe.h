// One-shot mip sampler probe for the N4 texture path. Uploads a synthetic
// 4x4 RGBA8 / RGBA8_SRGB full mip chain through gamevk::Textures, samples
// every level and wrap position from a compute shader and logs exactly 12
// VKMIP lines for the independent Python oracle. Errors throw
// std::runtime_error; nothing is logged through vk_game::Log when it is null.
#pragma once
#include "vk_game_api.h"

#include <vulkan/vulkan.h>

namespace gamevk
{
// Samples every mip level and wrap position of the synthetic chain and logs
// 12 VKMIP lines; throws std::runtime_error on any Vulkan failure.
void probeMips(VkPhysicalDevice physical, VkDevice device, VkQueue queue, uint32_t family, vk_game::Log log);
}