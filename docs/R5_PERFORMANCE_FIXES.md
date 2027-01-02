# Performance fixes, and which renderers can use them

**Author: Claude Opus 5.6 (claude-opus-5-6), Tech Lead · started 1 January 2027**

Vulkan columns checked against the source by Claude Sonnet 5.6 (claude-sonnet-5-6), 1 January 2027.

One row per fix of the [performance plan](R5_PERFORMANCE_PLAN.md) (N9). A row is added when work on a fix starts and completed when it is measured, also when it didn't help. The Vulkan lead can start from the Vulkan column. The first four rounds are measured and merged.

**How to read the renderer columns**

- **gets it**: the code is shared, the renderer gains from the same commit.
- **can copy**: the renderer has the same problem in code of its own; the idea fits, the work has to be done there.
- **later**: the problem isn't there yet, but appears when a missing feature is added.
- **no**: the renderer doesn't have the problem. R4 doesn't get renderer changes anyway: it is the reference.

## Round 1: merged on 2 January 2027

Measured by Claude Sonnet 5.6 on the merged Release build `14dd9e357`, 2560x1440. Each fix was switched off and on several times inside one start, all others on. Saved ms per frame, Extreme / Default. "Fight" is the quiet end of the fight with all bodies and weapons on the ground. The smallest difference the check can prove is about 0.05 ms standing and 0.35 ms in the fight; "–" means less than that. Pictures with a fix on and off match within the scatter of repeated pictures in three places, and the debug layer is clean.

| Fix (switch) | What was wrong | What changed | Saved standing | Saved in the fight | R4 | Vulkan |
|---|---|---|---|---|---|---|
| **Check and store each rigid mesh once** (`mesh_reuse`; 1, 2) | Every rigid mesh was copied each frame and its checksum calculated five times | One shared mesh that can't be changed, checked when it is created, kept between frames | 1.7 / 3.3 | **34.7 / 34.3** | no: never had these checks | **can copy**: same problem, eight checks per view. Its lead allows the reuse in the collector (`level_rigid_bridge.h`, `consider`) and in `world.cpp:1303-1351` (`validateRigid`) |
| **Check each list once** (`list_checks`; 33) | Shadow casters, static draws and trees were checked two to four times per frame, drawn indices again for each shadow view, the finished view was copied | One walk where the list is finished, view handed over without a copy. Particles, emissive and transparent keep their second check | 0.1 / 1.1 | **3.9 / 3.9** | no: has no such lists | **can copy**: it checks again in `Include/vk_frame.h:1846`, called from `game.cpp:1139`; its lead has to allow it |
| **Tonemap once per frame** (`tonemap_once`; 22) | The full ACES tonemap ran 28 times per pixel, 38 with the Extreme sun shafts | The tonemapped picture is stored once and read by the later passes | **2.9 / 1.9** | 1.1 / – | no: tonemaps once | no: tonemaps once (`display_chain.cpp:168`). Whoever adds temporal anti-aliasing or sharpening should read that stored picture |
| **Model meshes in graphics memory** (`mesh_gpu`; 30, 3, 4, 29) | Meshes were uploaded every frame, skinned ones found by comparing all bytes, and the GPU read vertices over the PCIe bus | Uploaded once, kept in graphics memory, found by pointer | 0.66 / 0.67 | 2.6 / 2.4 | no: does it already | **can copy**: rigid per draw (`world.cpp:1695`), skinned and hands (`world.cpp:1741`), equipment (`equipment.cpp:71`), grass (`grass.cpp:221`), shadow models (`caster_recorder.cpp:326`). `Include/level_resident.h` can be used as it is |
| **Lamp masks** (`lamp_masks`; 9) | Every pixel went through all lamps | One bit per lamp for each screen tile and depth range, built on the CPU in 0.03 ms | 0.47 / 0.45 | – (GPU 0.4 to 0.6) | no: draws each lamp's volume | **can copy**: loop at `n7_hlsl/level_deferred_shader.h:733`, `local_lights.cpp:197`, `:272`; needs `Include/level_lamp_mask.h` and one storage buffer per batch |
| **Smaller post repairs** (`post_repairs`; 23) | A blur nobody read, sun shafts in 16 bits, exposure read 900 texels per pixel | Blur only for a reader, 8 bits as in R4, exposure in two draws | 0.37 / 0.42 | – (GPU 0.5) | no: 8 bits already; it blurs every frame too | no: its blur feeds the bloom, its targets have 8 bits |
| **Scene work on the GPU** (`gpu_scene`, `gpu_motion`; 24, 25, 27, 28) | Grass and trees drawn twice for their motion, full-screen copies around transparent surfaces and distortion, two clears per shadow map | Motion written in the first draw, targets swapped instead of copied, one clear | 0.11 / 0.14 | – (GPU 0.27) | partly the same waste, kept as reference | **can copy**: forward (`display_stage.cpp:201`, `scene_encode.cpp:104-110`), distortion (`second_order.cpp:238-246`), clear (`local_shadows.cpp:30`, `caster_recorder.cpp:462`). Motion: later, it writes none yet |
| **Draw setup** (`draw_delta`, `draw_prepare`, `pose_share`, `opaque_ps`; 5, 6, 26) | Every draw set all state again, bones were uploaded for each shadow view, solid surfaces used the shader with the alpha test | Only differences are set, each pose uploaded once, solid surfaces have their own shader | up to 0.07 | pose 0.59 / 0.56, delta 0.40 / – | no | **can copy**: descriptor set per static draw (`deferred_surface.cpp:1079`, `:1217-1223`), set and bones per model shadow draw (`caster_recorder.cpp:412`), `discard` in `surface.frag:103` |
| **HUD** (`ui`) | A buffer created and destroyed every frame, HUD data checked and its checksum calculated twice | Memory from the frame's own block, one check, checksum only in test runs | 0.06 / 0.12 | 0.56 / – | no | **can copy** the single check: `game.cpp:904` and again `flat.cpp:642` |
| **Leftovers** (`leftovers`; 7b, 8) | Needless state changes, old test draws, lamp shadow maps of the other preset kept | Removed; the unused maps are released | no time | no time | no | no: its array is replaced when its size changes (`light_stage.cpp:38`) |
| **Object scheduler** (no switch) | Each due object was removed from the middle of a list, 1.4 ms once a second | All removed in one pass | not measured on its own | not measured on its own | **gets it** | **gets it** |
| **All switches together** | | | **5.2 / 6.4** | **41.1 / 40.8** | | |

