# Notes on a faster renderer structure

**Author: Claude Opus 5.6 (claude-opus-5-6), Tech Lead · 1 January 2027**

Step 1 corrected after a check against the source by Claude Sonnet 5.6 (claude-sonnet-5-6), 1 January 2027.

**Status: notes, nothing decided or started.** The owner asked for them. The focused fixes of the [performance plan](R5_PERFORMANCE_PLAN.md) come first; the profile after them decides what of this gets built. Everything marked *expected* is a judgement, not a measurement. Two workers are checking the open points in the source, see [Open](#open).

## The problem in numbers

R5 DX12, standing in the Cordon village, 2560x1440, one run on 1 January 2027. The steps run one after another on the main thread. Lines with a dash are part of the line above.

| Step of the frame | ms |
|---|---|
| Preparing the view (`render`) | 7.9 |
| – joining the parts into one view, with checks (`r_commit`) | 3.8 |
| – collecting objects from the engine's lists (`r_graph`), about 0.5 of it checksums of rigid meshes | 1.4 |
| – sun shadow maps, prepare and consume | 1.3 |
| – lamps and their shadows | 1.1 |
| Recording the draw commands, about 850 draws | 2.9 |
| Rest of present, waiting included | 1.3 |
| Game logic (`frame_move`) | 0.9 |
| **Whole frame** | **13.1** |
| GPU work of one frame, in parallel | 9.6 |

R4 needed about 4 ms for a whole frame at a similar place at Default. The goal is therefore out of reach as long as the main thread does all of this in a row, even if the GPU cost nothing.

The repeated mesh checks are 3.1 ms of this and are being removed now. What is left has three causes:

1. **The scene is rebuilt every frame.** The engine's lists are walked, each object becomes a plain record with copies of its data, the records are checked, joined into one `level_view::View` and copied into the renderer's queue. On the way the same lists are checked in full again: static draws twice, shadow casters three to four times, once of them while recording. Most of it is the same as in the frame before.
2. **The steps wait for each other.** The engine has a thread pool, and R4 uses it: visibility, bones, particles, one task per sun shadow map, tasks for lamp shadows, each with its own command list (`r2_R_calculate.cpp:30-110`, `render_phase_sun.cpp:266`, `:339`, `r2_R_lights.cpp:97`, `:122`). For R5 the same steps run in a row on the main thread (`r4_R_render.cpp:402-520`).
3. **A draw is expensive to record:** 2.9 ms for about 850 draws is more than 3 µs each. State, resources and tables are worked out again for each draw.

There is an advantage too. Because R5 copies everything out of the engine, the finished view doesn't depend on game objects any more. That is the base for recording on other threads, and R4 doesn't have it.

## Principles

- **Do less before doing it in parallel.** Work that disappears needs no synchronisation. Parallel waste also takes cores from AI, sound and the driver.
- **Pay for changes, not for existence.** An object that doesn't move and doesn't change costs a visibility test and nothing else.
- **Check at the border, once.** Data is checked when it enters the scene. Afterwards it can't be changed, so nobody has to check it again. The full checks stay as a test switch.
- **Few large tasks.** A task should be worth at least about 50 to 100 µs, otherwise handing it over costs more than it saves.
- **Same picture.** The order of draws that blend, of lamps and of history updates is fixed by data, never by which thread is faster.
- **One scene, two renderers.** The scene is shared by DX12 and Vulkan; the GPU part stays separate.

## Step 1: keep the scene

*Expected to be the most important step.*

A scene that lives as long as the level, with stable numbers for everything:

| Table | One entry per | Holds | Changes when |
|---|---|---|---|
| Meshes | mesh | buffers in graphics memory, size, bounds | loading, unloading |
| Materials | surface, including animated models | textures, constants, pipeline per pass, flags; values of a single object are kept apart | loading, preset change |
| Caster candidates | face of a lamp's shadow | static geometry inside the lamp's range | the lamp moves, turns or changes its range; distance cuts and level of detail still per frame |
| Instances | visible part of an object | mesh, material, matrix now and before, bounds, flags | the object moves, appears, disappears, changes its model |
| Poses | animated model | bone matrices now and before | every animated frame, once for all passes |
| Lamps | lamp | position, colour, shadow data | the lamp changes |

A frame then does this: take the list of changed objects, update their entries, run visibility per view (camera, sun maps, lamps, scope), and make a sorted list of instance numbers per pass. Recording walks these lists. Static geometry and trees are no longer turned into records every frame. Which of them are visible, their distance cuts and their level of detail are still worked out per view and per frame.

How to get there without a big jump, because both renderers depend on the collector:

1. Shared meshes (candidates 1 and 2, being built) are already the first table.
2. Materials and pipelines as prepared entries: this is what candidates 5 and 6 need anyway.
3. Static geometry: a kept list with one visibility result per frame.
4. Rigid objects: instance entries with an "it moved" flag.
5. Animated models and hands last. They change every frame, so they gain the least from being kept.

After each part the old way stays behind a switch, and both can run in the same frame and compare their draw lists. That is a strong test: the lists must be identical, before any picture is looked at.

**Main difficulty:** knowing that a kept entry is still right. Static and tree data is set at load. A lamp is the same as long as its 64-byte matrix is. For rigid objects and models the world matrix and the visible bones are compared each frame. The harder part is the cuts that depend on the camera, which stay per frame. The comparing mode finds forgotten cases in a fight, with quickload, dropped weapons, doors and preset changes.

**First kept part, by the source check:** the static objects in lamp shadows. In the village each of the 41 lamp faces searches the static geometry of every sector again each frame. Estimated saving 0.5 to 0.8 ms of 1.1; the static share is measured before it is built. Checking each list only once comes even earlier, needs no kept scene and is estimated at 0.7 to 1.2 ms.

## Step 2: a small task graph

Not a new system: the pool is there (`TTAPI`, `xrCore/xrCore.cpp:104`). What's missing is a description of the frame as tasks with their inputs. A fixed graph written in code, 10 to 20 tasks:

```
game logic ─┬─ bones ──────┬─ models (main view) ───┐
            ├─ particles ──┤                        │
            ├─ visibility ─┼─ static + trees ───────┤
            │              ├─ sun near+mid+far ─────┼─ join ─ record ─ submit ─ present
            │              ├─ lamps + lamp shadows ─┤
            │              ├─ grass ────────────────┤
            └─ UI ─────────┴─ effects, wallmarks ───┘
```

- Each task writes only into its own stream. `level_view::View` already consists of separate streams (rigid, skin, shadows, particles, ...), so the join can become a set of moves instead of copies.
- The three sun maps stay in one task: the near one has under 100 draws in most frames.
- The longest chain decides the frame time. *Expected:* visibility, then the largest stream, then recording.
- A task that fails drops the view in the same way as today; the join decides that, not the task.

**Main difficulty:** hidden shared state. The bridges use static state objects, caches without locks, the engine's `ref_smem` counters (not safe when two last releases race), lazily calculated bones, and log lines in a fixed order. Each of these needs an owner before its task moves off the main thread.

**Why not "everything is a task":** scripts, AI and physics change shared objects from everywhere, and the script engine runs on one thread. In the village they take about 1 ms. A general scheduler with hundreds of small tasks would cost more care than it can return here. In large fights game logic may matter more; the profile of the fight shows that.

## Step 3: record in parallel

One command list per group of passes, recorded at the same time, submitted together in a fixed order:

1. sun and lamp shadow maps
2. G-buffer, velocity
3. lighting, resolve, forward
4. post effects, UI

What has to be clean first: resource states at the border of two lists must be known without having recorded the list before; descriptor and upload memory needs its own block per list; histories (temporal, exposure, blur) may only be switched by the list that owns them. Candidate 13 (send part of the frame early) has the same conditions, so both come from one piece of work.

With step 1 done, recording may be so cheap that this isn't needed. Measure first.

## Step 4: a render thread

The main thread finishes the view and goes on with the next frame's game logic, while another thread records and submits the finished view. The frame time is then the larger of the two instead of their sum.

- It fits R5, because the view no longer depends on game objects.
- It can add up to one frame of input delay. Measure the delay from input to present. At 200 fps that is 5 ms, at 60 fps 17 ms. Keep it switchable.
- Everything that talks to the device must go through one place: video restart, resize, screenshots, save pictures, loading textures, shutdown, device loss.
- It is the riskiest step. It comes only if steps 1 to 3 miss the goal.

## GPU side

- The GPU needs 9.6 ms in the village, so it becomes the limit as soon as the CPU is fixed. Its first repairs are in the plan (tonemap once, post effects).
- After that the question is the same as on the CPU: what is calculated again although it's known? Examples are lamps whose shadow can't have changed, full-screen passes that only copy, and wide formats.
- Culling on the GPU and many draws in one command are worth little with about 850 draws. They return to the list if scenes get much larger. Step 1 prepares them: instance and material numbers in tables are exactly what they need.
- Compute on a second queue stays last, as in the plan.

## What to expect

Rough, for the village, main thread only, to be replaced by measurements:

| After | Main thread, ms | Why |
|---|---|---|
| today | about 13 | measured |
| focused fixes | 8 to 10 | mesh checks 2.5 to 3, recording somewhat cheaper |
| step 1 | 6 to 8 | collecting and joining mostly disappear |
| step 2 | 3 to 5 | the rest side by side |
| step 3 or 4 | 2.5 to 4 | recording leaves the main thread |

Needed for the goal there: about 4.3 ms at Default and 7 ms at Extreme, on both CPU and GPU. So Extreme needs step 1 and perhaps step 2, and Default probably needs more than that.

## Rules for building it

- One step and one stream at a time, each behind a switch, old and new comparable in one build.
- Draw lists identical first, then the picture gates, then the speed.
- A thread check in test builds: each stream knows its owner and stops on a foreign access.
- Vulkan gets each shared change as the smallest edit that keeps its behaviour, in the same commit. Its lead decides when it uses the new structure.
- R4 stays as it is.

## Open

| Question | How it gets answered |
|---|---|
| How much of the view is really the same from frame to frame, standing, walking and in the fight | Count in the collector, one run |
| Share of static objects in the lamp shadow step | Two timers, one run |
| Which shared state each collecting step touches, and what it waits for | Source reading, S2 |
| Where the 3 µs per draw go | Candidates 5 and 6 |
| Share of game logic in the fight | Profile of the fight |
