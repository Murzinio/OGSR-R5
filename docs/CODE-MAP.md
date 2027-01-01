# R5 code map

Author — GPT-6.2 Sol (gpt-6.2-sol, Codex) and gpt-6.3-astra · 29 December 2026
DX12 snapshot refresh — GPT-6.2 Sol (gpt-6.2-sol, Codex) · 30 December 2026
Step 6 refresh — GPT-6.2 Sol (Codex) · 31 December 2026
End-of-6b single-index update — Muse Wonder (muse-wonder-1.0, Muse Code) · 31 December 2026
Index-v2 refresh — Muse Wonder (muse-wonder-1.0, Muse Code) · 31 December 2026
Index-v3 single-CSV update — Mistral Vibe (mistral-5-0-flash, T3 Code) · 1 January 2027
Joined-tree update — Claude Sonnet 5.6 (claude-sonnet-5-6), 1 January 2027
AI-Model: gpt-6.2-sol
AI-Model: mistral-5-0-flash

R4, R5 DX12 and R5 Vulkan are in one source tree. One scene collection feeds both R5 renderers and their GPU parts are separate ([Architecture](ARCHITECTURE.md)). R4 remains the default. The links below are to files in this tree.

**Description coverage** — [CODE-INDEX.csv](CODE-INDEX.csv) is the single public code-description index with exactly five columns: `path`, `backend`, `new or changed`, `description`, `author`. Empty descriptions and missing bylines remain visible for review; no second descriptions CSV or public exceptions CSV is used. The table below reports row, description, and byline counts at the listed pins; regenerate after any credits refresh and verify byte-for-byte equality with `--check`.

## Start here

Shared by both R5 renderers:

| Task | Files |
|---|---|
| Boundary and rules | [Backend interface](../ogsr_engine/Include/level_backend.h), [rules that differ](../ogsr_engine/Include/level_rules.h) |
| Scene collection | [Traversal and harvest](../ogsr_engine/Layers/xrRenderPC_R4/level_collect_dsgraph.cpp), [load hooks](../ogsr_engine/Layers/xrRenderPC_R4/level_collect_load.cpp), `level_*_bridge.h` in [xrRenderPC_R4](../ogsr_engine/Layers/xrRenderPC_R4/) |
| Start-up and saved choice | [Selection](../ogsr_engine/Include/renderer_selection.h), [Vulkan options](../ogsr_engine/Include/vk_startup_options.h), [saved setting](../ogsr_engine/Include/renderer_setting.h), [renderer attach](../ogsr_engine/xr_3da/EngineAPI.cpp) |
| Tests and replay | [Unit suite](../tests/run_tests.cmd), [VK_TEST](../tests/side.h), [replay contract](../tools/immersion_test/CONTRACT.md) |

Per renderer:

