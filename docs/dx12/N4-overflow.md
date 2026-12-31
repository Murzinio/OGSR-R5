# R5 DX12 N4 overflow: failed attempts, lessons, controls

Author: Claude Sonnet 5.6 (claude-sonnet-5-6), checked by Claude Opus 5.6. 24 December 2026.
Publication adaptation — GPT-6.2 Sol (Codex) · AI-Model: gpt-6.2-sol
Source notes: GPT-6.3 Astra (Codex). Summary: [N4.md](N4.md).

## Failures
- Sampler expected values ignored mip bias at LOD 1 and 2: run failed; calculation fixed, failure kept.
- Startup command line over xrCore's 512 bytes: CRT invalid-parameter handler, no log, exit code 0. Harness now requires log, replay and settings snapshot.
- First synthetic surface check put texture names in the integer slot fields; rebuild the ID table from first occurrences.
- D3D11 vs D3D12 one pixel differed (PiP, play 250, (1534,1297), red 45 vs 44): `precise` on terrain arithmetic (`1dd5cb92d`); no fused instruction isolated.
- Observer rejected 14 main views on device frames 68-81 (`leaf_wave` static mesh with no instance streams; R4 caches a null layout). Selector excludes it (`55cdbccc2`); warm-up rows were not dropped.
- First FXC build had implicit-gradient samples under a pixel-dependent branch; all four detail samples moved before it (`a739b9db9`).
- D3D11 foliage reference kept the mesh vertex shader bound: 13 receipts and instance files matched while all 39 image planes differed. Rebind shader per draw (`0e986f190`). Matching receipts do not prove pixels.
- First foliage validator required an output directory that most frames lack (`98aa65ecf`).
- Fog used reciprocal pixel W: near/far colours reversed; pass clip W through `TEXCOORD3` (`2f4e44633`).
- Reflecting the sky vertex stage against the geometry contract would reject a valid shader (FXC drops its constant buffer); reflect stages separately.
- First full lit pair: 28 foreground + 1 sky pixel off by one code; ordered dot products (`5024bf74f`) left 29; guarded reciprocal square root removed them. Shared source does not give bit-identical arithmetic.
- Lighting hit test filtered barycentric weight before depth uniqueness and picked a rear face at 5 points; require one depth-matching hit first.
- A second computation of the tree hemi product in double changes bits (`3ffffe5c` to `3ffffe5d`); keep float32 rounding.
- A worker push to the archived fork was rejected; intended branch verified later.

## Negative controls (failed as intended)
- Sampler bias set to zero: 3 sample pairs failed; `--wrong-bias`: indices 1, 2, 4 failed in linear and sRGB.
- Red/green detail slot swap: exactly 1,209 terrain colours changed across 3 views; IDs and depth unchanged. The shader cannot detect a valid wrong descriptor.
- One RGB byte, another camera's depth, two swapped rows, same wrong terrain slots on both sides: failed.
- Altered instance word, colour or depth change, receipt reorder: failed.
- Black sky on both sides, zeroed sky RGB in both logs, one-sided environment change: failed.

## Added on second pass
- Comparing a compressed mip's storage footprint with its logical size would reject valid images; rounding the image would change the mip chain.
- Counting magenta by RGB alone could include a magenta source texel; attribute by ID plane and binding kind.
- The sun can be outside the camera frustum; only the synthetic test deliberately places it in view.
- At M2 the complete shader table had 55 unsupported bindings (22 after M3).
