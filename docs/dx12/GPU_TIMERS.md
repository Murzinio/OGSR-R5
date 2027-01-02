# GPU pass timers and the frame CSV

Author: Claude Sonnet 5.6 (claude-sonnet-5-6, Claude Code), 1 January 2027.

Per-frame times for the [performance plan](../R5_PERFORMANCE_PLAN.md): GPU time per pass and view on R5 DX12, the parts of `r_commit`, the engine's phase times and a few counts. One CSV row per frame and view, written when the level closes. Nothing is logged per frame.

## Switch

`-r5_diag -r5_gpu_timers`. Off by default, and without `-r5_diag` the switch is ignored.

- **R5 DX12 native:** all columns.
- **R4:** CPU phase times and the present times; the GPU and count columns are empty or zero.
- **R5 translated (`-r5`) and Vulkan:** no GPU columns. Not tested.

`-r5_diag` normally also writes the per-frame log rows (about 20 lines a frame, each flushed to disk). With `-r5_gpu_timers` they stay off, because they would change the times being measured. Add `-r5_frame_log` to have them anyway.

With the switch off, the command lists are the same as without this code: the pass markers do nothing, no clock is read in a loop and nothing is counted.

## Fix switches

Each performance fix of [the plan](../R5_PERFORMANCE_PLAN.md) has an off switch, so that one start can measure it off and on. Both need `-r5_diag`:

- `-r5_fix_off name1,name2` at start (`all` for every fix);
- the console command `r5_fix_off name1,name2` at any time (`none` turns all fixes on again; without an argument it says which are off).

The names are in [r5_fix_switches.h](../../ogsr_engine/Include/r5_fix_switches.h). A change counts from the next frame. The CSV column `fix_off` is the mask of the fixes that were off in that row: bit 0 is the first name of the list. The full mesh diagnostic `-level_live_full_mesh_check` keeps `list_checks` off for the whole run, and the column shows it.

With the CSV on, every creation call over 2 ms in play writes `R5CREATE <frame> <play> <method> ms= at=<module>+0x<offset>`: the caller as an offset in its module, to be named offline with the PDB. `-r5_creation_stacks` (needs `-r5_diag`, off by default) adds the call stack; naming it takes over 100 ms and changes the working directory meanwhile, so such a run is no measurement. `R5TARGETS <frame> <play> ms= created= createMs=` is written for every preparation of a frame slot's targets over 2 ms.

Not seen: objects made before play (loading, the menu), command lists, objects of a second device (the methods are replaced once, for the first device), and destructions.

The fix `keep_objects` (author: Claude Sonnet 5.6) stops the per-frame creations: the wallmark and water descriptor heaps of a frame slot are kept and only grow, the water scene copy survives a frame without water, and the distortion targets survive a frame without particles.

## File

`r5_frames_<date>_<time>_<process id>_<n>.csv` in the logs folder, written when a level is unloaded and at quit. An existing file is never overwritten. The log says where it went:

```
R5CSV on rows_limit=200000
R5GPUTIMERS on frequency=<ticks per second> queries_per_slot=512
R5CSV written rows=<n> dropped=<n> gpu_unmatched=<n> path=<file>
```

A row is kept for each successfully presented frame with a level loaded, warm-up frames included. A failed present, a menu frame and a loading frame keep no row. The table holds 200,000 rows (about 16 minutes at 200 fps); later frames are counted in `dropped` and logged once as `R5CSV full`. A process that crashes or is killed writes no CSV.

## Columns

All times are in milliseconds. A frame has a `main` row, and a `pip` row when a scope view did something. Columns of the whole frame (present, frame time, engine phases) are filled on the `main` row only.

