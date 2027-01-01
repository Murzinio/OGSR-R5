// Which model meshes get a buffer in graphics memory (level_resident.h). Author: Claude Sonnet 5.6
// (claude-sonnet-5-6).
#include "side.h"
#if __has_include("../ogsr_engine/Include/level_resident.h")
#include "mini_test.h"

#include "../ogsr_engine/Include/level_resident.h"

#include <memory>
#include <vector>

namespace
{
std::shared_ptr<const int> mesh(int value = 0) { return std::make_shared<const int>(value); }
} // namespace

TEST(Resident, AdmitsAtOnceAndFindsByPointer)
{
    level_resident::Store<int> store;
    std::vector<int> released;
    store.nextFrame(released);
    const auto a = mesh();
    const auto b = mesh(); // same content, another mesh
    CHECK(store.find(a.get()) == nullptr);
    CHECK(store.admit(a, 100, false));
    CHECK_EQ(store.insert(a, 7, 100), 7);
    CHECK_EQ(*store.find(a.get()), 7);
    CHECK(store.find(b.get()) == nullptr);
    CHECK(!store.admit(a, 100, false)); // has one
    CHECK_EQ(store.size(), std::size_t{1});
    CHECK_EQ(store.bytes(), std::uint64_t{100});
}

TEST(Resident, SecondSightWaitsForALaterFrame)
{
    level_resident::Store<int> store;
    std::vector<int> released;
    store.nextFrame(released);
    const auto a = mesh();
    CHECK(!store.admit(a, 100, true));
    CHECK(!store.admit(a, 100, true)); // same frame, second pass
    store.nextFrame(released);
    CHECK(store.admit(a, 100, true));
}

TEST(Resident, ANewMeshEveryFrameIsNeverAdmitted)
{
    level_resident::Store<int> store;
    std::vector<int> released;
    for (int frame = 0; frame < 50; ++frame)
    {
        store.nextFrame(released);
        const auto a = mesh(frame);
        CHECK(!store.admit(a, 100, true));
    }
    CHECK_EQ(store.size(), std::size_t{0});
}

TEST(Resident, DropsAMeshNobodyElseHoldsAndHandsOutItsPayload)
{
    level_resident::Store<int> store;
    std::vector<int> released;
    store.nextFrame(released);
    auto a = mesh();
    const auto b = mesh();
    store.insert(a, 1, 10);
    store.insert(b, 2, 20);
    const void* const address = a.get();
    store.nextFrame(released);
    CHECK(released.empty()); // both still held outside
    a.reset();
    // The address can't be reused while the entry lives: the store holds the mesh.
    CHECK_EQ(*store.find(address), 1);
    store.nextFrame(released);
    CHECK_EQ(released.size(), std::size_t{1});
    CHECK_EQ(released[0], 1);
    CHECK(store.find(address) == nullptr);
    CHECK_EQ(store.size(), std::size_t{1});
    CHECK_EQ(store.bytes(), std::uint64_t{20});
}

TEST(Resident, NoRoomKeepsAMeshOutUntilOneLeaves)
{
    level_resident::Store<int> store({2, 100});
    std::vector<int> released;
    store.nextFrame(released);
    auto a = mesh();
    const auto b = mesh();
    const auto c = mesh();
    CHECK(!store.admit(a, 101, false)); // larger than the whole store
    CHECK(store.admit(a, 60, false));
    store.insert(a, 1, 60);
    CHECK(!store.admit(b, 41, false)); // bytes
    CHECK(store.admit(b, 40, false));
    store.insert(b, 2, 40);
    CHECK(!store.admit(c, 0, false)); // count
    a.reset();
    store.nextFrame(released);
    CHECK(store.admit(c, 60, false));
}

TEST(Resident, ClearDropsEverything)
{
    level_resident::Store<int> store;
    std::vector<int> released;
    store.nextFrame(released);
    const auto a = mesh();
    const auto b = mesh();
    store.insert(a, 1, 10);
    CHECK(!store.admit(b, 10, true)); // now waiting
    store.clear();
    CHECK(store.find(a.get()) == nullptr);
    CHECK_EQ(store.size(), std::size_t{0});
    CHECK_EQ(store.bytes(), std::uint64_t{0});
    CHECK_EQ(a.use_count(), 1L);
    CHECK(!store.admit(b, 10, true)); // waiting forgotten too
}
#endif
