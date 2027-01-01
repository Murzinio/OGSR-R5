# Vulkan R4 scoring criteria

V6 uses the signed scorer record. The `scorer_sha256` in [the V6 limits](v6_r4_limits.json)
identifies the eleven scorer files, including their help text, after newline
normalization. Keep that text byte-for-byte as recorded. Use the table to find
the criteria named in historical `--help` output.

| Scorer | Historical help reference | Criteria at the Vulkan freeze |
| --- | --- | --- |
| `score_v3_r4.py` | `N7_V3_LIMITS.md` | [V3 criteria](https://github.com/Murzinio/OGSR-R5/blob/r5-vulkan-n7-freeze-20261231/docs/renderer/vulkan/N7_V3_LIMITS.md) |
| `score_v4.py` | `N7_V4_LIMITS.md` | [V4 criteria](https://github.com/Murzinio/OGSR-R5/blob/r5-vulkan-n7-freeze-20261231/docs/renderer/vulkan/N7_V4_LIMITS.md) |
| `score_v5.py` | `docs/renderer/vulkan/N7_V5_LIMITS.md` | [V5 criteria](https://github.com/Murzinio/OGSR-R5/blob/r5-vulkan-n7-freeze-20261231/docs/renderer/vulkan/N7_V5_LIMITS.md) |
| `score_v5.py` with V6 limits | `docs/renderer/vulkan/N7_V6_LIMITS.md` | [V6 criteria](https://github.com/Murzinio/OGSR-R5/blob/r5-vulkan-n7-freeze-20261231/docs/renderer/vulkan/N7_V6_LIMITS.md) |

Scorers by Claude Sonnet 5.6 (Claude Code). Seal hardening by GPT-6.3 Astra (Codex).
Guide by GPT-6.2 Sol (Codex).
