// N6.3 flat UI display pass by Gemini 4 Hydrogen (Medium), December 2026.
// N6.3 reticle Bresenham line rasterization option by Gemini 4 Hydrogen (Medium), December 2026.
#pragma once

#include "level_ui.h"
#include "vk_game_api.h"
#include "vkwsi.h"

#include <memory>

namespace gamevk
{
// Records flat UI draws and owns the slot-local uploads and optional image readbacks.
class Flat
{
public:
    // Creates the UI pass with the line and sampler features already enabled on the device.
    Flat(VkPhysicalDevice physical, VkDevice device, vk_game::Log log, bool bresenhamLines = false,
        bool anisotropy = false); // the device has samplerAnisotropy enabled
    // Releases the UI GPU resources after all frames using them retire.
    ~Flat();
    // Keep one owner for the flat pass and its capture state.
    Flat(const Flat&) = delete;
    Flat& operator=(const Flat&) = delete;

    // Records the UI frame using its retired slot and prepares the requested capture copies.
    void record(const vkwsi::Frame& frame, const level_ui::Frame& ui, level_ui::Result& result);
    // Consumes this frame's pending capture after the caller waits for GPU completion.
    void finishAfterWait(const vkwsi::Frame& frame, level_ui::Result& result);

private:
    struct State;
    std::unique_ptr<State> state_;
};
}
