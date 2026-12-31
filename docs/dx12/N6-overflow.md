# R5 DX12 N6 overflow: limits, failures, controls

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

## Added on second pass
- Unsampled rows held only hashes, so samples could not attribute all 1,643 differing rows.
- The isolated skin depth test does not measure general game visibility or final character shading.
- The UI CPU probe records only the first glyph rectangle or primitive endpoints per batch; the rest needs a pixel check.
- Scene lighting remains open alongside PiP lens integration (long UI walk).
- Keep dump paths short (engine command-line limit).
- The release executable lacks the console command for switch distance; the 30 m test uses a temporary `system.ltx` override.
