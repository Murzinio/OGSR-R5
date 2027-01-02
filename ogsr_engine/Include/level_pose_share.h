#pragma once

// Per-frame index of the bone poses already written to upload memory, so that the G-buffer, velocity
// and shadow draws of one skeleton bind one block. Submeshes of a skeleton name different bone
// counts: each palette is a prefix of the same pose, so a block serves every draw whose bones it
// begins with. Std only (unit tested).
// Author: Claude Sonnet 5.6 (claude-sonnet-5-6).

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <unordered_map>
#include <utility>
#include <vector>

namespace level_pose_share
{
// The index owns the comparison bytes; the caller owns the block the slice refers to.
template <class Slice>
class Index
{
public:
    static constexpr std::size_t kMaxEntries = 1024; // past it, blocks are just not shared

    // Forgets every block. The byte store keeps its capacity for the next frame.
    void clear()
    {
        skeletons_.clear();
        entries_.clear();
        bytes_.clear();
    }

    // The block whose pose begins with current[0..size) and, with previous, whose history begins with
    // previous[0..size). A caller without history may take a block that has one, never the reverse.
    const Slice* find(std::uint64_t skeleton, const void* current, const void* previous, std::size_t size) const
    {
        const auto range = skeletons_.equal_range(skeleton);
        for (auto it = range.first; it != range.second; ++it)
        {
            const Entry& entry = entries_[it->second];
            if (entry.size < size || (previous != nullptr && !entry.history))
                continue;
            const std::uint8_t* stored = bytes_.data() + entry.offset;
            if (std::memcmp(stored, current, size) == 0 &&
                (previous == nullptr || std::memcmp(stored + entry.size, previous, size) == 0))
                return &entry.slice;
        }
        return nullptr;
    }

    // Remembers a written block. previous: null for a block of the current pose only.
    void add(std::uint64_t skeleton, const void* current, const void* previous, std::size_t size, const Slice& slice)
    {
        if (entries_.size() >= kMaxEntries || size == 0)
            return;
        const std::size_t offset = bytes_.size();
        const auto* first = static_cast<const std::uint8_t*>(current);
        bytes_.insert(bytes_.end(), first, first + size);
        if (previous != nullptr)
        {
            const auto* history = static_cast<const std::uint8_t*>(previous);
            bytes_.insert(bytes_.end(), history, history + size);
        }
        entries_.push_back({offset, size, previous != nullptr, slice});
        skeletons_.emplace(skeleton, entries_.size() - 1);
    }

    std::size_t size() const { return entries_.size(); }
    // No further block is remembered, so a new pose is best written as without sharing.
    bool full() const { return entries_.size() >= kMaxEntries; }

private:
    struct Entry
    {
        std::size_t offset = 0, size = 0;
        bool history = false;
        Slice slice{};
    };

    std::unordered_multimap<std::uint64_t, std::size_t> skeletons_;
    std::vector<Entry> entries_;
    std::vector<std::uint8_t> bytes_;
};

// One skeleton of one object: the draws of its submeshes carry both.
inline std::uint64_t skeleton(std::uint32_t object, std::uint64_t model) noexcept
{
    return model * 1099511628211ull ^ object;
}

// The draws of [first, end) that name the most bones of their skeleton. Writing these first lets
// every other submesh of the frame bind the same block. bones(draw) 0: the draw has no pose.
template <class Draws, class Bones>
std::vector<std::size_t> longest(const Draws& draws, std::size_t first, std::size_t end, Bones bones)
{
    std::unordered_map<std::uint64_t, std::size_t> best;
    for (std::size_t i = first; i < end && i < draws.size(); ++i)
    {
        const auto count = bones(draws[i]);
        if (count == 0)
            continue;
        const auto [at, added] = best.try_emplace(skeleton(draws[i].object, draws[i].model), i);
        if (!added && bones(draws[at->second]) < count)
            at->second = i;
    }
    std::vector<std::size_t> out;
    out.reserve(best.size());
    for (const auto& entry : best)
        out.push_back(entry.second);
    return out;
}

// A range of draws with more skeletons than this is recorded as without sharing, nothing written ahead and
// no pose indexed. The content cache gives its places out in draw order; blocks written longest first, or
// not offered to it, change which poses get one, and a range that fills it could then need more memory.
inline constexpr std::size_t kMaxRangeSkeletons = Index<int>::kMaxEntries / 2;

// Whether the draws of [first, end) may share by skeleton. False also when they can't be counted.
template <class Draws, class Bones>
bool shareable(const Draws& draws, std::size_t first, std::size_t end, Bones bones) noexcept
{
    try
    {
        return longest(draws, first, end, bones).size() <= kMaxRangeSkeletons;
    }
    catch (...)
    {
        return false;
    }
}

// The blocks written ahead of a run of draws, each kept for the draw it was written for, so that it is
// bound whether or not the index could remember it. Planning never fails: a draw without a block here
// writes its own.
template <class Slice>
class Primed
{
public:
    // Writes the longest pose of every skeleton of [first, end). write(draw index, slice) returns false
    // when it wrote no block that should be kept (the index is full, or the upload failed). False: the
    // range is not shareable(), nothing was written and its draws must not use the index either.
    template <class Draws, class Bones, class Write>
    bool plan(const Draws& draws, std::size_t first, std::size_t end, Bones bones, Write write) noexcept
    {
        blocks_.clear();
        try
        {
            std::vector<std::size_t> chosen = longest(draws, first, end, bones);
            if (chosen.size() > kMaxRangeSkeletons)
                return false;
            std::sort(chosen.begin(), chosen.end());
            blocks_.reserve(chosen.size()); // before any upload: keeping a block cannot fail
            for (const std::size_t i : chosen)
            {
                Slice slice{};
                if (write(i, slice))
                    blocks_.emplace_back(i, slice);
            }
        }
        catch (...)
        {
            // Only counting and reserving throw, before any upload.
            return false;
        }
        return true;
    }

    // The block written for this draw, or null.
    const Slice* of(std::size_t draw) const noexcept
    {
        const auto at = std::lower_bound(blocks_.begin(), blocks_.end(), draw,
            [](const std::pair<std::size_t, Slice>& block, std::size_t wanted) { return block.first < wanted; });
        return at != blocks_.end() && at->first == draw ? &at->second : nullptr;
    }

private:
    std::vector<std::pair<std::size_t, Slice>> blocks_; // by draw index
};
} // namespace level_pose_share
