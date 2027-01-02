#pragma once
// Rows of the frame CSV behind -r5_gpu_timers (docs/dx12/GPU_TIMERS.md). No engine or GPU code.
//
// One row per frame and view, kept in memory and written when the level closes. CPU values arrive
// during their frame; GPU values arrive some frames later and find their row by the frame number.
// A frame's row is "open" until its present: a present without a level drops it, so menu and loading
// frames are not kept. Up to kOpenRows frames are open at once and their values may come in any order
// (the render thread writes one frame while the main thread writes the next, N9 T1). Presents come in
// frame order. Rows are reserved ahead and the table stops growing when full.
//
// Author: Claude Sonnet 5.6 (claude-sonnet-5-6, Claude Code), 1 January 2027.

#include "r5_gpu_timer_slots.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <string_view>
#include <vector>

namespace r5_csv
{
// CPU work that is timed per view, in milliseconds.
#define R5_CSV_CPU(X) \
    X(rigid_harvest_hash) \
    X(rigid_check_pre) \
    X(rigid_history) \
    X(rigid_check_post) \
    X(skin_prepare) \
    X(submit) \
    X(submit_rigid_check) \
    X(submit_model_scan) \
    X(submit_copy) \
    X(submit_view_checks) \
    X(lamp_build) \
    X(lamp_static) \
    X(lamp_collect) \
    X(harvest_wallmarks) \
    X(harvest_dynwm) \
    X(harvest_particles) \
    X(harvest_forward) \
    X(harvest_emissive) \
    X(harvest_transparent) \
    X(harvest_meadow) \
    X(harvest_wet) \
    X(commit_setup) \
    X(commit_rigid) \
    X(commit_skin_hands_light /* skin_prepare is part of it */) \
    X(commit_sun) \
    X(commit_effects) \
    X(commit_meadow) \
    X(commit_local) \
    X(commit_emissive) \
    X(commit_tail)

// Counts per view.
#define R5_CSV_COUNTS(X) \
    X(fix_off) \
    X(draws) \
    X(lamps) \
    X(shadowed_lamps) \
    X(shadow_faces) \
    X(shadow_batches) \
    X(upload_bytes) \
    X(frame_upload_bytes) \
    X(rigid_draws) \
    X(rigid_meshes) \
    X(rigid_hashed_bytes) \
    X(rigid_copied_bytes) \
    X(model_upload_bytes) \
    X(model_compare_bytes) \
    X(model_resident_bytes) \
    X(lamp_faces_empty) \
    X(lamp_checked) /* -r5_lamp_mask_check: 1 for a view that was counted */ \
    X(lamp_missed_hits) \
    X(d3d12_creations) \
    X(caster_made)   /* lamp and sun model records built this frame */ \
    X(caster_reused) /* ... and taken from an earlier face or cascade (caster_once) */

// The engine's phase spans of the whole frame, in milliseconds.
#define R5_CSV_PHASES(X) \
    X(frame_move) \
    X(camera) \
    X(parallel) \
    X(frame_mt) \
    X(begin) \
    X(render) \
    X(present) \
    X(wait_tasks) \
    X(d3d11_messages) \
    X(messages) \
    X(r_calculate) \
    X(r_render) \
    X(r_ui) \
    X(r_static_wait) \
    X(r_sun_prepare) \
    X(r_dynamic) \
    X(r_lights) \
    X(r_graph) \
    X(r_hands) \
    X(r_sun_consume) \
    X(r_harvest) \
    X(r_local_lights) \
    X(r_commit) \
    X(live_record) \
    X(gpu_wait) \
    X(swapchain) \
    X(present_compose) \
    X(present_ui) \
    X(present_ui_check) \
    X(present_execute) \
    X(present_signal) \
    X(latency_wait) \
    X(fps_lock) \
    X(latency_wait_next) \
    X(render_wait) /* the main thread's wait for the render thread (`on`, N9 T2) */ \
    X(render_job)  /* the render thread's job of a frame that was not waited for (`on`) */

#define R5_CSV_ID(id) id,
#define R5_CSV_NAME(id) #id,
enum class Cpu : unsigned { R5_CSV_CPU(R5_CSV_ID) count };
enum class Count : unsigned { R5_CSV_COUNTS(R5_CSV_ID) count };
enum class Phase : unsigned { R5_CSV_PHASES(R5_CSV_ID) count };
inline constexpr std::size_t kCpuCount = static_cast<std::size_t>(Cpu::count);
inline constexpr std::size_t kCountCount = static_cast<std::size_t>(Count::count);
inline constexpr std::size_t kPhaseCount = static_cast<std::size_t>(Phase::count);
inline constexpr const char* kCpuNames[kCpuCount] = {R5_CSV_CPU(R5_CSV_NAME)};
inline constexpr const char* kCountNames[kCountCount] = {R5_CSV_COUNTS(R5_CSV_NAME)};
inline constexpr const char* kPhaseNames[kPhaseCount] = {R5_CSV_PHASES(R5_CSV_NAME)};
#undef R5_CSV_ID
#undef R5_CSV_NAME

// The phases that run inside `present`. cpu_present_rest_ms is what `present` takes beyond them.
// The last four are waits; a name that is not a phase here is skipped.
inline constexpr const char* kPresentParts[] = {"live_record", "gpu_wait", "swapchain", "present_compose",
    "present_ui", "present_ui_check", "present_execute", "present_signal", "latency_wait", "fps_lock",
    "latency_wait_next", "render_wait"};
// A frame with `render_job`: only these parts of its `present` ran on the main thread, the rest of its
// recording ran beside it.
inline constexpr const char* kMainPresentParts[] = {"latency_wait", "fps_lock", "latency_wait_next", "render_wait"};

inline const char* name(Cpu part) { return kCpuNames[static_cast<std::size_t>(part)]; }

// Rows one level can keep: about 16 minutes at 200 frames a second.
inline constexpr std::size_t kRowLimit = 200000;
// Frames that can be open at once: the render thread's, the main thread's and one to spare.
inline constexpr std::size_t kOpenRows = 3;

// Distinct values among the first `count`, which are sorted in place: the up to six light rows of a
// point lamp name one lamp.
inline std::size_t distinct(const void** values, std::size_t count) noexcept
{
    std::sort(values, values + count);
    return static_cast<std::size_t>(std::unique(values, values + count) - values);
}

// Vertex and index bytes of one draw's mesh, 0 without one.
template <class Draw> std::uint64_t meshBytes(const Draw& draw) noexcept
{
    if (!draw.geometry)
        return 0;
    const auto& mesh = *draw.geometry;
    return mesh.vb.size() * sizeof(mesh.vb[0]) + mesh.ib.size() * sizeof(mesh.ib[0]);
}

// Draws, meshes of different content (by `mesh` hash) and mesh bytes of one rigid stream. `scratch`
// holds at least the stream's draw limit and is overwritten.
struct RigidStats
{
    std::uint64_t draws, meshes, bytes;
};
template <class Stream, std::size_t N>
RigidStats rigidStats(const Stream& stream, std::array<std::uint64_t, N>& scratch) noexcept
{
    RigidStats out{stream.draws.size(), 0, 0};
    std::size_t n = 0;
    for (const auto& draw : stream.draws)
    {
        out.bytes += meshBytes(draw);
        if (n < N)
            scratch[n++] = draw.mesh;
    }
    std::sort(scratch.begin(), scratch.begin() + n);
    out.meshes = static_cast<std::uint64_t>(std::unique(scratch.begin(), scratch.begin() + n) - scratch.begin());
    return out;
}

struct View
{
    float gpu[r5_gpu::kPassCount];
    float lightsBatch[r5_gpu::kLightBatchValues];
    float cpu[kCpuCount];
    std::uint32_t counts[kCountCount];
    bool used;
};

struct Row
{
    std::uint32_t frame;
    double presentMs;
    double inputMs; // when the main thread read the input of the frame, 0 without
    std::uint32_t timeGlobal;
    r5_gpu::State gpu;
    float gpuFrameMs;
    float phases[kPhaseCount];
    View views[r5_gpu::kViews];
};

class Table
{
public:
    // Reserves all rows, so a frame allocates nothing.
    explicit Table(std::size_t limit = kRowLimit) : limit_(limit) { rows_.reserve(limit); }

