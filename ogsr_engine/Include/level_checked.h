#pragma once
// Each list of a view is checked in full once per frame, where the scene collection finishes it.
// Author: Claude Sonnet 5.6 (claude-sonnet-5-6).
//
// A Proof belongs to one view: only the named functions below set a list's bit, only when its check
// passes, and a failed check clears it. seal() takes the finished view over: from then on it is
// reachable only as const, and R5 DX12 queues that same object without a copy. A bit is kept only if
// the view's list is made of the same buffers as the one that was checked and the level catalogs are at
// the revision they were at when the Proof was made.
//
// What a bit saves when the view is queued is only what depends on nothing but the list's entries and
// the catalogs: the walk over the entries. Everything that reads camera, light, fog or wind values (the
// view's or the list's own header), the view's size or another list is checked at every hand-over, after
// the collection's last write (anti-aliasing jitter). A walk does read the matrix kept beside its entries
// (sun cascade, lamp face); that matrix is itself checked at every hand-over. Particles, emissive and
// transparent are checked in full there: their entries or header are written for the view after the
// collection's check.
//
// The queued views are not checked again while they are recorded, unless a catalog changed in between.
// The off switch list_checks (r5_fix_switches.h, also while the game runs) brings every check back; the
// full mesh diagnostic (-level_live_full_mesh_check) forces it off. R5 Vulkan keeps all its checks.

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <utility>
#include <vector>

#include "r5_fix_switches.h"
#include "level_catalog.h"
#include "level_foliage.h"
#include "level_forward.h"
#include "level_local.h"
#include "level_meadow.h"
#include "level_rules.h"
#include "level_shadow.h"
#include "level_texture.h"
#include "level_view.h"
#include "level_wallmark.h"

