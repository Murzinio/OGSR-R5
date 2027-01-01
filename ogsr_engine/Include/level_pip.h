#pragma once
// Portable second-view sampling bounds (generic view support). Self-contained
// (C++ standard library only). The second view keeps its own culling, targets,
// history and exposure; only its scissor bounds are modelled here. The scope
// display resolve that consumed these bounds is removed.

#include <cstdint>

namespace level_pip {

// Second-view scissor bounds in source pixels; inactive means full source.
struct Rect {
    int x = 0;
    int y = 0;
    int width = 0;
    int height = 0;
};

// Per-view sampling bounds carried across the bridge: the second view's
// scissor rect in source pixels, filled by the producer from the renderer's
// own rect. Inactive means the whole source.
struct Sampling {
    bool active = false;
    Rect bounds{};
};

// True when the whole rect lies inside the source image.
inline bool validRect(const Rect& r, int imageWidth, int imageHeight) {
    return r.width > 0 && r.height > 0 && r.x >= 0 && r.y >= 0 &&
           r.x + r.width <= imageWidth && r.y + r.height <= imageHeight;
}

} // namespace level_pip
