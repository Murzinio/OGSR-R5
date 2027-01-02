// Which model meshes get a buffer in graphics memory (level_resident.h). Author: Claude Sonnet 5.6
// (claude-sonnet-5-6).
#include "side.h"
#if __has_include("../ogsr_engine/Include/level_resident.h")
#include "mini_test.h"

#include "../ogsr_engine/Include/level_resident.h"

#include <memory>

namespace
{
using level_resident::Kind;
using level_resident::Limits;

std::shared_ptr<const int> mesh(int value = 0) { return std::make_shared<const int>(value); }
// A payload whose destruction shows: the store's copy is gone when use_count() is 1 again.
using Payload = std::shared_ptr<int>;
Payload payload(int value) { return std::make_shared<int>(value); }
} // namespace

TEST(Resident, AdmitsAtOnceAndFindsByPointer)
{
    level_resident::Store<int> store;
    store.nextFrame(0);
    const auto a = mesh();
    const auto b = mesh(); // same content, another mesh
    CHECK(store.find(a.get()) == nullptr);
    CHECK(store.admit(a, 100, false));
    CHECK_EQ(store.insert(a, 7, 100, Kind::skin), 7);
    CHECK_EQ(*store.find(a.get()), 7);
    CHECK(store.find(b.get()) == nullptr);
    CHECK(!store.admit(a, 100, false)); // has one
    CHECK_EQ(store.size(), std::size_t{1});
    CHECK_EQ(store.bytes(), std::uint64_t{100});
}

TEST(Resident, SecondSightWaitsForALaterFrame)
{
    level_resident::Store<int> store;
    store.nextFrame(0);
    const auto a = mesh();
    CHECK(!store.admit(a, 100, true));
    CHECK(!store.admit(a, 100, true)); // same frame, second pass
    store.nextFrame(1);
    CHECK(store.admit(a, 100, true));
    CHECK(store.admit(a, 100, true)); // not inserted (no room to upload it): still admitted
    store.nextFrame(2);
    CHECK(store.admit(a, 100, true));
}

TEST(Resident, ANewMeshEveryFrameIsNeverAdmitted)
{
    level_resident::Store<int> store;
    for (int frame = 0; frame < 50; ++frame)
    {
        store.nextFrame(static_cast<std::size_t>(frame % 3));
        const auto a = mesh(frame);
        CHECK(!store.admit(a, 100, true));
    }
    CHECK_EQ(store.size(), std::size_t{0});
}

TEST(Resident, KeepsADroppedPayloadUntilItsFrameSlotComesBack)
{
    level_resident::Store<Payload> store;
    store.nextFrame(0);
    auto a = mesh();
    const auto b = mesh();
    const Payload first = payload(1);
    const Payload second = payload(2);
    store.insert(a, first, 10, Kind::rigid);
    store.insert(b, second, 20, Kind::rigid);
    const void* const address = a.get();
    store.nextFrame(1);
    CHECK_EQ(store.size(), std::size_t{2}); // both still held outside
    a.reset();
    // The address can't be reused while the entry lives: the store holds the mesh.
    CHECK_EQ(**store.find(address), 1);
    store.nextFrame(2);
    CHECK(store.find(address) == nullptr);
    CHECK_EQ(store.size(), std::size_t{1});
    CHECK_EQ(first.use_count(), 2L); // the GPU may still read it
    CHECK_EQ(store.held(), std::size_t{2});
    CHECK_EQ(store.bytes(), std::uint64_t{30});
    store.nextFrame(0);
    store.nextFrame(1);
    CHECK_EQ(first.use_count(), 2L);
    store.nextFrame(2);
    CHECK_EQ(first.use_count(), 1L);
    CHECK_EQ(second.use_count(), 2L);
    CHECK_EQ(store.held(), std::size_t{1});
    CHECK_EQ(store.bytes(), std::uint64_t{20});
}

TEST(Resident, NoRoomKeepsAMeshOutUntilOneIsReallyReleased)
{
    level_resident::Store<int> store(Limits{2, 100, 60});
    store.nextFrame(0);
    auto a = mesh();
    const auto b = mesh();
    const auto c = mesh();
    CHECK(!store.admit(a, 101, false)); // larger than the whole store
    CHECK(store.admit(a, 60, false));
    store.insert(a, 1, 60, Kind::skin);
    CHECK(!store.admit(b, 41, false)); // bytes
    CHECK(store.admit(b, 40, false));
    store.insert(b, 2, 40, Kind::skin);
    CHECK(!store.admit(c, 0, false)); // count
    a.reset();
    store.nextFrame(1);
    // Retired, not released: its room is still taken.
    CHECK(!store.admit(c, 60, false));
    store.nextFrame(2);
    CHECK(!store.admit(c, 60, false));
    store.nextFrame(1);
    CHECK(store.admit(c, 60, false));
}

TEST(Resident, ARefusedMeshIsNotAskedAgainForAWhile)
{
    level_resident::Store<int> store(Limits{8, 1000, 3});
    store.nextFrame(0);
    const auto a = mesh();
    const auto b = mesh();
    CHECK(store.admit(a, 10, false));
    store.refuse(a);
    CHECK(!store.admit(a, 10, false)); // the next pass of this frame
    CHECK(store.admit(b, 10, false));  // others are not affected
    store.nextFrame(1);
    store.nextFrame(2);
    CHECK(!store.admit(a, 10, false));
    store.nextFrame(0);
    CHECK(store.admit(a, 10, false));
}

TEST(Resident, ASwitchedOffKindIsRetiredOnce)
{
    level_resident::Store<Payload> store;
    store.nextFrame(0);
    const auto a = mesh();
    const auto b = mesh();
    const Payload first = payload(1);
    const Payload second = payload(2);
    store.insert(a, first, 10, Kind::grass);
    store.insert(b, second, 20, Kind::shadow);
    store.nextFrame(1);
    store.retire(Kind::grass);
    CHECK(store.find(a.get()) == nullptr);
    CHECK(store.find(b.get()) != nullptr);
    CHECK_EQ(store.bytes(), std::uint64_t{30});
    store.retire(Kind::grass); // nothing left of that kind
    CHECK_EQ(store.held(), std::size_t{2});
    store.nextFrame(0);
    CHECK_EQ(first.use_count(), 2L);
    store.nextFrame(1);
    CHECK_EQ(first.use_count(), 1L);
    CHECK_EQ(store.bytes(), std::uint64_t{20});
}

TEST(Resident, ClearDropsEverything)
{
    level_resident::Store<Payload> store;
    store.nextFrame(0);
    const auto a = mesh();
    const auto b = mesh();
    const Payload kept = payload(1);
    const Payload retired = payload(2);
    store.insert(a, kept, 10, Kind::rigid);
    store.insert(b, retired, 10, Kind::grass);
    store.retire(Kind::grass);
    CHECK(!store.admit(b, 10, true)); // now waiting
    store.clear();
    CHECK(store.find(a.get()) == nullptr);
    CHECK_EQ(store.held(), std::size_t{0});
    CHECK_EQ(store.bytes(), std::uint64_t{0});
    CHECK_EQ(a.use_count(), 1L);
    CHECK_EQ(kept.use_count(), 1L);
    CHECK_EQ(retired.use_count(), 1L);
    CHECK(!store.admit(b, 10, true)); // waiting forgotten too
    store.retire(Kind::rigid);        // before the next frame
}
#endif
