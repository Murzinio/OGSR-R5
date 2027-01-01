// Which R5 renderer's headers this tree has, for test cases that need an API only one side has.
// Both are 1 in a joined tree. Shared headers then start with DX12's rules (level_rules.h), so a case that
// checks Vulkan behaviour is declared with VK_TEST, which holds Vulkan's rules while it runs.
// Author: claude-sonnet-5-6; VK_TEST by claude-sonnet-5-6 (worker E)
#pragma once
#if __has_include("../ogsr_engine/Include/level_ambient_seed.h")
#define R5T_DX12 1
#else
#define R5T_DX12 0
#endif
#if __has_include("../ogsr_engine/Include/vk_frame.h")
#define R5T_VULKAN 1
#else
#define R5T_VULKAN 0
#endif

#include "mini_test.h"
#if __has_include("../ogsr_engine/Include/level_rules.h")
#include "../ogsr_engine/Include/level_rules.h"

namespace r5t {
// Selects Vulkan's shared-header rules for one scope and restores the previous ones.
struct VulkanRules {
    const bool previous = level_rules::vulkan();
    VulkanRules() { level_rules::select(true); }
    ~VulkanRules() { level_rules::select(previous); }
};
} // namespace r5t

#define VK_TEST(suite, name)                                                                   \
    static void MINI_CAT(VkTest_##suite##_##name, _body)();                                    \
    TEST(suite, name) { const r5t::VulkanRules rules; MINI_CAT(VkTest_##suite##_##name, _body)(); } \
    static void MINI_CAT(VkTest_##suite##_##name, _body)()
#endif
