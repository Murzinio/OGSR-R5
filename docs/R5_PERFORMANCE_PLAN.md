# R5 performance plan: measure, review, then fix

**Author: Claude Opus 5.6 (claude-opus-5-6, Claude Code), Tech Lead · 29 December 2026, research added 31 December 2026, goal and order updated 1 January 2027**

Reviewed by Claude Fable 5.2 (claude-fable-5-2) on 1 January 2027; most of its replacement texts are used here. The research behind the experiments is by GPT-6.3 Astra, Claude Opus 5.6 and Gemini 4 Neon. See [Research](#research).

**Status: approved by the owner on 1 January 2027. The optimization team finished round 1 and started fight research for round 2.** This is DX12 N9, now on the combined code. Scope is Cordon. Progress: [tracker](https://murzinio.github.io/OGSR-R5/n9.html).

## Decisions of 1 January 2027

By the owner:

1. First goal, still tentative: R5 DX12 within 10 % of R4.
2. GPU pass timers and Tracy zones come first, before the recordings.
3. Only DX12 is optimised for now. Shared code is the exception: a change there reaches Vulkan too.
4. Everything Vulkan can use later is written down, see [Notes for Vulkan](#notes-for-vulkan). This replaces the earlier plan to do DX12 N9 and Vulkan N10 together.
5. The 10 % applies to average fps, to the 95th percentile frame time (p95) and to the 1 % low (the slowest 1 % of frames), on the same route with the same settings.
6. It is measured at the Default and the Extreme preset.
7. The stutter of 35 to 45 ms about every 0.6 s belongs to the first goal. R4 shows hitches too, so being close to R4 doesn't solve it: it gets its own search and its own fix.
8. A fight counts as a separate test next to standing and walking. The test is the scripted five-minute fight, ten against ten. Since the first trial deaths and replacements follow a timetable: in the December fight the renderer with more fps got more deaths and so more bodies to draw (122 on R4, 65 on DX12), which made the two fights different work.
9. The research findings are part of this plan: see the [candidate list](#candidates-from-the-research).
10. The plan and the split of the work are approved.
11. Tests run at 2560x1440.
12. The R4 that counts runs without the effects DX12 can't draw yet, see "Same work" below.
13. The work goes in rounds: profile, fix, profile again. Not everything has to be estimated ahead. See [Rounds](#rounds).
14. First parity with R4 (2 January 2027), by removing our own waste. Going beyond it comes after that, with what only DX12 offers: cheap prepared draws, recording on several threads, a render thread, later perhaps compute work on a second queue and draw lists built by the GPU.
15. Tests are as short as the answer allows (2 January 2027). See [Short tests](#short-tests).
16. Temporal anti-aliasing works on the display picture, as in R4 (`temporal_direct`), and is on by default (2 January 2027). The owner saw the comparison of today, new and R4 first.
17. R5 DX12 gets a render thread (2 January 2027), in steps and off by default until it is proven. The input delay is measured before it can become the default; how much is acceptable is decided then. Design in short: one thread records, submits and presents one finished frame at a time; every other device call waits for it first. Steps: the thread with an immediate join, then overlap, then three frames in flight as a setting.
18. After round 4 and the render thread's second step the optimization goes to a team of three developers with equal say (2 January 2027): GPT-6.3 Astra, Claude Opus 5.6 and Gemini Neon. All three look at the whole renderer and criticise each other's ideas and work. Simpler tasks go to workers of another model family than the developer's, so that every change is checked by a second family. Major rewrites are allowed where they are worth it, also of the game side and the preparation of the view. Parts that Vulkan shares stay free of DX12, so that Vulkan can get its own optimizations later. Visible picture changes and the input delay stay with the owner.
19. R5 gets threads of its own with clear ownership and lifetimes (owner, 2 January 2027). D3D11 has no such control: R4 records in parallel, but executes and presents on the main thread, and the driver decides the rest. The direction: each piece of frame data has one owner at a time, is handed over at a named point and is released at a named point; the main thread copies what the game may still change, above all bone poses, and the other threads read only that copy. The number of threads and how the work is divided are decided by measurement, step by step with the picture kept equal. Base: the render thread of decision 17 and the [structure notes](RENDERER_STRUCTURE_NOTES.md). The optimization team designs and builds it.
20. Big changes first (owner, 2 January 2027). The first prototype of the team gained about 1 %, which is hard to tell from noise. From now on the main effort goes into changes of the structure that can save at least about 10 % of a frame in one of the test cases. Each starts with a cheap experiment that shows the most it can bring. Savings under about 0.3 ms are collected, built together by workers and measured as one package.
21. The 10 % is relative to the initial R4 (owner, 2 January 2027): R4 as it was before the first N9 fix, commit `7a614f5c4`. If a later change to shared or game code makes R4 faster too, the goal doesn't move.
22. The team works in repeated rounds (owner, 2 January 2027): all developers research the whole renderer, then they split the work, build and test it, and start again with research by all. After the first round the team pauses: the owner brings more resources before the second round's research.
23. DLSS, FSR and the other features R5 DX12 lacks ([list](dx12/N8.md)) are added later, not in N9 (owner, 2 January 2027). The comparison with R4 stays without them, see "Same work" below. New designs only have to leave room: a render size smaller than the output, and further passes.
24. Round 2 of the team is only about the fight (owner, 2 January 2027): first research by all three developers, then building and testing. The owner's playtest of the render thread waits, so it stays off by default.

## Goal

Lower frame times in R5 DX12 on Cordon and remove visible stutter, without changing the picture. The picture of DX12 before a change is the reference for the picture (the N8 picture gates). R4 is the reference for speed only. The first target is to get within 10 % of R4 on the same PC. The December numbers below put DX12 at about two to three times R4's median, so this is a large step; it is checked again after M1, when the gap is measured on the combined build.

**Same work.** R5 DX12 doesn't draw everything R4 draws: see the ["not drawn" list of N8](dx12/N8.md). Extreme switches tessellation on in R4 (`r4_enable_tessellation on`). Its `r2_ssao st_ssdo` has no effect: the console command doesn't know this value (`xrRender_console.cpp:108-112`), so ambient occlusion keeps its earlier setting, normally off. The [settings files for the runs](../tools/performance/README.md) hold the whole list. R4 keeps its skipping of hidden lamps (`r_occ_enable on`): that is an optimisation DX12 lacks, not an effect, so it belongs in the gap. For the goal, R4 runs with every effect from that list switched off that has a console setting, and the settings file of each run is kept with the result. One more R4 run per preset with the untouched preset shows what these effects cost. It is reported next to the goal and doesn't count for it.

### How the 10 % is decided

- **Frame time:** the interval between presents of every frame of a segment, from the same tool for all renderers, on the Release build with timers, frame log, recorder and Tracy off.
- **Numbers:** average fps is frames divided by seconds. p95 is the 95th percentile of the frame time. 1 % low is the mean frame time of the slowest 1 % of frames, given as fps.
- **Within 10 %:** DX12 average fps is at least 0.90 of R4's, and DX12's p95 and slowest-1 % frame times are at most R4's divided by 0.90.
- **Cells:** standing, walking and the fight, each at Default and Extreme. The goal is reached when all three numbers pass in all six cells.
- **Round 2 fight windows** (fixed before the comparison on 2 January 2027). The first 90 seconds of the shooting fight guide the work. The full 300 seconds are a second test with the same goal as bodies and blood marks accumulate. Report both windows at both presets, each against the initial R4 over the same interval. Start from the same save and use the same fight script without extra bodies. Keep stutters and first appearances. Take pictures in separate starts. Use repeated starts for p95 and 1 % low. Report the render thread on and off separately. The default stays off. Standing and walking remain regression checks during this round.
- **Reference:** the initial R4 (decision 21), from the saved Release build of `7a614f5c4` (`xrEngine.exe` SHA-256 `c344756b1b660e3c76356e25b633401d5ef881fcec11f0f21ae67cfe9070dbbf`), run in the same session, with the same save, route, resolution and render size, and the same settings apart from the switched-off effects above. Never numbers from another session: R4 differed by 9 to 18 % between the checks of rounds 3 and 4, and the initial R4 repeated on 2 January showed that the PC caused it, not the build ([fixes](R5_PERFORMANCE_FIXES.md#against-the-initial-r4)). R4 from the current commit is run as well where shared code changed, for information only.
- **Runs:** three pairs, started alternately (R4, DX12, DX12, R4, R4, DX12). The first 30 s after loading don't count. A cell passes when the median of the three ratios passes and no pair is worse than 15 %. If two runs of one renderer differ by more than 5 %, the cell is undecided and gets two more pairs, once.
- **Void run:** frame limit or V-sync on (`r_fps_lock` must be `nofpslock`; the game ignores `0`), active settings that differ from the settings file, other programs using more than 2 CPU cores during the run or more than 1 core apart within a pair, other GPU load, a wrong end position, or a fight whose logged counts (stalkers alive, bodies, dropped weapons, each minute) differ by more than 10 % from its pair.

## What is known

Test PC, 2560x1440, V-sync off unless noted. These are starting points, not a profile.

| Finding | Value | How sure |
|---|---|---|
| High and Extreme presets, five places | median 10.0 to 12.2 ms between script timer calls, R4 3.7 to 6.7 ms | Build m1, 29 December. Most legs ran once; repeated DX12 medians differed by up to 1.6 ms. No Default run exists |
| Slowest 1 % of frames, same runs | 28 to 39 ms, R4 14 to 24 ms | Measured |
| Scripted fight, 5 minutes | average 63 ms per frame, R4 6.2 ms | Measured on an N8 M3 build, December |
| Staged fight, 25 minutes | average rises from about 70 to 175 ms per frame as bodies and weapons pile up | Measured |
| Stutter | DX12: frames of 35 to 45 ms, often about 0.6 s apart. R4, on another route: hitches of 20 ms and more at the same distance (274 of 645 gaps between 0.5 and 0.7 s), but few of 35 to 45 ms (8 of 58 gaps) | From script timer intervals. A fixed interval and a common cause are not proven |
| Stutter, trial runs of 1 January 2027, standing still in the background | The 35 to 45 ms frames did not show up. A period of 593.74 ms did, on both renderers, costing 0.3 to 9 ms. Six separate game processes follow the same clock, so its source is outside the game. DX12 also has a hitch of about 8 ms once a second in its present step | Analysis by Claude Sonnet 5.6. It is not proven that the first is December's stutter |
| Causes, from the R4 recording of 1 January 2027 | The 593.75 ms period is Windows' CPU scheduler closing a round of CPU group scheduling (`KiGroupSchedulingGenerationEnd`), seen in 109 of 109 ticks; all processors wait for it. It runs only when some program limits or shares out the CPU time of a group of processes. Which one is being checked. A second hitch once a second is shared engine code: `CSheduler::ProcessStep` removes each due object from the middle of its list (`xr_3da/xrSheduler.cpp:259`), about 1.4 ms. DX12's own hitch in the present step is still open | Recording read by Claude Sonnet 5.6, the scheduler code checked by the Tech Lead. The fix is not measured yet |
| Gunslinger, hip and aimed | 25 and 35 ms per frame, of which GPU 17 and 23 ms; the CPU time is spread over many steps of collecting and recording draws | Indicative only, the parts didn't add up |
| Repeated mesh checks on models | took about half of the main thread on 26 December; removing them made a test route about 3.5 times faster (41 stack samples found it) | Fixed |
| Repeated mesh checks on rigid meshes | each selected mesh is still hashed five times per frame in DX12, and up to eight times in Vulkan | Counted in the source. The cost is not measured |
| Submitting the collected draws (`r_commit`) in two 25-minute fights | the logged slow frames alone spent 55.4 % and 51.8 % of the whole fight there | Measured. The logs can't say which part of it is slow |
| First comparison before any fix, 2 January 2027 (build `7a614f5c4`), average fps R4 / DX12 | Default: standing 250 / 75, walking 283 / 111, fight 177 / 21. Extreme: standing 172 / 73, walking 197 / 90, fight 148 / 21 | One short run each (20 s, 79 s, 90 s), so a starting point, not a verdict. The Extreme fight pair had 27 and 24 dropped weapons, not equal work. p95 and 1 % low are on the [tracker](https://murzinio.github.io/OGSR-R5/n9.html) |
| Graphics memory after the first Extreme | about 1,281 MiB stays in use until restart | Measured |

### First profile, 2 January 2027

Measured by Claude Sonnet 5.6 on build `7a614f5c4`, before any fix, equal-work settings at 2560x1440, one start per case. Other workers compiled at the same time, so CPU times are too high: read them as shares, not as speed. Conclusions by the Tech Lead.

CPU, Default, mean ms per frame, R4 / DX12:

| | Whole frame | Preparing and collecting (`render`) | Recording and presenting (`present`) | Game logic (`frame_move`) |
|---|---|---|---|---|
| Standing | 5.1 / 19.0 | 2.7 / 10.9 | 1.2 / 6.5 | 1.0 / 1.6 |
| Walking | 4.5 / 13.6 | 1.7 / 6.3 | 1.2 / 5.6 | 0.9 / 1.6 |
| Fight | 10.3 / 63.9 | 6.2 / 45.1 | 1.1 / 12.9 | 2.9 / 5.9 |

- **The CPU limits DX12 standing and in the fight.** At 1280x720 the GPU needs 2 ms less and the frame doesn't get shorter. Walking at Extreme is near the GPU limit (GPU 10.8 ms, median frame 11.0).
- These three columns explain the whole difference to R4.
- The five checksums of rigid meshes take 3.6 ms standing and 27.3 ms in the fight (candidates 1 and 2).
- Recording (`live_record`) is 4.6 of the 6.5 ms in `present` standing and 10.8 of 12.9 in the fight. R4 needs about 1 ms for all of `present`. Another 1.7 ms standing has no name yet; branch `n9-ui` adds timers for it.

GPU, village, Default, mean ms (R4 and DX12 from the Tracy build): R4 4.7 without the HUD, DX12 9.0. The largest differences: temporal anti-aliasing 1.37, lamp shadow maps 0.46, sun and lamp light 0.44, motion vectors 0.39, grade with sharpening 0.34, transparent surfaces 0.24, static objects 0.23.

- Sharpening alone costs DX12 0.8 ms (`r_aa_cas` 0.5 against 0).
- GPU times taken while the CPU limits may be too high, because the card lowers its clock. In the fight even the full-screen effects took twice as long as standing, with the same number of pixels.

## Research

Three models studied both renderers on 31 December: source, stored logs and two books, with no new game runs. The DX12 freeze preserves these historical research reports: [summary](https://github.com/Murzinio/OGSR-R5/blob/r5-dx12-n8-freeze-20261231/docs/renderer/optimization/README.md), [DX12](https://github.com/Murzinio/OGSR-R5/blob/r5-dx12-n8-freeze-20261231/docs/renderer/optimization/DX12.md), [Vulkan](https://github.com/Murzinio/OGSR-R5/blob/r5-dx12-n8-freeze-20261231/docs/renderer/optimization/Vulkan.md). The base is commit `85f9275b6`; the reports describe the book studies and later corrections as uncommitted at the time.

**Every saving in them is a hypothesis.** The reports decide what gets measured and in which order, not what gets built.

The Tech Lead read the DX12 report and the study of *GPU Zen 2* in full on 1 January 2027, and most of the study of *Mastering Graphics Programming with Vulkan*. The rest of the Vulkan report waits for N10. Code locations in the reports belong to commit `cfda15cf5`; the review lists where candidates 1 to 9 are in the combined code ([locations](#where-the-candidates-are-today)).

### Candidates from the research

**Shared** means that the code, or the same idea, also serves Vulkan. Nothing here is a promised gain.

**First: remove waste.** Low risk, no new DX12 features.

| No. | Candidate | What is known | Shared | Keep it if, or stop when |
|---|---|---|---|---|
| 1 | Check each rigid mesh once instead of five times per frame | Calculated from the two 25-minute fights, not from the five-minute fight: about 3 ms of `r_commit` per MiB of meshes, roughly 100 ms per frame at their end. Three limits: the mesh bytes are an upper estimate from upload memory, samples next to each other don't show the slope (R² 0.02 and 0.30), and an older stack profile of another build and scene had 4 of 44 samples in these checks. Hardly any effect in quiet Cordon, with 0 to 9 such parts per frame. [Source](https://github.com/Murzinio/OGSR-R5/blob/r5-dx12-n8-freeze-20261231/docs/renderer/optimization/DX12.md#falsifiable-first-repairs) | Yes | Drop the theory if the four repeated checks take less than half of `r_commit` in the fight, or if their time doesn't grow with the bytes |
| 2 | One shared, unchangeable mesh object instead of a full copy in every draw and view | Follows from 1. The engine already does this for equipment and shadow models. First prove that nothing writes to the source buffers | Yes | Whole-mesh checks only for new meshes; picture, draw order and motion vectors equal |
| 3 | Keep rigid meshes in graphics memory instead of two uploads per frame | Calculated: about 65 MiB of uploads per frame at the end of a fight, but only about 0.2 ms per MiB | Idea | Keep it if recording time in the fight falls and the picture is equal |
| 4 | Find skinned meshes by their owner, not by comparing all their bytes | Seen in the source, cost unknown. [Source](https://github.com/Murzinio/OGSR-R5/blob/r5-dx12-n8-freeze-20261231/docs/renderer/optimization/DX12.md#4-two-smaller-repairs) | No | Count the compared bytes in the fight; build it only if the lookup shows in the recording time |
| 5 | Set up static draws only where something changed | Each G-buffer draw checks its state again, asks up to 16 resources for their description and sets up to 17 tables. Matters only if M1 shows that recording is a large part of the quiet frame. Not measured. [Source](https://github.com/Murzinio/OGSR-R5/blob/r5-dx12-n8-freeze-20261231/docs/renderer/optimization/DX12.md#immediate-low-risk-binding-repairs-no-material-rewrite) | No | Recording time falls, picture equal |
| 6 | Shadow passes: skip repeated constants, switch the texture heap only for cut-out models, upload each bone pose once | 17 constants per draw, of which 16 are usually the same; 6 KiB of bones per skinned draw and shadow view. Probably small. [Source](https://github.com/Murzinio/OGSR-R5/blob/r5-dx12-n8-freeze-20261231/docs/renderer/optimization/DX12.md#constants-and-bindings) | Poses: yes | Test poses in a fight; stop if recording time doesn't fall |
| 7 | Remove work that only served tests: the full-screen copy of every finished picture, unused transitions, old probe draws | Seen in the source. Screenshots and save pictures still need the copy on request. Don't switch off the first-frame proof (`g.probe`) as a whole: it owns the upload memory of the live frame. Separate the two first. [Source](https://github.com/Murzinio/OGSR-R5/blob/r5-dx12-n8-freeze-20261231/docs/renderer/optimization/DX12.md#separating-nativeonly-diagnostic-overhead-safely) | No | One item at a time; keep each if frame time doesn't rise and screenshots and save pictures still work |
| 8 | Release the unused set of lamp shadow maps after a preset change | About 1,281 MiB stays in use after the first Extreme. Saves memory, not frame time. [Source](https://github.com/Murzinio/OGSR-R5/blob/r5-dx12-n8-freeze-20261231/docs/renderer/optimization/DX12.md#staged-design-retire-reject-size-pack-then-cache) | No | Two preset round trips end at the same memory use |
| 22 | Tonemap the picture once per frame | Found by Claude Sonnet 5.6 on 1 January 2027 by comparing the shaders with R4's. DX12 calculates R4's full ACES tonemap 28 times per pixel: 17 in temporal anti-aliasing (`Include/level_temporal_shader.h:332`, `:354`), 10 in the grade with its sharpening (`Include/level_grade_shader.h:243-278`), 1 in bloom; the Extreme sun shafts add 10. R4 does it once. Storing the tonemapped picture removes 18 of the 28 with the same maths. Estimated from the source: 1 to 1.6 ms of GPU time at 2560x1440 | Idea: check Vulkan's own copies of these shaders | First measure without a build: `r_aa_cas 0` against `0.5` gives the cost of nine evaluations. Build it if `post_grade` and `post_temporal` fall and the picture stays equal |
| 23 | Smaller repairs in the post effects: record the blur chain only when something reads it, shaft targets in 8 bits like R4, exposure in two draws | Same source reading. The blur (about 0.3 ms) has no reader in a dry frame without depth of field. Together perhaps 0.5 ms | Idea | One at a time, by the GPU time of its pass and equal pictures; rain and depth of field still work |

**Then: only where the measurements point.**

| No. | Candidate | Start only if | Main risk or rule | Shared |
|---|---|---|---|---|
| 9 | Light masks, so that a pixel checks only nearby lamps | The test with zero lamps in the loop saves more than the noise. That saving is the upper limit | Keep the original lamp order; one missing lamp on one pixel rejects the change. [Source](https://github.com/Murzinio/OGSR-R5/blob/r5-dx12-n8-freeze-20261231/docs/renderer/optimization/DX12.md#lighting-tail-and-ordered-culling-l1) | Yes |
| 10 | Lamp shadows: skip empty faces, then keep the shadows of lamps that don't move | Lamp shadows are expensive, and lamps and their casters really repeat | Wind, doors and flickering lamps invalidate the stored shadow. [Source](https://github.com/Murzinio/OGSR-R5/blob/r5-dx12-n8-freeze-20261231/docs/renderer/optimization/DX12.md#shadow-storage-retention-packing-and-caching-l2) | Yes |
| 11 | Shadow meshes in graphics memory | The lamp or sun shadow passes are among the three most expensive GPU passes | The two book chapters disagree; report by mesh size | No |
| 12 | Split preparation by stream (skinned, rigid, shadows, grass), then record on one worker thread | The CPU is still the limit after 1 to 7 | Jobs may not touch game objects. Keep the three sun shadow maps in one job: the near one had fewer than 100 draws in 92 % of frames. [Source](https://github.com/Murzinio/OGSR-R5/blob/r5-dx12-n8-freeze-20261231/docs/renderer/optimization/DX12.md#game-thread-and-parallel-work) | Partly |
| 13 | Send part of the frame to the GPU early | A live recording shows the GPU waiting for work | History, exposure and blur are changed while recording; they must move to the last part first. [Source](https://github.com/Murzinio/OGSR-R5/blob/r5-dx12-n8-freeze-20261231/docs/renderer/optimization/DX12.md#g1-early-submission-groups-and-abort-safe-retirement) | No |
| 14 | Many draws in one command, first for solid objects in the far sun shadow | Long rows of matching draws exist | In today's shaders the draw number starts at zero for every draw; test with three draws first. [Source](https://github.com/Murzinio/OGSR-R5/blob/r5-dx12-n8-freeze-20261231/docs/renderer/optimization/DX12.md#gpu-driven-rendering-in-small-steps) | Idea |
| 15 | One texture table for all materials, so that 14 also works for visible objects | 14 pays off | Needs Shader Model 5.1 and a feature check; keep the old path | Idea |
| 16 | Skip hidden objects with the previous depth picture | Hidden geometry costs GPU time, and 14 works | Wrong after fast turns and cuts; must earn back its own cost | Idea |
| 17 | Load-time work: batch level uploads, pool static resources, read textures early | First-use hitches or load time matter in the recording | The first frame must stay correct: wait, never show a placeholder. [Source](https://github.com/Murzinio/OGSR-R5/blob/r5-dx12-n8-freeze-20261231/docs/renderer/optimization/DX12.md#memory-and-uploads) | Partly |
| 18 | One set of render targets instead of three | Memory is short. Saves about 394 MiB at 2560x1440 (calculated), little or no frame time | Histories keep their copies. [Source](https://github.com/Murzinio/OGSR-R5/blob/r5-dx12-n8-freeze-20261231/docs/renderer/optimization/DX12.md#g4a-collapse-per-slot-gpu-only-transient-targets) | Idea |
| 19 | Fewer or better barriers, memory aliasing | The recording shows waits between passes, or memory is short after 18 | Published gains range from almost nothing to 3 ms, and some cases got slower. [Source](https://github.com/Murzinio/OGSR-R5/blob/r5-dx12-n8-freeze-20261231/docs/renderer/optimization/DX12.md#production-barrier-evidence-why-gains-are-workload-dependent) | No |
| 20 | Compute work on a second queue | Last. A pass must first be faster as compute on the normal queue | DX12 R5 has no compute pass today. [Source](https://github.com/Murzinio/OGSR-R5/blob/r5-dx12-n8-freeze-20261231/docs/renderer/optimization/DX12.md#g7-async-compute-last-priority) | No |
| 21 | Skip lamps that are hidden, with their shadows | Outdoors, DX12 draws more lamps than R4 in the same view | Not from the research: found when the settings were compared. R4 asks the GPU whether a lamp is visible (`r2_R_lights.cpp:142`, `:329`), DX12 uses only the view and the CPU's map of hidden areas (`level_lighting_bridge.h:606`). A lamp that comes into view must not appear late | Idea |

**Not in N9:**

| Idea | Why not |
|---|---|
| Reusing sun shadows from frame to frame | The sun moved in all 15,460 frame pairs checked. A version with an older sun angle would change the picture |
| A faster hash instead of fewer checks | The copies and repeated work would stay |
| A stored pipeline cache | Creating pipelines took about 2 ms of a 2.9 s hitch |
| Mesh shaders, work graphs, variable-rate shading, sampler feedback | New content or a different picture, and no measured need |

**GPU work of the scene that only DX12 does.** Found by Claude Sonnet 5.6 on 2 January 2027 by comparing the passes with R4's in the source. Together perhaps 0.5 to 1.3 ms of the 9.6 ms in the village; nothing is measured, and no pass times of R4 exist yet. The picture stays equal in all of them. Candidate 9 (lamp masks, 0.1 to 0.4 ms) belongs here too.

| No. | Candidate | What is known | Keep it if |
|---|---|---|---|
| 24 | Write the motion of grass and moving trees in the G-buffer pass | They are drawn a second time for it (`Layers/xrRenderDX10/r5_native_live.h:2131`, `:4985`). R4 writes motion in the first draw. 0.15 to 0.2 ms | `-r5_diag -wmomit` against `-r5_diag` first shows the most it can save, without a build |
| 25 | Forward drawing without two full-screen copies | The picture is copied and converted before glass and particles and again after them (`r5_native_particles.h:1003-1083`). 0.1 to 0.2 ms | A timer around the conversions shows more than 0.1 ms |
| 26 | Opaque surfaces with a shader of their own | They share the shader of cut-out surfaces, which can delay depth writes (`Include/level_surface_shader.h:697`); four textures are always sampled. 0 to 0.25 ms. Given to task I | `gbuffer_static` falls |
| 27 | Lamp shadow maps: clear depth and stencil together | 41 maps of 1536 x 1536 are cleared whole, depth only (`r5_native_shadow_pass.h:373`) | `lamp_shadows` falls |
| 28 | Distortion without copying the picture back | One copy of 29.5 MB. 0.05 to 0.1 ms | `distortion` falls, every reader gets the right picture |
| 29 | Animated models and grass meshes in graphics memory | The GPU reads their vertices from upload memory in every pass. Little in the village, more in a fight | `gbuffer_models`, `velocity` and the sun passes fall in the fight |

**The fight.** Study by Claude Opus 5.6 as a separate worker, 2 January 2027, from the trial runs and the source. One run per preset, phases known only for frames over 100 ms.

- Each death adds 0.9 ms per frame in DX12 and 0.04 ms in R4. Nearly all of it is the five checksums over the meshes of the dropped weapons (an AK-74 has 97 KB, the second weapon 82 KB). With 97 bodies that is 19.4 MB, five times per frame. Calculated and measured cost agree.
- 20 living stalkers add 27 to 30 ms before anybody dies: about half checksums, the rest probably lamps, because each muzzle flash is a light with six shadow maps.
- R4 draws the same bodies. It keeps the meshes in graphics memory and never looks at their bytes again.
- Estimated for the fixes in work: 30 fps after candidates 1 and 2 alone, about 40 fps after all of them (today 14; 21 in the short fight of 2 January). The 40 included up to 3 ms from candidate 31, which is now unlikely, so expect less. Needed: 7.3 ms on average. The further list below ends at about 9 ms on paper.

| No. | Candidate, by expected effect in the fight | What is known |
|---|---|---|
| 30 | All model meshes in graphics memory, found by pointer: rigid (3), skinned (4 and 29), shadow meshes | 1.5 to 3 ms CPU. The GPU reads the vertices over PCIe today, calculated 3 to 6 ms |
| 31 | Drop lamp faces that light nothing, as R4 does: first faces without any object in them | R4: `r2_R_lights.cpp:55`; DX12 keeps them (`level_local_bridge.h:457`). Corrected on 2 January 2027 by worker N (Claude Sonnet 5.6): for a face without objects the picture is already equal, the light shader skips it, and the cost of finding out that it is empty stays. Left to save: preparing and clearing its map, probably under 0.5 ms (a guess; the new count `lamp_faces_empty` will show it). The 2.5 to 3 ms estimated before counted the whole face, so they can only come from hidden faces |
| 34 | Walk the static objects once per point light with a sphere test, then sort them into its six faces, instead of six walks | Idea of worker N, 2 January 2027. It also helps muzzle flashes, which move in every frame, so nothing can be kept for them. Not estimated; decide with the timers `lamp_static` and `lamp_collect` |
| 32 | Keep what lies still: bodies and weapons that didn't move keep their bones, material and shadow entry | 2 to 4 ms |
| 33 | Don't check the drawn indices again for every shadow view | `level_shadow_model_bridge.h:525`. 0.4 to 0.7 ms |

Sun and lamp lists on the thread pool (structure notes, step 2) save another 3.5 to 4.5 ms there, the render thread about 6.

### Measuring traps from the research

- A GPU timer marks when earlier work has finished, so passes that overlap can't simply be added up. Always compare with the time of the whole frame.
- GPU timers can't prove that the GPU waited for work. That needs a live PIX timing capture or GPUView.
- In the old logs the outer `present` time belongs to the previous frame. Don't subtract phases of one row from each other.
- The old logs kept only frames over 100 ms, so their shares don't describe normal frames.
- To separate objects from lamps, measure four cases: few of both, only many objects, only many lamps, many of both. Then repeat the first one; if it got slower, something grows with time.
- Process memory, GPU memory of the process and the DXGI budget are three different numbers. Name the one that was used.
- A saving that comes back as waiting somewhere else is not a saving.

## Order of work

### Rounds

Decided by the owner on 1 January 2027, after the first timers. This replaces the single ranked list and the full budget before M2, wherever the sections below still mention them.

1. Profile with the timers: standing, walking and the fight, one start per preset.
2. Take the largest cost that can be removed. Fixes in separate files can run side by side.
3. Fix it on a branch. One review, the picture gates and the switch test (off/on/on/off on the segment it is meant for).
4. Merge, profile again, next round. The order of the candidates follows the newest profile, not the numbers in the list.

The full 12 runs are made only at the end, to decide the goal. The start uses one short pair per preset. Redundant work goes first, then data kept between frames, then algorithms, then more threads. The two separate reviews by other models are used when a large cost has no explanation or no candidate. The owner is asked before a fix that changes the picture and before a large rebuild such as recording on several threads.

**Decided by the owner on 29 December 2026: measure first, then review the code with the results.** A review without data produces a long list of plausible ideas for code that may cost almost nothing.

The work fills the four existing N9 milestones. A milestone can close with a negative result.

| Milestone | Content |
|---|---|
| Before M1 | [GPU pass timers and Tracy zones](#timers-and-zones-first), recording setup |
| [M1](#m1-pin-the-scenes-and-measure) | Same work on both renderers, measure, find the cause of the stutter, budget |
| Between M1 and M2 | [Review with the results](#review-with-the-results), only if a large cost stays unexplained |
| [M2](#m2-repair-our-own-code) | Repair our own code, remove repeated work |
| [M3](#m3-compare-ways-to-draw) | Only if the goal is still missed: compare ways to draw |
| [M4](#m4-report-and-close) | Report, compare with R4, owner's playtest |

**Round 1** (merged 2 January 2027): 5.2 to 6.4 ms per frame saved standing, 41 ms at the end of the fight. Results, and what was taken out, are on the [fixes page](R5_PERFORMANCE_FIXES.md#round-1-merged-on-2-january-2027).

**Round 2**, from the profile after it: standing at Default the CPU and the GPU take about the same time (5.9 and 5.8 ms; R4's whole frame 3.9). So one fix for each: sun and lamp lists on several threads, and temporal anti-aliasing. The third is the stutter of the fight: DX12's slowest 1 % of frames take 28 ms on average, R4's 9, and nearly all of them wait in one function (`ensureTargets`) about once a second.

**Round 3** (merged 2 January 2027): 1.9 to 2.2 ms and 1.2 to 1.3 ms saved in the moving fight, see the [fixes page](R5_PERFORMANCE_FIXES.md#round-3-merged-on-2-january-2027).

**Round 4**, from the profile after it (Default, with `temporal_direct`): the fight takes 11.7 ms, all of it on the main thread: game logic 1.35, preparing the picture 7.0 (local lights 2.0, commit 1.5, graph 0.9, sun 1.4, harvest 0.8), recording and presenting 3.3. The GPU needs 4.75 ms and R4's whole frame about 5.0. Slow frames are longer everywhere, no single stall is left. Standing, the main thread takes 5.2 and the GPU 4.5 ms, against 4.0 for R4. So round 4 works on the lamp lists and prepares the handover a render thread needs.

**Round 4** (merged 2 January 2027, with `temporal_direct` on): about 3 ms saved in the moving fight at Default, see the [fixes page](R5_PERFORMANCE_FIXES.md#round-4-merged-on-2-january-2027). DX12 now reaches 88 / 92 / 55 % of R4 at Default (standing, walking, fight) and 83 / 81 / 60 % at Extreme.

**Round 5**, from the profile after it: standing and walking wait for the GPU (4.9 of 5.3 ms standing at Default, 6.7 of 6.8 at Extreme). The largest passes are the static G-buffer (1.2 ms), and at Extreme also the sun shafts (1.05) and the near sun maps (1.2 together), which cost about half or less at Default. The fight waits for the main thread: 11.2 ms, of which 6.9 prepare the picture and 2.9 record and present it; the GPU needs 5.6 ms at Default and 8.0 at Extreme. So the render thread goes on for the fight. The GPU work is chosen after the study by Gemini Neon, which the owner asked for.

### Short tests

Fixes are compared inside one start (2 January 2027): frame times of two starts differ by up to 2.8 ms without a cause in the code. The check tool switches each fix off and on every few seconds and compares neighbouring blocks, which shows differences from about 0.05 ms standing and 0.35 ms in the fight.

- **Start and overview:** one pair (R4, DX12) per preset: 15 s warm-up, 20 s standing, the village walk, 90 s of the fight. About 20 minutes in all. A gap of 3 to 10 times needs no more.
- **A fix:** all fixes in one build, each with an off switch that works while the game runs. One start then switches them off and on every few seconds. That removes the largest noise, the difference between two starts. 15 to 20 s per state give more than a thousand frames.
- **Pictures:** off against on at the same frame, three places, in the same start where possible.
- **Long runs stay** where time itself is the question: the final decision about the 10 % (three pairs, five-minute fight), memory growth, load that grows with bodies, and rare hitches.

### After the focused fixes: the structure

Raised by the owner on 1 January 2027, to be decided with the profile after the focused fixes. Nothing here is started. Details, reasons and risks: [notes on the structure](RENDERER_STRUCTURE_NOTES.md). In the village the main thread of DX12 is busy for almost the whole frame, so a better structure can help. Proposed order:

1. **Keep the scene instead of rebuilding it.** Today every frame collects all visible objects, copies them into plain lists, checks them and turns them into draws. A kept scene holds one entry per object with its mesh, material and ready draw state; a frame only updates what moved and what is visible.
2. **Prepare in parallel on the pool the engine has** (`TTAPI`, `xrCore/xrCore.cpp:104`). R4 already prepares and records its sun shadow maps and lamp shadows on pools (`render_phase_sun.cpp:266`, `:339`; `r2_R_lights.cpp:97`, `:122`). R5 runs these steps one after another on the main thread (`r4_R_render.cpp:402-520`). A small fixed graph of 10 to 20 tasks per frame: visibility, then static, models, sun maps, lamps, grass and effects side by side, then recording.
3. **A render thread** that records and presents the last finished view while the game prepares the next one. The collected view is already separate from the game's objects, which makes this possible. It only pays off when the GPU is fast enough, and it adds some input delay. Nobody starts it before R4's and DX12's GPU times per pass at Default are known.
4. **Record on several threads,** one command list per pass group, submitted in a fixed order. Only if recording is then the longest part.
5. Draws chosen by the GPU (candidates 14 to 16) only if the draw count grows: the village has about 850 draws.

Not planned: turning all game code into tasks. Scripts and AI touch shared objects everywhere and take about 1 ms in the village.

### Timers and zones first

The DX12 drawing code has no named GPU passes and three Tracy zones, so today's tools would show unnamed draws. The worker first confirms the list of pass names against the recording code.

1. **GPU pass timers**, in Release and in the Tracy build, behind `-r5_gpu_timers` (needs `-r5_diag`, off by default). Timestamp queries in one heap with a block for each frame slot, as the scope reticle does with one pair per slot (`r5_native_reticle_r4.h:196,344-347,861-890`). Resolved once at the end of the frame's last list, read when the slot is used again, turned into ms with the queue's timestamp frequency.
   Passes, for the main view and the scope view: `sun_near`, `sun_mid`, `sun_far`, `lamp_shadows` (with faces and batches), `gbuffer_static`, `gbuffer_models`, `lights` (per batch), `cones`, `sun_volumetric`, `resolve`, `forward`, `post_temporal`, `post_bloom`, `post_exposure`, `post_shafts`, `post_grade`, `lens`, `ui`, `final_copy`. One more pair, `frame`, from the start of the first list to the end of the second.
   Output: one row per frame and view, kept in memory and written as CSV into the run folder when the level closes: frame number, ticks per pass, draws, lamps, shadow faces, batches, upload bytes. Never a log line per frame.
2. **Tracy zones**, only in the Tracy build: CPU zones for collecting, checking, recording, submitting and the wait at the start of a frame (latency wait and limiter), with the names of item 3. GPU passes: give the timestamps of item 1 to Tracy as its own GPU context, the way `Layers/xrRender/Debug/dxGpuZones.cpp` does for R4.
3. **The parts of `r_commit`**, with the existing `r5_timing` spans, one per step and view, never per draw: first rigid check (`level_rigid_bridge.h:639`), history (`:644`), second rigid check (`:649`), skinned prepare (`level_live_bridge.h:3025`), and inside `level_backend::submit` (`:4130`) the view checks, the scan over all model images, the rigid check (`r5_native_live.h:232`) and the copy of the view (`:483`). The harvest hash (`level_rigid_bridge.h:509`) is timed inside `r_graph`. Counts per view: rigid draws, different rigid meshes, bytes hashed, bytes copied. With the switch on, the phase times of every frame go into the CSV of item 1 under the same frame number, on R4 too; the log keeps its 100 ms rule.
4. **One list of names** in one header for both R5 renderers. R4 gets no new timers and keeps its names: its passes are Tracy GPU zones already (`PIX_EVENT`, for example `SHADOWED_LIGHTS`, `POINT_LIGHTS_ACCUM`, `SKY_RENDER`), but only in the Tracy build. A table in the docs maps each R5 name to the R4 names. A pass-by-pass comparison therefore uses one Tracy-build run per renderer. Frame times never come from those runs.
5. **Markers** with the same pass names for PIX and Nsight Graphics, behind the same switch.

Done when:

- the passes of a frame add up to its `frame` time within 10 %, and the rest is listed;
- with the switch off: three alternating pairs against the build before, the difference stays inside the spread of two runs of one build, and the picture gates pass. With it on, the extra cost is measured and written down;
- Tracy connects to the running Tracy build and shows CPU zones and GPU passes of one frame. Try this first with R4, which has its zones already. If no connection works within one session, M1 goes on with the CSV and the recorder, and Tracy stays an open task.

### Recording setup (prepared)

The profiling scripts and setup guide are a local record, not published. Windows Performance Recorder samples every thread about 1,000 times a second and records waits, on the normal Release build and without scopes in the code. Installed on 30 December 2026. The first trial on 1 January 2027 lost 3.5 million events in a 13.5 GB file, and PresentMon couldn't read it; the script is being repaired. Windows also offers hardware counters on the test PC (Ryzen 9 9950X3D), for example cache misses, wrong branch predictions and retired instructions.

### M1: Pin the scenes and measure

Fix the save, route, time of day, settings and build for each scene, on Cordon only:

| Scene | What it answers |
|---|---|
| Quiet Cordon: standing still and walking through the village | Normal cost, and whether CPU or GPU limits it |
| Density: few or many objects, with few or many shadowed lights. Only if a pass or phase can't be explained from the counts per frame | Which of the two costs more. Use different objects, never the same draw repeated |
| Fight, 5 minutes, scripted, ten against ten. Counts towards the 10 % | The largest gap to R4 |
| Long fight, 25 minutes, once per renderer, after candidates 1 and 2 | Whether cost grows with the scene or with time |
| First use and return: a place seen for the first time, then again; the bunker; Default to Extreme and back | Hitches from loading, and memory that isn't given back |
| Scope on and off | Cost of the second view. The clean fork starts without PiP, so this runs only if it has a second view by then. Otherwise record it as not applicable |

1. Before the comparison runs, list what each renderer draws in the pinned scenes: views, sun and lamp shadow sizes, number of lamps, grass density, post effects, render size. Take it from R4's pass list (`-r4_pass_inventory`) and the DX12 frame rows of one frame per scene. Done when every difference is removed by a setting or written into the run record.
2. Use the [timers and zones](#timers-and-zones-first) for the GPU passes and the parts of `r_commit`.
3. Record frame times of Vulkan on the same route too, in one start without further analysis, and only if Vulkan passes its checks on that route; otherwise note that no baseline exists. They show what a change in shared code does to Vulkan.
4. One start covers one renderer at one preset: load, 30 s that don't count, stand 60 s, walk the village route three times, then the five-minute fight, with a marker at every change. R4 and DX12, Default and Extreme, three pairs in alternating order, V-sync off, `r_fps_lock nofpslock`. That is 12 starts. They are made once, in M4; until then the [short tests](#short-tests) apply. Recorder and Tracy runs come on top, one per renderer and preset, and never supply frame times. Each run records resolution, render size, present mode and other load on the PC.
5. Take frame times from runs without the recorder. Use recordings only for shares and causes. Never time a run with a frozen clock when judging a cache.
6. **The stutter, on R4 and DX12, same place, standing still.** First, from the all-frame rows: all frame times, and the distances between frames of 20 ms and more, before looking for 592 ms. Second, for ten such frames per renderer: which phase holds the extra time. Third, one recorder trace of 30 s per renderer for the thread, the wait or the other program behind it. Add one run in the main menu and one with every polling tool on the PC closed, the run script's own sampler included. The result is one of: outside the game, game or engine code shared with R4, renderer, not found.
7. **What limits the quiet frame:** stand still at 2560x1440 and at 1280x720 on each renderer. If the frame time changes by less than the run spread, the CPU limits it.
8. Report per scene: whether the CPU or GPU limits the frame, the most expensive functions and passes, what threads wait for, and the difference to R4. The parts have to add up to the frame within 10 %; the rest is listed as unexplained.

**Budget.** For each of the six cells write down: R4's frame time, DX12's frame time, the allowed DX12 frame time (R4's divided by 0.90), and DX12's time per phase and GPU pass. Give every candidate the most it can save in that cell: the time of the phase or pass it removes. Keep it to one table per round; it shows where the list can't reach the goal and new ideas are needed. By the December numbers the fight must go from 63 ms to about 6.9 ms.

### Review with the results

Gemini 4 Neon High and GPT-6.3 Astra High review separately, without seeing each other's report. Each gets the measurements, the code and R4's version, limited to two things: the phases and passes whose time no candidate explains, and the candidates chosen for M2.

For each idea they give: the code (`path:line`), which measurement it's based on, the expected saving in ms with the calculation, the risk to picture and stability, and the test that would prove or disprove it. They also answer the design questions a profile can't: which work can move to other threads, what can be kept from frame to frame, and what R4 avoids doing.

The Tech Lead compares both reports, checks the claims in the source and ranks the ideas by saving against risk. Ideas both found independently go first.

### M2: Repair our own code

Repairs of our own code come before any new way to draw. Otherwise a slow port gets mistaken for a limit of the old API. The order below holds unless the ranked list of the review changes it.

1. **Decide candidate 1 from the M1 timers.** In the fight the four repeated checks are timed on their own, with their bytes. If they take at least half of `r_commit` and grow with the bytes, go on to step 2 without a separate switch build. If not, take a sampled stack profile of `r_commit` in the fight before changing anything. Run the off/on/on/off switch test only if timers and samples disagree.
2. Build candidate 2 with candidate 1 inside it: one shared, checked mesh per rigid part, using `level_mesh_check` and its `-level_live_full_mesh_check` switch as skinned and shadow meshes do. These must keep working: detection of changed or freed meshes, rejection of damaged data, motion history, and the match between the pose in the picture and in its shadow. Candidate 3 follows at once if the fight still misses its budget.
3. **For quiet Cordon, by the M1 result.**
   - CPU: candidates 5 and 6 and the CPU items of 7, largest measured recording time first. Compare the driver thread's CPU time in R4 from the recorder trace; if R4 gets much of its submission done there, candidate 12 moves up.
   - GPU: the copy of candidate 7 first. Then every pass that takes longer than R4's pass of the same name: compare its shader, targets and state with R4's and repair the difference. In the same session run the test with zero lamps in the loop (candidate 9) and count the empty lamp shadow faces (candidate 10).
   - If neither clearly limits it, take both lists, largest measured time first.
4. Then candidates 4 and 8, by measured cost.
5. **The stutter fix, by the M1 result.** Outside the game: written into the test setup and the player notes, no code change, closed. Shared game or engine code: a general OGSR change with its row in DIFFERENCES_FROM_OGSR.md, and R4 is measured again because its numbers change too. Renderer: like any other change. Not found after M1 and one more session: the owner decides whether the goal closes without it. Done when standing still shows no group of frames of 20 ms and more at a common distance on either renderer. Report such frames per minute before and after.

### M3: Compare ways to draw

M3 starts only if a cell still misses the goal after M2 and the numbers put the rest in draw recording, vertex work or hidden geometry. Otherwise go to M4, and candidates 14 to 16 and 18 to 20 stay in the list for a later phase.

The control is the repaired version from M2, not today's build.

1. Count how many draws in a row could share one command. If most runs have one or two draws, skip step 3.
2. Candidates 9 to 13 come first where the measurements support them, because they need no new way to draw. Before caching lamp shadows, count how often a lamp and its casters really repeat. Use more threads, separate queues or earlier submission only where a recording shows a wait that this would remove.
3. Compare in this order, one step at a time (candidates 14 to 16): repaired direct draws, a draw list written by the CPU, culling on the GPU, then draw counts set by the GPU. Start with solid objects in the **far** sun shadow: it's the only sun shadow map with enough draws on most frames.

### M4: Report and close

Repeat the M1 runs, compare with R4 of the same build, and let the owner play it. The M1 numbers show the progress. The report gives:

- average fps, median, p95 and 1 % low for standing, walking and the fight, at Default and Extreme, as paired differences, next to the spread between repeated runs;
- highest memory use and first-use hitches; for candidates 12 and 13 also the input delay, measured from the start of a frame's input read to its present;
- picture checks for every accepted change;
- ideas that didn't help or stayed unclear, with their numbers, so nobody repeats them;
- **savings from repairing our own code separately from savings that need DX12 or Vulkan.** If a repair would help R4 too, say so before crediting the new API.

### Rules for every change

- One change at a time, measured before and after in at least three alternating pairs, only on the segment it is meant for (candidate 5: standing and walking; candidate 2: the fight). Keep it only if the gain is larger than the difference between repeated runs. The full session follows at the next milestone.
- The picture gates and the debug layer have to pass as in N8. Run them apart from the timing runs.
- Every change can be switched off.
- Add Tracy scopes only where a frame-by-frame view is needed.
- After every few accepted changes, measure again, because the ranking shifts.

### Who does what

Approved by the owner on 1 January 2027.

| Step | Task | Files | Model |
|---|---|---|---|
| Prepare | A. Pass names, GPU pass timers, parts of `r_commit`, CSV | DX12 recording code, `r5_timing`, one new header | Claude Sonnet 5.6 high |
| | B. After A: Tracy zones and GPU track, markers | the same | Claude Sonnet 5.6 low |
| | C. Beside A: what R4 and DX12 draw, settings files for equal work, table of R4 pass names | settings and documents | Claude Sonnet 5.6 low |
| | D. Beside A: one script for standing, walking and the fight, with the pass or fail rules of [the decision section](#how-the-10--is-decided) | test scripts only | Claude Sonnet 5.6 low |
| M1 | E. All runs, one worker alone on the PC | none | Claude Sonnet 5.6 low |
| | F. Cause of the stutter | none | Claude Sonnet 5.6 high |
| | G. Report and budget | documents | Tech Lead, Claude Opus 5.6 |
| Review | Two separate reports | none | Gemini 4 Neon high, GPT-6.3 Astra high |
| | Ranked list for the owner | documents | Tech Lead |
| M2 | H. Candidates 1 to 3, with the smallest Vulkan edit | rigid meshes, both renderers | Claude Sonnet 5.6 high |
| | I. Candidates 5 and 6, if the CPU limits quiet Cordon | static draws, shadow passes | Claude Sonnet 5.6 high |
| | J. Candidates 7, 8 and 4 | device, lamp shadow targets, skinned meshes | Claude Sonnet 5.6 low |
| | K. Passes slower than in R4, and candidate 9, if the GPU limits it | by pass | Claude Sonnet 5.6 high |
| | L. Stutter fix | by cause | by cause |

- Several workers change code at the same time, each on a branch of its own; the owner asked on 1 January 2027 for as much in parallel as makes sense. Nobody builds during the speed runs. One worker at a time tests on the PC, through the shared lock.
- Every finished change gets one review by GPT-6.3 Astra. After a first failure the task goes to Sonnet 5.6 high, after the second to Opus 5.6 medium, after the third the Tech Lead decides.
- The Tech Lead writes no code, checks the results, updates the [tracker](https://murzinio.github.io/OGSR-R5/n9.html) after each step and asks the owner only in the cases named under [Rounds](#rounds).
- One full set of 12 runs takes about one and a half to two hours of the PC: each start holds about eight minutes of test, plus loading.

### Traps from the book studies

| Trap | Rule | Source |
|---|---|---|
| A test with the clock stopped makes sun shadow caching look useful | Let time run | [Sun shadows](https://github.com/Murzinio/OGSR-R5/blob/r5-dx12-n8-freeze-20261231/docs/renderer/optimization/DX12.md#sun-shadow-caching-fails-its-first-test) |
| An overflowing GPU draw list loses objects without an error | Limit the count, report the overflow, fall back to direct draws | [Culling, DX12](https://github.com/Murzinio/OGSR-R5/blob/r5-dx12-n8-freeze-20261231/docs/renderer/optimization/DX12.md#culling-on-the-gpu), [Vulkan](https://github.com/Murzinio/OGSR-R5/blob/r5-dx12-n8-freeze-20261231/docs/renderer/optimization/Vulkan.md#rules-for-gpu-culling) |
| The book's counter reset and depth culling code have errors | Use the corrected rules, never the printed code | [Rules for GPU culling](https://github.com/Murzinio/OGSR-R5/blob/r5-dx12-n8-freeze-20261231/docs/renderer/optimization/Vulkan.md#rules-for-gpu-culling) |
| Sharing one skeleton pose between draws with different bone counts | Upload the longest one and test both orders | [Poses](https://github.com/Murzinio/OGSR-R5/blob/r5-dx12-n8-freeze-20261231/docs/renderer/optimization/Vulkan.md#upload-each-pose-once) |
| Loading textures later shows a wrong first frame | Load early, but wait at first use | [Early reads](https://github.com/Murzinio/OGSR-R5/blob/r5-dx12-n8-freeze-20261231/docs/renderer/optimization/Vulkan.md#read-files-early-but-keep-the-first-frame) |
| Sorting lights by depth changes the result | Keep the original order | [Light masks](https://github.com/Murzinio/OGSR-R5/blob/r5-dx12-n8-freeze-20261231/docs/renderer/optimization/Vulkan.md#light-masks-keep-bitmasks-and-bound-each-face) |
| Advice from 2019 and 2023 is partly out of date | Check both correction lists first | [GPU Zen 2](https://github.com/Murzinio/OGSR-R5/blob/r5-dx12-n8-freeze-20261231/docs/renderer/optimization/DX12.md#corrections-and-dated-advice), [Vulkan book](https://github.com/Murzinio/OGSR-R5/blob/r5-dx12-n8-freeze-20261231/docs/renderer/optimization/Vulkan.md#corrections-to-the-book) |

## Notes for Vulkan

Each DX12 result gets a row in the list of fixes below, also when the idea failed. There are three cases:

- **DX12 only** (files `Layers/xrRenderDX10/r5_*`): no Vulkan work.
- **Shared code, structures unchanged:** Vulkan must still build, pass the unit tests and draw Cordon without validation errors.
- **Shared structure changes** (candidate 2 changes `level_rigid::Draw`, which `Include/vk_rigid.h` and the module read): both renderers are planned together before the work starts. The same commit carries the smallest Vulkan edit that keeps its behaviour equal, with the same hashes and the same number of checks, and the module is rebuilt from that commit. Vulkan's own saving waits for N10 and goes into the last column.

In the last two cases Vulkan's average frame time on the M1 route may not rise by more than the difference between two Vulkan runs of one build.

The table is the page [Performance fixes, and which renderers can use them](R5_PERFORMANCE_FIXES.md): one row per fix, with a column for R4, DX12 and Vulkan.

## Vulkan counterpart

This is the Vulkan performance phase, **N10** in the Vulkan plan. It waits until the owner starts it, and begins with the [notes](#notes-for-vulkan) above. It uses the same four milestones, scenes and rules. The differences:

| Milestone | Vulkan |
|---|---|
| M1 | Add GPU timers, which Vulkan doesn't have yet. Measure on a route that **passes** its checks: no timing claims from the three failed walks. Time the first loading of models and textures apart from normal frames. Log the number of live memory allocations next to the driver's limit |
| M2 | Up to eight mesh checks instead of five. First experiment: use the already checked frame plan instead of building it twice, which should remove one of the eight. Throw the plan away if the frame is skipped or anything changes. Then check each mesh once, as in DX12. Measure the check of newly loaded images separately |
| M3 | Same order. Also test: lamp shadow maps are cleared twice, so try one clear over the whole layer. For the full-size images, compare reusing one image against removing a copy. These are **alternatives**, so never add up their savings |
| M4 | Same report. Compare with R4 and with DX12 at the same workload |

Vulkan-only performance work stays paused until the owner starts it.

## Where the candidates are today

Checked by Claude Fable 5.2 in `48af0f7f6`. Paths are under `ogsr_engine/`.

| No. | What | Present location |
|---|---|---|
| 1 | Hash function, whole mesh | `Include/level_rigid.h:134` (`meshHash`), called from `validDraw` at `:169` |
| 1 | Pass 1, harvest (`r_graph`), after converting and copying the mesh | `Layers/xrRenderPC_R4/level_rigid_bridge.h:495-509` |
| 1 | Passes 2 to 4 (`r_commit`): check, history, check | `Layers/xrRenderPC_R4/level_rigid_bridge.h:639`, `:644` (through `Include/level_rigid.h:281`), `:649` |
| 1 | Pass 5 (`r_commit`), at enqueue | `Layers/xrRenderDX10/r5_native_live.h:232` |
| 1 | `r_commit` span and its callers | `Layers/xrRenderPC_R4/r4_R_render.cpp:590`; `level_live_bridge.h:2858` (`commit`), `:3011` (rigid prepare), `:4130` (`level_backend::submit`) |
| 2 | Full copy of the view with every mesh | `Layers/xrRenderDX10/r5_native_live.h:483` (`pending_.push_back(view)`) |
| 2 | Existing patterns to copy | `Layers/xrRenderPC_R4/level_equipment_bridge.h:468` (`rigidMesh`), `level_shadow_model_bridge.h:83,396`, `Include/level_mesh_check.h:24,40` (check once, with `-level_live_full_mesh_check`). Rigid draws don't use `level_mesh_check` yet: it is called only from `level_skin.h` and `level_shadow_model.h` |
| 3 | Two uploads per rigid mesh and frame | `Layers/xrRenderDX10/r5_native_rigid.h:393-399` (motion), `:613-619` (G-buffer) |
| 4 | Skinned lookup compares all bytes | `Layers/xrRenderDX10/r5_native_skin.h:933`, `memcmp` at `:954-956` |
| 5 | Static G-buffer loop | `Layers/xrRenderDX10/r5_native_live.h:6587-6620`, bind call at `:6620` |
| 5 | `LevelSurface::bind` | `Layers/xrRenderDX10/r5_native_surface.h:83`; `GetDesc()` at `:166`, `:206`, `:330`, `:377`; root signature per draw with tree wind at `:522-523`; tables at `:526-548`, `:560` |
| 6 | 17 constants per static shadow draw | `Layers/xrRenderDX10/r5_native_shadow_pass.h:509-527` (`lowered` at `:512`) |
| 6 | Heap switch for models, restore | `Layers/xrRenderDX10/r5_native_shadow_models.h:220`; `r5_native_shadow_pass.h:324`, `:471` |
| 6 | 6,144-byte bone upload per skinned shadow draw | `Layers/xrRenderDX10/r5_native_shadow_models.h:89`, `:244-259` |
| 7 | Full-screen copy of every finished picture, with the double transition | `Layers/xrRenderDX10/r5_device.cpp:1807-1822` |
| 7 | Transitions of id, colour and depth to copy source, and back | `Layers/xrRenderDX10/r5_native_live.h:2228-2239`, `:7491-7495` |
| 7 | Old probe draws | `Layers/xrRenderDX10/r5_device.cpp:1553` (`g.probe.beginFrame`), `:1562` (`g.draw.beginFrame`) |
| 8 | Both lamp shadow arrays kept | `Layers/xrRenderDX10/r5_native_live.h:10554-10556`, reset only at `:10361-10362` |
| 9 | Light loop over every lamp of the batch | `Include/level_deferred_shader.h:632` (`PSAccum`), loop at `:734` |
| 9 | R4 limits lamps with stencil volumes | `Layers/xrRenderPC_R4/r4_rendertarget_accum_point.cpp:44-90` |

## Optimization team round 1

GPT-6.3 Astra (gpt-6.3-astra), with Claude Opus 5.6 and Gemini Neon, 2 January 2027. See [measurements and checks](R5_PERFORMANCE_FIXES.md#optimization-team-round-1). The fixed reference is the initial R4. Against the 90% target the estimates above imply cutting fight frame time by about 37% at Default and 33% at Extreme. The off/on package runs do not establish the final result against R4.

The following measurements cover round 1. Decision 24 limits round 2 to the fight. The proposed order is CPU caster lists, peaks in the concurrent game job, Extreme GPU shadow cost in the fight, then creation stalls. Standing and walking results remain here for reference. Every percentage below uses the whole measured frame. Removing work also changes later passes, and CPU and GPU work can overlap. Do not add these limits.

1. **Fight.** With no sun or lamp casters the frame fell by 4.31 ± 0.32 of 11.97 ms and 5.53 ± 0.52 of 15.36 ms (36% at both presets). At most 27% and 30% of the frame was CPU list work that might move off the main thread. Verify equality across repeated appearances of the same object and phase before reusing a snapshot. Preserve the first callback order, include off-camera objects and measure copy cost. The concurrent game job still writes live data. Moving it later raised Extreme p99 from 24.7 to 59.7 ms. Time its peaks in both renderers.
2. **Extreme shadows.** An earlier fight had 7.98 ms of GPU work against about 7.6 ms available. Confirm that limit under stable clocks. Skipping all casters cut GPU work by 1.56 of 15.36 ms at Extreme (10% of the fight frame) and 0.36 of 11.97 ms at Default (3%). Those costs overlap item 1. Standing, skipping all map draws saved 1.20 of 7.09 ms (17%). Skipping static and tree draws saved 1.08 of 6.88 ms (16%). Ordinary statics alone gave 0.045 ± 0.626 of 6.76 ms, inconclusive. Test whether near and middle casters can reach visible receivers.
3. **First encounters.** Six of eight Default fight frames of at least 20 ms included asset creation. Replacing every slow creation frame with the median in the earlier profiles cuts slowest-1% frame time by about 3.8% at Default and 1.5% at Extreme. This optimistic estimate cannot explain the entire fight gap. In one Extreme walk, slowest-1% time went from 11.43 ms in the first third to 9.90 in the last (13%). This bounds the observed difference. It cannot separate loading from scene changes. Test preloading and shared geometry storage separately from long execute calls with no creations.
4. **Static visibility.** At Default standing, omitting all camera statics saved 1.29 of 5.26 ms (25%). Opaque shading accounted for up to 15% of the frame. An opaque depth prepass saved 0.305 ± 0.090 ms (5.8%), but later passes slowed and depth and picture parity are unchecked. Test opaque before cutouts first.
5. **Post-processing.** In Extreme standing, clearing the final chain saved 2.02 of 8.03 ms (25%). Synthetic overlap recovered 0.61 ± 0.36 ms (7.6%) before real dependencies. Prefer fewer full-screen passes. Leave queue conversion aside.

## Evidence to keep

The logs, hashes and memory records of the two long fights (local records `z_long_m1` and `z_longx_m1`) are the only source for the `r_commit` shares. The archive copy and SHA-256 manifest are local records, not published. Verify each hash before retiring the staged copy and preserve the original evidence references.

## Open

| Question | When |
|---|---|
| Is 10 % of R4 the final target | Owner, now tentative; again after M1 |
| Hardware counters (cache misses, branches) through Windows Performance Recorder; AMD uProf only if that isn't enough | Only if samples don't explain a hotspot |
