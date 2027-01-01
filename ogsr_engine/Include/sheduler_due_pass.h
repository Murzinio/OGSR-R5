#pragma once
// The list handling of one CSheduler::ProcessStep pass. No engine code, so tests can run it.
//
// OGSR erased every due object from the list as it reached it, and each erase moved the rest of the
// list: about 1.4 ms on one frame a second, when many objects come due together (R5 N9 traces,
// 1 January 2027). Here the due entries stay behind as empty slots and one erase at the end removes
// them. What is updated, in which order, and the list afterwards are the same
// (tests/test_sheduler_due_pass.cpp).
//
// Author: Claude Sonnet 5.6 (claude-sonnet-5-6, Claude Code), 1 January 2027.

#include <algorithm>
#include <cstddef>
#include <utility>

namespace sheduler_list
{
// What an unregister during a pass does to the list: the first entry of `object` stays as a null
// entry. False when the list has none.
template <class Items, class Object> bool clearFirst(Items& items, const Object* object)
{
    for (auto& item : items)
    {
        if (item.Object == object)
        {
            item.Object = nullptr;
            return true;
        }
    }
    return false;
}

// Walks the list once. Each entry is either kept or taken; finish() then removes the taken ones.
// The list may be searched with clearFirst() at any time, but must not be resized until finish().
// A taken or moved-from slot has a null Object, so a search sees what it saw with the erases.
template <class Items> class DuePass
{
public:
    explicit DuePass(Items& items) : items_(items) {}

    bool done() const { return read_ >= items_.size(); }
    const auto& current() const { return items_[read_]; }

    // The current entry stays in the list.
    void keep()
    {
        if (write_ != read_)
        {
            items_[write_] = std::move(items_[read_]);
            items_[read_].Object = nullptr;
        }
        ++write_;
        ++read_;
    }
    // The current entry leaves the list. Copy it first.
    void take()
    {
        items_[read_].Object = nullptr;
        ++read_;
    }
    // Also after an early stop: the entries not reached follow the kept ones.
    void finish()
    {
        const std::size_t end = std::min<std::size_t>(read_, items_.size());
        if (write_ < end)
            {
            using Step = typename Items::difference_type;
            items_.erase(items_.begin() + static_cast<Step>(write_), items_.begin() + static_cast<Step>(end));
        }
        read_ = write_;
    }

private:
    Items& items_;
    std::size_t read_ = 0, write_ = 0;
};
} // namespace sheduler_list
