#pragma once
// Which R5 renderer's contract the shared level headers apply. The two renderers accept different
// inputs (limits, influence counts, shader pairs) and check different amounts, so a shared header
// holds both and asks here. A tree with one renderer starts with its rules; a joined tree starts
// with DX12's, and the Vulkan startup selects Vulkan's before it reads any level data.
// Author: claude-sonnet-5-6

#include <atomic>

namespace level_rules {

// True for a tree that holds only the Vulkan headers; the same choice as tests/side.h.
#if __has_include("vk_frame.h") && !__has_include("level_ambient_seed.h")
inline constexpr bool kVulkanTree = true;
#else
inline constexpr bool kVulkanTree = false;
#endif

namespace detail {
inline std::atomic<bool> selectedVulkan{kVulkanTree};
}

// True while the Vulkan rules are in force.
inline bool vulkan() noexcept { return detail::selectedVulkan.load(std::memory_order_relaxed); }

// Chooses the rules; called once, at renderer startup.
inline void select(bool vulkanRenderer) noexcept { detail::selectedVulkan.store(vulkanRenderer, std::memory_order_relaxed); }

} // namespace level_rules
