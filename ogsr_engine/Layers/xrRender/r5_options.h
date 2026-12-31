// Native-only rendering substitutes supported values without overwriting saved console settings.
#pragma once

#include "../xrRenderDX10/level_live_mode.h"
#include "../xrRenderPC_R4/level_interactive.h"

namespace r5_options
{
inline constexpr float kDepthScale = 1.00001f; // xrRender_console.cpp default r2_ls_depth_scale
inline constexpr float kDepthBias = -0.00005f; // and r2_ls_depth_bias

// Caches whether the selected native-only path uses supported defaults.
inline bool substitute() noexcept
{
    static const bool value = level_interactive::nativeOnly() && !r5::legacyN7Mode();
    return value;
}

// Returns the effective setting for this renderer without changing the saved value.
template <typename T>
inline T pick(T player, T supported) noexcept
{
    return substitute() ? supported : player;
}
} // namespace r5_options
