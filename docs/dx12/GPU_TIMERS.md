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

## File

`r5_frames_<date>_<time>_<process id>_<n>.csv` in the logs folder, written when a level is unloaded and at quit. An existing file is never overwritten. The log says where it went:

```
R5CSV on rows_limit=200000
R5GPUTIMERS on frequency=<ticks per second> queries_per_slot=512
R5CSV written rows=<n> dropped=<n> gpu_unmatched=<n> path=<file>
```

A row is kept for each presented frame with a level loaded, warm-up frames included. Rows of menu and loading frames are not kept. The table holds 200,000 rows (about 16 minutes at 200 fps); later frames are counted in `dropped` and logged once as `R5CSV full`. A process that crashes or is killed writes no CSV.

## Columns

All times are in milliseconds. A frame has a `main` row, and a `pip` row when a scope view did something. Columns of the whole frame (present, frame time, engine phases) are filled on the `main` row only.

| Column | Meaning |
|---|---|
| `frame` | Engine frame number (`Device.dwFrame`), the same for the CPU and GPU values of the row |
| `view` | `main` or `pip` |
| `present_ms` | `QueryPerformanceCounter` time of the present that ended the frame, in ms. A script can read the same clock, so its markers match the rows; frame times are the differences between rows |
| `time_global_ms` | Engine clock of the frame (`Device.dwTimeGlobal`) |
| `gpu_state` | `ok`; `none` (no GPU values: R4, a skipped frame, or the last frames of a removed device); `overflow` (more timestamps than a slot holds: only `gpu_frame_ms`); `bad` (timestamps out of order) |
| `gpu_frame_ms` | From the first timestamp of the frame's first command list to the last timestamp of its second |
| `gpu_<pass>_ms` | GPU time of one pass of this view, see below |
| `draws` | Opaque draw items of the view: static and tree draws, rigid, skinned, hands, equipment, grass batches. Not shadow, decal, particle or forward draws |
| `lamps` | Lamps lit in the view |
| `shadow_faces` | Lamp shadow faces drawn (a point lamp has six) |
| `shadow_batches` | Batches of those faces |
| `upload_bytes` | Bytes the view took from the frame's upload arena (constants, instance rows, dynamic vertices). First-use geometry and texture uploads are not in it |
| `frame_upload_bytes` | The same for the whole recording, post chain included (main row) |
| `rigid_draws`, `rigid_meshes` | Rigid draws, and how many different meshes (by content) they use |
| `rigid_hashed_bytes` | Bytes the mesh checks hashed for this view, all passes together |
| `rigid_copied_bytes` | Rigid vertex and index bytes in the view's copy at submit |
| `cpu_rigid_harvest_hash_ms` | Hashing meshes while collecting rigid draws; part of `cpu_r_graph_ms` |
| `cpu_rigid_check_pre_ms`, `cpu_rigid_history_ms`, `cpu_rigid_check_post_ms` | First rigid check, motion history, second rigid check |
| `cpu_skin_prepare_ms` | Preparing the skinned stream |
| `cpu_submit_ms` | The whole backend submit; the next three columns and `cpu_submit_view_checks_ms` are its parts |
| `cpu_submit_rigid_check_ms` | The rigid check at submit |
| `cpu_submit_model_scan_ms` | Checking the material and images of every animated draw |
| `cpu_submit_copy_ms` | Copying the view into the queue |
| `cpu_submit_view_checks_ms` | `submit` minus the three above: the other checks |
| `cpu_<phase>_ms` | The engine's phase spans of the frame, as in the slow-frame log lines: `frame_move`, `camera`, `parallel`, `frame_mt`, `begin`, `render`, `present`, `wait_tasks`, `d3d11_messages`, `messages`, `r_calculate`, `r_render`, `r_ui`, `r_static_wait` to `r_commit`, `live_record`, `gpu_wait`, `swapchain`. Phases are inclusive and nest (`render` contains `r_render`), so don't add them up |

