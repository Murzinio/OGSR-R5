#pragma once
// Each moving caster is recorded once per frame for the shadow maps (fix caster_once). The first lamp face or
// sun cascade that holds a caster builds its record; the later ones take that record and add only what is
// theirs, the ordinal and the transform into their own map. A record is taken again only while everything it
// was made from is unchanged: the caster's visual and material pass, its level of detail, gameplay id, object
// matrix and alpha threshold (Source), and the bone values it copied, which are compared value by value. The
// bone calculation time can't stand in for that compare: a pose that is invalidated and calculated again
// within one frame keeps its time. Std only (unit tested).
// Author: Claude Sonnet 5.6 (claude-sonnet-5-6).

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <functional>
#include <unordered_map>
#include <vector>

#include "level_shadow_model.h"

namespace level_caster_once
{
// What a record is made from, besides the pose. Four-byte words only, compared as bytes.
struct Source
{
    float lod = 0.f;
    std::uint32_t object = 0;
    float alphaRef = 0.f;
    float objectWorld[16]{};
};
static_assert(sizeof(Source) == 76, "Source is compared as bytes: no padding");

inline bool same(const Source& a, const Source& b) noexcept { return std::memcmp(&a, &b, sizeof(Source)) == 0; }

// Where the pose of a record was read: a rigid part's bone, or the skeleton whose palette the record copied.
struct Pose
{
    void* skeleton = nullptr;
    std::uint16_t bone = 0;
    float rigid[16]{};
};

// Whether every bone still holds the values of the stored palette. read(i, rows) writes bone i's 12 words.
template <class Read>
bool samePalette(const level_shadow_model::Palette& stored, Read read)
{
    for (std::size_t i = 0; i < stored.size(); ++i)
    {
        float rows[12];
        read(i, rows);
        if (std::memcmp(rows, stored[i].rows, sizeof(rows)) != 0)
            return false;
    }
    return true;
}

struct Key
{
    const void* visual = nullptr;
    const void* pass = nullptr;
    friend bool operator==(const Key&, const Key&) = default;
};

struct KeyHash
{
    std::size_t operator()(const Key& key) const noexcept
    {
        return std::hash<const void*>{}(key.visual) * 1099511628211ull ^ std::hash<const void*>{}(key.pass);
    }
};

// The records of one view of one frame.
class Cache
{
public:
    struct Entry
    {
        Source source;
        Pose pose;
        level_shadow_model::Draw record;
    };

    // Past it, casters are recorded as before.
    static constexpr std::size_t kMaxEntries = 16384;

    // A new frame or view forgets every record.
    void begin(std::uint32_t frame, bool pip)
    {
        if (frame != frame_ || pip != pip_)
        {
            entries_.clear();
            frame_ = frame;
            pip_ = pip;
        }
    }

    void clear() { entries_.clear(); }

    // The entry of this caster, when it was made from the same source and samePose(entry) holds.
    template <class SamePose>
    const Entry* find(const Key& key, const Source& source, SamePose samePose) const
    {
        const auto at = entries_.find(key);
        if (at == entries_.end() || !same(at->second.source, source) || !samePose(at->second))
            return nullptr;
        return &at->second;
    }

    // Keeps a record, in place of an older one of the same caster. The record given shares its palette with the
    // kept one from here on.
    void put(const Key& key, const Source& source, const Pose& pose, level_shadow_model::Draw& record)
    {
        record.palette.share();
        const auto at = entries_.find(key);
        if (at != entries_.end())
            at->second = Entry{source, pose, record};
        else if (entries_.size() < kMaxEntries)
            entries_.emplace(key, Entry{source, pose, record});
    }

