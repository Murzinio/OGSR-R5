# R5 Vulkan N6: overflow of limits, failures and controls

Author: Claude Sonnet 5.6 (claude-sonnet-5-6), checked by Claude Opus 5.6. 24 December 2026.
Publication adaptation — GPT-6.2 Sol (Codex) · AI-Model: gpt-6.2-sol
Source: [N6.md](https://github.com/Murzinio/OGSR-R5/blob/0d2cff9f89b1e5c98ceb712d85cc23c11b48df30/docs/renderer/vulkan/N6.md), [N6-1-rigid-engine.md](https://github.com/Murzinio/OGSR-R5/blob/0d2cff9f89b1e5c98ceb712d85cc23c11b48df30/docs/renderer/vulkan/N6-1-rigid-engine.md), [N6-2-skin-engine.md](https://github.com/Murzinio/OGSR-R5/blob/0d2cff9f89b1e5c98ceb712d85cc23c11b48df30/docs/renderer/vulkan/N6-2-skin-engine.md), [N6-3-hands-engine.md](https://github.com/Murzinio/OGSR-R5/blob/0d2cff9f89b1e5c98ceb712d85cc23c11b48df30/docs/renderer/vulkan/N6-3-hands-engine.md) @ `8531b90ea`. Engine-note items were written before integration ("not built/run"); the integration runs are in [N6.md](N6.md).

## Limits
- Rigid rows: main view only; no PiP, HUD. Attachments repeating one model on one owner fail the view closed.
- R4 rigid observer needs a Release (`NDEBUG`) build; Debug fails closed `observer_missing`.
- `RM_SKINNING_SOFT`, over 128 bones, replica mismatch, non-finite value or full geometry cache (4096; Cordon headroom unverified) fails the view closed.
- Skin equality assumes bones final before `r_dsgraph_insert_dynamic`; full R4 control expected to differ.
- Vulkan hands: `Render_MAIN` runs held-item HUD code, so other `::Render->` calls hit the unsupported path; a leaf that shader selection sends elsewhere than `mapHUD` cannot be detected (R4 fails closed on `mapHUDSorted`).
- Matched control skips PiP, HUD walk and ROS updates (beyond DX12 `c90b0abdc`); its G-buffer is never lit; only diagnostic output is meaningful. Old checkers did not know the switch or `LEVELOPAQUE` line.
- Attachment check: 178 matrices on 89 draws matched; 206 unpaired parts and unrelated models unclaimed; compiler schedule not uniquely identified.
- Rigid: samples show no consecutive visible motion vectors; only 5 visible moving draws.
- Actor test uses `switch_distance` 30 (stock 150); no network ID reuse, continuous visibility or final materials; NPC 34022 has a very small visible area.
- Projection reconstruction (≤0.000001071) takes scale from the arm matrix: chosen FOV not verified.
- Arm omission control ran on R4 only. Hand fixture omits plays 1900 and 1972.
- CPU timers (second skin validation about 7% of log span) overlap; no performance or caching research closure.
- Composition: stock tinted text does not prove coverage/inverse shader behaviour (only the offscreen probe does). Offscreen test: no window, level or R4.
- Label: revisit display encoding for sRGB/HDR; change N6 fallback identifier before later direct launches.
- `PHSimpleCharacter.cpp` constant overflow and `r5_yard.h` C4305 warnings pre-existing.
- `flat.cpp` has four unused line-mode flag copies; mesh data prepared twice (pre-acquire and recording).
- DeepSeek constructor fix (`PHDisabling.cpp`) changes gameplay on both backends.

## Failed runs and controls (keep failing)
- First rigid pairs: Vulkan twice 417/414 records and 1 file differ; full R4 vs Vulkan 1,807 rigid, 1,394 key, 8 files; restricted 1,383/1,382, 7 files. Joined pair: 1,211/1,139. A 2,229-play pilot timed out.
- Gameplay frustum: Vulkan `ViewBase` empty accepted every sphere (151 vs 110 updates per object) → fixed `36c51c06a`.
- Crouch idle: thread-shared generator chose `cr_idle_0` vs `cr_idle_1` at device frame 87; which consumer moved the stream is unknown.
- `skin-a` rejected old DLL (expected 9/168, got 8/160), trailing CR files → LF.
- Attachment sum, left-associated, missed 6 of 40 matrices. Variant C (projection FMA) untested on GPU.
- Actor fog fix establishes a match for the tested device/compiler only.
- Hand checker: omit-press control rejected; `LEVELSKINPROF` timing rows collide with the strict skin scanner (excluded only in a diagnostic check).
- Hands ABI mismatches (168/176/192) exit 3.
- DirectInput failed with no pointing device; desktop settings changed → restore and check mouse inside lease.
- Device test: wrong alpha and reordered sprites must fail.
- Preview recording: fresh save had a second swapchain (resize), strict verifier rejected it; no lifecycle credit. Capture failed at 2560×1421 and 2542×1399; a change to 1417 high tripped the UI extent check.
- Save thumbnail controls: flipped source 12.13 dB, other frame 15.91 dB vs 32.02 dB.

## Source disagreement, settled in review
- 1,807 rigid mismatches: over 2,551 plays, as [N6.md](https://github.com/Murzinio/OGSR-R5/blob/0d2cff9f89b1e5c98ceb712d85cc23c11b48df30/docs/renderer/vulkan/N6.md) says. [n6-rigid-pilots.json](https://github.com/Murzinio/OGSR-R5/blob/0d2cff9f89b1e5c98ceb712d85cc23c11b48df30/docs/renderer/vulkan/n6-rigid-pilots.json) records `compared` 2,551, `different` 1,807. [N6-1-rigid-engine.md](https://github.com/Murzinio/OGSR-R5/blob/0d2cff9f89b1e5c98ceb712d85cc23c11b48df30/docs/renderer/vulkan/N6-1-rigid-engine.md) wrongly gives 2,229 plays, which is the separate timed-out pilot.

## Added on the second pass
- First ABI 8 CPU run had 2 failures: `tools/immersion_test` scenarios and `pip_scopes.ltx` missing from the CPU test root.
- Worker's partial export lacked inputs for 3 fixture tests.
- The earlier actor check could pass with an occluded moving draw plus a visible stationary one → require motion, bones and pixels on the same draw (`5b26edd0b`).
- Review's offline Vulkan discovery ran 468 tests with 9 skips (no private inputs).
