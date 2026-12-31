# R5 DX12 N6 overflow: limits, failures, controls

[Evidence](../EVIDENCE.md)

Author: Claude Sonnet 5.6 (claude-sonnet-5-6), checked by Claude Opus 5.6. 24 December 2026.
Publication adaptation — GPT-6.2 Sol (Codex) · AI-Model: gpt-6.2-sol
Source notes: GPT-6.3 Astra (Codex). Summary: [N6.md](N6.md).

## Further limits and open differences
- Reduced opaque control only; full R4 lighting, shadows, late passes, materials and visibility not compared.
- M1 covers real single-bone parts, immediate normal-phase priority-zero pass-zero; other skeletons and visual types only counted.
- Rigid tint shows world displacement; it is not temporal motion vectors. One camera; camera transforms and jitter conventions still needed by temporal consumers.
- Model identity and registration source are shared by producer and observer.
- Skin: more than 128 bones rejected; hardware route used 1 and 2 influences only (3 and 4 synthetic). Same-ID reuse not exercised on the route.
- Skin mesh cache: 512 entries, 128 MiB, plus CPU copy. Arena peak 4,959,488 of 8,388,608 (M2), 5,009,664 (M3). No performance or memory conclusion.
- Loading-only differences, cause unproven: frame 238 multi-bone count 76 vs 73 (M1); frame 98 static/tree digests (M1); frame 89 draw/tree digests in a native repeat (M2, `dr12`; corrected pair matched); R4 frames 88, 224, 225 (M3); UI skin rows 284–285 and 148–149 at 1440p (keep open).
- Instrumented (private trace) build differed on 43 world skin rows (devices 1676–1718): camera measurement only, fails repeatability.
- Arm shading and torch illumination not shown; torch timing is not display latency or physical input latency.
- UI: D3D11On12 and original UI calls still run; only sampled frames get the reference; the two paused samples share one movie frame (changing movie versions only synthetic).
- UI CPU pixel check allows 4 codes; max 3 (1440p), 2 (720p). Both backends share shader math; checked-in validator cannot detect all shared RGB errors or reordering of overlapping artwork.
- Lifecycle validator pins 2560×1440; check 720p manually.
- Before N8/HDR: move CPU blend check into permanent regression suite; use empty written range on UI readback unmaps; audit command list closure on UI draw failure; keep image cache on render thread or synchronize before asynchronous movie updates. Closure not recorded in sources searched.
- Readback Unmap with `nullptr` in `r5_native_level_draw.h` (~line 947) noted as a follow-up in [NATIVE_ARCHITECTURE.md](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/native/NATIVE_ARCHITECTURE.md).
- Review did not run GPU, build or C++ tests.
- Project paper white: identify the caller; `ui_is_rendering` alone does not mark UI (effects/ReShade may run).
- Full-process debug and performance qualification not claimed.

## Failed attempts and lessons
- Type filter/model path cannot identify rigid parts: use the `RM_SINGLE` decision in `CSkeletonX::_Render`.
- `prepare` cleared totals before logging (rows showed 0 with 11 PiP/52 main parts): preserve totals (`da134173d`).
- Dynamic map grouped by resource addresses, so order differed across processes (1,967 views differed): first-insertion order during reference replay (`fcfc98425`); do not sort saved receipts.
- Matching pixels hid both errors; compare ordered key digests.
- Repeatability failed before fix: 6 launches, 9 pairings, 4 failed (1,643 rows from frame 185; radio prop of object 7782). Cause: uninitialized `m_disabled` in `PHDisabling` (`06b78850d`). Only engine repeats can show this fixed it; two passing repeats cannot cover all initial states.
- Empty `.rigid` files written with capture off broke the N5 gate (`a1cd00ea9`).
- Rebuilt pair after that revision still failed six main receipts (same variants); full control still differed on eight.
- M1 build lost rendering after play 973: a worker registered object 34022 and the render thread revoked it; owner table now locked (`6baa1e3d8`). Exit code and matching CSV did not show 1,525 blank frames.
- Actor checker wrongly keyed mesh words and omitted influence/bone counts; real receipts exposed it.
- M2 first pair failed (3 receipts, 845 pose mismatches; repeat also 89 skin + 69 rigid rows with identical samples): R4 object lighting update rebuilt collision and re-posed NPC 8596 (Y differed 1.49011612e-7). Disabling async bones did not help. Fixed by running the same CPU update in item order (`070a99a90`).
- Hands: first instrumentation took equal list sizes as no new entries; `CRender::End` resets maps each frame.
- Projection rebuild assuming HUD FOV 0.65 failed (error 0.66356, frame 2546): value is a multiplier at ≤1, degrees above 1.
- First action checker had a regex type error and missed timestamped rows.
- UI pilot build called a nonexistent accessor; first menu run quit in the activation tick (no menu rendered), excluded.
- UI build `n6-pa` stopped with `ui_font_role` yet exit 0 and skipped Windows session restore; launcher now checks. Logical name `font` is not enough: tinted `stub_default` differs from `hud_font` and `font2` (`n6-fp`).
- `n6-pb`: D3D11On12 rejected immutable texture with zero bind flags (`0x80070057`); initialize reference target from pre-UI bytes (`442e43264`); exit zero again.
- Hardware UI harness: warning 820 on clears from mismatched optimized clear value; one target per background fixed it.
- Strict combined debug test failed: two 1328 warnings after the first D3D11On12 reference (none before).
- Error records must be checked even on exit zero.