namespace level_checked {

// particles, emissive and transparent have no function in Proof, so no view ever skips them.
enum class List : std::uint32_t {
    staticTrees, sunCasters, lampCasters, wallmarks, particles, forward, emissive, transparent, meadow, count
};

// True when a list that passed its check need not be checked again. The off switch is this frame's on the
// main thread; it is read when a view is handed over, and the answer travels with the view.
inline bool once() noexcept {
    return !r5_fix_switches::off(r5_fix_switches::Fix::list_checks) && !level_rules::vulkan();
}

// What a handed-over view was checked under.
struct Stamp {
    bool full = true;           // check everything again: the switch, or Vulkan
    std::uint64_t catalog = 0;  // level_catalog::revision
    std::uint64_t textures = 0; // level_texture::revision
    static Stamp now() noexcept {
        return {!once(), level_catalog::revision.load(std::memory_order_relaxed),
                level_texture::revision.load(std::memory_order_relaxed)};
    }
    // False when a catalog was loaded or unloaded since: compares two numbers, walks nothing.
    bool sameCatalogs() const noexcept {
        return catalog == level_catalog::revision.load(std::memory_order_relaxed) &&
            textures == level_texture::revision.load(std::memory_order_relaxed);
    }
};

namespace detail {

// The recorder's answer for the views it is recording (RecordScope).
inline thread_local const bool* recording = nullptr;

inline constexpr std::uint32_t bit(List list) noexcept { return 1u << static_cast<std::uint32_t>(list); }

// The buffers a list is made of, as one number: the list that was checked and the list in the view must
// agree. 0 when there is nothing in it: checking that again costs nothing, so it is never skipped.
template <class... Vectors>
std::uint64_t key(bool active, std::uint32_t generation, const Vectors&... vectors) noexcept {
    std::uint64_t hash = 14695981039346656037ull;
    bool any = false;
    const auto mix = [&hash](std::uint64_t value) { hash = (hash ^ value) * 1099511628211ull; };
    mix(active ? 1u : 0u);
    mix(generation);
    ((any = any || !vectors.empty(), mix(reinterpret_cast<std::uintptr_t>(vectors.data())), mix(vectors.size())), ...);
    return any ? (hash | 1u) : 0u;
}
inline std::uint64_t key(const level_shadow::Stream& s) noexcept {
    return key(s.active, s.generation,
        s.cascades[0].statics, s.cascades[0].trees, s.cascades[0].models,
        s.cascades[1].statics, s.cascades[1].trees, s.cascades[1].models,
        s.cascades[2].statics, s.cascades[2].trees, s.cascades[2].models);
}
inline std::uint64_t key(const level_local::Stream& s) noexcept { return key(s.active, s.generation, s.volumes); }
inline std::uint64_t key(const level_wallmark::Stream& s) noexcept { return key(s.active, s.generation, s.draws, s.runtime); }
inline std::uint64_t key(const level_forward::Stream& s) noexcept { return key(s.active, s.generation, s.draws); }
inline std::uint64_t key(const level_meadow::Stream& s) noexcept { return key(s.active, s.generation, s.lods, s.batches); }
// What the walk over the sun casters reads besides the list buffers: a model's matrix is checked against
// its cascade's transform, and the counts bound the draws.
struct SunCascades {
    float transform[3][16]{};
    std::uint32_t counts[3][3]{};
};
inline SunCascades cascades(const level_shadow::Stream& s) noexcept {
    SunCascades out;
    for (std::size_t i = 0; i < 3; ++i) {
        const level_shadow::Cascade& c = s.cascades[i];
        std::memcpy(out.transform[i], c.transform, sizeof c.transform);
        out.counts[i][0] = c.treeBatches;
        out.counts[i][1] = c.treeInstances;
        out.counts[i][2] = c.dynamic;
    }
    return out;
}
// Every word the same: no member leaves a gap.
inline bool same(const SunCascades& a, const SunCascades& b) noexcept {
    static_assert(sizeof(SunCascades) == 3 * 16 * sizeof(float) + 3 * 3 * sizeof(std::uint32_t));
    return std::memcmp(&a, &b, sizeof a) == 0;
}

inline std::uint64_t staticKey(const level_view::View& v) noexcept { return key(v.foliage, 0u, v.draws, v.trees); }

inline std::uint64_t key(const level_view::View& v, List list) noexcept {
    switch (list) {
    case List::staticTrees: return staticKey(v);
    case List::sunCasters: return key(v.shadows);
    case List::lampCasters: return key(v.local);
    case List::wallmarks: return key(v.wallmarks);
    case List::forward: return key(v.forward);
    case List::meadow: return key(v.meadow);
    default: return 0u;
    }
}

} // namespace detail

// True when the views being recorded, checked when they were queued, are checked again.
inline bool recheck() noexcept { return detail::recording ? *detail::recording : !once(); }

// For the recorder: recheck() answers for its queued views until the scope ends.
class RecordScope {
public:
    explicit RecordScope(bool full) noexcept : full_(full), previous_(detail::recording) { detail::recording = &full_; }
    ~RecordScope() { detail::recording = previous_; }
    RecordScope(const RecordScope&) = delete;
    RecordScope& operator=(const RecordScope&) = delete;

private:
    bool full_;
    const bool* previous_;
};

// A view handed over to be queued, with the lists that passed their check. Const access only.
class Sealed {
public:
    const level_view::View& view() const noexcept { return *view_; }
    // The view itself, for a queue that keeps it.
    const std::shared_ptr<const level_view::View>& shared() const noexcept { return view_; }
    const Stamp& stamp() const noexcept { return stamp_; }
    // True when the entries of this list need not be walked again.
    bool skip(List list) const noexcept {
        return !stamp_.full && stamp_.sameCatalogs() && (passed_ & detail::bit(list)) != 0u;
    }

private:
    friend class Proof;
    Sealed(std::shared_ptr<const level_view::View> view, std::uint32_t passed, const Stamp& stamp) noexcept
        : view_(std::move(view)), passed_(passed), stamp_(stamp) {}
    std::shared_ptr<const level_view::View> view_;
    std::uint32_t passed_;
    Stamp stamp_;
};

// The checks of one view's lists. Each function runs the full check; a pass is remembered together with
// the buffers that were checked, a failure forgets it.
class Proof {
public:
    // Static draws and every tree row.
    bool staticTrees(const level_view::View& view) {
        return mark(List::staticTrees, detail::staticKey(view), level_foliage::validate(view));
    }
    // The sun casters of all three cascades, with the published (no rehash) model checks.
    bool sunCasters(const level_shadow::Stream& stream, const level_catalog::Catalog& cat, std::uint32_t imageCount) noexcept {
        sun_ = detail::cascades(stream);
        return mark(List::sunCasters, detail::key(stream), level_shadow::validatePublished(stream, cat, imageCount));
    }
    // The lamp shadow casters of every face, with the volumes, cookies and receiver matrices around them.
    // A skip covers the casters only: the lights and receivers read the view's lighting.
    bool lampCasters(const level_local::Stream& local, const level_lighting::Stream& lights,
                     const level_catalog::Catalog& cat, std::uint32_t imageCount, level_local::Diagnosis& diag) noexcept {
        return mark(List::lampCasters, detail::key(local),
            level_local::validate(local, lights, cat, imageCount, false, diag));
    }
    bool wallmarks(const level_wallmark::Stream& stream, const level_catalog::Catalog& cat,
                   const level_texture::Catalog& textures) noexcept {
        return mark(List::wallmarks, detail::key(stream), level_wallmark::validate(stream, cat, textures));
    }
    bool forward(const level_forward::Stream& stream, const level_catalog::Catalog& cat,
                 const level_texture::Catalog& textures) {
        return mark(List::forward, detail::key(stream),
            level_forward::validateMaterials(stream, cat, textures, false));
    }
    bool meadow(const level_meadow::Stream& stream) noexcept {
        return mark(List::meadow, detail::key(stream), level_meadow::validate(stream, false));
    }

