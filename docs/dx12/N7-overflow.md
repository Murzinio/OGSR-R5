# N7 overflow · limits, failures, results by source note

Author: Claude Sonnet 5.6 (claude-sonnet-5-6), checked by Claude Opus 5.6. 24 December 2026.
Publication adaptation — GPT-6.2 Sol (Codex) · AI-Model: gpt-6.2-sol
Revision d1c6ee9f0, docs/renderer/native/.

Companion page: [N7.md](N7.md).

## [N7_LIGHTING.md](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/native/N7_LIGHTING.md) (GPT-6.3 Astra (Codex), 14 Dec)

### Controls, parity
- "No native lighting milestone has passed" (R4 control section). N0 image, sorted-item, dynamic limits frozen.
- Fresh N6 vs fresh N0: dynamic order FAIL, image pass, 43/78 byte-identical. Archived N0 BS vs fresh N0/N6: order and image FAIL, 6/78; 66 image metrics on 26 targets; owner 8443 moved 1.445 mm, basis 0.0021104. Cause unknown; historical parity open.
- Probe builds: final repeats pass 78-target gate but fail six metrics at play 251 main (velocity, AA, TAA history): temporal difference open. 6 G-buffer pixels differ at play 80 (max RGB 0.0260467529296875).
- First native unarmed run failed (rigid/skin plays 691-1372, owner 7567); repeat passed; unexplained.
- R4 vs native inputs: 6/423 RGB words (max 0.00156863, traced to lamp 7613 update gap: R4 153 updates, native 43; traversal not identified; do not force updates) and 3 LOD words (2.98e-8) open, original limits.
- 0.0005: CPU float32 reconstruction one float step on RGB (3 calls), attenuation (14 calls); no tolerance gained.
- Route had no rain; wet weather untested throughout.

### Pose history (repeatability OPEN)
- Lighting switch changes NPC poses via sun update (LightTrack visibility tests move bones): retain sun update on both sides of comparisons.
- ea0 59 skin rows (plays 1125-1183); eb12 84 rows (1090-1173); bt12 loading 202-203; bu12 reproduces eb12, 253/55,157 rows differ; mu12 328 skin rows (623-826, 883-1006), 7/10 depth pixels at 710/712 (object 8499); md12 41 rigid+41 skin rows 1255-1295, repeated in me12, unsampled; mv12 clean; pn5 (switches off) rigid/skin 1335-1383 differ, pn6 matches. Targeted repeats es12/es0/et12/et0 matched but do not explain originals. Cause and object unidentified.
- an12 animated probe: 4/24,448 rows differ (loading).
- mt12 and mr12 (incremental LTCG link): camera route FAIL (684 / 238 fields). Keep normal Release link and full-route checks; cause not isolated.

### Rejected runs and fixes
- First deferred live run: constant-array lights, 360,524 bytes, 265 temps, median 1,118.5 ms/frame, stopped. Fix: raw SRV t5 (6,476 bytes, 8 temps), 42.5 ms (loading segment, two builds; not a gameplay rate).
- db12: unsupported static pixel shader at frame 36. Terrain names added in 679b8b006.
- dc2 route diverged play 590 (cause open). dc3 depth differed 232,469 pixels: `precise` on interpolator changed clip W; removed in 5564a3f82. dh12 sky pipeline empty input layout; fixed 0bb013751.
- 214816fd4 GGX missing /pi: 53,479 of 281,062 positions >0.001 (max 0.031654); fixed 2f915f84d (0.000243).
- Animated view matrix rows vs columns; fixed 10465d747.
- Stock alpha threshold is 0.78431 (3f48c88a), not default 200/255.
- pn1/pn2 failed before renderer start: no mouse, DirectInput DIERR_DEVICENOTREG, null deref Xr_input.cpp:81 (CHK_DX unchecked in Release).
- Probe slips: invalid denied R32_UINT texture (test cannot isolate denial bit); ID resource usage; GBuffer packing CPU divide (pinned multipliers 0x3b809a53, 0x3d302c0b); cutout probe copy destination and clear-value warning 820; PN probe 0x80070057 (cause not isolated); gloss verifier misread header.
- Pillow BC3 green differs from hardware (138 vs 134): 4 sky positions >0.01.

