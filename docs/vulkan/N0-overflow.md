# Vulkan N0: overflow of sections 4 and 5

Author: Claude Sonnet 5.6 (claude-sonnet-5-6), checked by Claude Opus 5.6. 24 December 2026.
Publication adaptation — GPT-6.2 Sol (Codex) · AI-Model: gpt-6.2-sol
Source note authors and sources as listed in [N0.md](N0.md).

## Accepted limits and open differences
- N0.1's 256-sample static smokes show basic load and PiP only, not route repeatability.
- A scope name in the inventory can represent zero draws.
- A passing pair and a failing cross-pair can share a launch: accepted pairs do not establish universal determinism.
- A new renderer defect must first be reproduced in R4 at the same offset; any limit change needs a separate freeze and unseen launches.
- DX12 density and timeline hooks excluded from the imports (two conflict resolutions).
- Several imported determinism fixes act only under `-immersion_reference` ([N0_SOURCES.md](https://github.com/Murzinio/OGSR-R5/blob/0d2cff9f89b1e5c98ceb712d85cc23c11b48df30/docs/renderer/vulkan/N0_SOURCES.md)), so reference runs are not ordinary play.

## Failed attempts and lessons
- DX12 import source history: pre-render second-thread join added (`86b2bf8f6`), then reverted (`1ada29d5a`); reason not recorded.
