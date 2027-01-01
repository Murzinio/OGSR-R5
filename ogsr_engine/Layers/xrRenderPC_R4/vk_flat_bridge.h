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
// True while a healthy menu-frame UI capture is open.
bool menuOpen();
// True when this device frame is sampled for the archive.
bool selected(uint32_t dev);
// Closes this frame's UI capture and submits it with the scene (null for a menu).
// True when flat is off; false on capture, validation, submit or archive failure.
bool submitNative(const vk_game::FlatScene* scene);
// Closes the open capture on the R4 reference path; renders and archives the sample when selected.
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
