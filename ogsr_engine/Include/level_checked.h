#pragma once
// Each list of a view is checked in full once per frame, where the scene collection finishes it.
// Author: Claude Sonnet 5.6 (claude-sonnet-5-6).
//
// A Proof records which lists passed their full check: only the named functions below set a bit, and
// only when the check passes. seal() takes the finished view over with those bits: from then on it is
// reachable only as const, and R5 DX12 queues that same object without a copy. It does not repeat the
// check of a proven list when the view is queued, and it does not check the queued views again while
// recording them. A list that was not
// proven is checked when it is queued. -level_live_full_list_check (and -level_live_full_mesh_check)
// brings every check back. R5 Vulkan keeps all its checks.
//
// Between a list's check and seal() the collection changes only camera matrices of the view
// (anti-aliasing jitter) and the world*view-projection products it derives from them. After seal() it
// only reads the view.

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <utility>
#include <vector>

#include "level_emissive.h"
#include "level_foliage.h"
#include "level_forward.h"
#include "level_local.h"
#include "level_meadow.h"
#include "level_particles.h"
#include "level_rules.h"
#include "level_shadow.h"
#include "level_texture.h"
#include "level_transparent.h"
#include "level_view.h"
#include "level_wallmark.h"

namespace level_checked {

enum class List : std::uint32_t {
    staticTrees, sunCasters, lampCasters, wallmarks, particles, forward, emissive, transparent, meadow
};

// Test switch: repeat every check.
inline std::atomic<bool> forceFull{false};

// True when a list that passed its check is not checked again.
inline bool once() noexcept { return !forceFull.load(std::memory_order_relaxed) && !level_rules::vulkan(); }
// True when the queued views, checked when they were queued, are checked again while recording.
inline bool recheck() noexcept { return !once(); }

// A view handed over to be queued, with the lists that passed their check. Const access only.
class Sealed {
public:
    const level_view::View& view() const noexcept { return *view_; }
    // The view itself, for a queue that keeps it.
    const std::shared_ptr<const level_view::View>& shared() const noexcept { return view_; }
    // True when this list need not be checked again.
    bool skip(List list) const noexcept { return once() && (passed_ & bit(list)) != 0u; }

private:
    friend class Proof;
    static constexpr std::uint32_t bit(List list) noexcept { return 1u << static_cast<std::uint32_t>(list); }
    Sealed(std::shared_ptr<const level_view::View> view, std::uint32_t passed) noexcept
        : view_(std::move(view)), passed_(passed) {}
    std::shared_ptr<const level_view::View> view_;
    std::uint32_t passed_;
};

// The checks of one view's lists. Each function runs the full check and remembers a pass.
class Proof {
public:
    // Static draws and every tree row.
    bool staticTrees(const level_view::View& view) { return mark(List::staticTrees, level_foliage::validate(view)); }
    // The sun casters of all three cascades, with the published (no rehash) model checks.
    bool sunCasters(const level_shadow::Stream& stream, const level_catalog::Catalog& cat, std::uint32_t imageCount) noexcept {
        return mark(List::sunCasters, level_shadow::validatePublished(stream, cat, imageCount));
    }
    // The lamp shadow casters of every face, with the volumes, cookies and receiver matrices around them.
    bool lampCasters(const level_local::Stream& local, const level_lighting::Stream& lights,
                     const level_catalog::Catalog& cat, std::uint32_t imageCount, level_local::Diagnosis& diag) noexcept {
        return mark(List::lampCasters, level_local::validate(local, lights, cat, imageCount, false, diag));
    }
    bool wallmarks(const level_wallmark::Stream& stream, const level_catalog::Catalog& cat,
                   const level_texture::Catalog& textures) noexcept {
        return mark(List::wallmarks, level_wallmark::validate(stream, cat, textures));
    }
    bool particles(const level_particles::Stream& stream) {
        return mark(List::particles, level_particles::validate(stream, false));
    }
    bool forward(const level_forward::Stream& stream, const level_catalog::Catalog& cat,
                 const level_texture::Catalog& textures) {
        return mark(List::forward, level_forward::validateMaterials(stream, cat, textures, false));
    }
    // hudProjection and vkHud are read by the Vulkan rules only.
    bool emissive(const level_emissive::Stream& stream, const float viewProjection[16],
                  const float* hudProjection = nullptr, bool vkHud = false) {
        return mark(List::emissive,
            level_emissive::validate(stream, viewProjection, false, hudProjection, vkHud));
    }
    bool transparent(const level_transparent::Stream& stream, const float* viewProjection,
                     const level_catalog::Catalog& cat, const level_texture::Catalog& textures,
                     const float* hudProjection = nullptr) noexcept {
        return mark(List::transparent,
            level_transparent::validate(stream, viewProjection, cat, textures, false, hudProjection));
    }
    bool meadow(const level_meadow::Stream& stream) noexcept {
        return mark(List::meadow, level_meadow::validate(stream, false));
    }

    // True when this list passed and need not be checked again.
    bool skip(List list) const noexcept { return once() && (passed_ & Sealed::bit(list)) != 0u; }
    Sealed seal(std::shared_ptr<const level_view::View> view) const noexcept { return Sealed(std::move(view), passed_); }
    // A copy of a view nobody proved anything about: every list is checked when it is queued.
    static Sealed unproven(const level_view::View& view) {
        return Sealed(std::make_shared<const level_view::View>(view), 0u);
    }

private:
    bool mark(List list, bool passed) noexcept {
        if (passed)
            passed_ |= Sealed::bit(list);
        return passed;
    }
    std::uint32_t passed_ = 0;
};

// The views waiting to be recorded. A view goes in after its checks and is read only from then on.
class ViewQueue {
    using Items = std::vector<std::shared_ptr<const level_view::View>>;

public:
    // Just enough for a range-for over the views.
    class const_iterator {
    public:
        explicit const_iterator(Items::const_iterator at) noexcept : at_(at) {}
        const level_view::View& operator*() const noexcept { return **at_; }
        const level_view::View* operator->() const noexcept { return at_->get(); }
        const_iterator& operator++() noexcept { ++at_; return *this; }
        bool operator==(const const_iterator& other) const noexcept { return at_ == other.at_; }
        bool operator!=(const const_iterator& other) const noexcept { return at_ != other.at_; }

    private:
        Items::const_iterator at_;
    };

    // Keeps the handed-over view. With the full checks switched on it keeps a copy, as before.
    void push_back(const Sealed& sealed) {
        views_.push_back(once() ? sealed.shared() : std::make_shared<const level_view::View>(sealed.view()));
    }
    std::size_t size() const noexcept { return views_.size(); }
    bool empty() const noexcept { return views_.empty(); }
    void clear() noexcept { views_.clear(); }
    void swap(ViewQueue& other) noexcept { views_.swap(other.views_); }
    const level_view::View& front() const { return *views_.front(); }
    const level_view::View& back() const { return *views_.back(); }
    const level_view::View& operator[](std::size_t i) const { return *views_[i]; }
    const_iterator begin() const noexcept { return const_iterator(views_.begin()); }
    const_iterator end() const noexcept { return const_iterator(views_.end()); }

private:
    Items views_;
};

} // namespace level_checked
