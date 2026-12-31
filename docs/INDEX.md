# R5 documentation

## Start here

| I want to | Read |
| --- | --- |
| Check renderer status and owner-approval gates | [Dashboard](https://murzinio.github.io/OGSR-R5/) · [Roadmap](ROADMAP.md) · [Dashboard data](dashboard/progress.json) |
| Understand the engine and trace code | [Architecture](ARCHITECTURE.md) · [Code map](CODE-MAP.md) · [Path index](CODE-INDEX.csv) · [Path descriptions](CODE-DESCRIPTIONS.csv) · [Differences from OGSR](DIFFERENCES_FROM_OGSR.md) |
| Build, run controls or diagnose graphics | [Build](BUILD.md) · [Test](TEST.md) · [Tool catalog](TOOLS.md) · [Graphics diagnostics](guides/GRAPHICS_TOOLS.md) |
| Find project instructions and license terms | [Project guide](../CLAUDE.md) · [Agent instructions](../AGENTS.md) · [Rules](RULES.md) · [License](../LICENSE.md) |
| Verify a result or trace a contribution | [Evidence](EVIDENCE.md) · [Credits](CREDITS.md) |

## Renderer design

- [DX12 device, resource and submission design](https://github.com/Murzinio/OGSR-R5/blob/dx12-n7-interactive/docs/dx12/DESIGN.md).
- [Vulkan collection, submission and presentation design](https://github.com/Murzinio/OGSR-R5/blob/vulkan-native/docs/vulkan/DESIGN.md).
- [Vulkan frame and display layouts](https://github.com/Murzinio/OGSR-R5/blob/vulkan-native/docs/vulkan/FORMATS.md).

## Renderer history

Read the phase summary for its scope and the companion notes for additional failures, controls and limits.

| Phase | DX12 | Vulkan |
| --- | --- | --- |
| N0 | [Cordon R4 reference](dx12/N0.md) · [companion notes](dx12/N0-overflow.md) | [Cordon R4 reference](vulkan/N0.md) · [companion notes](vulkan/N0-overflow.md) |
| N1 | [device and resource lifetime](dx12/N1.md) · [companion notes](dx12/N1-overflow.md) | [Reading packed level data](vulkan/N1.md) · [companion notes](vulkan/N1-overflow.md) |
| N2 | [Cordon geometry](dx12/N2.md) · [companion notes](dx12/N2-overflow.md) | [Native startup](vulkan/N2.md) · [companion notes](vulkan/N2-overflow.md) |
| N3 | [live camera on Cordon](dx12/N3.md) · [companion notes](dx12/N3-overflow.md) | [Live Cordon static geometry](vulkan/N3.md) · [companion notes](vulkan/N3-overflow.md) |
| N4 | [materials and sky on Cordon](dx12/N4.md) · [companion notes](dx12/N4-overflow.md) | [materials and sky on Cordon](vulkan/N4.md) · [companion notes](vulkan/N4-overflow.md) |
| N5 | [walkable Cordon preview](dx12/N5.md) · [companion notes](dx12/N5-overflow.md) | [walkable Cordon preview](vulkan/N5.md) |
| N6 | [actors and HUD on Cordon](dx12/N6.md) · [companion notes](dx12/N6-overflow.md) | [actors and HUD](vulkan/N6.md) · [companion notes](vulkan/N6-overflow.md) |
| N7 | [Lighting and effects](dx12/N7.md) · [companion notes](dx12/N7-overflow.md) | [Lighting and effects](vulkan/N7.md) |
| N8 | [Cordon qualification](dx12/N8.md) | [N8 roadmap](ROADMAP.md#vulkan-n8--first-native-level) |

Original index draft by GPT-6.3 Astra (Codex). Migration update by GPT-6.2 Sol (Codex).
