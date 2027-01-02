#pragma once
// Names of the GPU passes of one R5 frame, for both R5 renderers. DX12 times them behind
// -r5_gpu_timers (docs/dx12/GPU_TIMERS.md says what is in each); Vulkan uses the same list later.
//
// Every GPU command of a level frame lies in exactly one of these. `rest` is the named remainder:
// whatever is not in another pass. The values index the timing columns, so add new passes at the end
// of their group only together with the documentation.
//
// Author: Claude Sonnet 5.6 (claude-sonnet-5-6, Claude Code), 1 January 2027.

#include <cstddef>

namespace r5_gpu
{
// X(enumerator, column name)
#define R5_GPU_PASSES(X) \
    X(rest, "rest") \
    X(sky, "sky") \
    X(gbuffer_static, "gbuffer_static") \
    X(gbuffer_models, "gbuffer_models") \
    X(grass, "grass") \
    X(wallmarks, "wallmarks") \
    X(sun_near, "sun_near") \
    X(sun_mid, "sun_mid") \
    X(sun_far, "sun_far") \
    X(wet, "wet") \
    X(lamp_shadows, "lamp_shadows") \
    X(lights, "lights") \
    X(cones, "cones") \
    X(sun_volumetric, "sun_volumetric") \
    X(emissive, "emissive") \
    X(resolve, "resolve") \
    X(ssr, "ssr") \
    X(forward, "forward") \
    X(forward_convert, "forward_convert") \
    X(particles, "particles") \
    X(volumetric_combine, "volumetric_combine") \
    X(distortion, "distortion") \
    X(post_exposure, "post_exposure") \
    X(velocity, "velocity") \
    X(post_temporal, "post_temporal") \
    X(post_display, "post_display") \
    X(post_shafts, "post_shafts") \
    X(lens, "lens") \
    X(post_blur, "post_blur") \
    X(post_bloom, "post_bloom") \
    X(post_dof, "post_dof") \
    X(post_grade, "post_grade") \
    X(final_copy, "final_copy") \
    X(ui, "ui")

enum class Pass : unsigned
{
#define R5_GPU_PASS_ID(id, name) id,
    R5_GPU_PASSES(R5_GPU_PASS_ID)
#undef R5_GPU_PASS_ID
        count
};

inline constexpr std::size_t kPassCount = static_cast<std::size_t>(Pass::count);

inline constexpr const char* kPassNames[kPassCount] = {
#define R5_GPU_PASS_NAME(id, name) name,
    R5_GPU_PASSES(R5_GPU_PASS_NAME)
#undef R5_GPU_PASS_NAME
};

inline constexpr const char* name(Pass pass) { return kPassNames[static_cast<std::size_t>(pass)]; }

// Main view and scope view.
inline constexpr unsigned kViews = 2;
} // namespace r5_gpu
