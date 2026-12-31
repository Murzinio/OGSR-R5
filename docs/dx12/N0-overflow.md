# R5 DX12 N0: overflow of sections 4 and 5

[Evidence](../EVIDENCE.md)

Author: Claude Sonnet 5.6 (claude-sonnet-5-6), checked by Claude Opus 5.6. 24 December 2026.
Publication adaptation — GPT-6.2 Sol (Codex) · AI-Model: gpt-6.2-sol
Source: [N0_CORDON.md](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/native/N0_CORDON.md) and [DX12_NATIVE_CHECKPOINT.md](https://github.com/Murzinio/OGSR-R5/blob/d1c6ee9f0a0a7d06797d5258eb9e679705209751/docs/DX12_NATIVE_CHECKPOINT.md) at `d1c6ee9f0`.

Companion page: [N0.md](N0.md).

- `6018b0b42` pair: ordered digests differed in both views; camera, weather and draw lists differed despite equal jitter phase; `post_pp` hook sampled the input texture. Excluded from tolerances.
- `pilot2` run: sector evidence rejected, actor reported the invalid sector sentinel throughout.
- Clean `d023920df` build: replay clock 10 ms but simulation on wall time; wind and sun shafts vary by launch.
- K/L revision added an unintended 15-frame delay to the ordinary grass branch; use `cb1cea748` or later.
- O/P: shadow totals 5,581 / 5,579 after deterministic skeleton bounds; 744 and 156 index draws still unmatched.
- S/T: rejected for world matrix differences (7 opaque, 15 shadow) and 6 LOD values; trace cannot tell colocated copies of one model apart.
- Particle-off diagnostic profile still gave 18 / 19 sorted draws at frame 80; primary profile keeps particles on.
- S/T at 1,775: 459,272 G-buffer position pixels differed by one code in packed hemisphere lighting.
- AA/AB, AC/AD: matching recording order, but 14 transform differences (AA/AB) and 21 changed main depth pixels (AC/AD). Not used for tolerances.
- History controls: history can disagree between launches though continuous within each; captured old slot cannot show an independent scope history.
- Waiting for physics and network updates before render (`b914ceeb8`) did not remove prop and lighting variation; removed at `30ace961a`.
- Indoor lighting variation: shared random draw chose the starting foot; fixed in reference mode only at `019d396d1` (seed, actor ID, frame).
- AU/AV: one object's six records still differed by 0.141 mm at 251.
- Tree order: AZ/BA/BB vs AW/AX/AY swapped shader 505 (91 batches) and 510 (19); cause taken from source inspection (equal area ties, resource-address order), area values not logged. Fixed by traversal-creation order tie-break at `b8377d682`.
- BA/BB: object matrices differed up to 10.2453 mm (object 8455, attached visual); none of AW-BB qualified as final reference.
- `-immersion_sim` run checks only the independent clock mode.
- First-gate holdouts BK/BL (also 144 main depth pixels at 800) and BM/BN (owners 8430, 8455 attachments) failed.

## Further limits (section 4)
- Five debug-layer runs gave 11 distinct D3D11 messages (linkage, signature mismatch, unbound targets), no IDs or severities; inspect each permutation before native use.
- Shutdown report lists 44-46 live objects before last release; cause and later lifetime unknown.
- RTSS and NVIDIA capture DLLs stayed resident with overlays disabled.
- 2,196 other level records (instancing, dynamic casters, accumulation) have no level shader index; N2/N4 must resolve material dependencies and permutations.

## Further failures (section 5)
- M/N: two extra draws (744, 156 indices), the crow; fixed by per-object crow flight and animation seeds.

## Additional reference controls
- Module presence alone cannot prove device creation (33).
- Shadow totals count submissions, including accumulation and unsupported draws, not unique objects; neither view had native credit (55).
- The D/E and F/G diagnostic comparisons skipped the slow FNV recheck (68).
- A transient upload offset can change between runs (70).
- Sorted items without object or model metadata keep explicit unknowns (126).
- The 510 dynamic shadow submissions are labelled `missing` because they lack a static leaf (235).

## Rejected R4 controls and capture boundaries

The level-container census covered normal and alternate geometry streams. It did not describe dynamic, particle, detail or UI vertex streams. A shader-table index identified source data without establishing which material permutation bound at submission. [N0 CORDON](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/native/N0_CORDON.md#L16-L28)

The rejected `6018b0b42` pair counted shadow submissions, including accumulation and unsupported draws, rather than distinct objects. Fallbacks were outside the diagnostic snapshot subset. Neither view earned native coverage. Within each run, main TAA reproduced the saved history and carried frame 250 to 251 byte for byte, even though the two launches disagreed on camera, weather and order. The pair was excluded from tolerance calibration and cross-renderer comparison. [N0 CORDON](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/native/N0_CORDON.md#L38-L58) · [route manifest](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/evidence/2026-12-13-n0-route.json)

One fixed-clock pair had only 0.0058 mm of camera separation and crossed the portal on the same play frame, yet failed the dynamic and shadow checks. Both ordered pairs matched main and PiP static graph digests at frame 250 while all 78 image targets differed within each pair. The diagnostic comparison also skipped the slow FNV recheck. Neither pair belongs in tolerance calibration. Disk matches establish known geometry ranges. Instancing, dynamics and accumulation still need independent attribution, with unknown fallbacks kept in order. [N0 CORDON](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/native/N0_CORDON.md#L59-L71)

The pass trace counts backend render calls at the innermost scope. It excludes clears, copies, dispatches, direct API calls outside the backend and presentation. Deferred CPU recording order may change with scheduling, so cascade execution requires its own ledger. A named scope does not establish that the effect contributed pixels. During the failed F/G phase, main light visibility at frame 80 submitted 2 vs 42 calls. [N0 CORDON](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/native/N0_CORDON.md#L72-L77)

The ordinary-path smoke proved startup, completion and switch isolation with no diagnostic markers. It set no performance bound. The portable inventory rejected D/E on the main far cascade and F/G on several lists, and expected two deliberately unbound PiP velocity slots. [N0 CORDON](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/native/N0_CORDON.md#L78-L83)

The K/L level checker passed even though the main far cascade’s missing-leaf stream changed order at index 105. M/N diverged at the same index with two extra 744- and 156-index draws. The exact routes still matched, and only five of 78 raw targets matched between M and N despite smaller depth divergence than F/G. None of those pairs set tolerances. [N0 CORDON](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/native/N0_CORDON.md#L98-L105) · [shadow controls](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/evidence/2026-12-13-n0-shadow-controls.json)

The draw-time layout audit counted 222 immediate-context screen draws outside both views. The 28-byte screen layout did not identify particular widgets. Equal strides can represent different layouts, and equivalent normalized `c4u8` inputs can come from different source declarations. Concurrent first-seen layout ordinals could differ, requiring content comparison. [N0 CORDON](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/native/N0_CORDON.md#L114-L121) · [five-frame inventory](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/evidence/2026-12-13-n0-layouts.json)

## R4 workload and reproduction

The reference particle seed could be shared by colocated equal effects and was suitable for correctness checking only. Matched recording order still left 14 transform differences in AA/AB and 21 changed main-depth pixels at each of plays 250 and 251 in AC/AD. AA/AB also had a one-code hemisphere-field difference in 459,272 G-buffer pixels, with 476,700 pixels different after UI composition. Neither pair qualified for tolerance calibration. [N0 CORDON](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/native/N0_CORDON.md#L122-L129) · [four order controls](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/evidence/2026-12-13-n0-order-controls.json)

Three cross-pairs failed tree order even though pass counts and per-context order matched. Two shader groups exchanged positions. Sorting the emitted rows would have concealed the failure, and image tolerance did not override it. BA/BB additionally changed transforms at fixed identity and order, with attachment displacement of 10.2453 mm on owner 8455 and an unchanged root. The independent-clock launch validated only that clock mode. [N0 CORDON](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/native/N0_CORDON.md#L144-L157) · [six sound-enabled runs](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/evidence/2026-12-13-n0-tree-order.json)

The accepted numerical comparison skipped the slower Python checksum loop only after a separate compiled reader verified every unpadded length and FNV-1a checksum. TAA continuity and old-matrix checks were within-launch controls. Raw capture reports are local records, not published. [N0 CORDON](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/native/N0_CORDON.md#L181-L211) · [pinned inputs](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/evidence/2026-12-13-n0-inputs.json) · [fixed-clock arguments](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/evidence/2026-12-13-n0-reference-clock.json)
