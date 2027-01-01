// Needs R5 Vulkan headers or sources (side.h); empty on a tree without them. Gate by claude-sonnet-5-6.
#include "side.h"
#if R5T_VULKAN
// HUD models loading with the ordinary material on the Vulkan route: listed and inherited keys match case-insensitively, everything else keeps the flag.
#include "mini_test.h"
#include "../ogsr_engine/Include/vk_prefetch_hud.h"
#include <string>
#include <vector>

namespace {
// The engine hands over one merged section: its own lines and the parent's.
const std::vector<std::string> keys{
    "actors\\stalker", // the section's own line
    "weapons\\ak74\\wpn_ak74_hud", // inherited from [prefetch_visuals_weapons]
    "weapons\\val\\wpn_val_hud.ogf"};

bool rule(bool vulkan, bool prefetch, bool hud, const char* model) {
    return vk_prefetch_hud::loadWithoutHudFlag(
        vulkan, prefetch, hud, keys, [](const std::string& k) { return std::string_view(k); }, model);
}

// Listed and inherited models (any case, with or without .ogf) load without the flag.
VK_TEST(VkPrefetchHud, ListedAndInheritedModelsLoadWithoutTheFlag) {
    CHECK(rule(true, true, true, "weapons\\ak74\\wpn_ak74_hud"));
    CHECK(rule(true, true, true, "Weapons\\AK74\\WPN_AK74_HUD"));
    CHECK(rule(true, true, true, "actors\\stalker.ogf"));
}

// Unlisted suffixes, non-HUD models and hands keep the flag.
VK_TEST(VkPrefetchHud, OtherModelsKeepTheFlag) {
    CHECK(!rule(true, true, true, "weapons\\ak74\\wpn_ak74_hud_2"));
    CHECK(!rule(true, true, true, "weapons\\ak74\\wpn_ak74"));
    CHECK(!rule(true, true, true, "weapons\\hands\\wpn_hand_01"));
}

// A key written with an extension matches nothing: R4 finds no "<key>.ogf" and prefetches nothing.
VK_TEST(VkPrefetchHud, AKeyWrittenWithAnExtensionMatchesNothing) {
    CHECK(!rule(true, true, true, "weapons\\val\\wpn_val_hud"));
    CHECK(!rule(true, true, true, "Weapons\\Val\\WPN_VAL_HUD"));
    CHECK(!rule(true, true, true, "weapons\\val\\wpn_val_hud.ogf"));
}

// Without prefetch, without HUD load or off the Vulkan route, nothing changes.
VK_TEST(VkPrefetchHud, NoPrefetchNoHudLoadOrR4RouteChangesNothing) {
    CHECK(!rule(true, false, true, "weapons\\ak74\\wpn_ak74_hud"));
    CHECK(!rule(true, true, false, "weapons\\ak74\\wpn_ak74_hud"));
    CHECK(!rule(false, true, true, "weapons\\ak74\\wpn_ak74_hud"));
}
} // namespace
#endif
