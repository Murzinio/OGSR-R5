# Performance fixes, and which renderers can use them

**Author: Claude Opus 5.6 (claude-opus-5-6), Tech Lead · started 1 January 2027**

Vulkan columns checked against the source by Claude Sonnet 5.6 (claude-sonnet-5-6), 1 January 2027.

One row per fix of the [performance plan](R5_PERFORMANCE_PLAN.md) (N9). A row is added when work on a fix starts and completed when it is measured, also when it didn't help. The Vulkan lead can start from the Vulkan column. No fix is measured or merged yet.

**How to read the renderer columns**

- **gets it**: the code is shared, the renderer gains from the same commit.
- **can copy**: the renderer has the same problem in code of its own; the idea fits, the work has to be done there.
- **later**: the problem isn't there yet, but appears when a missing feature is added.
- **no**: the renderer doesn't have the problem. R4 doesn't get renderer changes anyway: it is the reference.

"Gain" is an estimate until the last column has a measurement.

## Being built

| Fix | What was wrong | What is changed | R4 | DX12 | Vulkan | Gain, estimated | Measured |
|---|---|---|---|---|---|---|---|
| **Check and store each rigid mesh once** (candidates 1, 2), branch `n9-mesh` | The collector copies every rigid mesh each frame, and its checksum is calculated five times on the way to the GPU | One shared mesh that can't be changed, checked when it is created; kept from frame to frame | no: never had these checks | **gets it** | **can copy**: same problem. Eight checks per drawn view; each draw's mesh is copied at least four times and uploaded once. The shared type changes for both renderers in the same commit, but Vulkan keeps its full checks for now. Its lead has to allow the reuse in the collector and in `world.cpp` (`validateRigid`) | about 3 ms CPU standing in the village, more in fights | – |
| **Check each list once** (from the kept scene study), branch `n9-checks` | Shadow casters are checked in full three to four times per frame, static draws and trees twice, small lists three to five times | One full check where the list is finished; a switch brings the others back | no: has no such lists | **gets it** | **can copy**: the lists and most checks are shared code, but Vulkan keeps its checks until its lead allows it | 0.7 to 1.2 ms CPU in the village | – |
| **Tonemap once per frame** (candidate 22), branch `n9-tonemap` | Temporal anti-aliasing and the sharpening calculate the full ACES tonemap for every neighbour of a pixel: 28 times per pixel, 38 with the Extreme sun shafts | The tonemapped picture is stored once and read by the later passes; same maths | no: tonemaps once | **gets it** | no: it tonemaps once into a picture that the later passes read (`display_chain.cpp:168`), as R4 does. It has no temporal anti-aliasing and no sharpening; whoever adds them should read that stored picture | 1 to 1.6 ms GPU at 2560x1440 | – |
| **Cheaper draw setup** (candidates 5, 6), branch `n9-draw-setup` | For each draw the texture descriptions, tables and state are worked out again; shadow draws set 17 constants of which 16 are usually the same; a model's bones are uploaded for every shadow view | Prepared once per material; only differences are set; each pose uploaded once per frame | no | **gets it** | **can copy**: its own code has the same pattern. A descriptor set is allocated and written for every static, model and shadow draw, and bones are uploaded for every shadow view. Uploading each pose once fits directly ([research](https://github.com/Murzinio/OGSR-R5/blob/r5-dx12-n8-freeze-20261231/docs/renderer/optimization/Vulkan.md#upload-each-pose-once)); the cost per draw has to be measured first | part of 2.9 ms CPU in the village | – |
| **No copy of every finished picture** (candidate 7), branch `n9-leftovers` | Each finished picture is copied in case somebody wants a screenshot; some resources change state although nothing is copied; old test draws | Copied only on request | no | **gets it** | no: pictures are read back only for captures and save pictures | under 0.1 ms GPU | – |
| **Free unused lamp shadow maps** (candidate 8), branch `n9-leftovers` | After a preset change the old set stays in graphics memory | Released when the GPU has finished with it | no | **gets it** | no: a map array is replaced when its size changes. It keeps the largest number of layers it has needed, in both frame slots | 1,281 MiB of graphics memory, no frame time | – |
| **Model meshes in graphics memory, found by pointer** (candidates 30, 3, 4, 29), branch `n9-gpu-meshes` | Rigid meshes are uploaded twice per frame, skinned meshes are found by comparing all bytes (91 MB per frame at the end of the fight), and the GPU reads model vertices from upload memory in every pass | Uploaded once, kept in graphics memory, looked up by pointer | no: does it already | **gets it** | **can copy**: its uploads are its own, one per draw and frame. It looks meshes up by address or hash already | 1.5 to 3 ms CPU in the fight, GPU perhaps 3 to 6 ms | – |
| **Less HUD work** (from the render thread study), branch `n9-ui` | A graphics buffer for the HUD is created and destroyed every frame; the HUD is checked and its checksum calculated twice | Memory from the frame's own block; one check, checksum only in test runs | no | **gets it** | to check | part of 1.1 ms CPU that no timer named | – |
| **Object scheduler**, branch `n9-scheduler` | `CSheduler::ProcessStep` removes each due object from the middle of its list and moves the rest every time; about 1.4 ms on one frame per second in R4's recording | All due objects are removed in one pass | **gets it** | **gets it** | **gets it** | a hitch of 1.4 ms once a second | – |

