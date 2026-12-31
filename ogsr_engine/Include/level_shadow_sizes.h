#pragma once
// Sun shadow-map edge sizes for the native targets and the stream validator.
// The two near cascades share one edge; supported() accepts only the six
// sizes the engine shadow-size token allows. An unchanged default marks a
// disabled stream. Reference captures retain their original dimensions and
// never consume preview-only readbacks.
#include <cstdint>

namespace level_shadow
{
// Near/far cascade edges.
struct SunSizes
{
    uint32_t nearEdge = 2048;
    uint32_t farEdge = 1024;

    // True for the six console token sizes.
    static constexpr bool supported(uint32_t edge) noexcept
    {
        return edge == 1024 || edge == 1536 || edge == 2048 ||
            edge == 2560 || edge == 3072 || edge == 4096;
    }

    // Cascade edge by index: near, near, far, else none.
    constexpr uint32_t edge(uint32_t index) const noexcept
    {
        return index < 2 ? nearEdge : index == 2 ? farEdge : 0;
    }

    // Both edges are token sizes.
    constexpr bool valid() const noexcept { return supported(nearEdge) && supported(farEdge); }
    // Equal edges compare equal.
    constexpr bool operator==(const SunSizes&) const noexcept = default;
};
}
