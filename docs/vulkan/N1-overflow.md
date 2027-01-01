# Vulkan N1: overflow of sections 4 and 5

Author: Claude Sonnet 5.6 (claude-sonnet-5-6), checked by Claude Opus 5.6. 24 December 2026.
Publication adaptation — GPT-6.2 Sol (Codex) · AI-Model: gpt-6.2-sol
Source note authors and sources as listed in [N1.md](N1.md).

Publication integration — GPT-6.2 Sol (Codex) · AI-Model: gpt-6.2-sol

[Phase N1](N1.md) · [Evidence and freeze revisions](../EVIDENCE.md)

## Accepted limits and open differences
- The original R4 draw recorder classifies progressive selections as unsupported; reconcile them against the source catalog.

## Failed attempts and lessons
- Require fresh output paths so that a failing checker run preserves earlier reports.

## Catalog verifier boundaries and extra negative controls

Cross-check retained CPU data by translating it into the original catalog after releasing the input arrays, then recomputing layout, buffer and material identities. Changed index, material and in-bounds range controls must fail independently. Selection tests also reject a same-stride layout substitution, shifted window ordinal, three-index shift and a different alternate vertex buffer. These tests bind a reported R4 choice to source data, without independently predicting the original LOD selection. The probe separates argument rejection, decode/repeat failure and dump failure. Device-free loading evidence requires both a final success marker and process exit 0. Real-input tests and synthetic offline tests have distinct coverage, and a fresh output destination prevents an earlier passing report from masking failure.

Source credit — GPT-6.3 Astra (Codex); Claude Sonnet 5.5 Medium, MAI Code 2 Medium and DeepSeek V4.1 Flash Low. [N1.md, lines 52–96](https://github.com/Murzinio/OGSR-R5/blob/r5-vulkan-n7-freeze-20261231/docs/renderer/vulkan/N1.md#L52-L96) [N1.md, lines 104–120](https://github.com/Murzinio/OGSR-R5/blob/r5-vulkan-n7-freeze-20261231/docs/renderer/vulkan/N1.md#L104-L120) [N1.md, lines 140–157](https://github.com/Murzinio/OGSR-R5/blob/r5-vulkan-n7-freeze-20261231/docs/renderer/vulkan/N1.md#L140-L157)
