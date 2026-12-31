#pragma once

// Per-frame index of identical constant blocks already written to the upload
// arena, so one bone palette shared by many submeshes and passes is stored once.
// Std only (unit tested).

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <unordered_map>
#include <vector>

namespace level_arena_share
{
// Maps identical constant payloads to upload slices within one in-flight frame slot.
// The index owns comparison bytes; the arena owns the referenced GPU storage.
template <class Slice>
class Index
{
public:
    static constexpr std::size_t kMaxEntries = 1024; // past it, blocks are just not shared

    // Clears old slice lookups before the frame arena rewinds its upload cursor.
    void clear()
    {
        map_.clear();
        entries_ = 0;
    }

    // Checks the full byte range after matching the lookup key. The returned slice is borrowed from the index.
    const Slice* find(const void* data, std::size_t bytes) const
    {
        const auto range = map_.equal_range(hash(data, bytes));
        for (auto it = range.first; it != range.second; ++it)
            if (it->second.data.size() == bytes && std::memcmp(it->second.data.data(), data, bytes) == 0)
                return &it->second.slice;
        return nullptr;
    }

    // Remembers the payload and its arena location until a slot reset, up to 1024 entries.
    void add(const void* data, std::size_t bytes, const Slice& slice)
    {
        if (entries_ >= kMaxEntries)
            return;
        const auto* first = static_cast<const std::uint8_t*>(data);
        map_.emplace(hash(data, bytes), Entry{std::vector<std::uint8_t>(first, first + bytes), slice});
        ++entries_;
    }

    // Reports how many candidates the slot currently remembers for sharing.
    std::size_t size() const { return entries_; }

private:
    // Keeps a byte copy for collision checks and the corresponding borrowed arena location.
    struct Entry
    {
        std::vector<std::uint8_t> data;
        Slice slice;
    };

    // Groups candidate payloads for lookup; find still compares every byte.
    static std::uint64_t hash(const void* data, std::size_t bytes)
    {
        const auto* p = static_cast<const std::uint8_t*>(data);
        std::uint64_t h = 14695981039346656037ull;
        std::size_t i = 0;
        for (; i + 8 <= bytes; i += 8)
        {
            std::uint64_t word;
            std::memcpy(&word, p + i, 8);
            h = (h ^ word) * 1099511628211ull;
        }
        for (; i < bytes; ++i)
            h = (h ^ p[i]) * 1099511628211ull;
        return h;
    }

    std::unordered_multimap<std::uint64_t, Entry> map_;
    std::size_t entries_ = 0;
};
} // namespace level_arena_share