| Column | Meaning |
|---|---|
| `frame` | Engine frame number (`Device.dwFrame`), the same for the CPU and GPU values of the row |
| `view` | `main` or `pip` |
| `present_ms` | `QueryPerformanceCounter` time at which the frame's `Present` returned, in ms. A script can read the same clock, so its markers match the rows; frame times are the differences between rows |
| `time_global_ms` | Engine clock of the frame (`Device.dwTimeGlobal`) |
| `fix_off` | Performance fixes that were off for the view, as a bit mask (see Fix switches); 0 when all are on |
| `gpu_state` | `ok`; `none` (no GPU values: R4, a skipped frame, or the last frames of a removed device); `overflow` (more timestamps than a slot holds: only `gpu_frame_ms`); `bad` (timestamps out of order) |
| `gpu_frame_ms` | From the first timestamp of the frame's first command list to the last timestamp of its second |
| `gpu_<pass>_ms` | GPU time of one pass of this view, see below |
| `gpu_lights_batch0_ms` to `gpu_lights_batch3_ms`, `gpu_lights_batch_more_ms` | The part of `gpu_lights_ms` of each lamp batch; batches from the fifth on share the last column. Batch 0 includes the entry barriers and the sun light. The barriers after the last batch are in `gpu_lights_ms` only |
| `draws` | Opaque draw items of the view: static and tree draws, rigid, skinned, hands, equipment, grass batches. Not shadow, decal, particle or forward draws |
| `lamps` | Source lamps lit in the view. The up to six faces of a point lamp count once |
| `shadowed_lamps` | Those of them lit with a shadow map |
| `shadow_faces` | Lamp shadow faces drawn (up to six for a point lamp) |
| `shadow_batches` | Batches of those faces |
| `lamp_faces_empty` | Lamp faces of the view without a single caster. The light pass never reads their maps |
| `d3d12_creations` | D3D12 objects (resources, heaps, descriptor heaps, pipeline states, root signatures, query heaps, fences, command allocators, command signatures) created in play (main row, the engine's device) |
| `caster_made`, `caster_reused` | Model records of the lamp faces and sun cascades of the view: built, and taken from an earlier face or cascade of the same frame (fix switch `caster_once`, see [Shadow caster records](#shadow-caster-records)). The rain map is not counted |
| `upload_bytes` | Bytes the view took from the frame's upload arena (constants, instance rows, dynamic vertices). First-use geometry and texture uploads are not in it |
| `frame_upload_bytes` | The same for the whole recording, post chain included (main row) |
| `rigid_draws`, `rigid_meshes` | Rigid draws, and how many different meshes (by content) they use |
| `rigid_hashed_bytes` | Mesh bytes hashed for this view, all steps together (collecting, the checks, the motion history, the check at submit). Counted inside the hash, so only hashes that really ran |
| `rigid_copied_bytes` | Rigid vertex and index bytes copied from the game's mesh arrays for this view. Copies of the view share the meshes, and a mesh taken from the producer cache copies nothing. `r5_fix_off mesh_reuse` (also `-r5_fix_off mesh_reuse`) goes back to converting, copying and checking every draw; `-r5_rigid_no_reuse` switches only the producer cache off, for single measurements; `-level_live_full_mesh_check` converts every draw again, compares it with the cached mesh and fails the view on a difference (`LEVELMESHCHECK rigid_changed`), also with either of those |
| `model_upload_bytes` | Rigid, skinned, shadow and grass vertex and index bytes written for the GPU in the frame: per-draw arena copies, new upload buffers and the staging of new graphics memory buffers (main row) |
| `model_compare_bytes` | Bytes compared to find a skinned mesh's upload buffer by content (main row) |
| `model_resident_bytes` | Vertex and index bytes of the model meshes in graphics memory, buffers waiting for their release included (main row). The fix switch `mesh_gpu` (see Fix switches) releases the buffers and goes back to the earlier paths: rigid meshes in the arena, skinned meshes found by content in upload memory, shadow, emissive, transparent and grass meshes in upload memory, and the drawn indices of every shadow caster scanned again in every view |
| `cpu_rigid_harvest_hash_ms` | Hashing meshes while collecting rigid draws; part of `cpu_r_graph_ms` |
| `cpu_rigid_check_pre_ms`, `cpu_rigid_history_ms`, `cpu_rigid_check_post_ms` | First rigid check, motion history, second rigid check |
| `cpu_skin_prepare_ms` | Preparing the skinned stream |
| `cpu_submit_ms` | The whole backend submit; the next four columns are its parts. What they leave over is mostly the parts' own timing |
| `cpu_submit_rigid_check_ms` | The rigid check at submit |
| `cpu_submit_model_scan_ms` | Checking the material and images of every animated draw |
| `cpu_submit_copy_ms` | Copying the view into the queue |
| `cpu_submit_view_checks_ms` | All other checks of the view, timed on their own |
| `cpu_lamp_build_ms`, `cpu_lamp_static_ms`, `cpu_lamp_collect_ms` | Lamp shadow faces, all faces of the view together: building the draw graphs; the part of that spent on static geometry; turning the graphs into records. The three are inside `cpu_r_local_lights_ms` |
| `cpu_<phase>_ms` | The engine's phase spans of the frame, as in the slow-frame log lines: `frame_move`, `camera`, `parallel`, `frame_mt`, `begin`, `render`, `present`, `wait_tasks`, `d3d11_messages`, `messages`, `r_calculate`, `r_render`, `r_ui`, `r_static_wait` to `r_commit`, `live_record`, `gpu_wait`, `swapchain`, `latency_wait`, `fps_lock`, `latency_wait_next`, and the parts of `present` below. Phases are inclusive and nest (`render` contains `r_render`), so don't add them up |

`present` is further split into these, beside `live_record`, `gpu_wait` and `swapchain` (the `Present` call itself):

| Column | What is timed |
|---|---|
| `cpu_present_compose_ms` | Recording the compose list (world copy, last-frame copy, transitions, close of the lists), without the UI |
| `cpu_present_ui_ms` | Recording the HUD, menu and 3D PDA draws |
| `cpu_present_ui_check_ms` | The checks of the UI frame after the present |
| `cpu_present_execute_ms` | `ExecuteCommandLists` |
| `cpu_present_signal_ms` | The fence signal |
| `cpu_present_rest_ms` | `present` without all the columns above and the three waits below (computed when the file is written) |

Phases that only R5 has (`r_static_wait` to `r_commit`, `live_record`) stay zero on R4.

### Present and the waits around it

| Column | What is timed |
|---|---|
| `cpu_swapchain_ms` | The swap chain's `Present` call itself, on R4 and R5 |
| `cpu_latency_wait_ms` | The wait for a present-queue slot before `Present`. Normally no wait, as the slot was taken after the previous frame |
| `cpu_fps_lock_ms` | The frame limiter |
| `cpu_latency_wait_next_ms` | The wait for the next present-queue slot, after `Present` and the limiter |
| `cpu_render_wait_ms` | `-r5_render_thread=on`: the main thread's wait for the render thread to finish the frame before |
| `cpu_render_job_ms` | `-r5_render_thread=on`: the render thread's work of a frame the main thread did not wait for. The main thread ran beside it, so `cpu_present_rest_ms` of such a row takes only the waits from `cpu_present_ms`, and its `cpu_present_ui_check_ms` is work done in the next frame |
| `input_to_present_ms` | From the moment the main thread read the frame's input to the return of its `Present`. Empty for a frame without input (loading) |

`present_ms` is stamped when `Present` returns, so `cpu_fps_lock_ms` and `cpu_latency_wait_next_ms` of a row lie in the interval that ends at the next row's `present_ms`.

The new parts of `r_commit` are `r5_timing` spans, so a slow frame's `R5FRAME slow` line names them too while the switch is on.

### UI work per frame

Two repairs from N9 are on by default; the fix switch `ui` (see Fix switches) turns both off. Off brings back a committed upload buffer for the UI vertices, created and destroyed every frame, instead of a slice of the frame's upload arena, and a second validation of the UI frame and two digests of it after each present, which only sampled frames and diagnostic frame rows need. Author of this section: Claude Sonnet 5.6 (claude-sonnet-5-6).

## Shadow caster records

Added by Claude Sonnet 5.6 (claude-sonnet-5-6), 2 January 2027. One fix switch, for R5 DX12; R5 Vulkan keeps the earlier path.

| Fix switch | What it turns off | Columns that change |
|---|---|---|
| `caster_once` | A moving caster (rigid or skinned model part) is recorded for the first lamp face or sun cascade that holds it. The later ones take that record, with its bone palette, and add only their ordinal and their map's transform. A record is taken again only while the visual, the material pass, the level of detail, the object matrix, the object id, the alpha threshold and every bone value it copied are unchanged. A cutout caster resolves and checks its image again every time, as a new record does. Only records the map has taken are kept, and switching the fix off drops them. The checks of the lamp and sun streams read a bone palette that several draws share once | `cpu_lamp_collect_ms`, `cpu_r_sun_consume_ms`, `cpu_r_local_lights_ms`, `cpu_r_commit_ms` |

With `-r5_diag`, `-r5_caster_compare` or console `r5_caster_compare 1` also builds every taken record the old way, from the same item and the bone values the match read (each bone is read once), and compares all its fields, and whether the map takes the draw at all. `R5CASTERCMP` rows give the counts, apart for each mode, and the first 20 differences of a mode get a row each. `r5_caster_compare 2` first alters the copy that is compared, so every comparison must report a difference.

## Model shadow draws

Added by Claude Sonnet 5.6 (claude-sonnet-5-6), 2 January 2027. One fix switch, for R5 DX12.

| Fix switch | What it turns off | Columns that change |
|---|---|---|
| `render_thread` | Only with `-r5_render_thread=sync` or `on`: everything below `present()` runs on its own thread. Off takes the thread away between two frames, back to one thread | `cpu_frame_ms`, `cpu_render_wait_ms`, `cpu_render_job_ms`, `input_to_present_ms` |
| `shadow_proof` | The model draws of a sun cascade, a lamp face and the rain map aren't checked a second time while they are recorded. The collection or the hand-over has checked the same draws against the same transform, and the view is read only from then on; a catalog change, or the switch `list_checks` off, brings the check at recording back | `cpu_live_record_ms`, `cpu_present_ms` |

## GPU passes

The names are in [r5_gpu_passes.h](../../ogsr_engine/Include/r5_gpu_passes.h), for both R5 renderers.

| Pass | What is in it |
|---|---|
| `rest` | Everything outside the passes below: the frame's proof copy, barriers between passes, history clears, sun shadow transitions, staging of images first used by particles, water, emissive or glass, diagnostic captures, final transitions |
| `sky` | Sky, clouds, sun and moon discs |
| `gbuffer_static` | Clears of the view's targets; static world and trees |
| `gbuffer_models` | Rigid and skinned models, hands, equipment, the scope depth restore |
| `grass` | Grass, and the distant billboards of trees and other objects (R4's LOD pass) |
| `wallmarks` | Engine and level decals |
| `sun_near`, `sun_mid`, `sun_far` | Each sun shadow cascade: clear and draws |
| `wet` | Rain map and wetting of the G-buffer |
| `lamp_shadows` | Lamp shadow maps, all batches |
| `lights` | Accumulation of sun and lamp light, with its barriers |
| `cones` | Light cones of lamps |
| `sun_volumetric` | Volumetric sun light |
| `emissive` | Emissive surfaces and lamp bulbs |
| `resolve` | Sky copy and light resolve, the display draw and the closing barriers |
| `ssr` | Screen-space reflections |
| `forward` | Rain, puddles, water and forward static surfaces |
| `forward_convert` | The change of the scene from linear to gamma and back around forward draws, particles and the adding of sun rays and cones. Its time is not in the pass it interrupts |
| `particles` | Glass and particles |
| `volumetric_combine` | Adding sun rays and cones to the image |
| `distortion` | Distortion mask and its combine |
| `post_exposure` | Exposure measurement |
| `velocity` | Camera and object motion vectors |
| `post_temporal` | Temporal resolve (TAA or upscaler) |
| `post_display` | The [stored display image](#stored-display-images) of the resolved colour hub, read by the sun shafts, the bloom map and the grade |
| `post_shafts` | Screen-space sun shafts |
| `lens` | Scope reticle, thermal image, lens flare quad |
| `post_blur` | Display blur |
| `post_bloom` | Bloom chain |
| `post_dof` | Depth snapshot and depth of field |
| `post_grade` | Colour grade and post-process, shader lens flare included |
| `final_copy` | Copy to the back buffer and the kept copy of the last frame |
| `ui` | HUD and menu, world tracers, 3D PDA screen, preview label |

## Stored display images

R5 DX12 native keeps a linear FP16 colour hub, and the passes after the temporal resolve used to apply R4's display transform to it themselves, at every pixel and CAS tap. One full-screen draw now stores that image (`post_display`), and the readers load it. It is the same maths on the same inputs; only the FP16 rounding of the stored value differs. The decisions are in [level_post_store.h](../../ogsr_engine/Include/level_post_store.h).

The repairs of this table are fix switches (see Fix switches): `tonemap_once` turns off the three that read the stored image, `post_repairs` the other three. A repair whose optional shader or pipeline cannot be made logs one `R5REPAIR off=...` line and that pass takes its old path.

| Fix switch | What it turns off | Pass that changes |
|---|---|---|
| `tonemap_once` | The grade's pixel and nine CAS taps, and the bloom map, read the stored image | `post_grade`, `post_bloom`, `post_display` |
| `tonemap_once` | A pre-pass inside `post_temporal` stores the display image of the current scene and the resolve reads its 3x3 from it, in frames with a history | `post_temporal` |
| `tonemap_once` | The `ss_manowar` mask and its nine CAS taps read the stored image | `post_shafts`, `post_display` |
| `post_repairs` | The linear blur chain is drawn only when depth of field, bloom without its own map, rain streaks or a trace reads it | `post_blur` |
| `post_repairs` | Sun-shaft mask and blur (and `ss_manowar`'s three) targets are RGBA8 as R4's, and the OGSE term is drawn into the image grade reads, without a copy. A blur trace keeps FP16, so a picture comparison of this repair must be made without one | `post_shafts` |
| `post_repairs` | The exposure grid is reduced in two draws (512x512 block sums, then 64x64) over the same texels | `post_exposure` |

With `post_repairs` on there is one known difference: only when a script or the console starts rain from one frame to the next, the rain streaks are missing for that one frame, because the blur chain they read was not drawn in the frame before.

Frames without R4's ACES on the native display route, and frames with depth of field (which rewrites the hub before the grade), take the old path. One FP16 target per frame slot is added (28.1 MiB each at 2560x1440, three slots).

## Temporal resolve and scene copy

Added by Claude Sonnet 5.6 (claude-sonnet-5-6), 2 January 2027. Two more fix switches, both only on the native display route.

| Fix switch | What it turns off | Pass that changes |
|---|---|---|
| `temporal_fetch` | The resolve reads the nine depths with two gathers and two loads, the history with one bilinear sample, one object id and no alpha of a deferred view's hub; it neither writes nor reads the HUD mask history, which only the linear resolve reads | `post_temporal` |
| `resolve_copy` | The deferred display draw, which copies the scene into the colour hub, is left out when the temporal resolve has a history and the frame dumps nothing: the resolve reads the scene itself and its copy back writes the whole hub. The hub's alpha stays 1 | `resolve` |

`temporal_fetch` picks the same depth offset as before. The history sample has the value of the four loads where the reprojection lands on a pixel centre (a still camera on a still surface, and motion by whole pixels). Elsewhere the sampler holds the fraction in 1/256 steps, so the sampled position differs by up to 1/512 of a pixel per axis: less than one 8-bit code even over noise. R4 takes one bilinear sample too. A failed optional shader logs `R5REPAIR off=temporal_fetch` and the resolve reads as before.

### `temporal_direct`, on by default

On for everybody since 2 January 2027: the owner approved it after seeing the old path, the new one and R4 side by side. Bright areas differ by up to about two 8-bit codes from the old path, and the new one is the closer to R4. Not a fix switch, because it changes the picture: `r5_fix_off` does not touch it. Console `r5_temporal_direct 0`, with `-r5_diag`, takes the old path for comparison.

The display resolve's history already holds display values. On the old path the resolve's copy back maps them to scene linear (8 ACES iterations per pixel) and the grade maps them to display values again. On the new path the copy back and the stored hub image are left out, and the grade, the bloom map and the `ss_manowar` mask read the history. That is R4's order, which never maps its TAA output again. Passes: `post_temporal`, `post_display`.

A frame takes the old path when anything reads the linear hub: depth of field, the linear blur chain (rain streaks, bloom without its own map, `post_repairs` off), a dump, no history (first frame, resize, reset, camera cut, AA off), `tonemap_once` off, or a stored shader variant that is not there. The log says which: `R5DIRECT frame=... on=0|1 why=...`, one row per change, 64 rows at most. The decision is in [level_temporal_direct.h](../../ogsr_engine/Include/level_temporal_direct.h).

## How the passes add up

A timestamp is written where the recording moves from one pass to another, and the time between two neighbouring timestamps goes to the pass named at the first. So every command of the two lists is in exactly one pass or in `rest`, the passes of both views add up to `gpu_frame_ms`, and work that overlaps on the GPU is not counted twice. A nested pass (for example `cones` inside `lights`, or `lamp_shadows` between lamp batches) is taken out of the outer one. The gaps between the passes of the scope view are in the scope view's `rest`.

The limit of this: a timestamp is taken when the work before it has finished. A pass therefore gets the time it added to the timeline, not the time its own commands ran. Work that the GPU overlaps with the next pass is charged to that next pass. Small passes between heavy ones are the least exact.

The sum of the passes agrees with `gpu_frame_ms` by construction, so it checks nothing. A small `rest` says only that little of the frame's work has no pass name; it does not say that each pass has the right work.

The timers don't say what limits the frame rate either. A frame time on the GPU close to the frame interval suggests that the GPU does, but it stays a guess until the same scene is compared at two resolutions and a queue trace shows the GPU's idle gaps. The trace would also show where the rest of the frame interval goes.

Measured on 1 January 2027 (Release, 2560x1440, GeForce RTX 3090), standing still in the Cordon village, 60 s and 4,605 frames, one start:

- `gpu_frame_ms` 9.64 ms on average, `rest` 0.03 ms (0.3 %). The frame interval from `present_ms` was 13.07 ms.
- Every standing frame was `ok`. The first 8 rows of the level were `none`.
- A start at the same spot with the D3D12 debug layer (`-dxdbg`) and the switch reported 0 errors and 0 warnings.

The cost of the switch was looked at once, with an earlier version of the timers, indoors: 8.096 ms a frame with it and 8.076 ms without it (one start each). The 0.02 ms is less than the spread inside the run without the switch, so this shows no cost and does not measure it.

## Markers for PIX and Nsight Graphics

Added by Claude Sonnet 5.6 (claude-sonnet-5-6, Claude Code), 1 January 2027.

Under the same switch, in Release too, every pass above except `rest` is also a D3D12 event on the command list, and the recording of each view sits inside `view main` or `view pip`. The events use the old ANSI encoding of `ID3D12GraphicsCommandList::BeginEvent`, so no PIX runtime is linked. Without the switch the command lists have no events. A start with the D3D12 debug layer reported 0 errors and 0 warnings; **the names have not been looked at in PIX or Nsight Graphics yet.**

## Tracy

Added by Claude Sonnet 5.6 (claude-sonnet-5-6, Claude Code), 1 January 2027.

Only the Tracy build has this. There, with native R5 DX12 selected, every `r5_timing` span is a CPU zone of the same name (the phases of the CSV, plus the cause spans such as uploads), so a connected profiler gets them without the switch. The submit of the command lists is `execute_lists`. The wait at the start of a frame is in the zones the engine already had: `PresentWait`, `fps_lock` and `PresentWaitNext`.

With the switch, the recording of each pass is also a CPU zone `record <pass>`: a nested pass is a nested zone, the three `record sun_near/mid/far` are the sun shadow maps and `record lamp_shadows` is the lamp faces.

With the switch, the GPU passes are a Tracy GPU context of their own, `R5 D3D12 queue`: one zone `frame` with one zone per run of a pass inside it. Passes of the scope view are named `pip/<pass>`. A nested pass is cut out of the outer one, so a name's total in Tracy matches its CSV column. A frame is sent when its values are read, three native frames later; the zones carry the CPU time at which its lists went to the queue. A frame that ran before the profiler connected, or during an earlier connection, is not sent. The switch also adds the parts of `r_commit` (`rigid_check_pre` and the others) as CPU zones.

### Steps to record

1. Build the Tracy build: `msbuild Engine.sln -m -p:Configuration=Development -p:CONFIGURATION_GA=ReleaseTracyProfiler -p:Platform=x64` (output `bin_x64_dev`), or the `ReleaseTracyProfiler` setup that CI uses ([BUILD.md](../BUILD.md#ci)).
2. Use tools built from the revision `Update_Components.cmd` pins ([how to build them](../TOOLS.md#building-the-tracy-tools)): protocol 83. Tracy 0.11.2 tools (protocol 72) refuse it.
3. Set `TRACY_ONLY_LOCALHOST=1` for the game process, so it does not listen on the network.
4. Start the game with the usual switches and `-r5_diag -r5_gpu_timers`.
5. In the level, record with `tracy-capture -a localhost -o run.tracy -s 10`, or connect the viewer to `localhost`. With the variable of step 3 the game may listen on IPv6 only, so `127.0.0.1` can fail.
6. Export with `tracy-csvexport` (`-g` for the GPU zones).

Keep the recording short. The engine's own zones are fine-grained (hundreds of thousands a second in the village). Frame times from a Tracy run are not comparable with Release.

Steps 5 and 6 were run on 2 January 2027 with `tracy-capture` and `tracy-csvexport` built from the tree's Tracy revision ([TOOLS.md](../TOOLS.md)), standing in Cordon at 2560x1440: the R4 and DX12 captures carry the GPU zones, and the DX12 capture the CPU zones with the `record <pass>` zones. `tracy-csvexport -g` writes the GPU zones without their context or thread. The engine's own CPU zones number tens of thousands per frame, so CPU times and frame rate under a capture are far above those of a Release run. The graphical viewer was not used.

## Known limits

- The GPU values of a frame arrive when its slot is used again (three frames later) or when the GPU is idle at level unload. A frame that was recorded but never submitted has `gpu_state=none`.
- The GPU frame time covers the frame's two lists. Time between frames or on the queue is in no GPU column.
- 512 timestamps per frame are enough for the passes above; a frame that needs more is marked `overflow` and logged.
- The legacy non-deferred path is not split into passes (its work is `rest`); live play is deferred.
- The table reserves about 120 MB of memory while the switch is on.
- The timestamps themselves, the rigid counts and the clock reads cost some time. Compare runs with and without the switch before trusting small differences.