| Task | R5 DX12 | R5 Vulkan |
|---|---|---|
| Startup and frame lifetime | [Device and queue](../ogsr_engine/Layers/xrRenderDX10/r5_device.cpp), [frame slots](../ogsr_engine/Layers/xrRenderDX10/r5_native_frames.h) | [Collector device](../ogsr_engine/Layers/xrRenderPC_R4/vk_collect_renderer.h), [backend installation and submission](../ogsr_engine/Layers/xrRenderPC_R4/vk_level_backend.cpp), [module exports](../tools/renderer_research/nativevk/game/game.cpp) |
| Frame collection and recording | [Frame branch](../ogsr_engine/Layers/xrRenderPC_R4/r4_R_render.cpp), [backend](../ogsr_engine/Layers/xrRenderPC_R4/dx12_level_backend.cpp), [native frame recording](../ogsr_engine/Layers/xrRenderDX10/r5_native_live.h) | [Frame collection](../ogsr_engine/Layers/xrRenderPC_R4/level_collect_render.cpp), [module ABI](../ogsr_engine/Include/vk_game_api.h) |
| Surfaces and actor geometry | [Surface pass](../ogsr_engine/Layers/xrRenderDX10/r5_native_surface.h) | [Resident level data](../tools/renderer_research/nativevk/game/level_gpu.cpp) |
| Lighting and shadows | [Deferred pass](../ogsr_engine/Layers/xrRenderDX10/r5_native_deferred.h), [shadow pass](../ogsr_engine/Layers/xrRenderDX10/r5_native_shadow_pass.h) | [Lighting stage](../tools/renderer_research/nativevk/game/light_stage.cpp), [sun shadows](../tools/renderer_research/nativevk/game/sun_shadow.cpp) |
| Forward passes and blending | [Forward draws](../ogsr_engine/Layers/xrRenderDX10/r5_native_forward.h), [transparency](../ogsr_engine/Layers/xrRenderDX10/r5_native_transparent.h) | [Forward draws](../tools/renderer_research/nativevk/game/forward.cpp), [transparency](../tools/renderer_research/nativevk/game/transparent.cpp) |
| Post-processing, UI and display | [Post process](../ogsr_engine/Layers/xrRenderDX10/r5_native_post_pp.h), [native UI](../ogsr_engine/Layers/xrRenderDX10/r5_native_ui.h), [fullscreen composition](../ogsr_engine/Layers/xrRenderDX10/r5_compose.cpp) | [UI capture](../ogsr_engine/Layers/xrRenderPC_R4/vk_ui.cpp), [display chain](../tools/renderer_research/nativevk/game/display_chain.cpp) |
| Shader inputs and build entry | [Shader manifest](../ogsr_engine/xr_3da/r5_shaders.txt), [pack build and check](../tools/r5_shaders/make.cmd) | [Module build and shader inputs](../tools/renderer_research/nativevk/yard/CMakeLists.txt) |
| Offline checks | [native12 replay](../tools/renderer_research/native12/README.md) | [Offscreen harnesses](../tools/renderer_research/nativevk/offscreen/CMakeLists.txt) |

The Vulkan game module lives under `tools/renderer_research/nativevk/game/`. The `renderer_r5_vk` target identifies the shipping module inputs. That tree also contains shader generators and probes. Shared files outside the collection include [reference replay](../ogsr_engine/xrGame/ImmersionReplay.cpp), [background window mode](../ogsr_engine/Include/window_mode.h) and [R4 presentation and replay boundaries](../ogsr_engine/Layers/xrRenderPC_R4/r4.cpp).

## Read the single CSV

Every added or modified path has one row per applicable backend, including documentation, vendor changes, tests and data; deleted paths and generator-created CSV output are excluded. `backend` identifies the tree the row describes: `main` is the joined tree, `DX12` and `Vulkan` are the older separate branches, kept as history. A file of the joined tree has its current description in the `main` row. `new or changed` is `new` for an added path and `changed` for a modified one. `description` comes from source comments at that pin: usually the file header, or an explicitly scoped contiguous comment immediately above a unique main type, namespace, function or shader-source declaration. Missing, ambiguous and non-adjacent anchors fail closed. No commit message, Git author, filename guess, same-stem header or arbitrary internal remark supplies a description.

`author` preserves source bylines and backend-proven public [CREDITS.csv](CREDITS.csv) credits: the credit's source commit must be an ancestor of the row pin, or its source blob must be byte-identical to the file blob at that pin. Roles and distinct identities are preserved; only proven duplicate display names are resolved. A Git commit author is never a fallback. The default credits input is `<repo>/docs/CREDITS.csv`; `--credits-csv` selects another public snapshot.