## Negative controls (failed as intended)
M1 swapped rows, unbound ID, stale previous, changed mesh identity, missing R4 evidence, cleared history; M2 reordered rows, bad ordinal, stale pose, fake continuity, missing observer row, 129 bones, corrupt joint, dropped history; hardware 8 image/receipt and 9 interaction changes (M3); UI swaps (shadow/foreground, first two draws), alpha 255 to 254 in both, reversed/premultiplied/power-2.2 blends.

## Additional validation constraints
- Unsampled rows held only hashes, so samples could not attribute all 1,643 differing rows.
- The isolated skin depth test does not measure general game visibility or final character shading.
- The UI CPU probe records only the first glyph rectangle or primitive endpoints per batch; the rest needs a pixel check.
- Scene lighting remains open alongside PiP lens integration (long UI walk).
- Keep dump paths short (engine command-line limit).
- The release executable lacks the console command for switch distance; the 30 m test uses a temporary `system.ltx` override.

## Rigid history and registration

An address or net ID can be reused. History requires matching lifetime and consecutive accepted device frames in that view. Gaps, skipped PiP and replacements invalidate it. Motion tint is neither final shading nor a velocity output. [N6 GAMEPLAY](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/native/N6_GAMEPLAY.md#L11-L17)

The R4 observer validates actual applied transform and range, but shares identity and registration with the producer. Consecutive samples need not be consecutive device frames. An active view with no parts has an empty receipt. [N6 GAMEPLAY](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/native/N6_GAMEPLAY.md#L18-L23)

The first game build returned zero selected counts despite 11 PiP and 52 main receipts because prepare cleared totals before logging. Exact images also hid 1,967 differing key rows and eight rigid receipts. R4 repeats differed independently. Reference first-insertion order replaced process-local pass-address order. Sample ordinals and shared mesh identities cannot establish cross-frame identity. The isolated probe rejected an invalid count and preserved receipts for clipped draws. [N6 GAMEPLAY](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/native/N6_GAMEPLAY.md#L24-L36) · [first game build and its repeats](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/evidence/2026-12-13-n6-pilot.json)

Full R4 performs additional light, shadow and other visits. The pilot could not isolate which visit changed poses. The reduced opaque route cannot substitute for full-R4 regression, and selection harness cases establish build and switch behaviour only. [N6 GAMEPLAY](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/native/N6_GAMEPLAY.md#L37-L50)

Nine pairings represented six launches. Only the middle consecutive pair initially passed. Four comparisons had 1,643 differing key rows, with radio prop rotations differing in sampled receipts and no sampled image difference. Unsampled hashes cannot identify every changed actor. Loading differed at frames 98 and 238. Corruption checks reject reordered rows, unbound high-bit IDs, false history, stale previous transforms and missing issue evidence even when both sides agree. Full R4 still failed 1,908 keys/eight receipts. Rollback initially emitted 18 empty files with capture off. The fix keeps empty files only for active views. Upload cursor peaks exclude retained allocations and external padding. [N6 GAMEPLAY](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/native/N6_GAMEPLAY.md#L51-L78) · [repeat matrix](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/evidence/2026-12-13-n6-repeat.json) · [rebuilt rollback pair](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/evidence/2026-12-13-n6-rollback.json)

A private trace localized the first divergence to a body remaining enabled at loading frame 30, then quaternion at 184 and draw key at 185. It did not capture every force or flag. The correction initialized the indeterminate wake/sleep latch before its first read. Old harness outcomes were build-specific and only engine repeats qualified the fix. Trace is a local record, not published. [N6 GAMEPLAY](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/native/N6_GAMEPLAY.md#L79-L96) · [private CPU trace](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/evidence/2026-12-13-n6-physics.json)

Two corrected opaque pairs repeated exact output, which does not establish all initial states. At loading frame 238 counts still differed for excluded multi-bone candidates (76 vs 73), with 52 rigid parts matching. The pose check used observed poses and an independent static baseline, not a reconstruction from assets. Full R4 still failed 1,908 keys and eight receipts at equal diagnostic images. No full-process debug, performance or final material verdict. [N6 GAMEPLAY](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/native/N6_GAMEPLAY.md#L97-L111) · [rigid evidence](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/evidence/2026-12-13-n6-rigid.json)

The 30 m NPC test was separate from the stock 150 m route. The old executable exited zero with matching CSV but stopped accepting views after 973, then emitted 1,525 blanks. Render-side bookkeeping needed synchronization for off-thread registration. The trace establishes lifetime only, not animation reaching output. Private save and trace are local records, not published. [N6 GAMEPLAY](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/native/N6_GAMEPLAY.md#L114-L123) · [configuration hashes and isolated runs](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/evidence/2026-12-13-n6-registration.json)

## Skinned poses and stock controls

Keep the slightly negative residual weight after two 0.5 weights quantize to 128/255. More than 128 bones rejects instead of truncating. The isolated overlap probe rejected a missing palette and verifies controlled depth and intermittent PiP history, not general visibility or final shading. [N6 GAMEPLAY](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/native/N6_GAMEPLAY.md#L124-L131)

The 30 m test proved spawn and removal in one level but did not exercise same-ID reuse. Hardware used one and two influences. Three and four were synthetic. One loading repeat diverged at frame 89 at equal counts. The first actor checker projected the wrong key fields. Corrected tests reject even shared stale palettes with repaired hashes. [N6 GAMEPLAY](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/native/N6_GAMEPLAY.md#L132-L146) · [four runs](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/evidence/2026-12-13-n6-actors.json)

The lighting update correction retained exact floats and stock distance. Negative controls rejected reordered or unbound outputs, stale poses, false continuity, omitted observer records, 129 bones, bad joints and dropped history. Reported run times include diagnostics and cannot establish throughput. Cache payload caps exclude CPU comparison copies and allocation overhead. Full R4 and the earlier skin-off rigid discrepancy remain open. [N6 GAMEPLAY](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/native/N6_GAMEPLAY.md#L155-L166) · [stock comparison](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/evidence/2026-12-13-n6-skin.json)

## First-person projection and action checks

Equal HUD-list sizes did not imply no entries because context reset cleared the map every frame. Identical hand assets need slot and loaded-pair identity. Camera animation precedes the torch switch by tens of simulation ticks, which establishes neither physical input latency nor shading. The short pilot released forward early and does not qualify later comparison. Private probe is a local record, not published. [N6 GAMEPLAY](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/native/N6_GAMEPLAY.md#L169-L180) · [pilot evidence](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/evidence/2026-12-14-n6-hands-pilot.json)

The arm overlay has main-only receipts. Active empty main uses a zero-byte receipt. PiP has none. Image motion does not prove a torch switch. Separate gameplay and state logs provide that check. Overlay-off and no-torch controls isolate separate effects. [N6 GAMEPLAY](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/native/N6_GAMEPLAY.md#L181-L196)

The isolated depth probe rejected PiP arm packets, bad near plane and stale generation before issue. An empty main frame invalidated history. Clean isolated debug did not clear whole-process translation warnings. [N6 GAMEPLAY](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/native/N6_GAMEPLAY.md#L197-L202)

Exact first-person images cover the reduced opaque pass. Motion tint does not show production arm shading or illumination from the torch. Full-R4 parity and flat UI remained open. At plays 759 and 760, four valid arm submissions produced no surviving pixels. [N6 GAMEPLAY](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/native/N6_GAMEPLAY.md#L203-L217)

A fixed .65 HUD FOV reconstruction failed at .66356 matrix error. The live rule interprets values at or below 1 as a multiplier and larger values as degrees. Instrumentation retained matched arm samples but changed 43 unsampled world-skin rows. That trace can qualify camera math only. [N6 GAMEPLAY](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/native/N6_GAMEPLAY.md#L218-L225)

The measured 500 ms torch delay is simulation time, not display latency. R4 repeats changed loading frame 88 or the pose/history pair at 224–225 despite exact sampled files. Cause remains unproven. Action comparisons reject premature switches and invalid/missing state. The original validator missed timestamped rows due to a regex type error. [N6 GAMEPLAY](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/native/N6_GAMEPLAY.md#L226-L240) · [results and digests](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/evidence/2026-12-14-n6-hands.json)

## HUD, paused menu and UI evidence

The first instrumentation failed to build because a shader accessor did not exist. The first menu run quit before any menu output because activation and quit shared one replay tick. The corrected probe observed six paused frames with no new world views. It measured CPU batch inputs and only sampled geometry per batch, not native overlays or full pixel output. A two-pixel shadow at both resolutions defeats uniform half-scale. Glyphs retained the same pixel dimensions at both resolutions despite viewport-dependent panel and placement. [N6 GAMEPLAY](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/native/N6_GAMEPLAY.md#L243-L259) · [pilot manifest](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/evidence/2026-12-14-n6-ui-pilot.json)

UI frames use device time, unlike world play indexes. Once the menu pauses the replay, waiting in the replay does not advance it. The private menu fixture is a local record, not published. [N6 GAMEPLAY](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/native/N6_GAMEPLAY.md#L260-L277)

An unsupported font role stopped at frame 29 yet returned zero and skipped desktop restoration. Actual issue used stub_default on all 68 batches. Logical font naming could not distinguish tinted atlas RGB from hud_font or inverse font2. The shader probe reproduced world samples but changed two loading skin rows. [N6 GAMEPLAY](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/native/N6_GAMEPLAY.md#L278-L283)

The translated reference failed creating an immutable texture with zero bind flags (0x80070057). Initializing the default target from pre-UI bytes corrected it. Matching optimized clear values removed isolated warning 820. The combined debug test still failed with two 1328 warnings after the first translated reference, despite exact output and clean standalone D3D12. [N6 GAMEPLAY](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/native/N6_GAMEPLAY.md#L284-L291)

Both failed UI probes returned zero, so the launch also requires error and restoration evidence. Device and play sample indexes differ. The full route showed a flat pass, but left PiP lens composition and scene lighting open. [N6 GAMEPLAY](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/native/N6_GAMEPLAY.md#L317-L331)

The independent UI controls separately rejected reversed order, a premultiplied interpretation of RGB and gamma applied to glyph coverage. Repaired receipt digests could not rescue bad draw order. Applying an identical alpha change to both output images still failed opacity even though the images agreed. [N6 GAMEPLAY](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/native/N6_GAMEPLAY.md#L336-L348)

The independent N6 review used archived hardware output and reran the Python checks. The builds, 443 C++ tests and device runs came from the coordinator. Hardware replay exercised one and two skinning influences, with synthetic coverage for three and four. The paused samples shared one movie frame. Changing movie versions were tested only with the standalone probe. The light switched state and its contribution to scene lighting remained N7 work. Actor and first-person shading were diagnostic, with PiP lens composition still open. [N6 GAMEPLAY](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/native/N6_GAMEPLAY.md#L349-L356)

N6 flagged a command-list closure audit before abandoning a frame after UI draw failure. UI readback unmaps needed an empty written range. Future asynchronous movie updates needed explicit image-cache thread ownership or synchronization. The 1,908 full-R4 ordered-key differences and eight rigid receipt differences remained separate from the UI and pose controls. [N6 GAMEPLAY](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/native/N6_GAMEPLAY.md#L357-L365) · [actor manifest](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/evidence/2026-12-13-n6-actors.json)

## Contributions

GPT-6.3 Astra (Codex) coordinated and verified the work. DeepSeek V4.1 Flash handled traversal, registration and pose diagnosis, the constructor and object lighting fixes, ordered HUD collection and UI/font observation. Muse Spark 1.3 wrote the D3D12 paths, R4 observers, lifetime controls and flat primitive instrumentation. MiMo V2.6 Pro wrote portable packets, histories, tests and the action validator. Mistral Large 4 wrote the D3D11 controls, offline checks, movie handling and tinted glyph correction. OpenRouter Recursive Flint v1.1 Free drafted the rigid CPU tests, which DeepSeek corrected and extended. [Original credits and evidence](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/native/N6_GAMEPLAY.md).
