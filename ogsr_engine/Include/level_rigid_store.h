#pragma once
// Producer cache of rigid meshes: one shared, immutable level_rigid::Mesh per
// source vertex and index block, so an unchanged part is not converted, copied
// and hashed again every frame. Standard library and level_rigid.h only.
// Author: Claude Sonnet 5.6 (claude-sonnet-5-6)
//
// An entry holds the handles of its source blocks, so a block's address cannot
// be reused for other data while the entry lives. The source arrays are only
// written while a model loads; a change in place would not be noticed here
// (-level_live_full_mesh_check rebuilds and compares every draw). The owner
// clears the store on level load and unload, on a change of the mesh_reuse
// switch and on a lost view, before the memory the handles point into goes
// away; after a lost view nothing is kept until reopen().

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <unordered_map>
#include <utility>

#include "level_rigid.h"

namespace level_rigid_store {

// Bounds of the store: entries, and vertex plus index bytes of the meshes.
inline constexpr std::size_t kMaxEntries = 4096;
inline constexpr std::uint64_t kMaxBytes = 256ull * 1024ull * 1024ull;

// Source identity of one part: both blocks and the sizes read from them.
struct Key
{
    const void* vertexBlock = nullptr;
    const void* indexBlock = nullptr;
    std::uint32_t rows = 0;
    std::uint32_t indexCount = 0;

    friend bool operator==(const Key&, const Key&) = default;
};

struct KeyHash
{
    std::size_t operator()(const Key& key) const
    {
        std::size_t h = std::hash<const void*>{}(key.vertexBlock);
        h ^= std::hash<const void*>{}(key.indexBlock) + 0x9e3779b9u + (h << 6) + (h >> 2);
        h ^= std::hash<std::uint32_t>{}(key.rows) + 0x9e3779b9u + (h << 6) + (h >> 2);
        h ^= std::hash<std::uint32_t>{}(key.indexCount) + 0x9e3779b9u + (h << 6) + (h >> 2);
        return h;
    }
};

// Vertex and index bytes of a mesh.
inline std::uint64_t meshBytes(const level_rigid::Mesh& mesh)
{
    return mesh.vb.size() * sizeof(level_rigid::Vertex) + mesh.ib.size() * sizeof(std::uint16_t);
}

// Bitwise equality of two meshes.
inline bool sameBytes(const level_rigid::Mesh& a, const level_rigid::Mesh& b)
{
    return a.vb.size() == b.vb.size() && a.ib.size() == b.ib.size() &&
        (a.vb.empty() || std::memcmp(a.vb.data(), b.vb.data(), a.vb.size() * sizeof(level_rigid::Vertex)) == 0) &&
        (a.ib.empty() || std::memcmp(a.ib.data(), b.ib.data(), a.ib.size() * sizeof(std::uint16_t)) == 0);
}

// What a clear gave up, with the counts since the clear before it.
struct Dropped
{
    std::size_t entries = 0;
    std::uint64_t bytes = 0;
    std::uint64_t hits = 0;     // parts drawn from a kept mesh
    std::uint64_t compared = 0; // parts built again and compared with a kept mesh
};

// How the producer takes a part's mesh.
struct Mode
{
    bool shared = false;    // the run may keep meshes: native DX12 only
    bool reuse = false;     // a kept mesh is drawn again
    bool fullCheck = false; // every part is built again and compared with the kept mesh
};

// A part's mesh and its hash.
struct Built
{
    std::shared_ptr<const level_rigid::Mesh> mesh;
    std::uint64_t hash = 0;
};

// What take() gave.
struct Taken
{
    Built part;
    bool changed = false; // full check: the source no longer gives the kept bytes
    Dropped dropped;      // what a full store gave up
};

// VertexHold and IndexHold are the reference-counted handles of the source
// blocks (the engine's ref_smem; tests pass fakes). Not thread safe.
template <class VertexHold, class IndexHold>
class Store
{
public:
    struct Entry
    {
        std::shared_ptr<const level_rigid::Mesh> mesh;
        std::uint64_t hash = 0;
        VertexHold vertices{};
        IndexHold indices{};
    };

    explicit Store(std::size_t maxEntries = kMaxEntries, std::uint64_t maxBytes = kMaxBytes)
        : maxEntries_(maxEntries), maxBytes_(maxBytes)
    {
    }

    // The entry of this source, null when there is none. Valid until the next insert or clear.
    const Entry* find(const Key& key) const
    {
        const auto it = entries_.find(key);
        return it == entries_.end() ? nullptr : &it->second;
    }

    // The mesh of one part: the kept one, or build() which is then kept. A run
    // that reuses nothing but checks in full keeps meshes only to compare.
    template <class Build>
    Taken take(const Key& key, const Mode& mode, const VertexHold& vertices, const IndexHold& indices, Build&& build)
    {
        Taken out;
        const bool keep = mode.shared && (mode.reuse || mode.fullCheck);
        const Entry* kept = keep ? find(key) : nullptr;
        if (kept && mode.reuse && !mode.fullCheck)
        {
            ++hits_;
            out.part = { kept->mesh, kept->hash };
            return out;
        }
        out.part = build();
        if (kept)
        {
            ++compared_;
            out.changed = !sameBytes(*out.part.mesh, *kept->mesh);
        }
        else if (keep)
            out.dropped = insert(key, out.part.mesh, out.part.hash, vertices, indices);
        return out;
    }

    // Keeps a mesh for a key that has none. A full store is cleared first (draws
    // own their mesh, so that is safe at any time); returns what that dropped.
    // A mesh over the whole budget is not kept, nor is anything after lose().
    Dropped insert(const Key& key, std::shared_ptr<const level_rigid::Mesh> mesh, std::uint64_t hash,
        VertexHold vertices, IndexHold indices)
    {
        const std::uint64_t bytes = meshBytes(*mesh);
        Dropped dropped;
        if (lost_ || maxEntries_ == 0 || bytes > maxBytes_)
            return dropped;
        if (!entries_.empty() && (entries_.size() >= maxEntries_ || bytes_ + bytes > maxBytes_))
            dropped = clear();
        if (entries_.emplace(key, Entry{ std::move(mesh), hash, std::move(vertices), std::move(indices) }).second)
            bytes_ += bytes;
        return dropped;
    }

    // Releases every mesh and source handle.
    Dropped clear()
    {
        const Dropped dropped{ entries_.size(), bytes_, hits_, compared_ };
        entries_.clear();
        bytes_ = 0;
        hits_ = 0;
        compared_ = 0;
        return dropped;
    }

    // A lost view: releases everything and keeps nothing until reopen().
    Dropped lose()
    {
        lost_ = true;
        return clear();
    }

    // The lost view is cancelled, or a new view begins.
    void reopen() { lost_ = false; }

    std::size_t size() const { return entries_.size(); }
    std::uint64_t bytes() const { return bytes_; }
    std::uint64_t hits() const { return hits_; }
    std::uint64_t compared() const { return compared_; }

private:
    std::unordered_map<Key, Entry, KeyHash> entries_;
    std::uint64_t bytes_ = 0;
    std::size_t maxEntries_;
    std::uint64_t maxBytes_;
    std::uint64_t hits_ = 0;
    std::uint64_t compared_ = 0;
    bool lost_ = false;
};

} // namespace level_rigid_store
