# R5 DX12 N5 overflow

[Evidence](../EVIDENCE.md)

Author: Claude Sonnet 5.6 (claude-sonnet-5-6), checked by Claude Opus 5.6. 24 December 2026.
Publication adaptation — GPT-6.2 Sol (Codex) · AI-Model: gpt-6.2-sol
Source notes: GPT-6.3 Astra (Codex). Summary: [N5.md](N5.md).

## Further limits
- Executable path plus argument string must stay below xrCore's 512-byte limit.
- Dynamic objects must keep negative lookups across despawn; texture and target identity need separate checks from the geometry-slot proof.

## Walk executable
[N5_WALKABLE.md](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/native/N5_WALKABLE.md) does not state the walk executable hash. `975795041d49e86a…` is my reading of [2026-12-13-n5-walk.json](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/evidence/2026-12-13-n5-walk.json) (the later runs, tested `c15320bff`); the same file also has runs with the N4 executable `f5119d26…`.

## Collision and reload probes

The walk test distinguished collision from a frozen simulation using held input, position, capped static rays and retreat. An empty 3 m ray meant no hit in range. The test did not instrument physics contact callbacks. [N5 WALKABLE](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/native/N5_WALKABLE.md#L13-L20)

A first long pair failed at loading frame 51 despite matching routes and sampled images. Both sides made 76 progressive choices with different hashes. A repeat with no source changes passed. The reference-precache fix delayed early collection until updated screen-area and LOD thresholds were safe, leaving the ordinary clock path unchanged. The logs could not establish the exact interleaving or prove it was the sole cause. [N5 WALKABLE](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/native/N5_WALKABLE.md#L21-L26)

## Window, recording and review limits

The window test demonstrated minimize and restore on one windowed desktop only. Exclusive fullscreen, desktop Alt+Tab, device removal and adapter migration remained outside the evidence. [N5 WALKABLE](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/native/N5_WALKABLE.md#L70-L86) · [Resize and window evidence](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/evidence/2026-12-13-n5-window.json)

The historical preview blanked no-world frames, so menu visibility could not qualify it. A normal R4 screenshot was unsuitable as the numeric match for the reduced shader. The plain native switch alone still used the R4 world and surface unwrap. The staged executable’s path plus arguments had to fit xrCore’s then-512-byte limit. The older reference executable identified by the original input manifest was separate from the N5 tested executable. Private install assets and save are a local record, not published. [N5 WALKABLE](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/native/N5_WALKABLE.md#L87-L106) · [Final evidence](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/evidence/2026-12-13-n5-preview.json)

The static draw denominator covered only the instrumented graph. The catalog still had 22 diagnostic bindings for content including transparency, water, wallmarks and glass. The recording sampled replay time and did not measure throughput. Before encoding, the staged capture reproduced the stock samples and ordered streams. The private HEVC clip is a local record, not published. [N5 WALKABLE](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/native/N5_WALKABLE.md#L107-L122) · [walk hashes](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/evidence/2026-12-13-n5-walk.json)

The independent reviewer used archived hardware results and offline checks without launching the game, rebuilding or operating the desktop. The reviewer skipped the optional private-catalog input. The coordinator ran that case separately. [N5 WALKABLE](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/native/N5_WALKABLE.md#L141-L144)

The stale-buffer proof intentionally depended on first-slot reuse. Rotating the allocator could invalidate that particular test. Dynamic, texture and target handles needed their own generation and stale-lookup controls. Successful N5 waits never exercised fence-reuse failure. The growth check flagged only strictly rising peaks and could miss a plateau followed by a jump. The early precache launch remained on the ordinary clock. An accepted async window request alone did not prove the observed minimize/restore transition. [N5 WALKABLE](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/native/N5_WALKABLE.md#L145-L155)