Files without a folder are in `tools/renderer_research/nativevk/game` for Vulkan; `Include` is `ogsr_engine/Include`. The memory freed by `leftovers` after a preset change (calculated: 1,281 MiB) is not measured yet.

**Result, one short pair of runs per preset** (average fps, R4 measured again with the scheduler fix):

| | R4 | DX12 before | DX12 now | now against R4 |
|---|---|---|---|---|
| Default standing / walking / fight | 255 / 288 / 194 | 75 / 111 / 21 | 172 / 197 / 73 | 67 / 68 / 37 % |
| Extreme standing / walking / fight | 182 / 203 / 152 | 73 / 90 / 21 | 134 / 148 / 68 | 74 / 73 / 45 % |

### Tried and taken out

| Idea | Why |
|---|---|
| Shadow draws set their constants only when they change (6) | No difference in any of the four cases |
| Surface textures read only in the modes that use them | No difference in any of the four cases |
| No shadow map for lamp faces without objects (31) | There was not one such face in the whole test |
| Copy the finished picture only on request (7a) | It endangered screenshots and save pictures for a few hundredths of a millisecond (calculated) |
| Keep the static objects of each lamp between frames (10) | On hold. Finding them takes 0.37 ms in all; collecting lamps on several threads comes first |

## Round 2: merged on 2 January 2027

Measured on the Release builds `e8b647aa7` and `1ed7a5247` in the same way, this time with the fight while it moves. Saved ms per frame, Extreme / Default.

