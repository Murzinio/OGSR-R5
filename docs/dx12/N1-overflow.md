# R5 DX12 N1: overflow of sections 4 and 5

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