The scheduler is engine code, so the fix also gets a row in [DIFFERENCES_FROM_OGSR.md](DIFFERENCES_FROM_OGSR.md). R4's reference numbers change with it, so R4 is measured again after the merge.

## Planned, not started

| Fix | R4 | DX12 | Vulkan |
|---|---|---|---|
| Blur only when something reads it, sun shaft targets in 8 bits, exposure in two draws (23) | no: its shaft targets have 8 bits and its exposure samples down in small draws. It blurs every frame too | gets it | no: its blur feeds the bloom, its shaft targets have 8 bits, its exposure works as in R4 |
| Motion of grass and trees written in the G-buffer pass (24) | no: does it already | gets it | to check: it writes the motion of rigid objects in the first draw; grass and trees not checked |
| Forward drawing and distortion without full-screen copies (25, 28) | no | gets it | to check |
| Opaque surfaces with a shader of their own (26, built with the draw setup) | no: has it | gets it | to check: its shaders are its own |
| Lamp shadow maps: clear depth and stencil together (27) | no | gets it | can copy the idea |
| Drop lamp faces without any object in them (31); don't check drawn indices again per shadow view (33); keep what lies still (32) | no | gets it | can copy: the collector is shared, its lead decides |
| Skip hidden lamps (21) | no: has it | gets it | can copy: both use the same collected lamps. A test on the CPU in the collector reaches both, a test on the GPU has to be built twice |
| Check only nearby lamps per pixel (9) | no | gets it | can copy: the shader rules are similar ([research](https://github.com/Murzinio/OGSR-R5/blob/r5-dx12-n8-freeze-20261231/docs/renderer/optimization/Vulkan.md#light-masks-keep-bitmasks-and-bound-each-face)) |
| Keep the scene between frames; prepare it on several threads ([structure notes](RENDERER_STRUCTURE_NOTES.md)) | no | gets it | **gets it** for the shared collector; its GPU part needs its own step |
| Record on several threads; render thread | no: records sun and lamp shadows in parallel already | gets it | can copy |

## Waste only Vulkan has

For the Vulkan lead, found by reading the source on 1 January 2027, not measured. The order is no ranking. Files without a folder are in `tools/renderer_research/nativevk/game`, `Include` and `Layers` under `ogsr_engine`.

| Waste | Where | What to do | Watch out |
|---|---|---|---|
| The frame plan is built twice: all draws are checked and rebuilt, meshes copied and hashed, then everything again before recording. Model assets are checked a third time | `game.cpp:1207`, `world.cpp:1846`; again `world.cpp:2417`; third `deferred_model_assets.cpp:906` | Hand the first plan on; drop it if the frame is skipped or anything changes | The plan points into borrowed data and must not outlive the call |
| Lamp shadow maps are cleared twice | `local_shadows.cpp:25-30`, `caster_recorder.cpp:462` | One clear of the whole array, load it for lamps | Sun maps use the same recorder and need their clear; the first clear also covers the area outside a lamp's tile |
| Skinned and hand meshes are hashed about seven times per view, DX12 checks them once | the cache is off for Vulkan: `Include/level_mesh_check.h:80` | Allow the cache for meshes that can't change, the same decision as for rigid meshes | Its tests change a mesh in place on purpose and expect a failure |
| Shadow model meshes are uploaded twice per frame, by the sun pass and by the lamp pass | `caster_recorder.cpp:303-330`, `sun_shadow.cpp:19`, `local_shadows.h:38` | One upload for both, or keep the meshes in graphics memory | The lifetime rules of both passes have to come together |

One thing Vulkan does better: it writes the motion of rigid objects in the same draw as the G-buffer (`world.cpp:1689-1697`), while DX12 draws them a second time.

## Found, but not fixable in the game

| Finding | Affects |
|---|---|
| The whole PC stalls for a moment every 593.75 ms in Windows' CPU scheduler, 2 to 5 ms on one frame. It only happens when a program limits the CPU time of a group of processes; which one is being checked | all renderers on the test PC |
| DX12 loses about 8 ms once a second in its present step. Cause open, timers are being added | DX12, perhaps Vulkan |

## Tools made for this

| Tool | R4 | DX12 | Vulkan |
|---|---|---|---|
| Frame CSV with CPU phases, `-r5_diag -r5_gpu_timers` ([page](dx12/GPU_TIMERS.md), on branch `n9-timers`) | yes | yes | the phase timers of the shared collector; no GPU columns, not tested |
| GPU time per pass | Tracy build only | yes | **can copy**: it has no GPU timers. The pass names and the slot logic (`r5_gpu_passes.h`, `r5_gpu_timer_slots.h`) don't depend on DX12 |
| Equal settings for speed runs ([files](../tools/performance/README.md)) | yes | yes | needs files of its own: the DX12 files leave on settings Vulkan doesn't draw (temporal anti-aliasing, rain drops on the HUD, the Extreme sun shafts) |
