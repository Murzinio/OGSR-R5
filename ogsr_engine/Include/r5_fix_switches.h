#pragma once

// N9: one off switch per performance fix, for measuring and for finding a fault within one start.
// -r5_fix_off name1,name2 sets them at start and the console command r5_fix_off at any time, both only
// with -r5_diag. The main thread takes the mask once per frame, before anything of the frame is collected;
// the finished view carries it (level_view::View::fixOff) and recording answers from that copy. A fix that
// is off runs the code from before the fix. The frame CSV column fix_off holds the mask. Std only (unit
// tested).
// Author: Claude Sonnet 5.6 (claude-sonnet-5-6).

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <string>
#include <string_view>

// The fixes. A name's place in this list is its bit in the CSV column fix_off: removing a name moves the
// later ones, so a CSV is read with the list of its own build. A new fix goes to the end.
// render_thread acts between two frames, not per view, and only with -r5_render_thread= (dx10HW.cpp).
#define R5_FIX_SWITCHES(X) \
    X(draw_prepare) \
    X(draw_delta) \
    X(pose_share) \
    X(opaque_ps) \
    X(mesh_reuse) \
    X(list_checks) \
    X(mesh_gpu) \
    X(tonemap_once) \
    X(post_repairs) \
    X(leftovers) \
    X(gpu_scene) \
    X(lamp_masks) \
    X(ui) \
    X(gpu_motion) \
    X(keep_objects) \
    X(temporal_fetch) \
    X(resolve_copy) \
    X(wallmark_skin) \
    X(caster_once) \
    X(shadow_proof) \
    X(render_thread) \
    X(volume_filter) \
    X(manowar_direct) \
    X(static_early) \
    X(sun_static_early)

namespace r5_fix_switches
{
#define R5_FIX_ID(id) id,
#define R5_FIX_NAME(id) #id,
enum class Fix : unsigned { R5_FIX_SWITCHES(R5_FIX_ID) count };
inline constexpr std::string_view kNames[] = {R5_FIX_SWITCHES(R5_FIX_NAME)};
#undef R5_FIX_ID
#undef R5_FIX_NAME

using Mask = std::uint32_t; // bit i: fix i is off
static_assert(std::size(kNames) <= 32);
inline constexpr Mask kAll = static_cast<Mask>((1ull << std::size(kNames)) - 1u);
inline constexpr Mask bit(Fix fix) noexcept { return Mask{1} << static_cast<unsigned>(fix); }

// Names separated by commas or spaces, or "all" or "none". False when a name is unknown; mask is
// then left as it was.
inline bool parse(std::string_view text, Mask& mask) noexcept
{
    constexpr std::string_view separators = ", \t";
    Mask found = 0;
    for (std::size_t at = text.find_first_not_of(separators); at != std::string_view::npos;)
    {
        const std::size_t end = text.find_first_of(separators, at);
        const std::string_view name = text.substr(at, end == std::string_view::npos ? end : end - at);
        Mask one = name == "all" ? kAll : 0u;
        for (std::size_t i = 0; i < std::size(kNames); ++i)
            if (name == kNames[i])
                one = Mask{1} << i;
        if (one == 0 && name != "none")
            return false;
        found |= one;
        at = end == std::string_view::npos ? end : text.find_first_not_of(separators, end);
    }
    mask = found;
    return true;
}

// The names of a mask, comma separated; "none" for an empty one.
inline std::string format(Mask mask)
{
    std::string out;
    for (std::size_t i = 0; i < std::size(kNames); ++i)
        if (mask & (Mask{1} << i))
            out.append(out.empty() ? "" : ",").append(kNames[i]);
    return out.empty() ? "none" : out;
}

namespace detail
{
inline std::atomic<Mask> requested{0}; // what the command line or the console asks for
inline std::atomic<Mask> frame{0};     // the running frame's
inline std::atomic<Mask> forced{0};    // kept off for the whole run by a diagnostic
inline thread_local const Mask* view = nullptr; // the view this thread records
} // namespace detail

inline Mask requested() noexcept { return detail::requested.load(std::memory_order_relaxed); }
inline void request(Mask mask) noexcept { detail::requested.store(mask, std::memory_order_relaxed); }

// Main thread, once per frame, before anything of the frame is collected.
inline void takeFrame() noexcept
{
    detail::frame.store(requested() | detail::forced.load(std::memory_order_relaxed), std::memory_order_relaxed);
}

// Fixes that a diagnostic keeps off for the whole run (the full mesh check needs the list checks back):
// part of every frame's mask, so that the CSV says what ran. Replaces the earlier set; takes effect at once.
inline void force(Mask mask) noexcept
{
    detail::forced.store(mask, std::memory_order_relaxed);
    detail::frame.fetch_or(mask, std::memory_order_relaxed);
}

// The mask off() answers from on this thread.
inline Mask current() noexcept { return detail::view ? *detail::view : detail::frame.load(std::memory_order_relaxed); }

inline bool off(Fix fix) noexcept { return (current() & bit(fix)) != 0; }

// For the code that records a finished view: off() answers from the view's mask until the scope ends.
class ViewScope
{
public:
    explicit ViewScope(Mask mask) noexcept : mask_(mask), previous_(detail::view) { detail::view = &mask_; }
    ~ViewScope() { detail::view = previous_; }
    ViewScope(const ViewScope&) = delete;
    ViewScope& operator=(const ViewScope&) = delete;

private:
    Mask mask_;
    const Mask* previous_;
};
} // namespace r5_fix_switches
