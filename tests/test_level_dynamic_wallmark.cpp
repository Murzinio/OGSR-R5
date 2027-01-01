// Needs R5 DX12 headers or sources (side.h); empty on a tree without them. Gate by claude-sonnet-5-6.
#include "side.h"
#if R5T_DX12

#include <limits>
#include "mini_test.h"

#include "../ogsr_engine/Include/level_dynamic_wallmark.h"

// Accept a contiguous textured triangle stream and reject malformed batch ranges, textures or vertices.
TEST(LevelDynamicWallmark, ValidateRequiresContiguousTexturedTriangleBatches) {
    level_dynamic_wallmark::Stream s{};
    CHECK(!level_dynamic_wallmark::validate(s));
    s.vertices.resize(9);
    level_dynamic_wallmark::Batch b;
    b.count = 3;
    b.texture = std::make_shared<level_post_pp::NoiseImage>();
    s.batches.push_back(b);
    b.first = 3;
    b.count = 6;
    s.batches.push_back(b);
    CHECK(level_dynamic_wallmark::validate(s));
    s.batches[1].first = 6;
    CHECK(!level_dynamic_wallmark::validate(s));
    s.batches[1].first = 3;
    s.batches[1].count = 3;
    CHECK(!level_dynamic_wallmark::validate(s));
    s.batches[1].count = 6;
    s.batches[0].texture.reset();
    CHECK(!level_dynamic_wallmark::validate(s));
    s.batches[0].texture = s.batches[1].texture;
    s.bloodScale[0] = std::numeric_limits<float>::infinity();
    CHECK(!level_dynamic_wallmark::validate(s));
}
#endif