    // A phase span of `frame` by name; other names are not columns and are ignored.
    void phase(std::uint32_t frame, const char* category, double ms) noexcept
    {
        for (std::size_t i = 0; i < kPhaseCount; ++i)
            if (std::strcmp(kPhaseNames[i], category) == 0)
            {
                if (Row* target = row(frame))
                    target->phases[i] += static_cast<float>(ms);
                return;
            }
    }
    // The moment the input of `frame` was read, on the clock of present_ms; the first one counts.
    void input(std::uint32_t frame, double ms) noexcept
    {
        if (Row* target = row(frame); target && target->inputMs == 0.0)
            target->inputMs = ms;
    }
    void cpu(std::uint32_t frame, unsigned view, Cpu part, double ms) noexcept
    {
        Row* target = row(frame);
        if (!target)
            return;
        View& v = target->views[view < r5_gpu::kViews ? view : 0];
        v.cpu[static_cast<std::size_t>(part)] += static_cast<float>(ms);
        v.used = true;
    }
    // Adds to a count, which stays at its largest value when it would overflow.
    void count(std::uint32_t frame, unsigned view, Count item, std::uint64_t value) noexcept
    {
        Row* target = row(frame);
        if (!target)
            return;
        View& v = target->views[view < r5_gpu::kViews ? view : 0];
        std::uint32_t& out = v.counts[static_cast<std::size_t>(item)];
        const std::uint64_t sum = out + value;
        out = sum > 0xFFFFFFFFull ? 0xFFFFFFFFu : static_cast<std::uint32_t>(sum);
        v.used = true;
    }

