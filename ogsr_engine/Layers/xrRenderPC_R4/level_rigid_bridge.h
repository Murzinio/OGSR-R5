#pragma once
#include "../../Include/r5_diag_gate.h"

#include "level_recover_bridge.h"
#include "../../Include/level_peaks.h"
// N6 M1 rigid-object producer (-level_rigid, exact argv switch).
// Included from the engine PCH context (r4_loader.cpp / r4_R_render.cpp /
// r__dsgraph_render.cpp after stdafx.h); never from a backend header.
//
// Scope of this milestone: the already-sorted immediate dynamic list at
// priority 0, pass 0, phase NORMAL. Every candidate is counted, the types
// 4/5 (MT_SKELETON_GEOMDEF_PM / _ST) in RM_SINGLE are selected, other
// skeletons are counted as multi and every other type as other. Nothing is
// skipped silently: a malformed eligible draw fails the view with one
// LEVELIVE error line.
//
// For each selected draw the producer reads only the CPU replicas the loader
// already keeps (CSkeletonX vertex block and index replica, no mapped upload
// buffer, no hardware read), rebuilds the full local-space mesh (position and
// normal per vertex, whole u16 index buffer) and the actual world matrix
// Fmatrix(item.Matrix) * LL_GetTransform_R(bone) that CSkeletonX::_Render
// itself composes for RM_SINGLE. The chosen index window is exactly the one
// Render selects: the PM slide window for calcLOD(ssa) with the absolute
// window offset, or the full ST range.
//
// Native DX12 converts and hashes each source mesh once and then shares it
// between its draws (level_rigid_store.h). Vulkan, the R4 control and the
// mesh_reuse switch off convert every draw again and check each on its own.
// -r5_rigid_no_reuse converts every draw again too, but keeps the checks of one
// published mesh shared; for single measurements.
// -level_live_full_mesh_check converts every draw, compares it with the kept
// mesh and fails the view on a difference, also with either of those.
//
// The mode requires the exact -level_atmosphere pairing (therefore the whole
// N3/N4 live chain) and either native live (-level_live) or the R4 control
// (-level_live_control). Without a mode or without atmosphere the switch is
// rejected loudly instead of falling back.
//
// Ownership: the producer never writes a file and never touches a backend.
// prepare() resolves continuity and installs the stream in level_view::View::
// rigid before level_live_bridge::commit dispatches that view, so the native
// and the R4 control adapters persist <view>.rigid from their actual issue and
// draw exactly the submitted stream. After acceptance the producer logs
//   LEVELRIGID <dev> <pip|main> <total> <selected> <multi> <other>
//             <historyCount> <digest16>
//   LEVELRIGIDKEY <dev> <pip|main> <selected> <hash16>
// where the key row hashes the ordered submitted stream with the fields the
// independent R4 observer hashes from the actual call (ordinal, object,
// lifetime, model low/high, child, bone, first, count, vertices, world[16]).
//
// Authors: DeepSeek V4.1 Flash (deepseek)

#include "../../Include/r5_timing.h"
#include "../../Include/vk_frame_log.h"
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <string>
#include <utility>
#include <vector>
#include <shellapi.h>

#include "../../Include/level_live.h"
#include "../../Include/level_view.h"
#include "../../Include/level_rigid_store.h"
#include "../../xr_3da/bone.h" // vertBoned1W rows of the CPU replicas
#include "level_skin_bridge.h" // N6 M2 skin producer of the same view

#include "../../Include/level_backend.h"
#include "../../Include/level_r4_pack.h"
extern ENGINE_API int g_current_renderer;

