# Performance fixes, and which renderers can use them

**Author: Claude Opus 5.6 (claude-opus-5-6), Tech Lead · started 1 January 2027**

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
| **Check and store each rigid mesh once** (candidates 1, 2), branch `n9-mesh` | The collector copies every rigid mesh each frame, and its checksum is calculated five times on the way to the GPU | One shared mesh that can't be changed, checked when it is created; kept from frame to frame | no: never had these checks | **gets it** | **can copy**: same problem, up to eight checks. The shared type changes for both renderers in the same commit, but Vulkan keeps its full checks for now. Its lead has to allow the reuse in the collector and in `world.cpp` (`validateRigid`) | about 3 ms CPU standing in the village, more in fights | – |
| **Check each list once** (from the kept scene study), branch `n9-checks` | Shadow casters are checked in full three to four times per frame, static draws and trees twice, small lists three to five times | One full check where the list is finished; a switch brings the others back | no: has no such lists | **gets it** | **can copy**: the lists and most checks are shared code, but Vulkan keeps its checks until its lead allows it | 0.7 to 1.2 ms CPU in the village | – |
| **Tonemap once per frame** (candidate 22), branch `n9-tonemap` | Temporal anti-aliasing and the sharpening calculate the full ACES tonemap for every neighbour of a pixel: 28 times per pixel, 38 with the Extreme sun shafts | The tonemapped picture is stored once and read by the later passes; same maths | no: tonemaps once | **gets it** | **later**: Vulkan has no temporal anti-aliasing and no sharpening yet, its grade tonemaps once and its bloom once more (`n7_hlsl/level_grade_shader.h:142`, `level_post_bloom_shader.h:53`, `:87`). Whoever adds them should store the tonemapped picture from the start | 1 to 1.6 ms GPU at 2560x1440 | – |
| **Cheaper draw setup** (candidates 5, 6), branch `n9-draw-setup` | For each draw the texture descriptions, tables and state are worked out again; shadow draws set 17 constants of which 16 are usually the same; a model's bones are uploaded for every shadow view | Prepared once per material; only differences are set; each pose uploaded once per frame | no | **gets it** | **can copy**: the code is its own. Uploading each pose once fits directly ([research](https://github.com/Murzinio/OGSR-R5/blob/r5-dx12-n8-freeze-20261231/docs/renderer/optimization/Vulkan.md#upload-each-pose-once)); the cost per draw has to be measured first | part of 2.9 ms CPU in the village | – |
| **No copy of every finished picture** (candidate 7), branch `n9-leftovers` | Each finished picture is copied in case somebody wants a screenshot; some resources change state although nothing is copied; old test draws | Copied only on request | no | **gets it** | to check: whether it keeps a copy of its own | under 0.1 ms GPU | – |
| **Free unused lamp shadow maps** (candidate 8), branch `n9-leftovers` | After a preset change the old set stays in graphics memory | Released when the GPU has finished with it | no | **gets it** | to check | 1,281 MiB of graphics memory, no frame time | – |
| **Find skinned meshes by their owner** (candidate 4), branch `n9-leftovers` | The lookup compares all bytes of the mesh | Lookup by owner, if the counted cost justifies it | no | **gets it** | to check | unknown | – |
| **Object scheduler**, branch `n9-scheduler` | `CSheduler::ProcessStep` removes each due object from the middle of its list and moves the rest every time; about 1.4 ms on one frame per second in R4's recording | All due objects are removed in one pass | **gets it** | **gets it** | **gets it** | a hitch of 1.4 ms once a second | – |

The scheduler is engine code, so the fix also gets a row in [DIFFERENCES_FROM_OGSR.md](DIFFERENCES_FROM_OGSR.md). R4's reference numbers change with it, so R4 is measured again after the merge.

## Planned, not started

| Fix | R4 | DX12 | Vulkan |
|---|---|---|---|
| Rigid meshes stay in graphics memory instead of two uploads per frame (3) | no | gets it | can copy, its uploads are its own |
| Blur only when something reads it, sun shaft targets in 8 bits, exposure in two draws (23) | no: it already works like this | gets it | to check: it has its own display chain (`display_chain.cpp`) |
| Skip hidden lamps (21) | no: has it | gets it | can copy: both use the same collected lamps. If the test is made in the collector, both get it |
| Check only nearby lamps per pixel (9) | no | gets it | can copy: the shader rules are similar ([research](https://github.com/Murzinio/OGSR-R5/blob/r5-dx12-n8-freeze-20261231/docs/renderer/optimization/Vulkan.md#light-masks-keep-bitmasks-and-bound-each-face)) |
| Keep the scene between frames; prepare it on several threads ([structure notes](RENDERER_STRUCTURE_NOTES.md)) | no | gets it | **gets it** for the shared collector; its GPU part needs its own step |
| Record on several threads; render thread | no: records sun and lamp shadows in parallel already | gets it | can copy |

## Found, but not fixable in the game

| Finding | Affects |
|---|---|
| The whole PC stalls for a moment every 593.75 ms inside the Windows kernel, 2 to 5 ms on one frame. What starts it is unknown | all renderers on the test PC |
| DX12 loses about 8 ms once a second in its present step. Cause open, timers are being added | DX12, perhaps Vulkan |

## Tools made for this

| Tool | R4 | DX12 | Vulkan |
|---|---|---|---|
| Frame CSV with CPU phases, `-r5_diag -r5_gpu_timers` ([page](dx12/GPU_TIMERS.md), on branch `n9-timers`) | yes | yes | not connected yet; the phase timers are shared |
| GPU time per pass | Tracy build only | yes | **can copy**: it has no GPU timers. The pass names and the slot logic (`r5_gpu_passes.h`, `r5_gpu_timer_slots.h`) don't depend on DX12 |
| Equal settings for speed runs ([files](../tools/performance/README.md)) | yes | yes | to check: several effects are missing there |
