#pragma once

// level_wind_motion.h: last frame's wind and grass benders for the native
// velocity target. The shaders are in level_wind_motion_shader.h.
//
// Author: Claude Opus 5.6 (Claude Code)

#include <algorithm>
#include <cmath>
#include <iterator>
#include <type_traits>

namespace level_wind_motion
{

// R4 wind_params_old, ssfx_wind_anim_old and benders_pos_old. The wind setup
// words and the bender count have no old value in R4; both frames use the current ones.
struct Previous
{
    float direction = 0;
    float velocity = 0;
    float anim[3]{};
    float benders[32][4]{};
};

// Snapshot only the shader-visible grass fields before the next update.
template <class Current, class History>
void snapshotBenders(const Current& current, History& history)
{
    static_assert(std::extent_v<decltype(current.pos)> == std::extent_v<decltype(history.pos)>);
    static_assert(std::extent_v<decltype(current.dir)> == std::extent_v<decltype(history.dir)>);
    std::copy(std::begin(current.pos), std::end(current.pos), std::begin(history.pos));
    std::copy(std::begin(current.dir), std::end(current.dir), std::begin(history.dir));
}

// True when direction, velocity, anim and benders are all finite.
inline bool valid(const Previous& previous) noexcept
{
    if (!std::isfinite(previous.direction) || !std::isfinite(previous.velocity))
        return false;
    for (float word : previous.anim)
        if (!std::isfinite(word))
            return false;
    for (const auto& row : previous.benders)
        for (float word : row)
            if (!std::isfinite(word))
                return false;
    return true;
}

} // namespace level_wind_motion
