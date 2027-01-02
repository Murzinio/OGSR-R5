// Each list is checked once (level_checked.h). The broken-entry case of each list is in that list's own
// test file. Author: claude-sonnet-5-6.
#include "side.h"
#include "mini_test.h"

#include "../ogsr_engine/Include/level_checked.h"

#include <type_traits>

#if R5T_DX12
namespace
{
using level_checked::List;
using level_checked::Proof;

// Restores the full-check switch on scope exit.
struct FullChecks {
    FullChecks() { level_checked::forceFull = true; }
    ~FullChecks() { level_checked::forceFull = false; }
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

// A pass is skipped later; a list nobody proved is checked.
TEST(LevelChecked, OnlyAPassedCheckIsSkipped)
{
    const level_view::View view = PlainView();
    Proof proof;
    CHECK(!proof.seal(std::make_shared<level_view::View>(view)).skip(List::staticTrees));
    CHECK(!Proof::unproven(view).skip(List::staticTrees));
    CHECK(proof.staticTrees(view));
    CHECK(proof.seal(std::make_shared<level_view::View>(view)).skip(List::staticTrees));
    CHECK(level_checked::once());
    CHECK(!level_checked::recheck());
}

// -level_live_full_list_check: nothing is skipped and recording checks again.
TEST(LevelChecked, TheFullCheckSwitchBringsEveryCheckBack)
{
    const FullChecks full;
    const level_view::View view = PlainView();
    Proof proof;
    CHECK(proof.staticTrees(view));
    CHECK(!proof.seal(std::make_shared<level_view::View>(view)).skip(List::staticTrees));
    CHECK(!level_checked::once());
    CHECK(level_checked::recheck());
}

// Vulkan keeps its checks.
VK_TEST(LevelChecked, VulkanChecksEveryTime)
{
    const level_view::View view = PlainView();
    Proof proof;
    CHECK(proof.staticTrees(view));
    CHECK(!proof.seal(std::make_shared<level_view::View>(view)).skip(List::staticTrees));
    CHECK(level_checked::recheck());
}

// The queue keeps the handed-over view itself; with the full checks it keeps a copy.
TEST(LevelChecked, TheQueueKeepsTheHandedOverView)
{
    const auto view = std::make_shared<level_view::View>(PlainView());
    level_checked::ViewQueue queue;
    queue.push_back(Proof{}.seal(view));
    CHECK(&queue.back() == view.get());
    const FullChecks full;
    queue.push_back(Proof{}.seal(view));
    CHECK(&queue.back() != view.get());
    CHECK_EQ(queue.back().width, view->width);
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
