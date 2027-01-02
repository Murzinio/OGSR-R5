// Each list is checked once (level_checked.h). The broken-entry case of each list is in that list's own
// test file, the hand-over rules that need a filled list in test_level_meadow.cpp. Author: claude-sonnet-5-6.
#include "side.h"
#include "mini_test.h"

#include "../ogsr_engine/Include/level_checked.h"

#include <type_traits>

#if R5T_DX12
namespace
{
using level_checked::List;
using level_checked::Proof;

// The list checks forced on, as the full mesh diagnostic does, until the scope ends.
struct FullChecks {
    FullChecks() { r5_fix_switches::force(r5_fix_switches::bit(r5_fix_switches::Fix::list_checks)); }
    ~FullChecks() {
        r5_fix_switches::force(0);
        r5_fix_switches::takeFrame();
    }
};

// A view with no foliage and no trees: its static and tree check passes on any catalog.
level_view::View PlainView()
{
    level_view::View view{};
    view.width = 64;
    view.height = 64;
    return view;
}
} // namespace

// A view without static draws and trees passes its check, but there is nothing to skip.
TEST(LevelChecked, AnEmptyListIsNeverSkipped)
{
    const auto view = std::make_shared<level_view::View>(PlainView());
    Proof proof;
    CHECK(proof.staticTrees(*view));
    CHECK(!proof.seal(view).skip(List::staticTrees));
    CHECK(!Proof::unproven(*view).skip(List::staticTrees));
    CHECK(&proof.seal(view).view() == view.get());
    CHECK(level_checked::once());
    CHECK(!level_checked::recheck());
}

// The full mesh diagnostic: recording checks again, and the frame's mask says so.
TEST(LevelChecked, TheFullCheckSwitchBringsEveryCheckBack)
{
    const FullChecks full;
    r5_fix_switches::takeFrame(); // later frames too
    CHECK_EQ(r5_fix_switches::current(), r5_fix_switches::bit(r5_fix_switches::Fix::list_checks));
    CHECK(!level_checked::once());
    CHECK(level_checked::recheck());
    const level_checked::RecordScope skipping(false); // what the queued views say wins
    CHECK(!level_checked::recheck());
}

// The off switch list_checks, taken once per frame, brings the checks back without a restart.
TEST(LevelChecked, TheRuntimeSwitchIsTakenPerFrame)
{
    namespace fix = r5_fix_switches;
    fix::request(fix::bit(fix::Fix::list_checks));
    CHECK(level_checked::once()); // not before the next frame
    fix::takeFrame();
    CHECK(!level_checked::once());
    CHECK(level_checked::recheck());
    fix::request(0);
    fix::takeFrame();
    CHECK(level_checked::once());
}

// Vulkan keeps its checks.
VK_TEST(LevelChecked, VulkanChecksEveryTime)
{
    CHECK(!level_checked::once());
    CHECK(level_checked::recheck());
    level_checked::ViewQueue queue;
    queue.push_back(Proof::unproven(PlainView()));
    CHECK(queue.recheck());
}

// The queue keeps the handed-over view itself.
TEST(LevelChecked, TheQueueKeepsTheHandedOverView)
{
    const auto view = std::make_shared<level_view::View>(PlainView());
    level_checked::ViewQueue queue;
    queue.push_back(Proof{}.seal(view));
    CHECK(&queue.back() == view.get());
    CHECK(!queue.recheck());
}

// The queue gives its views out read only.
TEST(LevelChecked, QueuedViewsAreConst)
{
    level_checked::ViewQueue queue;
    queue.push_back(Proof::unproven(PlainView()));
    static_assert(std::is_const_v<std::remove_reference_t<decltype(queue.front())>>);
    static_assert(std::is_const_v<std::remove_reference_t<decltype(queue.back())>>);
    static_assert(std::is_const_v<std::remove_reference_t<decltype(queue[0])>>);
    static_assert(std::is_const_v<std::remove_reference_t<decltype(*queue.begin())>>);
    CHECK_EQ(queue.size(), 1u);
    level_checked::ViewQueue other;
    other.swap(queue);
    CHECK(queue.empty());
    CHECK_EQ(other.size(), 1u);
    other.clear();
    CHECK(other.empty());
}
#endif