### Limits and differences from R4
- Candidate list lacks R4 visibility, projected light textures, shadows. Unshadowed dry profile; shadows, transparency, bloom, phase reviews open.
- HDR highlight through bloom/transparency still needed (only sky 1.4296875 and foreground 1.05078125 traced to resolve).
- Coverage: native-only 6,024,380 (PiP full rectangle 5,766,109), R4-only 137,335. PiP footprint/mask parity open.
- Arms: R4 near range 3,682,511 vs native 1,027,072 (only two hand slots collected).
- Scene RGB error rose for rigid/skinned after view fix (0.0415->0.0652, 0.0271->0.0333) and at PN-changed pixels (0.0730->0.0806); rises at 2,422,730 positions with environment.
- Hemisphere residuals: terrain 6 candidates >2 codes (max 4); vertex/tree identity unconfirmed. 210/7,151 lightmap samples >2 codes from depth mismatch.
- Missing Cordon puddle mask (R4 missing-texture path). No sun disc, wet weather.
- Open: rigid coverage, cutouts, PN, wet materials; height displacement and temporal jitter outside PN check; no rigid PN pixel visible; no mixed-alpha in stock.
- 36 mesh keys, 3,265 bad tangent pairs (mesh normal fallback). Rain slot omitted for first-person.
- Clamp control insensitive on parallax samples.

### Results (dry, unshadowed, 2560x1440)
- Portable inputs f41a95ba3: full R4 pass vs N6 (56/78).
- Direct light max 0.000437 stock / 0.000455 torch (limit 0.001), final 399,253 / 1,029,633 positions; resolve+environment+fog max 0.000962.
- Parallax: normal error 10.57->5.67 deg, RGB 10.12->5.16.
- Final static/tree: normal error 0.01180 (1-dot), albedo 5.524, gloss 0.358, scene 0.03244 on 10,744,915 depth matches.
- Rollback pn5/pn6: 142 files equal lo12, sha 059efcfab1142752076e170a4e3763a11d9a561a7da7162be9fa03bfb331320c.
- Last build in note bd2070313, exe 89457b02b1018d1479f9c2ab9f282a191fe65676f4a8535cda7186ce0d2458c0; 601 C++, 1,112 Python.
- Models: Astra (lead, captures), Muse Spark 1.3 (probes, bindings), Qwen 3.8 Flash (G-buffer decoder), Qwen 3.8 Max (material probe), GLM 5.3 Flash (hemi selection), Nemotron 3 Ultra (parallax lifetime profile; commit author note wrongly says Mistral Large 4).

## [N7_EFFECTS.md](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/native/N7_EFFECTS.md) (Astra, 15 Dec; receivers, effects, M4, review)

- Failed/fixed: moving-route run stopped on new model at play 1392 (R4 lighting update on normal pass); first local view rejected (texel adjust changed clip W); two-sided local culling wrong (fix f362968f9); torch extra binding rejected at play 491 (same hash; compare all bytes); two-image path has no distinct-image GPU case. Probes: cube footprint crash, clear depth debug fail, water fixture upload reversed, first emissive expectation wrong.
- Controls that could not fail or were insensitive: projected-texture-white on stock; depth estimate shows 0 vertex/water pixels pass, so replay cannot verify their colour (8x8, 64x64 probes do); glass and distant quads no visible samples (offscreen test); emissive/bloom mask black on route; highlights cannot detect clamp confined to transparent draws (fixed by ha1/hn1); redundant `cookie_mismatch` diagnostic imprecise.
- Open: grass instances differ at 1775 (native 4,338/4,319, R4 4,326/4,322); 14 animated local calls are R4 stale-sector admissions (object 8925) not replicated; native draws 174 extra candidates; D24 culled local: 78,573,315 of 80,327,542 exact, 630,276 >32 codes, max 1,382,067, 10 native-only; torch R4 substitution changes 1,098 positions, peak 0.016193; 5 of 1,189,298 moving positions >0.001 with ideal filter (max 0.00172114; float32 + truncation model explains; original checker/tolerance unchanged).
- Additive particle group order differs from R4 and varies between native runs (<=0.000244140625, one display code); cause not isolated.
- Wallmarks IoU 93.22% (794 R4-only, 844 native-only). PiP scissor: R4 x[896,1658) y[388,1055), native full target. First-person lens region: 174,799 body pixels behind lens (N8). Lowest silhouette IoU 99.77% unzoomed, 54.68% zoomed (lens).
- Sun receipts: play 800/1775 animated differences from M2/M3 (object 8499/8485), cause unresolved; same D24 texels.
- Review evidence: the clamp control originally predated the integrated renderer and no changed transparent pixel had a highlight: HDR readiness blocked, then passed.
- Not verified: native bloom filtering, adaptive exposure (drift over replay untested), lens-visible highlights, HDR display, weather/rain ripples, R4 colour match of sprites/transparent meshes, stage 0 source CRC of shader cache, shader bytecode actually bound in R4, stale pre-freeze F and G captures (48/40 groups differ; use holdouts).
- N0 ledger cannot identify 679 dynamic material slots or 8 accumulation resource identities.
- Preview: provisional SDR, dark interiors, zoomed lens unfinished; no interactive/real-time claim.
- Results: receiver 494,418 positions max 0.000946256; 21 shadow matrices equal; bloom filter model max 0.00048828125; N0 34,940 calls (34,718 named + 222 outside).