| Snapshot | Pin | New | Changed | Rows | Described | With byline | Without byline |
|---|---|---:|---:|---:|---:|---:|---:|
| [main, joined tree](https://github.com/Murzinio/OGSR-R5/tree/8d150e650a3e0451b94a9bbad5df9c1b19e25a4c/) | `8d150e650a3e0451b94a9bbad5df9c1b19e25a4c` | 1,602 | 216 | 1,818 | 1,165 | 668 | 1,150 |
| [DX12, history](https://github.com/Murzinio/OGSR-R5/tree/33a51cd47a319d6c946d40403a7876a454ee3c3f/) | `33a51cd47a319d6c946d40403a7876a454ee3c3f` | 815 | 168 | 983 | 714 | 266 | 717 |
| [Vulkan, history](https://github.com/Murzinio/OGSR-R5/tree/66a2d7097dcd62c5fb6d64c4e2c82eec475d0440/) | `66a2d7097dcd62c5fb6d64c4e2c82eec475d0440` | 1,224 | 174 | 1,398 | 1,029 | 548 | 850 |
| **Total** | | **3,641** | **558** | **4,199** | **2,908** | **1,482** | **2,717** |

The baseline is [OGSR 49d57a775](https://github.com/Murzinio/OGSR-R5/tree/49d57a77563bdaa5ea3a8f43aa73673e3ad489e5/). Historical probes and dashboard artifacts remain indexed at their pinned revisions.

### Refresh and verify

From the public clone root, regenerate and verify with:

```text
python tools/generate_code_index.py --repo <repo> --out docs/CODE-INDEX.csv --main 8d150e650a3e0451b94a9bbad5df9c1b19e25a4c
python tools/generate_code_index.py --repo <repo> --out docs/CODE-INDEX.csv --main 8d150e650a3e0451b94a9bbad5df9c1b19e25a4c --check
python tools/generate_code_index.py --selftest
python -m unittest discover -s tests
```

The generator defaults are the heads of the older branches and an early `main`, so `--main` names the joined tree. Move that pin when the code changes. Regenerate the CSV after any credits refresh; pin overrides use `--upstream <sha> --main <sha> --dx12 <sha> --vulkan <sha>`. `--credits-csv` may select another public credits snapshot. Run `--check` and require byte-for-byte equality. See the [documentation index](INDEX.md) and [generator regression tests](../tests/test_generate_code_index.py).

## Historical source index and acceptance evidence

The earlier source index scanned filenames, includes, backend symbols, changed lines and untracked files. It listed 747 DX12 and 791 Vulkan files at its own snapshots. Its Gaps section records excluded and unmatched files. Resolve its historical Vulkan entries against the Vulkan research tree used for that read-only scan. The DX12 edition does not supply their path base. Marker-based classification could miss a file without an R5 marker, and renderer changes without an explicit marker needed dependency review. The current CSV starts with the complete Git diff and leaves unsupported descriptions empty. Historical research files and R4 diagnostic probes have no implied shipping status. [Archived source index](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/R5_SOURCE_INDEX.md) · [Gaps and exclusions](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/R5_SOURCE_INDEX.md#gaps-and-exclusions)

**Archived source index credits** — Claude Haiku 5.5 (claude-haiku-5-5), 21 December 2026. Coverage and classification updates by GPT-6.3 Astra (Codex), 21 December 2026.

- DX12 N8 closed at **36/36**. The owner played t2 and the final t3 package received the six-fix follow-up checks. The archived scope and failed rows apply to those builds. One m1 quickload frame measured **504 ms** against a **500 ms** limit. The final package's native-only HDR readiness had no verdict, and the assessed output was SDR. The archive preserves the debug-layer findings, overlay follow-up and untested actions. [DX12 acceptance and failed rows](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/N8_M4.md#failed-rows-and-gaps)
- Vulkan N7 M4 passed with **32/36 Cordon checks complete**. The owner session was about nine minutes against a 20–30 minute route. The record leaves unsupported action claims open and records the save thumbnail and distant portal cover omissions. See the evidence before reusing a result on another level or build. [Vulkan closure](https://github.com/Murzinio/OGSR-R5/blob/0d2cff9f89b1e5c98ceb712d85cc23c11b48df30/docs/renderer/vulkan/N7_CLOSED.md) · [V6 limits](https://github.com/Murzinio/OGSR-R5/blob/0d2cff9f89b1e5c98ceb712d85cc23c11b48df30/docs/renderer/vulkan/N7_V6_LIMITS.md)
