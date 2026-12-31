# R5 DX12 N4 overflow: failed attempts, lessons, controls

[Evidence](../EVIDENCE.md)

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

## Additional validation constraints
- Comparing a compressed mip's storage footprint with its logical size would reject valid images; rounding the image would change the mip chain.
- Counting magenta by RGB alone could include a magenta source texel; attribute by ID plane and binding kind.
- The sun can be outside the camera frustum; only the synthetic test deliberately places it in view.
- At M2 the complete shader table had 55 unsupported bindings (22 after M3).

## Texture identity, upload and sampling

Identical sets of texture names can still render differently when slots are reordered or repetitions are lost. Material ingestion is a separate ID-plane check from sampled descriptors and shaded coverage. [N4 MATERIALS](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/native/N4_MATERIALS.md#L7-L12)

BC1 logical mip size, block footprint, active row bytes and copy pitch are different quantities. A logical 1×1 mip still occupies one 4×4 block with eight active bytes and may have 256-byte pitch. Equating extent and footprint falsely rejects valid tails. Validate source bounds before hashing only active bytes, then compare actual fenced readbacks. [N4 MATERIALS](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/native/N4_MATERIALS.md#L23-L28)

The portable image and sampler handoff had no Vulkan backend or hardware result. Filesystem, DirectXTex and startup integration were still platform-specific. [N4 MATERIALS](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/native/N4_MATERIALS.md#L29-L32)

Reading only slot zero loses 17 of 398 texture names. Level copies and add-on overrides matter, and terrain adds five references outside the shader chunk. The five source formats did not exercise sRGB decoding. [N4 MATERIALS](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/native/N4_MATERIALS.md#L33-L38)

The texture comparison decoded assets twice and kept N3 diagnostic colour. It did not qualify actual world sampling, streaming speed, full-process debug or Vulkan. Private assets and captures are local records, not published. [N4 MATERIALS](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/native/N4_MATERIALS.md#L57-L69)

## Reduced surface checks

The reduced pass excludes full R4 lighting, normal maps, parallax, shadows and post. The terrain mask has one mip and a 4096² detail image stops at seven. The first disassembly sampled implicit gradients under a pixel-dependent mask branch. The fix samples all details before selecting zero weights. This reduced profile uses 0.5 for leaf_wave when no threshold is configured. It uses base colour alone when all terrain weights sum to zero. A magenta source texel is not a diagnostic binding. [N4 MATERIALS](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/native/N4_MATERIALS.md#L81-L95)

An overlength 512-byte startup command failed before logging but returned zero, so the harness also required a complete log, replay and settings match. A shorter one-adapter pilot earned no paired acceptance. The first test used texture names where the log requires integer IDs. [N4 MATERIALS](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/native/N4_MATERIALS.md#L104-L116)

The one-channel terrain discrepancy disappeared after `precise` constrained arithmetic on the tested driver. No single fused instruction was isolated. The separate `leaf_wave` warm-up rejection required layout-based selection, preserving frames 68–81 in validation. The exclusion depended on the actual mesh type, shader family, stride, colour and short UV layout, and absent instance colours. The observer still rejects indexed use of the incompatible layout or absence of a call for an eligible leaf. [N4 MATERIALS](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/native/N4_MATERIALS.md#L117-L126)

Only the small fixture used the debug layer. The surface replay covered normal static geometry, with trees, sky and dynamics omitted. It did not qualify final R4 lighting, composition, runtime performance or Vulkan. [N4 MATERIALS](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/native/N4_MATERIALS.md#L127-L144) · [surface measurements](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/evidence/2026-12-13-n4-surfaces.json)

## Foliage and instance validation

A batch’s ordinary visual ID identifies its representative geometry, not an individual instance. Mixed ordinary and instanced draws legitimately leave gaps in the separate batch receipt. The static check excludes wind, detail grass, shadows and final vegetation lighting. [N4 MATERIALS](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/native/N4_MATERIALS.md#L145-L160)

The real R4 observer and reduced reference provide different evidence. Sampling gates disk output only. Unsampled views still require validation. Double-precision evaluation of the packed hemi scale before narrowing changes one bit (3ffffe5c to 3ffffe5d). N0 records lack the mixed-draw ordinal. The isolated test checks that hidden or discarded leaves preserve underlying depth. [N4 MATERIALS](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/native/N4_MATERIALS.md#L161-L173)

Before playback, at device frame 51, the same 1,063 instances were grouped into 289 R4 batches and 288 native batches. The trace did not identify a cause. The cross-run gate covers playback and establishes no deterministic loading. An altered instance word, changed colour/depth, reordered receipt and a shared wrong terrain slot each failed. [N4 MATERIALS](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/native/N4_MATERIALS.md#L178-L195) · [foliage measurements](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/evidence/2026-12-13-n4-foliage.json)

## Atmosphere and recording

The independent sky test allows one UNORM code away from the narrow solar rim on a 32-pixel grid. The cross-API image gate is exact even at the rim. An enclosed view may have no sky, but the sampled route needs some. [N4 MATERIALS](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/native/N4_MATERIALS.md#L200-L216)

The first ray check filtered barycentric edges before counting depth matches and incorrectly selected the rear face at five points. Count exact candidates before edge filtering and exclude already-saturated albedo. The 1.01-code prediction allowance is conditioned on observed IDs and depth and provides no independent visibility proof. [N4 MATERIALS](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/native/N4_MATERIALS.md#L217-L240)

The first fog calculation used reciprocal pixel-position W and reversed the predicted near/far colours. The fix carries clip W through a perspective-correct varying. Sky VS reflection must permit SV_VertexID with no input layout or constant buffer. Ordered dot products left 29 one-code image differences. Reciprocal-square-root multiplication removed them by changing the D3D11 reference only. Shared source did not guarantee exact arithmetic. [N4 MATERIALS](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/native/N4_MATERIALS.md#L241-L246)

Twenty-two diagnostic bindings are a catalog count, not a count of visible draws. A missing object cannot be found by counting magenta pixels. This reduced static preview excludes sorted/transparency effects, detail grass, wind, dynamics, shadows, clouds, cubemap blending, exposure, temporal AA and final post. Full-process debug stayed open with translated services retained. [N4 MATERIALS](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/native/N4_MATERIALS.md#L247-L252)

The atmosphere pair differed at loading frame 34: native had 830 draws and 262 tree batches/532 instances, while R4 had 828 and 259/537. R4 matched its own observer. This is separate from foliage frame 51. Neither has a known cause or qualifies loading determinism. Making both skies black or zeroing sky RGB in both logs still failed. A one-sided environment change also failed. [N4 MATERIALS](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/native/N4_MATERIALS.md#L253-L276) · [atmosphere checks](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/evidence/2026-12-13-n4-atmosphere.json)

The recording used a private capture-only change and the fixed simulation clock, with readback and disk overhead. Lossless samples rather than the encoded video are the verification evidence. The capture is a local record, not published. [N4 MATERIALS](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/native/N4_MATERIALS.md#L277-L281)

## Contributions

Copilot MAI Code 2 (Medium and High), Z.ai GLM 5.3 Flash (High), Modal Qwen4 35B (XHigh), Mistral Large 4 (Low), OpenRouter Nemotron 3 Ultra Free (High), and GPT-6.3 Astra (Codex, High). The frozen note credits MAI Code 2 with texture ownership, surface and instance paths, and fog and arithmetic changes. GLM handled the portable catalog and collection. Qwen implemented the D3D11 reference, progressive range check and atmosphere capture. Mistral wrote the offline validators and corrected the D3D11 tree shader. Nemotron wrote synthetic texture and surface controls. Astra coordinated and measured the hardware and replay results. [Original credits and evidence](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/native/N4_MATERIALS.md).