namespace level_rigid_bridge
{

// Frozen draw-list limit of level_rigid::validate (draws per view, empty
// included). Checked before any allocation so a runaway list fails, not grows.
constexpr uint32_t kMaxDraws = 4096u;

// Classification of one pass-0 dynamic candidate.
enum class Kind : uint8_t
{
    Other = 0,  // not a skeleton mesh (type other than 4/5)
    Multi = 1,  // skeleton mesh, render mode not RM_SINGLE
    Single = 2, // skeleton mesh in RM_SINGLE: selected
};

// One candidate as the traversal sees it. The handles keep the visual's CPU
// replicas, never mapped GPU memory.
struct Candidate
{
    Kind kind = Kind::Other;
    uint32_t object = 0;
    uint32_t lifetime = 0;
    const char* model = nullptr; // exact debug name bytes, NUL terminated
    uint32_t child = 0;
    uint32_t bone = 0;
    uint32_t first = 0; // absolute index into the local index replica
    uint32_t count = 0;
    uint32_t vertices = 0;
    float world[16]{};
    // Whole local-space vertex block of the part; rows carry position and
    // normal in their own typed members, never as raw float arithmetic across
    // struct boundaries.
    ref_smem<vertBoned1W> vertexBlock;
    uint32_t vbRows = 0;
    ref_smem<u16> indexBlock;
    uint32_t ibCount = 0;
};

// The producer's mesh cache, keyed and pinned by the shared-memory blocks.
using MeshStore = level_rigid_store::Store<ref_smem<vertBoned1W>, ref_smem<u16>>;

// Bridge state: switches, view harvest, counters and continuity.
struct State
{
    bool parsed = false;
    bool enabled = false;
    bool native = false;
    bool control = false;
    bool failed = false;
    bool collecting = false;
    bool open = false;
    bool viewRequested = false; // this view began a rigid harvest
    uint32_t generation = 0;
    uint32_t viewDev = 0;
    bool viewPip = false;
    uint32_t total = 0;
    uint32_t selected = 0;
    uint32_t multi = 0;
    uint32_t other = 0;
    double hashMs = 0.0; // mesh hashing of the harvest, CSV only
    uint64_t hashedStart = 0; // level_rigid::meshBytesHashed at beginView, CSV only
    uint64_t copiedBytes = 0; // mesh bytes copied from the source arrays for the view, CSV only
    level_rigid::History history;
    level_rigid::Stream stream;
    bool noReuse = false;  // -r5_rigid_no_reuse
    bool reuseOff = false; // the mesh_reuse switch as the last view read it
    MeshStore meshes;
};

// The process-wide rigid producer state.
inline State& state()
{
    static State s;
    return s;
}

// Resets the stream and the per-view counters.
inline void clearCounters(State& s)
{
    s.stream = level_rigid::Stream{};
    s.total = 0;
    s.selected = 0;
    s.multi = 0;
    s.other = 0;
    s.viewDev = 0;
    s.viewPip = false;
}

// Logs a clear of the mesh store that released something.
inline void logMeshClear(const char* reason, const level_rigid_store::Dropped& dropped)
{
    if (dropped.entries == 0)
        return;
    Msg("LEVELRIGIDSTORE clear reason=%s entries=%u bytes=%llu hits=%llu compared=%llu", reason,
        static_cast<unsigned>(dropped.entries), static_cast<unsigned long long>(dropped.bytes),
        static_cast<unsigned long long>(dropped.hits), static_cast<unsigned long long>(dropped.compared));
}

// Releases every cached mesh and its source handles.
inline void clearMeshes(State& s, const char* reason)
{
    logMeshClear(reason, s.meshes.clear());
}

// Resets the counters and closes the view harvest.
inline void clearView(State& s)
{
    clearCounters(s);
    s.collecting = false;
    s.open = false;
    s.viewRequested = false;
    s.meshes.reopen();
}

// Poisons the run with one LEVELIVE error row.
inline void fail(const char* token)
{
    State& s = state();
    if (s.failed)
        return;
    s.failed = true;
    s.collecting = false;
    s.open = false;
    // A view that already began a harvest stays requested: its commit must
    // fail before dispatch instead of publishing a static-only view.
    clearCounters(s);
    Msg("LEVELIVE error %s", token ? token : "unknown");
}

// Exact case-sensitive switch parse on the main thread, once. A malformed
// combination never falls back to a narrower mode.
inline void initOnce()
{
    State& s = state();
    if (s.parsed)
        return;
    s.parsed = true;
    const level_recover::ParseGuard guard{s.failed};

    int argc = 0;
    LPWSTR* argv = r5_diag_gate::argv(&argc);
    if (!argv)
    {
        level_recover::latch().fatal();
        fail("command_line_parse_failed");
        return;
    }

    bool sawRigid = false;
    bool sawLive = false;
    bool sawControl = false;
    bool sawAtmosphere = false;
    bool noReuse = false;
    bool duplicate = false;
    for (int i = 1; i < argc; ++i)
    {
        if (std::wcscmp(argv[i], L"-r5_rigid_no_reuse") == 0)
        {
            noReuse = true;
        }
        else if (std::wcscmp(argv[i], L"-level_rigid") == 0)
        {
            if (sawRigid)
            {
                duplicate = true;
                break;
            }
            sawRigid = true;
        }
        else if (std::wcscmp(argv[i], L"-level_live") == 0)
        {
            sawLive = true;
        }
        else if (std::wcscmp(argv[i], L"-level_live_control") == 0)
        {
            sawControl = true;
        }
        else if (std::wcscmp(argv[i], L"-level_atmosphere") == 0)
        {
            sawAtmosphere = true;
        }
    }
    LocalFree(argv);

    if (!sawRigid)
        return;
    if (duplicate)
    {
        fail("duplicate_level_rigid_switch");
        return;
    }
    if (sawLive == sawControl)
    {
        fail(sawLive ? "invalid_level_rigid_mode" : "level_rigid_requires_mode");
        return;
    }
    if (!sawAtmosphere)
    {
        fail("level_rigid_requires_atmosphere");
        return;
    }
    if (sawLive && !level_backend::catalogUploads())
    {
        fail("level_rigid_requires_r5");
        return;
    }
    if (sawControl && (level_backend::catalogUploads() || g_current_renderer == 5))
    {
        fail("level_rigid_control_requires_r4");
        return;
    }

    s.enabled = true;
    s.native = sawLive;
    s.control = sawControl;
    s.noReuse = noReuse;
    level_rigid::unsharedRun = sawControl;
    if (noReuse)
        Msg("LEVELRIGIDSTORE reuse=0");
}

// Armed and not failed.
inline bool active()
{
    if (!state().parsed)
        initOnce();
    const State& s = state();
    return s.enabled && !s.failed;
}

// Armed for the whole run: the switch and its mode were accepted. Independent
// of a later failure, so the native bypass never falls back to D3D11 once the
// producer has armed.
inline bool enabled()
{
    if (!state().parsed)
        initOnce();
    return state().enabled;
}

// Armed in R4 control mode.
inline bool control()
{
    return enabled() && state().control;
}

// Armed in native mode.
inline bool native()
{
    return enabled() && state().native;
}

// True from beginView until prepare, cancel or unload: this view must be
// prepared or its commit fails.
inline bool requested()
{
    return state().viewRequested;
}

// Level replacement: one monotonic generation, no wrap, and no continuity
// across the replacement.
// M4 1c: forget a recoverable failure (the live bridge decides when).
inline void recover()
{
    State& s = state();
    s.failed = false;
    clearView(s);
    s.history.clear();
}

// Bumps the generation and drops continuity on load; an open view fails.
inline void onLevelLoad()
{
    if (!enabled())
        return;
    State& s = state();
    clearMeshes(s, "load");
    if (s.open || s.viewRequested)
    {
        fail("rigid_view_not_closed");
        return;
    }
    if (s.generation == UINT32_MAX)
    {
        fail("rigid_generation_exhausted");
        return;
    }
    ++s.generation;
    clearView(s);
    s.history.clear();
}

// Drops the view, continuity and cached meshes on unload.
inline void onLevelUnload()
{
    State& s = state();
    clearView(s);
    s.history.clear();
    clearMeshes(s, "unload");
}

// A lost view drops every cached mesh too, and collects nothing more: the
// request stays until the view is cancelled, and nothing fills the store again.
inline void clearCaches()
{
    State& s = state();
    s.collecting = false;
    logMeshClear("lost_view", s.meshes.lose());
}

// Opens one view. False when the producer cannot harvest (mode not armed,
// already failed, or a previous view was not closed): the caller then leaves
// the dynamic graph alone instead of guessing.
inline bool beginView(uint32_t dev, bool pip)
{
    if (!active())
        return false;
    State& s = state();
    if (s.open || s.viewRequested)
    {
        fail("duplicate_rigid_view");
        return false;
    }
    if (s.generation == 0)
    {
        fail("invalid_generation");
        return false;
    }
    clearCounters(s);
    s.meshes.reopen();
    // The switch is read here, before the view's collection; a change drops the store.
    const bool reuseOff = level_rigid::meshReuseOff();
    if (reuseOff != s.reuseOff)
    {
        s.reuseOff = reuseOff;
        clearMeshes(s, "switch");
    }
    s.hashMs = 0.0;
    s.hashedStart = level_rigid::meshBytesHashed.load(std::memory_order_relaxed);
    s.copiedBytes = 0;
    s.viewDev = dev;
    s.viewPip = pip;
    s.stream.active = true;
    s.stream.generation = s.generation;
    s.open = true;
    s.collecting = true;
    s.viewRequested = true;
    // [N6 M2] The skinned stream of this view begins at the same point; a
    // no-op without the exact -level_skin switch. Its own failures never
    // change the rigid request: level_live_bridge::commit fails the view when
    // the skin producer is in a failed state.
    level_skin_bridge::beginView(dev, pip);
    return true;
}

// One pass-0 candidate of the current view, already classified by the actual
// visual type and render mode.
// A refusal before the candidate was counted.
inline void refuse(const char* token)
{
    if (!level_recover::dropDraw("rigid", token))
        fail(token);
}

// Counts one surveyed candidate and keeps it when selected.
inline void consider(const Candidate& c)
{
    State& s = state();
    if (!s.collecting || s.failed)
        return;
    if (s.total == UINT32_MAX)
    {
        fail("rigid_candidate_overflow");
        return;
    }
    ++s.total;
    if (c.kind == Kind::Other)
    {
        ++s.other;
        return;
    }
    if (c.kind == Kind::Multi)
    {
        ++s.multi;
        return;
    }

    // Selected: every structural precondition is checked here so a malformed
    // draw reports a specific token instead of only failing validate later.
    // A refused candidate takes back its own count; the others stay.
    const auto refuseOne = [&s](const char* token) {
        if (level_recover::dropDraw("rigid", token))
            --s.total;
        else
            fail(token);
    };
    if (!c.model || !*c.model)
    {
        refuseOne("rigid_model_missing");
        return;
    }
    if (c.object >= 65535u)
    {
        refuseOne("rigid_object_id");
        return;
    }
    if (c.lifetime == 0)
    {
        refuseOne("rigid_object_lifetime");
        return;
    }
    if (c.child >= 65535u)
    {
        refuseOne("rigid_child_id");
        return;
    }
    if (c.bone >= 65535u)
    {
        refuseOne("rigid_bone_id");
        return;
    }
    if (!*c.vertexBlock || c.vbRows == 0 || c.vbRows > 65536u)
    {
        refuseOne("rigid_vertex_replica_missing");
        return;
    }
    if (!*c.indexBlock || c.ibCount == 0)
    {
        refuseOne("rigid_index_replica_missing");
        return;
    }
    if (c.count == 0 || (c.count % 3u) != 0)
    {
        refuseOne("rigid_index_count");
        return;
    }
    if (static_cast<uint64_t>(c.first) + c.count > c.ibCount)
    {
        refuseOne("rigid_index_range");
        return;
    }
    if (c.vertices == 0 || c.vertices > c.vbRows)
    {
        refuseOne("rigid_vertex_range");
        return;
    }
    for (int i = 0; i < 16; ++i)
    {
        if (!std::isfinite(c.world[i]))
        {
            refuseOne("rigid_world_not_finite");
            return;
        }
    }
    // Strict runs keep failing at stream validation.
    if (!level_rigid::detail::affineMatrix(c.world) && level_recover::dropDraw("rigid", "rigid_world_not_affine"))
    {
        --s.total;
        return;
    }
    level_peaks::note(level_peaks::List::rigid, s.stream.draws.size() + 1, kMaxDraws);
    if (s.selected == UINT32_MAX || s.stream.draws.size() >= kMaxDraws)
    {
        refuseOne("rigid_draw_limit");
        return;
    }

    level_rigid::Draw draw{};
    draw.object = c.object;
    draw.lifetime = c.lifetime;
    draw.model = level_rigid::modelHash(c.model);
    if (draw.model == 0)
    {
        refuseOne("rigid_model_hash");
        return;
    }
    draw.child = c.child;
    draw.bone = c.bone;
    draw.first = c.first;
    draw.count = c.count;
    draw.vertices = c.vertices;
    std::memcpy(draw.world, c.world, sizeof(draw.world));
    // No accepted history yet: the no-history rule requires an identical
    // previous until History::resolve proves continuity.
    std::memcpy(draw.previous, c.world, sizeof(draw.previous));
    draw.history = false;

    // Only native DX12 keeps meshes: Vulkan's checks expect a new mesh for every
    // draw, and the R4 control compares against DX12, so it shares nothing.
    const level_rigid_store::Mode mode{ s.native && !level_rules::vulkan(), !s.noReuse && !s.reuseOff,
        level_mesh_check::forceFull.load(std::memory_order_relaxed) };
    const level_rigid_store::Key key{ c.vertexBlock._get(), c.indexBlock._get(), c.vbRows, c.ibCount };
    const auto build = [&]() -> level_rigid_store::Built {
        auto mesh = std::make_shared<level_rigid::Mesh>();
        mesh->vb.resize(c.vbRows);
        const vertBoned1W* vertices = *c.vertexBlock;
        for (uint32_t row = 0; row < c.vbRows; ++row)
        {
            const vertBoned1W& src = vertices[row];
            level_rigid::Vertex& dst = mesh->vb[row];
            dst.position[0] = src.P.x;
            dst.position[1] = src.P.y;
            dst.position[2] = src.P.z;
            dst.normal[0] = src.N.x;
            dst.normal[1] = src.N.y;
            dst.normal[2] = src.N.z;
            if (level_backend::vulkan())
                level_r4_pack::direction(dst.normal);
        }
        const u16* indices = *c.indexBlock;
        mesh->ib.assign(indices, indices + c.ibCount);
        draw.geometry = mesh;
        std::uint64_t hash;
        if (r5_timing::csvOn())
        {
            s.copiedBytes += r5_csv::meshBytes(draw);
            const long long start = r5_timing::ticks();
            hash = level_rigid::meshHash(*mesh);
            s.hashMs += r5_timing::elapsedMs(start);
        }
        else
            hash = level_rigid::meshHash(*mesh);
        return { std::move(mesh), hash };
    };
    const level_rigid_store::Taken taken = s.meshes.take(key, mode, c.vertexBlock, c.indexBlock, build);
    logMeshClear("full", taken.dropped);
    draw.geometry = taken.part.mesh;
    draw.mesh = taken.part.hash;
    if (taken.changed)
    {
        Msg("LEVELMESHCHECK rigid_changed object=%u child=%u model=%s", c.object, c.child, c.model);
        fail("rigid_mesh_changed");
        return;
    }

    for (const level_rigid::Draw& other : s.stream.draws)
    {
        if (other.object == draw.object && other.lifetime == draw.lifetime &&
            other.model == draw.model && other.child == draw.child)
        {
            fail("duplicate_rigid_draw");
            return;
        }
    }

    s.stream.draws.push_back(std::move(draw));
    ++s.selected;
}

// Producer-side key hash: FNV-1a 64 over the ordered submitted stream, one row
// of 26 little-endian uint32 words per draw. Never shared with the observer.
inline uint64_t keyHash(const level_rigid::Stream& stream)
{
    constexpr uint64_t kOffset = 14695981039346656037ULL;
    constexpr uint64_t kPrime = 1099511628211ULL;
    uint64_t h = kOffset;
    auto word = [&h](uint32_t v) {
        for (int i = 0; i < 4; ++i)
        {
            h ^= static_cast<uint64_t>((v >> (8 * i)) & 0xFFu);
            h *= kPrime;
        }
    };
    uint32_t ordinal = 0;
    for (const level_rigid::Draw& d : stream.draws)
    {
        uint32_t world[16]{};
        std::memcpy(world, d.world, sizeof(world));
        word(ordinal++);
        word(d.object);
        word(d.lifetime);
        word(static_cast<uint32_t>(d.model & 0xFFFFFFFFu));
        word(static_cast<uint32_t>(d.model >> 32));
        word(d.child);
        word(d.bone);
        word(d.first);
        word(d.count);
        word(d.vertices);
        for (uint32_t w : world)
            word(w);
    }
    return h;
}

// Formats one LEVELRIGID summary row.
inline std::string formatRigidLine(uint32_t dev, bool pip, uint32_t total, uint32_t selected, uint32_t multi, uint32_t other, uint32_t historyCount, uint64_t digest)
{
    std::string line = "LEVELRIGID ";
    level_live::appendU32(line, dev);
    line.push_back(' ');
    line += pip ? "pip" : "main";
    line.push_back(' ');
    level_live::appendU32(line, total);
    line.push_back(' ');
    level_live::appendU32(line, selected);
    line.push_back(' ');
    level_live::appendU32(line, multi);
    line.push_back(' ');
    level_live::appendU32(line, other);
    line.push_back(' ');
    level_live::appendU32(line, historyCount);
    line.push_back(' ');
    level_live::appendDigest(line, digest);
    return line;
}

// Formats one LEVELRIGIDKEY digest row.
inline std::string formatKeyLine(uint32_t dev, bool pip, uint32_t selected, uint64_t hash)
{
    std::string line = "LEVELRIGIDKEY ";
    level_live::appendU32(line, dev);
    line.push_back(' ');
    line += pip ? "pip" : "main";
    line.push_back(' ');
    level_live::appendU32(line, selected);
    line.push_back(' ');
    level_live::appendDigest(line, hash);
    return line;
}

// Close the current view without publishing anything (the level producer
// rejected the same view or a backend failed): drops the request too, so the
// next view starts clean. A producer failure keeps the request instead, see
// fail().
inline void cancel()
{
    clearView(state());
    // N6 M2: the paired skin view is dropped with the rigid one, so the next
    // view starts clean on both sides.
    level_skin_bridge::cancel();
}

// Close the current view and install its stream in the view that is about to
// be dispatched. Continuity is resolved here, before anything is published; a
// rejected resolve publishes no new history. False means the caller must not
// dispatch this view at all.
inline bool prepare(level_view::View& view, uint32_t dev, bool pip)
{
    State& s = state();
    s.open = false;
    s.collecting = false;
    if (!s.viewRequested)
        return false;
    if (s.failed)
    {
        // Keep the request: the caller fails the commit before dispatch.
        return false;
    }
    if (dev != s.viewDev || pip != s.viewPip)
    {
        fail("rigid_view_mismatch");
        return false;
    }
    if (s.generation == 0)
    {
        fail("invalid_generation");
        return false;
    }

    level_rigid::Stream& stream = s.stream;
    stream.active = true;
    stream.generation = s.generation;

    // The parts of r_commit that the CSV times on their own.
    const unsigned csvView = pip ? 1u : 0u;
    if (r5_timing::csvOn())
        r5_timing::csvCpu(csvView, r5_csv::Cpu::rigid_harvest_hash, s.hashMs);
    {
        r5_timing::Part part(r5_csv::Cpu::rigid_check_pre, csvView);
        if (!level_rigid::validate(stream))
        {
            fail("rigid_validate_failed");
            return false;
        }
    }
    {
        r5_timing::Part part(r5_csv::Cpu::rigid_history, csvView);
        if (!s.history.resolve(stream, pip, dev))
        {
            fail("rigid_history_rejected");
            return false;
        }
    }
    {
        r5_timing::Part part(r5_csv::Cpu::rigid_check_post, csvView);
        if (!level_rigid::validate(stream))
        {
            fail("rigid_history_validate_failed");
            return false;
        }
    }
    // Accounting identity of consider(): every counted candidate is exactly
    // one selected, multi or other. A stream whose draw count disagrees with
    // the selected counter is malformed; fail closed before dispatch.
    const uint64_t classified =
        static_cast<uint64_t>(s.selected) + static_cast<uint64_t>(s.multi) + static_cast<uint64_t>(s.other);
    if (classified != static_cast<uint64_t>(s.total))
    {
        fail("rigid_count_mismatch");
        return false;
    }
    if (static_cast<uint64_t>(s.selected) != static_cast<uint64_t>(stream.draws.size()))
    {
        fail("rigid_selected_count_mismatch");
        return false;
    }

    view.rigid = std::move(stream);
    // Counters stay live for logAccepted(), which clears them after its rows.
    // beginView, cancel, fail and unload still clear them on every other path.
    s.viewRequested = false;
    return true;
}

// Mesh bytes hashed since the view began, the submit check included (CSV only).
inline uint64_t hashedBytes()
{
    return level_rigid::meshBytesHashed.load(std::memory_order_relaxed) - state().hashedStart;
}

// Mesh bytes copied from the source arrays for the view (CSV only).
inline uint64_t copiedBytes()
{
    return state().copiedBytes;
}

// One pair of rows per accepted view, after its LEVELSKY row. The counts and
// the submitted stream come from prepare(), which deliberately leaves the
// counters live so this row sees them; they are cleared here afterwards.
inline void logAccepted(uint32_t dev, bool pip, const level_rigid::Stream& rigid)
{
    State& s = state();
    if (s.failed)
        return;
    if (level_backend::vulkan() ? vk_frame_log::on() : r5_diag_gate::frameLog())
    {
        uint32_t historyCount = 0;
        for (const level_rigid::Draw& d : rigid.draws)
            if (d.history)
                ++historyCount;

        const uint64_t digest = level_rigid::digest(rigid);
        const uint64_t key = keyHash(rigid);
        Msg("%s", formatRigidLine(dev, pip, s.total, s.selected, s.multi, s.other, historyCount, digest).c_str());
        Msg("%s", formatKeyLine(dev, pip, s.selected, key).c_str());
    }
    clearCounters(s);
}

} // namespace level_rigid_bridge
