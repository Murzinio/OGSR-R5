#pragma once
// Animated (.seq) level textures: every frame is an ordinary catalog image and a lookup of the
// sequence's base id is redirected to the frame R4 binds at the same time.
// Pure std, covered by tests/test_level_texture_anim.cpp.
#include <cstdint>
#include <numeric>
#include <vector>

#include "texture_meta.h"

namespace level_texture {

// One .seq animation over catalog images.
struct Animation {
    std::uint32_t base = 0;
    std::uint32_t msPerFrame = 0;
    bool cycled = false;
    std::vector<std::uint32_t> frames; // image ids in .seq order
};

// A sequence animates only if every frame is usable; otherwise its static image stays.
template <typename Frames, typename Usable>
bool allFrames(const Frames& frames, Usable usable) {
    for (const auto& frame : frames)
        if (!usable(frame))
            return false;
    return true;
}

class Animations {
public:
    // Drops every animation; lookups become identity.
    void clear() {
        list_.clear();
        map_.clear();
    }

    // count = number of images in the table. False leaves the set unchanged.
    bool add(std::uint32_t count, const Animation& animation) {
        if (animation.base >= count || animation.msPerFrame == 0 || animation.frames.empty())
            return false;
        for (const std::uint32_t frame : animation.frames)
            if (frame >= count)
                return false;
        if (map_.size() != count) {
            map_.resize(count);
            std::iota(map_.begin(), map_.end(), 0u);
        }
        list_.push_back(animation);
        return true;
    }

    // Redirects each base id to the frame bound at this time. True when any id now maps elsewhere.
    bool select(std::uint32_t timeMs) {
        bool changed = false;
        for (const Animation& animation : list_) {
            std::uint32_t frame = 0;
            if (texture_meta::sequenceFrameIndex(timeMs, animation.msPerFrame,
                    animation.frames.size(), animation.cycled, frame) &&
                map_[animation.base] != animation.frames[frame]) {
                map_[animation.base] = animation.frames[frame];
                changed = true;
            }
        }
        return changed;
    }

    // The current image for an id: the frame, or the id itself.
    std::uint32_t map(std::uint32_t id) const { return id < map_.size() ? map_[id] : id; }

private:
    std::vector<Animation> list_;
    std::vector<std::uint32_t> map_;
};

} // namespace level_texture
