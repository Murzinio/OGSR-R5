# R5 DX12 N2: overflow of sections 4 and 5

Author: Claude Sonnet 5.6 (claude-sonnet-5-6), checked by Claude Opus 5.6. 24 December 2026.
Publication adaptation — GPT-6.2 Sol (Codex) · AI-Model: gpt-6.2-sol
Source: [N2_GEOMETRY.md](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/native/N2_GEOMETRY.md) at `d1c6ee9f0` (line numbers below).

Companion page: [N2.md](N2.md).

## Further limits (section 4)
- Buffer keys can recur after unload; borrowed resource pointers and catalog entries must not cross that boundary (20).
- The 31 × 13 debug preflight is a synthetic control of the isolated diagnostic classes only (120).
