# R5 DX12 N3: overflow of sections 4 and 5

[Evidence](../EVIDENCE.md)

Author: Claude Sonnet 5.6 (claude-sonnet-5-6), checked by Claude Opus 5.6. 24 December 2026.
Publication adaptation — GPT-6.2 Sol (Codex) · AI-Model: gpt-6.2-sol
Source: [N3_LIVE_CAMERA.md](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/native/N3_LIVE_CAMERA.md) at `d1c6ee9f0` (line numbers below).

Companion page: [N3.md](N3.md).

## Further limits (section 4)
- The substituted-image validator controls use earlier N2 images and do not measure N3 gameplay (70).

## Live camera validation

The N3 check needed live simulation, collision, actor camera and original visibility traversal. A replay could choose movement and sample frames, but could not provide render order, camera matrices or geometry directly. A frame number alone did not identify a view. Early duplicate dispatch could duplicate lists and reset before joins could invalidate worker data. Sorting by stable visual ID would erase order errors, including equal-depth winners. Even a matching list did not show which image reached the back buffer. [N3 LIVE CAMERA](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/native/N3_LIVE_CAMERA.md#L7-L21)

The hybrid pilot imported loading outputs around otherwise native live frames, so it needed per-frame receipts for both paths. The actual main colour sample came from the output buffer, while PiP stayed offscreen. A valid CPU receipt could not stand in for retirement or a clean GPU debug run. An incomplete PiP-only frame could not fall through to legacy import. [N3 LIVE CAMERA](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/native/N3_LIVE_CAMERA.md#L39-L48)

The two N2 anchors agreed in ordered draws while using different camera matrices. A digest can identify disagreement but cannot locate its first differing ordinal. Full sampled receipts and raw evidence are local records, not published. [N3 LIVE CAMERA](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/native/N3_LIVE_CAMERA.md#L55-L65)

Synthetic live log rows built from N2 captures rejected both substituted omitted-draw and shifted-projector planes. That controls the validator, without measuring N3 gameplay. The running projection check was sparse and main-only, rejecting ambiguous rays with a minimum weight below 0.04 or depth separation below `0.00001`. A missing occluded object could escape it. [N3 LIVE CAMERA](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/native/N3_LIVE_CAMERA.md#L66-L75)

## Ordering, presentation and debug limits

The no-import mode cleared loading to black. Motion readback in main measured the static world on the pre-Present swap-chain buffer without establishing actor drawing or display scan-out. The ordinary-clock control still used scripted input. Passing the disable switch without `-level_live` retained hybrid behavior, and deliberately reversed import expectations and corrupt path records failed validation. [N3 LIVE CAMERA](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/native/N3_LIVE_CAMERA.md#L164-L181) · [Path counters, samples and controls](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/evidence/2026-12-13-n3-direct.json)

The earlier vertex-to-hull errors did not recur. Diagnostic 695 named the non-indexed `DrawInstanced` call, while the level renderer used `DrawIndexedInstanced`. This narrows the search without identifying the translated pass or resource that produced the warning. [N3 LIVE CAMERA](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/native/N3_LIVE_CAMERA.md#L182-L195)