    // The present that ends `frame`. Not kept: no level, or the present failed. A second present with
    // the same frame number changes nothing.
    void present(std::uint32_t frame, double presentMs, std::uint32_t timeGlobal, bool kept) noexcept
    {
        if (!kept)
        {
            for (std::size_t i = 0; i < kOpenRows; ++i)
                if (openValid_[i] && open_[i].frame == frame)
                    openValid_[i] = false;
            return;
        }
        if (find(frame))
            return;
        Row* current = row(frame);
        if (!current)
            return;
        current->presentMs = presentMs;
        current->timeGlobal = timeGlobal;
        // Presents are in frame order: an older frame that is still open will never be presented.
        for (std::size_t i = 0; i < kOpenRows; ++i)
            if (openValid_[i] && open_[i].frame <= frame)
                openValid_[i] = false;
        if (rows_.size() >= limit_)
        {
            ++dropped_;
            return;
        }
        rows_.push_back(*current);
    }

    // The GPU values of an earlier frame. False when its row is not kept.
    bool gpu(const r5_gpu::Result& result) noexcept
    {
        Row* found = find(result.frame);
        if (!found)
        {
            ++unmatched_;
            return false;
        }
        found->gpu = result.state;
        found->gpuFrameMs = result.frameMs;
        for (unsigned v = 0; v < r5_gpu::kViews; ++v)
        {
            if (!result.viewUsed[v])
                continue;
            std::memcpy(found->views[v].gpu, result.ms[v], sizeof result.ms[v]);
            std::memcpy(found->views[v].lightsBatch, result.lightsBatch[v], sizeof result.lightsBatch[v]);
            found->views[v].used = true;
        }
        return true;
    }

    // Writes the header and the rows as text, in chunks, to `out(std::string_view)`.
    template <class Out> void write(Out&& out) const
    {
        std::string text;
        text.reserve(kChunk + 4096);
        header(text);
        for (const Row& r : rows_)
        {
            for (unsigned v = 0; v < r5_gpu::kViews; ++v)
                if (v == 0 || r.views[v].used)
                    line(text, r, v);
            if (text.size() >= kChunk)
            {
                out(std::string_view(text));
                text.clear();
            }
        }
        out(std::string_view(text));
    }

    std::size_t size() const noexcept { return rows_.size(); }
    std::size_t dropped() const noexcept { return dropped_; }
    std::size_t unmatched() const noexcept { return unmatched_; }
    // Forgets all rows; the reserved memory stays.
    void clear() noexcept
    {
        rows_.clear();
        for (bool& valid : openValid_)
            valid = false;
        dropped_ = unmatched_ = 0;
    }

private:
    static constexpr std::size_t kChunk = 1u << 16;

    // The row that takes values of `frame`: an open one, a kept one, or a new open one.
    // Null for a frame older than the last kept one that has no row: it was not kept. With every open
    // row taken, the oldest makes room, and a frame older than all of them gets none.
    Row* row(std::uint32_t frame) noexcept
    {
        for (std::size_t i = 0; i < kOpenRows; ++i)
            if (openValid_[i] && open_[i].frame == frame)
                return &open_[i];
        if (Row* kept = find(frame))
            return kept;
        if (!rows_.empty() && frame < rows_.back().frame)
            return nullptr;
        std::size_t at = 0;
        for (std::size_t i = 0; i < kOpenRows; ++i)
        {
            if (!openValid_[i])
            {
                at = i;
                break;
            }
            if (open_[i].frame < open_[at].frame)
                at = i;
        }
        if (openValid_[at] && frame < open_[at].frame)
            return nullptr;
        open_[at] = {};
        open_[at].frame = frame;
        openValid_[at] = true;
        return &open_[at];
    }
    // The kept rows are in frame order. GPU values can be many rows late: a slot is read when it is
    // used again, and frames without a live main view use none.
    Row* find(std::uint32_t frame) noexcept
    {
        const auto at = std::lower_bound(rows_.begin(), rows_.end(), frame,
            [](const Row& r, std::uint32_t wanted) { return r.frame < wanted; });
        return at != rows_.end() && at->frame == frame ? &*at : nullptr;
    }