Phases that only R5 has (`r_static_wait` to `r_commit`, `live_record`, `swapchain`) stay zero on R4.

The new parts of `r_commit` are `r5_timing` spans, so a slow frame's `R5FRAME slow` line names them too while the switch is on.

## GPU passes

The names are in [r5_gpu_passes.h](../../ogsr_engine/Include/r5_gpu_passes.h), for both R5 renderers.

| Pass | What is in it |
|---|---|
| `rest` | Everything outside the passes below: barriers between passes, history clears, sun shadow transitions, staging of images first used by particles, water, emissive or glass, diagnostic captures, final transitions |
| `sky` | Sky, clouds, sun and moon discs |
| `gbuffer_static` | Clears of the view's targets; static world and trees |
| `gbuffer_models` | Rigid and skinned models, hands, equipment, the scope depth restore |
| `grass` | Grass and its distant versions |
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
| `particles` | Glass and particles |
| `volumetric_combine` | Adding sun rays and cones to the image |
| `distortion` | Distortion mask and its combine |
| `post_exposure` | Exposure measurement |
| `velocity` | Camera and object motion vectors |
| `post_temporal` | Temporal resolve (TAA or upscaler) |
| `post_shafts` | Screen-space sun shafts |
| `lens` | Scope reticle, thermal image, lens flare quad |
| `post_blur` | Display blur |
| `post_bloom` | Bloom chain |
| `post_dof` | Depth snapshot and depth of field |
| `post_grade` | Colour grade and post-process, shader lens flare included |
| `final_copy` | Copy to the back buffer and the kept copy of the last frame |
| `ui` | HUD and menu, world tracers, 3D PDA screen, preview label |

## How the passes add up

A timestamp is written where the recording moves from one pass to another, and the time between two neighbouring timestamps goes to the pass named at the first. So every command of the two lists is in exactly one pass or in `rest`, the passes of both views add up to `gpu_frame_ms`, and work that overlaps on the GPU is not counted twice. A nested pass (for example `cones` inside `lights`, or `lamp_shadows` between lamp batches) is taken out of the outer one.

The limit of this: a timestamp is taken when the work before it has finished. A pass therefore gets the time it added to the timeline, not the time its own commands ran. Work that the GPU overlaps with the next pass is charged to that next pass. Small passes between heavy ones are the least exact.

Since the sum matches by construction, the check worth making is the share of `rest`. It has to stay under 10 % of `gpu_frame_ms`.

Measured on 1 January 2027 (Release, 2560x1440, GeForce RTX 3090), standing still in Cordon, 60 s and 7,407 frames, one start:

- `gpu_frame_ms` 7.87 ms on average and the passes add up to the same value. `rest` is 0.03 ms, 0.4 %.
- The frame interval from `present_ms` was 8.13 ms. The other 0.25 ms lies between one frame's second list and the next frame's first list, which these timers do not see.
- Every standing frame was `ok`. The first 8 rows of the level were `none`.
- With the switch a frame took 8.096 ms and without it 8.076 ms (presents 2400 to 9000 of one start each, from the `R5FRAME total` log lines). The 0.02 ms is less than the spread inside the run without the switch, so one pair shows no cost; it does not measure it.
- A start with the D3D12 debug layer (`-dxdbg`) and the switch reported 0 errors and 0 warnings.

## Known limits

- The GPU values of a frame arrive when its slot is used again (three frames later) or when the GPU is idle at level unload. A frame that was recorded but never submitted has `gpu_state=none`.
- The tiny proof copy that opens the first command list is recorded before the first timestamp.
- 512 timestamps per frame are enough for the passes above; a frame that needs more is marked `overflow` and logged.
- The legacy non-deferred path is not split into passes (its work is `rest`); live play is deferred.
- The table reserves about 110 MB of memory while the switch is on.
- The timestamps themselves, the rigid counts and the clock reads cost some time. Compare runs with and without the switch before trusting small differences.
