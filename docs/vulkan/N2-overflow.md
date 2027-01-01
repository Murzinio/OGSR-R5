# Vulkan N2: overflow of sections 4 and 5

Author: Claude Sonnet 5.6 (claude-sonnet-5-6), checked by Claude Opus 5.6. 24 December 2026.
Publication adaptation — GPT-6.2 Sol (Codex) · AI-Model: gpt-6.2-sol
Source note authors and sources as listed in [N2.md](N2.md).

Publication integration — GPT-6.2 Sol (Codex) · AI-Model: gpt-6.2-sol

[Phase N2](N2.md) · [Evidence and freeze revisions](../EVIDENCE.md)

## Accepted limits and open differences
- Yard tests after the change show diagnostic compatibility only.

## Loading, output and resource coverage

The selection and missing-DLL controls bound the earlier device selector, and yard success remains diagnostic. The loading renderer starts with positive client dimensions and uses the acquired extent once available. A skipped acquire keeps the last valid size. It does not expose a second view or dynamic resolution. A differing loading illustration can change pixels even with equal glyph counts. The retained UI reflection faults compiled but rejected incompatible layouts and left no stale header. Pool and fence observations cover two live records with no driver-allocation total or proof of simultaneous execution. Slot uploads are retired under the owning fence; the exact first-reuse release was not measured. The first idle cancellation used a model that had never entered a build, so waiting for READY hung even though a valid cancellation reached the level cleanup. No deliberately invalid GPU command was needed to exercise the guards.

Source credit — GPT-6.3 Astra (Codex); GPT-6.2 Sol Medium workers for selection/loading, presentation and UI; window probe adapted from Qwen3.8-Max and GPT-6.3 Astra. [N2.md, lines 7–45](https://github.com/Murzinio/OGSR-R5/blob/r5-vulkan-n7-freeze-20261231/docs/renderer/vulkan/N2.md#L7-L45) [N2.md, lines 53–93](https://github.com/Murzinio/OGSR-R5/blob/r5-vulkan-n7-freeze-20261231/docs/renderer/vulkan/N2.md#L53-L93)