    static void header(std::string& text)
    {
        text += "frame,view,present_ms,time_global_ms,gpu_state,gpu_frame_ms";
        for (const char* pass : r5_gpu::kPassNames)
            text.append(",gpu_").append(pass).append("_ms");
        for (unsigned b = 0; b < r5_gpu::kLightBatches; ++b)
        {
            text += ",gpu_lights_batch";
            integer(text, b);
            text += "_ms";
        }
        text += ",gpu_lights_batch_more_ms";
        for (const char* item : kCountNames)
            text.append(",").append(item);
        for (const char* part : kCpuNames)
            text.append(",cpu_").append(part).append("_ms");
        for (const char* phaseName : kPhaseNames)
            text.append(",cpu_").append(phaseName).append("_ms");
        text += ",cpu_present_rest_ms,input_to_present_ms\n";
    }

    static void number(std::string& text, double value, int precision = 4)
    {
        char digits[64];
        const auto result =
            std::to_chars(digits, digits + sizeof digits, value, std::chars_format::fixed, precision);
        text.append(digits, result.ptr);
    }
    static void integer(std::string& text, std::uint64_t value)
    {
        char digits[24];
        const auto result = std::to_chars(digits, digits + sizeof digits, value);
        text.append(digits, result.ptr);
    }

    // The part of `present` that no other column names. 0 without a `present` span.
    static double phaseOf(const Row& r, const char* phaseName) noexcept
    {
        for (std::size_t i = 0; i < kPhaseCount; ++i)
            if (std::strcmp(kPhaseNames[i], phaseName) == 0)
                return r.phases[i];
        return 0.0;
    }
    static double presentRest(const Row& r) noexcept
    {
        double rest = phaseOf(r, "present");
        if (rest == 0.0)
            return 0.0;
        if (phaseOf(r, "render_job") != 0.0)
        {
            for (const char* part : kMainPresentParts)
                rest -= phaseOf(r, part);
            return rest;
        }
        for (const char* part : kPresentParts)
            rest -= phaseOf(r, part);
        return rest;
    }

    static void line(std::string& text, const Row& r, unsigned view)
    {
        const View& v = r.views[view];
        const bool main = view == 0;
        integer(text, r.frame);
        text += main ? ",main," : ",pip,";
        // The frame-wide columns are written on the main row only.
        if (main)
            number(text, r.presentMs, 3);
        text += ',';
        if (main)
            integer(text, r.timeGlobal);
        text += ',';
        text += r5_gpu::name(r.gpu);
        text += ',';
        if (main && (r.gpu == r5_gpu::State::ok || r.gpu == r5_gpu::State::overflow))
            number(text, r.gpuFrameMs);
        for (std::size_t p = 0; p < r5_gpu::kPassCount; ++p)
        {
            text += ',';
            if (r.gpu == r5_gpu::State::ok)
                number(text, v.gpu[p]);
        }
        for (const float batch : v.lightsBatch)
        {
            text += ',';
            if (r.gpu == r5_gpu::State::ok)
                number(text, batch);
        }
        for (std::size_t i = 0; i < kCountCount; ++i)
        {
            text += ',';
            integer(text, v.counts[i]);
        }
        for (std::size_t i = 0; i < kCpuCount; ++i)
        {
            text += ',';
            number(text, v.cpu[i]);
        }
        for (std::size_t i = 0; i < kPhaseCount; ++i)
        {
            text += ',';
            if (main)
                number(text, r.phases[i]);
        }
        text += ',';
        if (main)
            number(text, presentRest(r));
        text += ',';
        if (main && r.inputMs > 0.0)
            number(text, r.presentMs - r.inputMs, 3);
        text += '\n';
    }

    std::size_t limit_;
    std::vector<Row> rows_;
    Row open_[kOpenRows]{};
    bool openValid_[kOpenRows]{};
    std::size_t dropped_ = 0, unmatched_ = 0;
};
} // namespace r5_csv