## [N7_SHADOWS.md](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/native/N7_SHADOWS.md) (Astra, 15 Dec)

- Failed: `a7a` shared model cache counted per slot, 708 targets at unload (fix 9f1f6fe1e); checker looked up R4 block by play not device frame (3437063da); probe missed `label=` prefix; measuring matrix rows rejected all 21 (use columns 0,1); volume/early walk placements left dynamic gap (crows advance on render traversal; fixed by loading traversal b8d14036c); early pose reading gave 899 worse PiP depths (split selection from pose capture, e5b8c63ea).
- Open: depth not equal to R4 (451 texels >65,536 codes; max 5,860,858); 6 unbatched tree items unsubmitted on both (layout HRESULT never recorded); tree-build pose diffs plays 958-1150 cause unresolved; owners 7561/7567 pose diffs before traversal fix; R4 play 80 attachments vary (14 hashes); tree inventory order varies; centroid diagnostic cannot establish ownership; hardware probe used constant textures (no UV accuracy); shadow runs had D3D12 debug layer off, D3D11On12 loaded.
- M2: a7e, 510/510 animated, 106/106 camera worlds, repeat a7f byte-exact (180 files). M3 renderer b879b7411, tools ef00e6112.

## [N7_OGSR_BUNKER.md](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/native/N7_OGSR_BUNKER.md), [N7_INSTALLATIONS.md](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/native/N7_INSTALLATIONS.md) (16 Dec, maintenance)

- Failed/fixed: sun change -> `shadow_stock_unpinned`; Extreme start lost world (662 textures, ec14c2163); old lifetime counts 307/661 missed terrain maps (now 312/666); black screen `particle_stages_invalid` (null distortion slot, 6183811fc); HUD draws omitted on ordinary shaders; upload hashes could not detect unloaded images; R4 1,769 depth pixels differed (detail visibility wait, reference replay only).
- Open: terrain parallax depth not in interactive; 4 `xadd` effects lose distortion (appearance unverified); UI checker 14/15 (no reticle on unarmed save); DLSS/DLAA report unisolated; native unjittered vs R4 jitter; interactive resize run had no local-light evidence; ground thresholds route-specific; GA not rerun; debug warnings remain (1,173 to 1,683); low FPS facing NPCs unmeasured (N9); door, minimize, sustained traversal untested.
- Results: 931 CPU tests; 144 strict files equal Recovery; engine 14ba97b670f0bda761e7b2add76e1fca866e168072b95f2a1e844afc435a59c7.

## Second pass (keyword sweep): items added

LIGHTING
- Unsupported static shader families still stop collection (line 224).
- Gloss build: isolated test archive first omitted PiP replay scripts and config; restored, same binary passed 519 tests (308).
- Torch route diverges before sample 800: stock pass list cannot be reused there (1,068 vs 1,104 draws); only 5 torch views reused it (330).
- Parallax depth sign inferred from decoded normals failed on 5 stock and 20 torch pixels (quantization at grazing angles); direct signed-normal runs resolved all (414).

EFFECTS
- Receiver checker cannot detect a whole missing group outside the sampled views (47).

SHADOWS
- Only the exact unbatched tree signature may stay pending; any other unbatched tree combination rejects the view (187).

OGSR_BUNKER
- SSFX Shadows and SSS unsupported; `N7SUN` only flags them (11).
- Old native path rejected `deffer_base_bump_d-hq` before playback and interactive could omit it; new world mode, without detail normals (26).
- Not run there: exhaustion tests, caster fault injection, full receiver/pass reconciliation, bloom filtering, HDR display, 11On12 removal (66 section).
- Untested: real click, pickup, equip, switch, moving NPC interaction, despawn, first-person animation, GA scope transitions (66 section).
- Black-screen log did not record the effect name (116).
- Recovery limits: corrupt traversal state, mismatched counters, core scene failures and D3D12 errors still stop rendering (126); `N7OMIT` repeats log at powers of two, so line counts do not measure lost draws (128).

INSTALLATIONS
- No omission marker does not establish visual fidelity (41).
