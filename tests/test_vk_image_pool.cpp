// Needs R5 Vulkan headers or sources (side.h); empty on a tree without them. Gate by claude-sonnet-5-6.
#include "side.h"
#if R5T_VULKAN
// Retained light-image pool: reuse, the 768 MB cap and what may be dropped.
#include "mini_test.h"
#include "../ogsr_engine/Include/vk_image_pool.h"

namespace {
using Pool = vk_image_pool::Pool<int>;

std::shared_ptr<void> image() { return std::make_shared<int>(0); }

// An image with no live users stays findable; unknown keys stay missing.
VK_TEST(VkImagePool, AnImageThatLeftEverySetIsFoundAgain) {
    Pool pool;
    {
        const auto held = image();
        pool.use(1, 10, held);
        pool.trim(100);
    }
    CHECK(pool.find(1) != nullptr);
    CHECK(pool.find(2) == nullptr);
    CHECK_EQ(pool.items.size(), 1u);
}

// Over the cap the oldest unused entry is dropped first; a reused entry is newest.
VK_TEST(VkImagePool, OverTheCapTheOldestUnusedGoesFirst) {
    Pool pool;
    for (int key = 1; key <= 3; ++key)
        pool.use(key, 10, image());
    pool.use(1, 10, std::shared_ptr<void>(pool.find(1))); // 1 is used again: 2 is the oldest
    CHECK_EQ(pool.bytes, 30u);
    pool.trim(20);
    CHECK(pool.find(2) == nullptr);
    CHECK(pool.find(1) != nullptr);
    CHECK(pool.find(3) != nullptr);
    CHECK_EQ(pool.bytes, 20u);
    CHECK_EQ(pool.dropped, 1u);
    pool.trim(10);
    CHECK(pool.find(3) == nullptr);
    CHECK(pool.find(1) != nullptr);
}

// Held images survive the trim even over the cap; only unheld bytes count as dropped.
VK_TEST(VkImagePool, AHeldImageIsNeverDropped) {
    Pool pool;
    const auto first = image(), second = image();
    pool.use(1, 10, first);
    pool.use(2, 10, second);
    pool.use(3, 10, image());
    pool.trim(5);
    CHECK_EQ(pool.items.size(), 2u);
    CHECK_EQ(pool.bytes, 20u); // over the cap: both are held
    CHECK(pool.find(1) != nullptr);
    CHECK(pool.find(2) != nullptr);
}

// Peak bytes/images persist across trims; destroying the pool releases the weak handle.
VK_TEST(VkImagePool, ThePeakIsKeptAndALevelEndFreesEverything) {
    Pool pool;
    std::weak_ptr<void> watch;
    {
        const auto held = image();
        watch = held;
        pool.use(1, 10, held);
    }
    CHECK(pool.trim(100));
    CHECK(!pool.trim(100));
    CHECK_EQ(pool.peakBytes, 10u);
    CHECK_EQ(pool.peakImages, 1u);
    CHECK(!watch.expired());
    pool = {};
    CHECK(watch.expired());
    CHECK_EQ(pool.bytes, 0u);
    CHECK_EQ(pool.peakBytes, 0u);
}

// The 768 MB cap is pinned at compile time: raising vk_image_pool::capBytes breaks the build here.
static_assert(vk_image_pool::capBytes == 768ULL * 1024 * 1024);
} // namespace
#endif