| Fix (switch) | What was wrong | What changed | Saved standing | Saved in the moving fight | R4 | Vulkan |
|---|---|---|---|---|---|---|
| **Create nothing during play** (`keep_objects`) | In every frame with bullet marks or blood a descriptor heap was created and the old one destroyed. About once a second such a call took 2 to 27 ms | The heap is kept per frame slot and only grows. A counter, `d3d12_creations`, shows new cases | 0 | 1.1 / 0.6, and **no more stalls** (84 before, 0 after in the same start) | no | **can copy**: a descriptor pool is destroyed and created per frame in `wallmarks.cpp:181-197`, `:245-253`, `emissive.cpp:155-163`, `forward.cpp:141-150`, `grass.cpp:199-207`, `particles.cpp:200-209`, `transparent.cpp:280-289`. Reset and reuse it as `deferred_surface.cpp:839-866` does |
| **No draw that only copies the scene** (`resolve_copy`) | The resolve ended with a full-screen copy that temporal anti-aliasing overwrites | Left out when nobody reads it | 0.06 / 0.07 | not measured | no | no: has no temporal anti-aliasing |
| **Fewer reads in temporal anti-aliasing** (`temporal_fetch`) | Depth and history were read texel by texel, and a mask was written that nobody reads | Gathers and one filtered sample | 0.02 / 0.03 | – | no | no |
| **Temporal anti-aliasing on the display picture, as in R4** (`temporal_direct`, on since 2 January 2027) | After anti-aliasing the picture was turned back into linear light and tonemapped again | The finished picture is used directly | 1.05 / 0.81 | – / 0.6 | no: works like this | no |

`temporal_direct` changes bright pixels slightly, on average 0.1 of 255 steps in two test places. Against R4's own shaders it is the closer one. The owner approved it on 2 January 2027 and it is on by default; `r5_temporal_direct 0` (with `-r5_diag`) takes the old path.

**Result, one short pair of runs per preset** (average fps):

| | R4 | DX12 | DX12 against R4 |
|---|---|---|---|
| Default standing / walking / fight | 254 / 288 / 198 | 173 / 199 / 74 | 68 / 69 / 37 % |
| Extreme standing / walking / fight | 185 / 204 / 150 | 133 / 147 / 75 | 72 / 72 / 50 % |
| Default with `temporal_direct` | | 192 / 240 / 74 | 75 / 83 / 37 % |

The slowest 1 % of the fight improved from 38 to 49 fps at Default and from 34 to 50 at Extreme.

### Tried and taken out

| Idea | Why |
|---|---|
| Sun and lamp lists on several threads (branch `n9-pool`) | The first version saved 2.9 ms in the fight, but read poses of moving objects that the game can change at the same time, and the lamp lists differed. What is safe, objects that never move, is only 34 to 46 % of the work, under 0.7 ms. Recording each moving caster once per frame (round 3) brings about the same without threads |

### A fault worth knowing

`resolve_copy` first made the whole picture black, past 2,201 tests, a review and the debug layer. Two passes of one command list wrote different textures into the same descriptor slot, and the GPU reads the slot only when it runs the list. All 103 places that write such slots were then checked. One more real fault came up, older than N9: the pass for marks on bodies always used the same slot, so a frame could overwrite the data of the frame before. Its fix came with round 3. **Vulkan has the same rule:** a descriptor set may not be changed while a recorded command buffer still uses it.

## Round 3: merged on 2 January 2027

Measured inside one start of the Release build `ed83d859b`, 16 pairs of blocks per cell. Saved ms per frame in the moving fight, Extreme / Default. Standing, neither changes the frame time.

| Fix (switch) | What was wrong | What changed | Saved in the moving fight | R4 | Vulkan |
|---|---|---|---|---|---|
| **Blood marks on several threads** (`wallmark_skin`) | One thread calculated every mark on every body in each frame | The marks are spread over the engine's thread pool, same marks in the same order | 2.16 ± 0.45 / 1.94 ± 0.47 | no: kept as reference | later: uses the shared collector, its lead decides |
| **Record each moving shadow caster once per frame** (`caster_once`) | In the fight 1,452 records per frame were made for 189 different casters | The record of the first shadow view is used again by the others, about 1,900 times per frame | 1.21 ± 0.50 / 1.28 ± 0.43 | no | can copy: the collector is shared, its lead decides |
| **Right frame slot for marks on bodies** (no switch) | The pass always used the same slot, so a frame could overwrite the data of the frame before. Older than N9 | It uses the slot and view of its own frame and refuses invalid ones | a fault, no gain | no | to check |

**Result, one short pair of runs per preset** (average fps, `temporal_direct` off):

| | R4 | DX12 | DX12 against R4 |
|---|---|---|---|
| Default standing / walking / fight | 252 / 284 / 200 | 170 / 196 / 84 | 68 / 69 / 42 % |
| Extreme standing / walking / fight | 180 / 202 / 150 | 135 / 148 / 85 | 75 / 73 / 57 % |

