# R5 Vulkan N6: overflow of limits, failures and controls

Author: Claude Sonnet 5.6 (claude-sonnet-5-6), checked by Claude Opus 5.6. 24 December 2026.
Publication adaptation — GPT-6.2 Sol (Codex) · AI-Model: gpt-6.2-sol
Source: [N6.md](https://github.com/Murzinio/OGSR-R5/blob/0d2cff9f89b1e5c98ceb712d85cc23c11b48df30/docs/renderer/vulkan/N6.md), [N6-1-rigid-engine.md](https://github.com/Murzinio/OGSR-R5/blob/0d2cff9f89b1e5c98ceb712d85cc23c11b48df30/docs/renderer/vulkan/N6-1-rigid-engine.md), [N6-2-skin-engine.md](https://github.com/Murzinio/OGSR-R5/blob/0d2cff9f89b1e5c98ceb712d85cc23c11b48df30/docs/renderer/vulkan/N6-2-skin-engine.md), [N6-3-hands-engine.md](https://github.com/Murzinio/OGSR-R5/blob/0d2cff9f89b1e5c98ceb712d85cc23c11b48df30/docs/renderer/vulkan/N6-3-hands-engine.md) @ `8531b90ea`. Engine-note items were written before integration ("not built/run"); the integration runs are in [N6.md](N6.md).

Publication integration — GPT-6.2 Sol (Codex) · AI-Model: gpt-6.2-sol

[Phase N6](N6.md) · [Evidence and freeze revisions](../EVIDENCE.md)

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

## What the dynamic diagnostics establish

Structural candidates are collected before material selection. The R4 issue observer proves each issued leaf belongs exactly once to the selected set with the actual indexed range, transform and, for skinning, palette. The independent issue hash stays in observed order. It does not prove every selected leaf was issued or that sorted/transparent leaves should draw opaque. Particles, PiP and other HUD routes are excluded. The matched R4 diagnostic skips work that ordinary R4 performs. Its G-buffer is never lit. Release is needed for the real issue observer and invalid mode combinations fail without fallback.

The 1,807 rigid differences belong to the 2,551-play full pair; 2,229 labels the separate timed-out pilot. A reference-only simulation join fixed a scheduling ambiguity but still left 1,211 and 1,139 mismatching records. The empty gameplay frustum admitted every sphere, changing leg updates, and corrected frustum population alone still did not eliminate pose differences. The shared thread generator chose different idle cycles during loading. The reference-only keyed choice fixed the tested route without identifying the earlier stream consumer. Ordinary animation remains outside that determinism claim.

Skinning assumes joints are final by insertion and refuses unsupported software skinning, palette, replicas, nonfinite values or a full 4,096-entry cache. Cordon headroom was unverified. Keep the nine play-251 depth-word mismatches and two one-code actor fog differences as failed controls despite matching receipts. The grouped FP32 attachment calculation matched the tested words, not a uniquely identified compiler schedule. Actors require simultaneous visible pixels, joint motion and multiple bones on the same lifetime. Same-frame, reversed, mismatched-generation and split-evidence controls reject. The evidence covers specific registrations and removals, without network-ID reuse or continuous visibility.

The hands route captures only registered hardware-skinned arms in main HUD traversal order. R4 rejects sorted arms; the Vulkan probe does not know which other queue a shader would select. Held-item calls outside the supported renderer interface can fail, and held item visuals are outside the comparison. History resets on owner, generation, mesh, palette or frame discontinuity.

Source credit — GPT-6.3 Astra (Codex); engine adapters by Claude Sonnet 5.5 (Anthropic); source contributions from DeepSeek V4.1 Flash 1017, Muse Spark 1.3, MiMo V2.6 Pro, Mistral Large 4, Gemini 4 Hydrogen Medium and Flint 1.1. [N6-1-rigid-engine.md, lines 20–40](https://github.com/Murzinio/OGSR-R5/blob/r5-vulkan-n7-freeze-20261231/docs/renderer/vulkan/N6-1-rigid-engine.md#L20-L40) [N6-1-rigid-engine.md, lines 47–90](https://github.com/Murzinio/OGSR-R5/blob/r5-vulkan-n7-freeze-20261231/docs/renderer/vulkan/N6-1-rigid-engine.md#L47-L90) [N6-2-skin-engine.md, lines 28–59](https://github.com/Murzinio/OGSR-R5/blob/r5-vulkan-n7-freeze-20261231/docs/renderer/vulkan/N6-2-skin-engine.md#L28-L59) [N6-2-skin-engine.md, lines 72–78](https://github.com/Murzinio/OGSR-R5/blob/r5-vulkan-n7-freeze-20261231/docs/renderer/vulkan/N6-2-skin-engine.md#L72-L78) [N6-3-hands-engine.md, lines 5–53](https://github.com/Murzinio/OGSR-R5/blob/r5-vulkan-n7-freeze-20261231/docs/renderer/vulkan/N6-3-hands-engine.md#L5-L53) [N6.md, lines 7–10](https://github.com/Murzinio/OGSR-R5/blob/r5-vulkan-n7-freeze-20261231/docs/renderer/vulkan/N6.md#L7-L10) [N6.md, lines 20–110](https://github.com/Murzinio/OGSR-R5/blob/r5-vulkan-n7-freeze-20261231/docs/renderer/vulkan/N6.md#L20-L110) [N6.md, lines 117–200](https://github.com/Murzinio/OGSR-R5/blob/r5-vulkan-n7-freeze-20261231/docs/renderer/vulkan/N6.md#L117-L200)

## SDR overlay, input and fresh-save control boundaries

The offscreen SDR pass verifies texture roles, scissors, command ordering and fenced slot/readback ownership. Wrong alpha and reversed draw order fail even with clean validation. Stock tinted text does not exercise all coverage/inverse shader behaviour. The live overlay output is downstream of scene readback and upstream of the test label. It samples no scene colour or exposure. Menu drawing clears opaque black and differs from gameplay load. The scripted overlay pairs covered 2560×1440 and 1280×720. They give no evidence for arbitrary resolutions, HDR or hardware without Bresenham lines. The first menu run crashed during teardown. Reticle coverage and ordered blend fixes are specific to the measured paths. Separate inventory samples matched while warm-up illustrations produced 58 rejected digests. Seeded selection and readback of illustration identity were required.

The hand gates require visible numeric palette motion for each arm; sign-bit zero or world transforms alone cannot satisfy them. The 21 one-code tint mismatch remained a failed comparison. Torch presses change state and arm history, without proving emitted light. The no-press and single-press probes show distinct samples and later camera/world divergence. The omission control ran only on R4, where the normal HUD observer still ran despite a missing diagnostic image. Incremental and full Release links from equivalent source diverged at play 133; use one full-link executable for paired comparisons. Private timing markers can collide with strict stream parsing and give no performance credit.

The first save wrote data successfully, but failed both the unarmed continuation replay and a reused world-capture directory. Retain the failed pilot with no restored-player evidence. The corrected test uses one named continuation, one clock and one shot at consuming permission. A queued-event check does not establish which script supplied those events. Fresh-slot checks test selected save, torch, placement, and thumbnail controls, with no overwrite, hardware-reset, arbitrary free play or atomic replacement claim. The recording run created a second swapchain and remained a failed lifecycle check even though the filmed save and other records were usable. An ordinary game cursor device and stable capture extent are prerequisites on that platform; the DirectInput missing-device and extent failures are retained.

Source credit — GPT-6.3 Astra (Codex); Gemini 4 Hydrogen Medium, MiMo V2.6 Pro, Claude Sonnet 5.5, Flint 1.1 and Recursive Flint v1.1 as credited in N6; review by Gemini 4 Neon Medium. [N6.md, lines 205–403](https://github.com/Murzinio/OGSR-R5/blob/r5-vulkan-n7-freeze-20261231/docs/renderer/vulkan/N6.md#L205-L403) [N6.md, lines 419–446](https://github.com/Murzinio/OGSR-R5/blob/r5-vulkan-n7-freeze-20261231/docs/renderer/vulkan/N6.md#L419-L446)
