#pragma once
// Flat UI bridge: native game UI capture handed to the Vulkan collector.

#include <cstdint>
#include <vector>

#include "../../Include/level_ui.h"
#include "../../Include/vk_game_api.h"

namespace vk_game
{
struct FlatScene;
}

namespace vk_flat
{
// True when flat UI capture is armed for the collector.
bool enabled();
// True when a menu overlay is open and needs compositing.
bool menuOpen();
// True when the given device frame is the selected UI source.
bool selected(uint32_t dev);
// Submits a native scene to the flat collector; false when the collector is down.
bool submitNative(const vk_game::FlatScene* scene);
// Drains the reference UI queue; call after the last submit of a frame.
bool finishReference();
// -vk_collect: the game UI of this device frame for Input::ui instead of flatFrame.
// flat borrows from the other members; keep the object until the frame is submitted.
struct CollectedUi
{
    level_ui::Frame frame;
    std::vector<vk_game::FlatImage> images;
    std::vector<vk_game::FlatDraw> draws;
    vk_game::FlatFrame flat{};
};
// False when no game UI capture is open or it failed; the capture is closed either way.
bool takeCollected(CollectedUi& out);
// Console save thumbnail (opt-in -vk_live + -level_ui only).
// queueSave owns the requested absolute .dds path until the next game world frame consumes it once.
// false (and a sticky LEVELUI error) for a duplicate pending request or an invalid name.
bool queueSave(const char* name);
// Level unload: a still pending save can no longer be satisfied and fails the run.
void retire();
// Releases flat UI state; call on renderer unload.
void shutdown();
} // namespace vk_flat
