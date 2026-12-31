# R5 DX12 N1: overflow of sections 4 and 5

[Evidence](../EVIDENCE.md)

Author: Claude Sonnet 5.6 (claude-sonnet-5-6), checked by Claude Opus 5.6. 24 December 2026.
Publication adaptation — GPT-6.2 Sol (Codex) · AI-Model: gpt-6.2-sol
Source: [N1_RESOURCES.md](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/native/N1_RESOURCES.md) at `d1c6ee9f0` (line numbers below).

Companion page: [N1.md](N1.md).

## Further limits (section 4)
- The compatibility present counter counts legacy-path presents, not retired native serials (40).
- A zero process exit alone cannot certify a run; both stationary debug launches failed the strict check (91).
- Debug warning categories: missing optimized clear values, ignored buffer initial states, empty scissor, unbound targets; the M2 native probe records no draws (95).
- The 45 VS / 45 PS candidate count excludes cross-stage and input-layout checks; later phases need more signatures and texture handling (114).
- Pipelines may be cleared only after draining their last use (116).

## Startup and resource validation

The stationary PiP smoke’s 400 counted frames and 256 central samples qualified replay lifecycle. Those timings could not be compared to the clean R4 performance baseline. Test logs and private inputs are local records, not published. [N1 RESOURCES](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/native/N1_RESOURCES.md#L17-L35)

The native ring serial selected an independent frame slot, and only its completed fence permitted CPU verification or slot reuse. The verifier counted each serial once across drains. The compatibility counter measured successful legacy presents and could not substitute for GPU serial retirement. [N1 RESOURCES](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/native/N1_RESOURCES.md#L36-L43)

The fatal legacy error handler could bypass the desktop guard. That pilot had no pre-launch snapshot of the screen saver or Sticky, Filter and Toggle Keys flags. Persisted preferences could not reconstruct the live state. Subsequent comparisons used the live state before launch and after process exit, including failure cleanup. [N1 RESOURCES](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/native/N1_RESOURCES.md#L50-L53)

Retiring a resource invalidated its generation-aware handle immediately while retaining the object until the supplied last-use fence completed. Generations survived resize of the registry and could not wrap. Failed arena requests did not advance either cursor or overwrite output. The three uploaded resources were synthetic, without level geometry or image parity evidence. [N1 RESOURCES](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/native/N1_RESOURCES.md#L69-L78)

## Pipeline and resize evidence

The hybrid resize replay verified pixels and memory yet failed strict debug validation with three vertex-to-hull errors (664) and 12,834 warnings. It exited zero and emitted a failure instead of the end marker. The standalone draw had no hull stage, and the D3D11 trace recorded the same stage mismatch. This game run had no 527 or 921 messages, preserving the distinction from the previous unwrap and standalone resize failures. [N1 RESOURCES](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/native/N1_RESOURCES.md#L167-L190)
