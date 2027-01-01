#include "mini_test.h"

#include "../ogsr_engine/Include/level_pip.h"

// CPU tests for the generic second-view sampling bounds kept after the
// scope display resolve removal: inactive means the whole source, and
// only rects fully inside the image are valid.

namespace {
using namespace level_pip;

// Default sampling is inactive, and its empty bounds reject even a full-frame rect.
TEST(LevelPip, SamplingDefaultsInactive) {
    const Sampling sampling{};
    CHECK(!sampling.active);
    CHECK(!validRect(sampling.bounds, 1920, 1080));
}

// Inside and edge-touching rects pass; negative origins, zero sizes, and overflows fail.
TEST(LevelPip, ValidRectAcceptsInsideAndRejectsOutside) {
    CHECK(validRect(Rect{0, 0, 1920, 1080}, 1920, 1080));
    CHECK(validRect(Rect{10, 20, 100, 50}, 1920, 1080));
    CHECK(!validRect(Rect{-1, 0, 100, 50}, 1920, 1080));
    CHECK(!validRect(Rect{0, -1, 100, 50}, 1920, 1080));
    CHECK(!validRect(Rect{0, 0, 0, 50}, 1920, 1080));
    CHECK(!validRect(Rect{1900, 0, 100, 50}, 1920, 1080));
    CHECK(!validRect(Rect{0, 1070, 100, 50}, 1920, 1080));
}
} // namespace