The slowest 1 % of the fight: 51 fps at Default, 57 at Extreme. The merged commit `0227cbe5e` adds one repair found in the last review: the particle pass kept a reference to the old scene picture when its resources were rebuilt, which also left three resources alive at quit. The pictures were compared without marks on bodies close up.

### Tried and taken out

| Idea | Why |
|---|---|
| Convert only the covered part of the picture for forward draws (`forward_rect`, branch `n9-gpu-rest`) | 0.00 ± 0.02 ms of GPU time. Every view that was checked draws glass, particles or sprites, so the conversion is needed |

## Round 4: merged on 2 January 2027

Saved ms per frame at Default, measured inside one start of a Release build. The two rows together saved 3.12 ± 0.61 ms of the moving fight in one start.

| Fix (switch) | What was wrong | What changed | Saved standing | Saved in the moving fight | R4 | Vulkan |
|---|---|---|---|---|---|---|
| **Test for valid numbers on the bits** (no switch) | `std::isfinite` was a real function call for every number in every check per draw, the largest single function of the fight | The bits are tested in place, four numbers at a time (`Include/level_finite.h`) | 0.35 of CPU time, the frame unchanged | 1.77 ± 0.57 | no: has no such checks | gets it in the shared headers. **Can copy** it in its own: `Include/vk_frame.h:503`, `:510`, `nativevk/game/deferred_models.cpp:126` |
| **Model shadow draws checked once** (`shadow_proof`) | Recording checked every model draw again for every sun cascade and lamp face | The proof of the first check holds, because the view can't change after it | none | 0.79 ± 0.49; in the merged build 0.60 ± 0.33, Extreme 0.31 ± 0.35 (not proven) | no: has no such checks | no: its recorder has no second check |
| **Clean handover from preparing to drawing** (no switch) | Drawing read engine state directly, and a wait for the swap chain depended on one thread | One packet per frame goes in, one result comes out. Needed before a render thread | preparation, no gain | – | gets the counted wait only, same behaviour | later: `Include/r5_frame_wait.h` can be used as it is |

`temporal_direct` (see round 2) is on by default since this merge. It lifts standing and walking by 20 to 33 % and does nothing for the fight, where the CPU is the limit.

**Result, one short run per renderer and preset** (average fps, `temporal_direct` on for DX12):

| | R4 | DX12 | DX12 against R4 | After round 3, without `temporal_direct` |
|---|---|---|---|---|
| Default standing / walking / fight | 217 / 236 / 164 | 190 / 219 / 90 | 88 / 92 / 55 % | 68 / 69 / 42 % |
| Extreme standing / walking / fight | 176 / 195 / 145 | 146 / 159 / 88 | 83 / 81 / 60 % | 75 / 73 / 57 % |

The PC was slower than in the round 3 check, R4 too, so only the percentages can be compared with it. Pictures: `shadow_proof` off and on is within the control at both presets. Between the builds of round 3 and 4 people, grass and a flickering lamp differ from start to start, so a small difference can't be excluded there; by eye there is none.

### Tried and not merged

| Idea | Why |
|---|---|
| One walk over the objects per point light instead of six (34) | Estimated from counts in the game: about 0.15 ms of the fight. Every face still needs its own visibility test, so little of the walk can be shared. Not built |
| Build each static shadow record once per frame (`leaf_once`, branch `n9-lamp-walk`) | Lists proven equal (22.7 million records compared), but only 0.12 ms standing and 0.17 ± 0.10 ms in the fight, and no provable change of the frame time. Too little for about 580 lines |

## Render thread: merged on 2 January 2027, off by default

Written by Claude Sonnet 5.6, reviewed three times by GPT-6.3 Astra, merged as `ea99c2fbb`. Measured at Default, 2560x1440, by switching the thread inside one start of a Release build, twice: on `fea33af45` and, after the review's repairs, on `a67b2df70`. The last commit only handles rare failures. The fight as a whole ran much faster in the second start, for an unknown reason, so only the differences count.

