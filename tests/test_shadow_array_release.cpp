// When the lamp shadow array of the other preset size is released (level_local.h). Claude Sonnet 5.6 (claude-sonnet-5-6).
#include "mini_test.h"

#include "../ogsr_engine/Include/level_local.h"

using level_local::releaseArray;

TEST(ShadowArray, ReleasedWhenTheOtherSizeIsUsedAndTheGpuIsDone)
{
    CHECK(releaseArray(true, false, true, 7, 7));
    CHECK(releaseArray(true, false, true, 7, 9));
}

TEST(ShadowArray, Kept)
{
    CHECK(!releaseArray(false, false, true, 0, 9)); // not allocated
    CHECK(!releaseArray(true, true, true, 7, 9));   // another view uses it
    CHECK(!releaseArray(true, false, false, 7, 9)); // a frame without lamp shadows
    CHECK(!releaseArray(true, false, true, 10, 9)); // the GPU still reads it
}
