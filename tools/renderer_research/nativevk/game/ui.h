// N5.2 bounded per-cycle UI retirement.
#pragma once

#include "vk_game_api.h"
#include "vkwsi.h"

#include <memory>

namespace gamevk
{
// Two-slot retained UI renderer over the presenter frames: texture handles with generations, per-frame draws, and an optional readback capture.
class Ui
{
public:
    // Creates pipelines, slots and the capture config; throws when the RGBA8 sampled/transfer features are missing. Non-copyable with an out-of-line destructor for the pimpl state.
    Ui(VkPhysicalDevice physical, VkDevice device, vk_game::Log log, bool anisotropy);
    ~Ui();
    Ui(const Ui&) = delete;
    Ui& operator=(const Ui&) = delete;

    static constexpr uint32_t slotCount = 2;
    // True when OGSR_VK_GAME_CAPTURE names a capture target.
    bool readbackRequested() const;
    // Claims the frame's slot (fence-waited by the presenter) and clears the per-frame draws; throws on slot reuse.
    void begin(const vkwsi::Frame& frame);
    // Uploads vertices and textures, draws every batch, queues the readback copy, and closes the frame.
    void record(const vkwsi::Frame& frame);
    // Marks the slot submitted after present, arming the capture write on a presented capture frame.
    void submitted(VkResult presentResult, const vkwsi::Frame& frame);
    // Uploads RGBA8 pixels as a generational handle, or null on bad dimensions; throws when the handle space is exhausted.
    vk_game::Texture texture(const uint8_t* pixels, uint32_t width, uint32_t height);
    // Frees the handle's entry for reuse; a stale handle is only counted and logged.
    void release(vk_game::Texture handle);
    // Queues one triangle-list draw, clipped and deduplicated per texture; empty draws and fully clipped batches succeed without recording.
    bool draw(vk_game::Texture handle, const vk_game::Vertex* vertices, uint32_t count, const vk_game::Rect* clip);
    // Arms the stale-handle and slot-reuse lifetime controls; true once the probe sequence passes.
    bool controls();
    // Call after vkDeviceWaitIdle succeeds when retiring a live world surface.
    void retireAfterIdle();
    // Call after the presenter has drained the device, before destroying the device.
    bool shutdown();

private:
    struct State;
    std::unique_ptr<State> state_;
};
}
