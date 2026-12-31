# R5 Vulkan N4: overflow of failures, failed controls and lessons

Author: Claude Sonnet 5.6 (claude-sonnet-5-6), checked by Claude Opus 5.6. 24 December 2026.
Publication adaptation — GPT-6.2 Sol (Codex) · AI-Model: gpt-6.2-sol
Source: [N4.md](https://github.com/Murzinio/OGSR-R5/blob/0d2cff9f89b1e5c98ceb712d85cc23c11b48df30/docs/renderer/vulkan/N4.md) @ `8531b90ea`.

Companion page: [N4.md](N4.md).

## Parsers and checkers that passed bad input
- Sample parser ignored a bad marker before a good one and threw on a 5,000-digit LOD → first marker authoritative, bounded numbers.
- Qwen probe draft used a compile stub, took the FNV for an image ID, requested views before sealing → upload both, verify, seal, then fetch IDs.
- Mip shader check passed an added field before the output array and a combined sampler → both kept as controls.
- Test label bounds excluded the outer inset → check sizes just above and below.
- First progressive check admitted a whole index range without a matching window → enumerate nonempty windows.
- Loose vertex declaration check accepted wrong normal type, stream, method, semantic index, overlapping byte 28 → check all six fields.
- Tree checker tested only the first transform; duplicate, zeros, unrelated transform passed → source membership with multiplicity.
- Tree checker put the transform in the grouping key and rejected good pairs 5128/5131, 5129/5132 → match mesh first, then payloads.
- Foliage checker accepted padded frame, full-width digit, two markers per line, 7 batches with 0 instances → fixed at `980a3aeb5`.
- Coverage report summed earlier samples into later per-view pixels → fixed `271b81b14` (reporting only).
- Gap checker's static-only range check rejected a real tree draw → mixed-range and tree receipt checks `54ccd3915`.
- Gap validator alone accepts the rejected `native-lit-a` (draw list was correct); only the atmosphere pair rejects it.
- First Python vertex check accepted wrong layouts; its positive fixture had overlapping fields.

## Shader and integration
- Surface GLSL first copied the old material ID into the clean attachment → separate uint ID target.
- Vulkan 1.3 discard emitted demote, not enabled on the device → compile for 1.2, require OpKill.
- First sky pipeline layout put the set at index 0 while shader reads set 1 → reuse two-set lit layout.
- `tex` loading frame 9 differed from N3 (intro 10 vs 4) → matched N2 `load-d` with the same intro.
- Recorder lacked explicit gdigrab demuxer.

## Negative controls that must keep failing
- Old N3 DLL (ABI 3, 104 bytes) rejected by ABI 4/128 loader, exit 3.
- Terrain scale 145, swapped detail R/G, alpha threshold 0.5, reversed rows.
- 648 flipped declaration fields; 160 mutated draw fields.
- Forced-opaque tree discard (−2): 587,216 IDs, 1,121,325 colours changed; isolates discard only, cannot qualify against R4.
- Separate XYZW products missed 10,686 world components; swapped fused order missed 8,886 world, 230,117 clip.
- Black first sky (193 codes; 255 at play 50), transposed matrix (77; 70).
- Keep failed runs `native-surf-a`, `native-trees-a`, `native-lit-a`.

## Added on the second pass
- Local 7-Zip could not open the GA archive compression; CRLF file lists silently selected zero files (use `unsquashfs` with LF lists, verify counts).
- Duplicate glyph linkage in the labelled module, fixed at `044853032`.
- N4.2: only the Vulkan side returned texture bytes from the device; R4 gave no readback.
- Synthetic full-population tree receipt (245 batches, 6,288 instances) does not claim all trees appear in one live view.
- Arithmetic variant B was compiled offline only, never run.
- Sky oracle preflight: indoor masks (seven) had no sky grid points; synthetic fixtures show checker orientation and sensitivity only.
- Independent review did not rebuild the engine or run the game; its Vulkan Python run had 8 skips.
