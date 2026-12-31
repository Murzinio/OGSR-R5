# R5 DX12 N0: overflow of sections 4 and 5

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

## Added from the keyword pass over [N0_CORDON.md](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/native/N0_CORDON.md) (line numbers)
- Module presence alone cannot prove device creation (33).
- Shadow totals count submissions, including accumulation and unsupported draws, not unique objects; neither view had native credit (55).
- The D/E and F/G diagnostic comparisons skipped the slow FNV recheck (68).
- A transient upload offset can change between runs (70).
- Sorted items without object or model metadata keep explicit unknowns (126).
- The 510 dynamic shadow submissions are labelled `missing` because they lack a static leaf (235).