    std::size_t size() const { return entries_.size(); }

private:
    std::unordered_map<Key, Entry, KeyHash> entries_;
    std::uint32_t frame_ = 0;
    bool pip_ = false;
};

// The bone values one compare looked at. The pose is written by more than the main thread, so the compare reads
// each bone once: the kept record is matched against these values and the second record is built from them.
struct Captured
{
    float rigid[16]{};
    std::vector<level_skin::Bone> palette;
};

// The image part of a cutout record, run for a built record and again for every kept one. The image cache can
// refuse a name later in a frame than it first handed it out (a sequence of that name that failed to load), so a
// kept record is refused exactly where a new one would be. Returns the refusal, or null.
template <class Resolve>
const char* cutoutImage(level_shadow_model::Draw& drawn, const char* stageName, float alphaRef, Resolve resolve)
{
    drawn.alpha = resolve(stageName);
    if (drawn.alpha == nullptr)
        return "cutout_image_missing";
    if (!level_model_surface::validateImage(*drawn.alpha, false))
        return "cutout_image_invalid";
    drawn.alphaRef = alphaRef;
    if (!std::isfinite(alphaRef) || alphaRef < 0.f || alphaRef > 1.f)
        return "alphatest_range";
    return nullptr;
}

// r5_caster_compare (with -r5_diag, main thread): 1 builds every reused record a second time the old way, from the
// bone values the match read, and compares the two (also whether the map takes the draw at all); 2 first alters
// the copy that is compared, which has to be reported.
inline int compare = 0;

// The compare's counts of one mode, and when a log row is due: for the first differences and then every 600 frames.
struct Tally
{
    static constexpr std::uint64_t kDifferenceRows = 20;
    static constexpr std::uint32_t kEvery = 600;

    std::uint64_t checked = 0, differences = 0;
    const char* last = "none";
    std::uint32_t row = 0;
    bool written = false;

    // One reused record compared. True when this difference gets its own row.
    bool add(const char* difference) noexcept
    {
        ++checked;
        if (!difference)
            return false;
        last = difference;
        return ++differences <= kDifferenceRows;
    }

    // True once per kEvery frames, the first time at once: a row with nothing compared says so.
    bool due(std::uint32_t frame) noexcept
    {
        if (written && frame - row < kEvery)
            return false;
        written = true;
        row = frame;
        return true;
    }
};

// The counts of mode 1 and of mode 2, apart.
inline Tally& tally(int mode) noexcept
{
    static Tally t[2]; // main thread
    return t[mode == 2 ? 1 : 0];
}

// The first field two records differ in, or null. The mesh and the image are compared as pointers.
inline const char* difference(const level_shadow_model::Draw& a, const level_shadow_model::Draw& b) noexcept
{
    const auto bytes = [](const float (&x)[16], const float (&y)[16]) { return std::memcmp(x, y, sizeof(x)) == 0; };
    if (a.ordinal != b.ordinal)
        return "ordinal";
    if (a.type != b.type)
        return "type";
    if (a.object != b.object)
        return "object";
    if (a.child != b.child)
        return "child";
    if (a.model != b.model)
        return "model";
    if (std::memcmp(&a.lod, &b.lod, sizeof(a.lod)) != 0)
        return "lod";
    if (a.first != b.first || a.count != b.count || a.vertices != b.vertices)
        return "window";
    if (!bytes(a.objectWorld, b.objectWorld))
        return "objectWorld";
    if (!bytes(a.world, b.world))
        return "world";
    if (!bytes(a.wvp, b.wvp))
        return "wvp";
    if (a.mesh != b.mesh)
        return "mesh";
    if (a.palette.size() != b.palette.size() ||
        (!a.palette.empty() &&
            std::memcmp(a.palette.data(), b.palette.data(), a.palette.size() * sizeof(level_skin::Bone)) != 0))
        return "palette";
    if (a.alpha != b.alpha)
        return "alpha";
    if (std::memcmp(&a.alphaRef, &b.alphaRef, sizeof(a.alphaRef)) != 0)
        return "alphaRef";
    return nullptr;
}
} // namespace level_caster_once
