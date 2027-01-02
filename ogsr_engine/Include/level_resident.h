#pragma once

// N9 W: which model meshes have a copy in graphics memory. The policy of r5_native_resident.h,
// without any GPU code (unit tested).
//
// A mesh is found by the address of its immutable shared object. The store holds a strong
// reference, so that address can't be used by another mesh while the entry lives. When the
// store is the only owner left, the next frame retires the entry. Limits never fail anything:
// a mesh that gets no room stays on the caller's upload path.
//
// A retired payload may still be read by the GPU. It waits in the list of the frame slot that
// retired it, and counts against the limits until that slot comes round again.
//
// Author: Claude Sonnet 5.6 (claude-sonnet-5-6).

#include <cstddef>
#include <cstdint>
#include <iterator>
#include <memory>
#include <unordered_map>
#include <utility>
#include <vector>

namespace level_resident
{
// What a mesh is drawn as; one off switch each.
enum class Kind : unsigned char
{
    rigid,
    skin,
    shadow,
    grass,
};
constexpr std::size_t kKinds = 4;

struct Limits
{
    std::size_t meshes = 8192;
    std::uint64_t bytes = 256ull << 20; // vertex plus index bytes
    std::uint64_t retryFrames = 60;     // wait after a refuse()
};

// Payload is what the owner of the store keeps per mesh (the GPU buffer). Not thread safe.
template <class Payload>
class Store
{
public:
    explicit Store(Limits limits = {}) : limits_(limits) {}

    // Start of a recorded frame in this slot, whose earlier submission the GPU has finished:
    // destroys what the slot retired then, and retires the meshes that only the store still holds.
    void nextFrame(std::size_t slot)
    {
        ++frame_;
        if (slot >= retired_.size())
            retired_.resize(slot + 1);
        slot_ = slot;
        for (const Retired& old : retired_[slot_])
            retiredBytes_ -= old.bytes;
        retiredCount_ -= retired_[slot_].size();
        retired_[slot_].clear();
        for (auto it = entries_.begin(); it != entries_.end();)
        {
            if (it->second.mesh.use_count() == 1)
                it = retireEntry(it);
            else
                ++it;
        }
        prune(waiting_);
        prune(refused_);
    }

    // Retires every mesh of one kind (its switch is off). Nothing to walk when it has none.
    void retire(Kind kind)
    {
        std::size_t& left = kinds_[static_cast<std::size_t>(kind)];
        for (auto it = entries_.begin(); left != 0 && it != entries_.end();)
        {
            if (it->second.kind == kind)
                it = retireEntry(it);
            else
                ++it;
        }
    }

    // The payload of a resident mesh, null otherwise. Valid until the next frame or clear().
    const Payload* find(const void* mesh) const
    {
        const auto it = entries_.find(mesh);
        return it == entries_.end() ? nullptr : &it->second.payload;
    }

    // True when the caller may make this mesh resident now; it then calls insert(). With
    // secondSight a mesh is admitted only in a later frame than the first one that asked for it,
    // so a producer that builds a new mesh every frame never fills graphics memory.
    bool admit(const std::shared_ptr<const void>& mesh, std::uint64_t bytes, bool secondSight)
    {
        if (!mesh || entries_.count(mesh.get()) != 0)
            return false;
        const auto refused = refused_.find(mesh.get());
        if (refused != refused_.end() && same(refused->second.mesh, mesh) && frame_ < refused->second.frame)
            return false;
        if (secondSight)
        {
            const auto it = waiting_.find(mesh.get());
            if (it == waiting_.end() || !same(it->second.mesh, mesh))
            {
                waiting_[mesh.get()] = Mark{ mesh, frame_ };
                return false;
            }
            if (it->second.frame == frame_)
                return false;
        }
        return held() < limits_.meshes && bytes <= limits_.bytes && bytes_ + retiredBytes_ <= limits_.bytes - bytes;
    }

    // The caller could not make this mesh resident: don't admit it for a while.
    void refuse(const std::shared_ptr<const void>& mesh)
    {
        if (mesh)
            refused_[mesh.get()] = Mark{ mesh, frame_ + limits_.retryFrames };
    }

    // Keeps an admitted mesh and returns its payload.
    const Payload& insert(std::shared_ptr<const void> mesh, Payload payload, std::uint64_t bytes, Kind kind)
    {
        const void* const key = mesh.get();
        waiting_.erase(key);
        refused_.erase(key);
        const auto [it, added] = entries_.emplace(key, Entry{ std::move(mesh), std::move(payload), bytes, kind });
        if (added)
        {
            bytes_ += bytes;
            ++kinds_[static_cast<std::size_t>(kind)];
        }
        return it->second.payload;
    }

    // Drops everything, payloads included: only while the GPU is idle.
    void clear()
    {
        entries_.clear();
        waiting_.clear();
        refused_.clear();
        for (auto& slot : retired_)
            slot.clear();
        for (std::size_t& count : kinds_)
            count = 0;
        bytes_ = 0;
        retiredBytes_ = 0;
        retiredCount_ = 0;
    }

    // Meshes that can be found.
    std::size_t size() const { return entries_.size(); }
    // Payloads not destroyed yet and their bytes, retired ones included.
    std::size_t held() const { return entries_.size() + retiredCount_; }
    std::uint64_t bytes() const { return bytes_ + retiredBytes_; }

private:
    struct Entry
    {
        std::shared_ptr<const void> mesh;
        Payload payload;
        std::uint64_t bytes;
        Kind kind;
    };
    struct Retired
    {
        Payload payload;
        std::uint64_t bytes;
    };
    struct Mark
    {
        std::weak_ptr<const void> mesh;
        std::uint64_t frame;
    };
    using Marks = std::unordered_map<const void*, Mark>;

    static bool same(const std::weak_ptr<const void>& a, const std::shared_ptr<const void>& b)
    {
        return !a.owner_before(b) && !b.owner_before(a);
    }

    static void prune(Marks& marks)
    {
        for (auto it = marks.begin(); it != marks.end();)
            it = it->second.mesh.expired() ? marks.erase(it) : std::next(it);
    }

    typename std::unordered_map<const void*, Entry>::iterator retireEntry(
        typename std::unordered_map<const void*, Entry>::iterator it)
    {
        Entry& entry = it->second;
        // Allocates before the payload moves: a failure leaves the entry whole.
        retired_[slot_].emplace_back(std::move(entry.payload), entry.bytes);
        retiredBytes_ += entry.bytes;
        ++retiredCount_;
        bytes_ -= entry.bytes;
        --kinds_[static_cast<std::size_t>(entry.kind)];
        return entries_.erase(it);
    }

    std::unordered_map<const void*, Entry> entries_;
    Marks waiting_;
    Marks refused_;
    std::vector<std::vector<Retired>> retired_ = std::vector<std::vector<Retired>>(1); // one list per frame slot
    std::size_t slot_ = 0;
    Limits limits_;
    std::size_t kinds_[kKinds]{};
    std::uint64_t bytes_ = 0;
    std::uint64_t retiredBytes_ = 0;
    std::size_t retiredCount_ = 0;
    std::uint64_t frame_ = 0;
};
} // namespace level_resident