| Fix (switch) | What was wrong | What changed | Saved standing | Saved in the moving fight | R4 | Vulkan |
|---|---|---|---|---|---|---|
| **Render thread** (`-r5_diag -r5_render_thread=on`, default `off`; `sync` waits at once) | Recording, submitting and `Present` ran on the main thread | A second thread does them for one frame while the main thread prepares the next. Two frames in flight, as before | 0.07 ± 0.06 and 0.02 ± 0.12 (the GPU is the limit) | **2.96 ± 0.54** (13.1 to 10.1 ms, control 0.26 ± 0.36); first start 2.68 ± 0.82 (18.5 to 15.9 ms) | no: the D3D11 driver decides this | can copy `Include/r5_render_thread.h`, later |

- **Input delay**, from reading the input to the return of `Present`: +0.25 ± 0.49 and +0.43 ± 0.26 ms in the fight, +0.26 ± 0.15 and +0.16 ± 0.08 ms standing. The way from there to the screen is not measured. In a start of its own R4 needs 1.9 ms standing and 5.5 ms in the fight, DX12 without the thread 4.8 to 5.1 and 12 to 16 ms, so most of the gap is there without the thread too.
- **Checks on the final code:** 2,283 unit tests without a failure; debug layer with `off`, `sync` and `on` without an error or warning; pictures with and without the thread within the control (on `fea33af45`).
- **Not tested:** full screen, Alt-Tab, minimising, a level change, closing the game while it loads. Walking and Extreme are not measured.
- **Known limits of `on`:** replay timing rows are written at the hand-over, so they don't prove a frame that fails later; while the ReShade add-on is registered the frames don't overlap.
- Found on the way, for every renderer: scrolling up or repeating a line after the console's `clear` read or removed entries of an empty log ([row](DIFFERENCES_FROM_OGSR.md)).

## Against the initial R4

The goal counts from R4 before the first N9 fix (`7a614f5c4`). Claude Sonnet 5.6 ran it again on 2 January 2027 next to R4 of round 4 (`4fe9a2213`): three pairs at Default, one at Extreme. Our shared changes didn't make R4 slower. The new R4 is about 5 % faster standing and walking and 4 % in the fight at Default, and 3, 3 and 0 % at Extreme. Which change did it is not known. The lower R4 numbers of the round 4 check came from the PC.

DX12 of round 4 against the initial R4, average fps, **calculated** from both comparisons, about ± 5 points:

| | Standing | Walking | Fight |
|---|---|---|---|
| Default | 92 % | 96 % | 57 % |
| Extreme | 85 % | 83 % | 60 % |

p95 and the slowest 1 % count for the goal too and are not in this table. The goal is decided by measured runs at the end of N9.

## In work

| Task | What it is for | State |
|---|---|---|
| Optimization team, round 1 | Experiments that show the most each big change can bring, and some small savings | Being finished; the small ones are merged together |

## Planned, not started

| Fix | R4 | DX12 | Vulkan |
|---|---|---|---|
| Keep what lies still (32) | no | gets it | can copy: the collector is shared, its lead decides |
| Skip hidden lamps (21) | no: has it | gets it | can copy: both use the same collected lamps. A test on the CPU in the collector reaches both, a test on the GPU has to be built twice |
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

## Found, but not fixable in the game

| Finding | Affects |
|---|---|
| The whole PC stalls for a moment every 593.75 ms in Windows' CPU scheduler, 2 to 5 ms on one frame. It only happens when a program limits the CPU time of a group of processes; which one is being checked | all renderers on the test PC |

## Tools made for this

| Tool | R4 | DX12 | Vulkan |
|---|---|---|---|
| Switch single fixes off while the game runs: `-r5_diag`, console `r5_fix_off name1,name2`, `all` or `none` (`Include/r5_fix_switches.h`) | no | yes | the header is free of DX12; its own fixes can use it |
| Frame CSV with CPU phases, `-r5_diag -r5_gpu_timers` ([page](dx12/GPU_TIMERS.md)) | yes | yes | the phase timers of the shared collector; no GPU columns, not tested |
| GPU time per pass | Tracy build only | yes | **can copy**: it has no GPU timers. The pass names and the slot logic (`r5_gpu_passes.h`, `r5_gpu_timer_slots.h`) don't depend on DX12 |
| Equal settings for speed runs ([files](../tools/performance/README.md)) | yes | yes | needs files of its own: the DX12 files leave on settings Vulkan doesn't draw (temporal anti-aliasing, rain drops on the HUD, the Extreme sun shafts) |
