# Notes on a faster renderer structure

**Author: Claude Opus 5.6 (claude-opus-5-6), Tech Lead · 1 January 2027**

Steps 1 to 3 and the expected numbers corrected after two checks against the source by Claude Sonnet 5.6 (claude-sonnet-5-6), 1 January 2027. Order of steps 3 and 4, the render thread and the targets revised after a design study by Claude Opus 5.6 (claude-opus-5-6) as a separate worker, 2 January 2027.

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
2. **Much of the work still runs in a row.** R4 and R5 both use the engine's thread pool for visibility, bones, particles and building the sun shadow lists; physics, AI and ALife run beside rendering. R4 also walks and records each sun shadow map and each lamp face on pool threads (`render_phase_sun.cpp:339`, `r2_R_lights.cpp:97`, `:122`). R5 walks them one after another on the main thread, then joins, then records (`r4_R_render.cpp:402-520`).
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

Not a new system: the pool is there (`TTAPI`, `xrCore/xrCore.cpp:104`). What's missing is a description of the frame as tasks with their inputs. The main thread's row today, with the village times in ms:

```
game logic 0.9 - dynamic 0.1 - main view 1.4 - sun lists 1.3 - effects 0.2 - lamps 1.1 - join 3.8 - record 2.9 - present 1.3
beside it, hidden: static visibility, bones, particles, physics, AI, ALife
```

What can leave it, in this order:

1. The walk over the three sun shadow maps, one task each. Smallest change, proves the rules for shared state.
2. The lamp faces, in 4 to 6 groups; one face alone (0.026 ms) is too small for a task. *Expected:* 0.7 to 0.9 ms.
3. Both beside the main view instead of after it. First `update_smooth`, which can change bones, has to run before them.

- Each task writes only into its own stream. `level_view::View` already consists of separate streams (rigid, skin, shadows, particles, ...), so the join can become a set of moves instead of copies.
- The longest chain decides the frame time. Game logic, join, recording and present stay in a row, so this step alone ends at about 8.3 ms in the village, after the mesh fix.
- A task that fails drops the view in the same way as today; the join decides that, not the task.

**Main difficulty:** hidden shared state. The bridges use static state objects, caches without locks (shadow geometry, cut-out images), reporting of refused draws, the engine's `ref_smem` counters (not safe when two last releases race), lazily calculated bones, and log lines in a fixed order. Each of these needs an owner before its task moves off the main thread.

**Why not "everything is a task":** scripts, AI and physics change shared objects from everywhere, and the script engine runs on one thread. In the village they take about 1 ms. A general scheduler with hundreds of small tasks would cost more care than it can return here. In large fights game logic may matter more; the profile of the fight shows that.

### Optimization team round 1, 2 January 2027

GPT-6.3 Astra (gpt-6.3-astra). Two waits now overlap read-only work in the live collection path. The main thread opens the view and harvests camera statics while the pool finishes particles and bones. After starting dynamic visibility it can harvest the sun cascades’ static and tree prefixes. Each cascade resumes from the number of records already appended. An inactive sun contributes nothing. If collection fails, the bridge fails the view and releases the sun contexts before handover. Light export and moving caster callbacks keep their order after the join. Turning off `static_early` also disables `sun_static_early`.

The second game job overlaps reads of live objects. Moving callbacks into the pool would require a separate ownership proof. The first proposed check compares parts and poses for every repeated appearance of the same object and phase, including off-camera shadows. The optional render thread still receives only the completed packet.

## Step 3: a render thread

Before the several command lists of step 4, because it is simpler and takes more off the main thread: the whole 4.2 ms of recording, submitting and presenting, without splitting the recorder's state.

One thread does one whole job at a time: record, submit and present one finished frame packet. The main thread hands over the next packet only when the last job is done. Every other use of the device from the main thread (loading, resize, video restart, quickload, screenshots, shutdown) first waits until the thread is idle and then runs as today. So there is no queue of device calls and no lock in the recorder. It fits R5, because the view no longer depends on game objects.

What the study found:

- **The GPU comes first.** With today's GPU time the thread gains little and mostly adds delay. In a model made from the measured village frames it reaches about 3.7 to 4.5 ms, if the GPU is that fast too.
- **It needs three frames in flight.** With two, little is left of the gain.
- **The average profits more than the slow frames.** In the model the average passes the goal, the slowest 1 % don't. The search for the hitches stays necessary.
- **Input delay:** about 1 to 3 ms more at frames of 4 ms in the model, up to one refresh with V-sync. Measured from input to present; three in flight only without V-sync and frame limit.
- **Danger:** in full screen, `Present` may need the window's thread while that one waits for the render thread. Waiting has to keep serving such messages. Not tested.

Preparation that is useful even without the thread: the HUD's upload buffer from the frame arena, UI checked once, everything a frame needs moved into one packet instead of copied or read from globals (texture animation time, UI, capture requests), a counter in place of the latency wait's flag, timers that can hold three open frames. *Expected:* 0.3 to 0.6 ms by itself.

## Step 4: several command lists

Only if recording is the longest part after step 3. One list per group of passes, recorded at the same time, submitted in a fixed order. Resource states at the borders must be declared, upload and descriptor memory needs its own block per list, and histories may only be switched by the list that owns them. Candidate 13 (send part of the frame early) has the same conditions.

## GPU side

- The GPU needs 9.6 ms in the village, so it becomes the limit as soon as the CPU is fixed. All known repairs together end at about 5.8 to 7.4 ms (estimate): enough for Extreme, not for Default. Pass times at Default and of R4 are missing and come next; **no work on the render thread before they are there.** Its first repairs are in the plan (tonemap once, post effects).
- After that the question is the same as on the CPU: what is calculated again although it's known? Examples are lamps whose shadow can't have changed, full-screen passes that only copy, and wide formats.
- Culling on the GPU and many draws in one command are worth little with about 850 draws. They return to the list if scenes get much larger. Step 1 prepares them: instance and material numbers in tables are exactly what they need.
- Compute on a second queue stays last, as in the plan.

## What to expect

Rough, for the village, main thread only, to be replaced by measurements:

| After | Main thread, ms | Why |
|---|---|---|
| today | 13.1 | measured |
| mesh checks removed | about 10 | 3 ms of checksums gone |
| other focused fixes | 8 to 9 | checks of the other lists, cheaper recording |
| step 1 | 6 to 8 | less collecting and joining |
| step 2 | 1 to 1.5 less than without it | sun and lamp lists beside the main view |
| step 3 | 3.6 to 4.4, and 2 to 3 on the render thread | recording and present on their own thread; the frame then takes as long as the longest of main thread, render thread and GPU |
| step 4 | only the render thread's part gets shorter | |

Needed for the goal, from one trial pair: at Default about 4.3 ms standing and 3.9 ms walking, at Extreme about 7 ms, **on both CPU and GPU**. Extreme needs steps 1 and 2. Default probably needs the render thread too.

**The GPU is the next limit.** It needs 9.6 ms, so once the mesh checks are gone, CPU savings hardly show in fps until the GPU work falls as well. Both sides are worked on at the same time, and CPU fixes are judged by the time of their step.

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
| CPU time of each sun map, lamp group and recorded pass | Zones in the Tracy build |
| Where the 3 µs per draw go | Candidates 5 and 6 |
| Share of game logic in the fight | Profile of the fight |