    // True when this list passed and need not be checked again.
    bool skip(List list) const noexcept { return once() && (passed_ & detail::bit(list)) != 0u; }

    // The hand-over. The view must not be written to afterwards.
    Sealed seal(std::shared_ptr<const level_view::View> view) const noexcept {
        std::uint32_t passed = stamp_.sameCatalogs() ? passed_ : 0u;
        for (std::uint32_t i = 0; i < static_cast<std::uint32_t>(List::count); ++i) {
            const List list = static_cast<List>(i);
            if ((passed & detail::bit(list)) != 0u &&
                (keys_[i] == 0u || keys_[i] != detail::key(*view, list)))
                passed &= ~detail::bit(list);
        }
        // Changed cascades: the queue walks the sun casters again.
        if (!detail::same(sun_, detail::cascades(view->shadows)))
            passed &= ~detail::bit(List::sunCasters);
        return Sealed(std::move(view), passed, Stamp::now());
    }
    // A copy of a view nobody proved anything about: every list is checked when it is queued.
    static Sealed unproven(const level_view::View& view) {
        return Sealed(std::make_shared<const level_view::View>(view), 0u, Stamp::now());
    }

private:
    bool mark(List list, std::uint64_t key, bool passed) noexcept {
        if (passed) {
            passed_ |= detail::bit(list);
            keys_[static_cast<std::size_t>(list)] = key;
        } else
            passed_ &= ~detail::bit(list);
        return passed;
    }
    std::uint32_t passed_ = 0;
    std::uint64_t keys_[static_cast<std::size_t>(List::count)]{};
    detail::SunCascades sun_{}; // as the sun casters were checked
    const Stamp stamp_ = Stamp::now(); // the catalogs the checks ran against
};

// The views waiting to be recorded. A view goes in after its checks and is read only from then on.
class ViewQueue {
    struct Item {
        std::shared_ptr<const level_view::View> view;
        Stamp stamp;
    };

public:
    // Just enough for a range-for over the views.
    class const_iterator {
    public:
        explicit const_iterator(std::vector<Item>::const_iterator at) noexcept : at_(at) {}
        const level_view::View& operator*() const noexcept { return *at_->view; }
        const level_view::View* operator->() const noexcept { return at_->view.get(); }
        const_iterator& operator++() noexcept { ++at_; return *this; }
        bool operator==(const const_iterator& other) const noexcept { return at_ == other.at_; }
        bool operator!=(const const_iterator& other) const noexcept { return at_ != other.at_; }

    private:
        std::vector<Item>::const_iterator at_;
    };

    // Keeps the handed-over view. With the full checks switched on it keeps a copy, as before.
    void push_back(const Sealed& sealed) {
        items_.push_back({sealed.stamp().full ? std::make_shared<const level_view::View>(sealed.view())
                                              : sealed.shared(),
            sealed.stamp()});
    }
    // Moves another queue's views to the end of this one.
    void take(ViewQueue& other) {
        if (items_.empty())
            items_.swap(other.items_);
        else {
            for (Item& item : other.items_)
                items_.push_back(std::move(item));
            other.items_.clear();
        }
    }
    // Takes the storage of a queue that was emptied, so a steady run of hand-overs allocates none (N9 T0).
    void recycle(ViewQueue& spent) noexcept {
        if (items_.empty() && spent.items_.empty() && spent.items_.capacity() > items_.capacity())
            items_.swap(spent.items_);
    }
    // True when recording must check the queued views again: asked for when they were handed over, or a
    // catalog changed since.
    bool recheck() const noexcept {
        for (const Item& item : items_)
            if (item.stamp.full || !item.stamp.sameCatalogs())
                return true;
        return false;
    }
    std::size_t size() const noexcept { return items_.size(); }
    bool empty() const noexcept { return items_.empty(); }
    void clear() noexcept { items_.clear(); }
    void swap(ViewQueue& other) noexcept { items_.swap(other.items_); }
    const level_view::View& front() const { return *items_.front().view; }
    const level_view::View& back() const { return *items_.back().view; }
    const level_view::View& operator[](std::size_t i) const { return *items_[i].view; }
    const_iterator begin() const noexcept { return const_iterator(items_.begin()); }
    const_iterator end() const noexcept { return const_iterator(items_.end()); }

private:
    std::vector<Item> items_;
};

} // namespace level_checked
