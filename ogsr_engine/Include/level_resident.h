#pragma once

// N9 W: which model meshes have a copy in graphics memory. The policy of r5_native_resident.h,
// without any GPU code (unit tested).
//
// A mesh is found by the address of its immutable shared object. The store holds a strong
// reference, so that address can't be used by another mesh while the entry lives. When the
// store is the only owner left, the next frame drops the entry. Limits never fail anything:
// a mesh that gets no room stays on the caller's upload path.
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
struct Limits
{
    std::size_t meshes = 8192;
    std::uint64_t bytes = 256ull << 20; // vertex plus index bytes
};

// Payload is what the owner of the store keeps per mesh (the GPU buffer). Not thread safe.
template <class Payload>
class Store
{
public:
    explicit Store(Limits limits = {}) : limits_(limits) {}

    // Start of a recorded frame. Meshes that only the store still holds are dropped and their
    // payloads appended to `released`: the caller keeps those until the GPU is done with them.
    void nextFrame(std::vector<Payload>& released)
    {
        ++frame_;
        for (auto it = entries_.begin(); it != entries_.end();)
        {
            if (it->second.mesh.use_count() == 1)
            {
                released.push_back(std::move(it->second.payload));
                bytes_ -= it->second.bytes;
                it = entries_.erase(it);
            }
            else
                ++it;
        }
        for (auto it = waiting_.begin(); it != waiting_.end();)
            it = it->second.mesh.expired() ? waiting_.erase(it) : std::next(it);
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
        if (secondSight)
        {
            const auto it = waiting_.find(mesh.get());
            const bool seen = it != waiting_.end() && !it->second.mesh.owner_before(mesh) &&
                !mesh.owner_before(it->second.mesh);
            if (!seen)
            {
                waiting_[mesh.get()] = Waiting{ mesh, frame_ };
                return false;
            }
            if (it->second.frame == frame_)
                return false;
        }
        return entries_.size() < limits_.meshes && bytes <= limits_.bytes && bytes_ <= limits_.bytes - bytes;
    }

    // Keeps an admitted mesh and returns its payload.
    const Payload& insert(std::shared_ptr<const void> mesh, Payload payload, std::uint64_t bytes)
    {
        const void* const key = mesh.get();
        waiting_.erase(key);
        const auto [it, added] = entries_.emplace(key, Entry{ std::move(mesh), std::move(payload), bytes });
        if (added)
            bytes_ += bytes;
        return it->second.payload;
    }

    // Drops everything, payloads included: only while the GPU is idle.
    void clear()
    {
        entries_.clear();
        waiting_.clear();
        bytes_ = 0;
    }

    std::size_t size() const { return entries_.size(); }
    std::uint64_t bytes() const { return bytes_; }

private:
    struct Entry
    {
        std::shared_ptr<const void> mesh;
        Payload payload;
        std::uint64_t bytes;
    };
    struct Waiting
    {
        std::weak_ptr<const void> mesh;
        std::uint64_t frame;
    };

    std::unordered_map<const void*, Entry> entries_;
    std::unordered_map<const void*, Waiting> waiting_;
    Limits limits_;
    std::uint64_t bytes_ = 0;
    std::uint64_t frame_ = 0;
};
} // namespace level_resident
