# Vulkan N0: overflow of sections 4 and 5

Author: Claude Sonnet 5.6 (claude-sonnet-5-6), checked by Claude Opus 5.6. 24 December 2026.
Publication adaptation — GPT-6.2 Sol (Codex) · AI-Model: gpt-6.2-sol
Source note authors and sources as listed in [N0.md](N0.md).

Publication integration — GPT-6.2 Sol (Codex) · AI-Model: gpt-6.2-sol

[Phase N0](N0.md) · [Evidence and freeze revisions](../EVIDENCE.md)

## Accepted limits and open differences
- N0.1's 256-sample static smokes show basic load and PiP only, not route repeatability.
- A scope name in the inventory can represent zero draws.
- A passing pair and a failing cross-pair can share a launch: accepted pairs do not establish universal determinism.
- A new renderer defect must first be reproduced in R4 at the same offset; any limit change needs a separate freeze and unseen launches.
- DX12 density and timeline hooks excluded from the imports (two conflict resolutions).
- Several imported determinism fixes act only under `-immersion_reference` ([N0_SOURCES.md](https://github.com/Murzinio/OGSR-R5/blob/0d2cff9f89b1e5c98ceb712d85cc23c11b48df30/docs/renderer/vulkan/N0_SOURCES.md)), so reference runs are not ordinary play.

## Failed attempts and lessons
- DX12 import source history: pre-render second-thread join added (`86b2bf8f6`), then reverted (`1ada29d5a`); reason not recorded.

## R4 reference checks worth retaining

The preview requires the explicit main-only diagnostic mode and must preserve unused PiP slots and inactive history. Accepted preview and full pairs have separate populations. Replay rows include the initial ten flashes, so the actor and camera portal samples are offset from the measured play indices. A wrong sector or changed view word failed the route control. Keep whole failed pairs even if route and images pass. The two crow failures establish a transform change and missing caster rows, without isolating the cause. Visibility and render scheduling remain hypotheses for a controlled trace. Calibrated image maxima use only accepted comparisons with the original DX12 ceiling; supplying a new holdout or extending frame exceptions requires a separately signed freeze.

Source credit — GPT-6.3 Astra (Codex, high reasoning); original DX12 contributors credited in the N0 source index. [N0.md, lines 24–59](https://github.com/Murzinio/OGSR-R5/blob/r5-vulkan-n7-freeze-20261231/docs/renderer/vulkan/N0.md#L24-L59) [N0.md, lines 66–94](https://github.com/Murzinio/OGSR-R5/blob/r5-vulkan-n7-freeze-20261231/docs/renderer/vulkan/N0.md#L66-L94)
