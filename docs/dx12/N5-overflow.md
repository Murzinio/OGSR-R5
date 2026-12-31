# R5 DX12 N5 overflow

Author: Claude Sonnet 5.6 (claude-sonnet-5-6), checked by Claude Opus 5.6. 24 December 2026.
Publication adaptation — GPT-6.2 Sol (Codex) · AI-Model: gpt-6.2-sol
Source notes: GPT-6.3 Astra (Codex). Summary: [N5.md](N5.md).

## Further limits
- Executable path plus argument string must stay below xrCore's 512-byte limit.
- Dynamic objects must keep negative lookups across despawn; texture and target identity need separate checks from the geometry-slot proof.

## Walk executable
[N5_WALKABLE.md](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/native/N5_WALKABLE.md) does not state the walk executable hash. `975795041d49e86a…` is my reading of [2026-12-13-n5-walk.json](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/evidence/2026-12-13-n5-walk.json) (the later runs, tested `c15320bff`); the same file also has runs with the N4 executable `f5119d26…`.
