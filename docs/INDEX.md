# R5 documentation

Index-v3 single-CSV update — Mistral Vibe (mistral-5-0-flash, T3 Code) · 1 January 2027
AI-Model: mistral-5-0-flash

## Start here

| I want to | Read |
| --- | --- |
| Check renderer status and owner-approval gates | [Dashboard](https://murzinio.github.io/OGSR-R5/) · [Roadmap](ROADMAP.md) · [Plan for combining the renderers](COMBINE_PLAN.md) · [Dashboard data](dashboard/progress.json) |
| Understand the engine and trace code | [Architecture](ARCHITECTURE.md) · [Code map](CODE-MAP.md) · [Code index](CODE-INDEX.csv) · [Differences from OGSR](DIFFERENCES_FROM_OGSR.md) |
| Build, run controls or diagnose graphics | [Build](BUILD.md) · [Test](TEST.md) · [Tool catalog](TOOLS.md) · [Graphics diagnostics](guides/GRAPHICS_TOOLS.md) |
| Find project instructions and license terms | [Project guide](../CLAUDE.md) · [Agent instructions](../AGENTS.md) · [Rules](RULES.md) · [License](../LICENSE.md) |
| Verify a result or trace a contribution | [Evidence](EVIDENCE.md) · [Credits](CREDITS.md) · [Credits data](CREDITS.csv) |

## Single code index

[CODE-INDEX.csv](CODE-INDEX.csv) is the single public code-description index. Its exact five columns are `path`, `backend`, `new or changed`, `description`, `author`. Empty descriptions and missing bylines remain visible for review; no second descriptions CSV or public exceptions CSV is used. See the [code map](CODE-MAP.md) for pinned snapshot counts and source evidence.

The headers-tools review accepted **69 header-extraction holds** (**37 DX12**, **32 Vulkan**): outside the assigned roster, protected docstrings, line-sensitive sources, ambiguous headers/credits, and overlap with a reviewed correction. Reasons overlap, so category counts are not additive. These holds are a subset of the empty description cells in [CODE-INDEX.csv](CODE-INDEX.csv), not the total empty-cell count.

The [generator](../tools/generate_code_index.py) reads public `docs/CREDITS.csv` by default; `--credits-csv` selects another public snapshot. It never infers an author from Git commit authorship. The published renderer heads are the defaults. Regenerate the CSV after any credits refresh and verify byte-for-byte equality with `--check`. Pin overrides use `--upstream <sha> --main <sha> --dx12 <sha> --vulkan <sha>`.

From the public clone root, regenerate and verify with:

```text
python tools/generate_code_index.py --repo <repo> --out docs/CODE-INDEX.csv
python tools/generate_code_index.py --repo <repo> --out docs/CODE-INDEX.csv --check
python tools/generate_code_index.py --selftest
python -m unittest discover -s tests
```

Regression tests: [tests/test_generate_code_index.py](../tests/test_generate_code_index.py).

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

Original index by GPT-6.3 Astra (Codex). Migration update by GPT-6.2 Sol (Codex).
