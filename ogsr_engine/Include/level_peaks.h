// Tracks peak demand for capped draw lists per level and view.
// Demand is noted before the cap is tested, so a refused list is in the table too.
// No cap is changed here. std only.

#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <string>

namespace level_peaks {
// Maximum static draws one native view accepts.
inline constexpr std::size_t kMaxStaticViewDraws = 8192;
constexpr bool staticViewFits(std::size_t draws) noexcept { return draws <= kMaxStaticViewDraws; } // Checks a proposed static draw count against the native view pass budget.

// Row identities: append only, the names are what the tables are keyed by.
#define LEVEL_PEAK_LISTS(X) \
    X(static_view) X(surface_rigid) X(surface_skin) X(surface_hands) X(equipment) X(rigid) X(skin) \
    X(emissive) X(emissive_visit) X(forward) X(particle) X(wallmark) X(wallmark_visit) \
    X(transparent_sorted) X(transparent_hud) X(transparent_distort) X(transparent_priority) \
    X(transparent_ordinal) X(transparent_sum) X(reticle) X(ui) X(shadow_cascade) X(local_total) \
    X(hands_draw) X(equipment_draw) X(shadow_ordinal) X(hud_ordinal) X(priority_demand) X(priority_ordinal) \
    X(lod_groups) X(grass_batches) X(particle_visit)

enum class List : unsigned {
#define LEVEL_PEAK_ENUM(n) n,
    LEVEL_PEAK_LISTS(LEVEL_PEAK_ENUM)
#undef LEVEL_PEAK_ENUM
    count
};

inline constexpr const char* kNames[] = {
#define LEVEL_PEAK_NAME(n) #n,
    LEVEL_PEAK_LISTS(LEVEL_PEAK_NAME)
#undef LEVEL_PEAK_NAME
};

// A peak above this threshold is logged immediately.
inline constexpr size_t kWatch = 2048;
// Carries one list's measured high-water mark and accepted capacity for the diagnostic sink.
struct Row {
    const char* list;
    bool pip;
    size_t demand, cap;
    bool over, final;
    const char* level;
    // Frame of the recorded view the row comes from; 0 outside recording (the sink takes its own).
    std::uint32_t frame;
};
// Publishes per-list demand and capacity so producer observations can be reported together.
struct Slot {
    std::atomic<size_t> peak{0}, cap{0}, reported{0};
    std::atomic<bool> watched{false}, refused{false};
};
// Keeps the current level's peak counters and the callback that consumes changed totals.
struct State {
    Slot slots[2][static_cast<unsigned>(List::count)];
    void (*sink)(const Row&) = nullptr;
    bool (*pip)() = nullptr;
    // Copied while the level is alive: the unload flush runs inside ~IGame_Level,
    // where the level's virtual name() is already gone.
    std::string level = "none";
};

inline State& state() {
    static State s;
    return s;
}
// The level's name is written on the main thread and read by the recorder's rows, which may run meanwhile
// with a render thread (N9 T2).
inline std::mutex& levelLock() {
    static std::mutex lock;
    return lock;
}
// Names the level used by subsequent receipts, defaulting to none for an empty name. Every main view asks;
// the string is written only for a new name (N9 T0): a row from below present() reads it at any time.
// True when it was written.
inline bool setLevel(const char* name) {
    const char* wanted = name != nullptr && name[0] != '\0' ? name : "none";
    const std::scoped_lock guard(levelLock());
    if (state().level == wanted)
        return false;
    state().level = wanted;
    return true;
}

// A null sink turns collection and rows off (every mode but native-only).
// -1: ask the renderer. A packet-side counter knows its own view.
inline int& viewOverride() {
    static thread_local int v = -1;
    return v;
}
inline std::uint32_t& frameOverride() {
    static thread_local std::uint32_t f = 0;
    return f;
}
// Groups peak observations by the active view and restores the caller's attribution at scope exit.
// The recorder gives the view's frame too: a row from below present() must not read the renderer or the
// device, which may already be on a later frame. An inner scope without a frame keeps the outer one.
struct ViewScope {
    int before = viewOverride();
    std::uint32_t frameBefore = frameOverride();
    explicit ViewScope(bool pip, std::uint32_t frame = 0) {
        viewOverride() = pip ? 1 : 0;
        if (frame)
            frameOverride() = frame;
    }
    ~ViewScope() {
        viewOverride() = before;
        frameOverride() = frameBefore;
    }
    ViewScope(const ViewScope&) = delete;
    ViewScope& operator=(const ViewScope&) = delete;
};
// Installs the report sink and the fallback callback for identifying the current view.
inline void configure(void (*sink)(const Row&), bool (*pip)()) {
    state().sink = sink;
    state().pip = pip;
}
// Publishes one list's latest counters and remembers the reported peak.
inline void emit(Slot& slot, unsigned list, bool pip, bool final) {
    const size_t demand = slot.peak.load(), cap = slot.cap.load();
    slot.reported.store(demand);
    if (state().sink) {
        const std::scoped_lock guard(levelLock()); // the sink reads the name
        state().sink(Row{kNames[list], pip, demand, cap, demand > cap, final, state().level.c_str(), frameOverride()});
    }
}

// demand: entries the list would hold if nothing were refused (a push site passes size + 1).
inline void note(List list, size_t demand, size_t cap) {
    State& s = state();
    if (!s.sink)
        return;
    const bool pip = viewOverride() >= 0 ? viewOverride() == 1 : (s.pip && s.pip());
    const unsigned i = static_cast<unsigned>(list);
    Slot& slot = s.slots[pip ? 1 : 0][i];
    size_t seen = slot.peak.load(std::memory_order_relaxed);
    while (demand > seen && !slot.peak.compare_exchange_weak(seen, demand)) {
    }
    slot.cap.store(cap, std::memory_order_relaxed);
    // Once each: the watch mark and the first refusal. The stop that follows a refusal
    // must not take the row with it.
    bool now = demand > cap && !slot.refused.exchange(true);
    now = (demand > kWatch && !slot.watched.exchange(true)) || now;
    if (now)
        emit(slot, i, pip, false);
}

// Per frame (final = false): rows for peaks that grew by a quarter since their last row.
// At level unload (final = true): every list seen, then the table starts again.
inline void flush(bool final) {
    State& s = state();
    for (unsigned v = 0; v < 2; ++v)
        for (unsigned i = 0; i < static_cast<unsigned>(List::count); ++i) {
            Slot& slot = s.slots[v][i];
            const size_t peak = slot.peak.load(), reported = slot.reported.load();
            if (peak == 0)
                continue;
            if (final || peak >= reported + reported / 4 + 1)
                emit(slot, i, v == 1, final);
            if (final) {
                slot.peak.store(0);
                slot.reported.store(0);
                slot.watched.store(false);
                slot.refused.store(false);
            }
        }
}

} // namespace level_peaks
