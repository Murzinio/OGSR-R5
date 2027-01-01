# R5 code map

Author — GPT-6.2 Sol (gpt-6.2-sol, Codex) and gpt-6.3-astra · 29 December 2026
DX12 snapshot refresh — GPT-6.2 Sol (gpt-6.2-sol, Codex) · 30 December 2026
Step 6 refresh — GPT-6.2 Sol (Codex) · 31 December 2026
End-of-6b single-index update — Muse Wonder (muse-wonder-1.0, Muse Code) · 31 December 2026
Index-v2 refresh — Muse Wonder (muse-wonder-1.0, Muse Code) · 31 December 2026
Index-v3 single-CSV update — Mistral Vibe (mistral-5-0-flash, T3 Code) · 1 January 2027
AI-Model: gpt-6.2-sol
AI-Model: mistral-5-0-flash

The DX12 and Vulkan snapshots are the **Step 6b comment batches on Step 5** listed below. The common strip is a separate fixed main pin. R4 remains the default.

**Description coverage** — [CODE-INDEX.csv](CODE-INDEX.csv) is the single public code-description index with exactly five columns: `path`, `backend`, `new or changed`, `description`, `author`. Empty descriptions and missing bylines remain visible for review; no second descriptions CSV or public exceptions CSV is used. The table below reports row, description, and byline counts at the listed pins; regenerate after any credits refresh and verify byte-for-byte equality with `--check`.

## Start here

| Task | R5 DX12 | R5 Vulkan |
|---|---|---|
| Startup and frame lifetime | [Device and queue](https://github.com/Murzinio/OGSR-R5/blob/33a51cd47a319d6c946d40403a7876a454ee3c3f/ogsr_engine/Layers/xrRenderDX10/r5_device.cpp), [frame slots](https://github.com/Murzinio/OGSR-R5/blob/33a51cd47a319d6c946d40403a7876a454ee3c3f/ogsr_engine/Layers/xrRenderDX10/r5_native_frames.h) | [Collector device](https://github.com/Murzinio/OGSR-R5/blob/66a2d7097dcd62c5fb6d64c4e2c82eec475d0440/ogsr_engine/Layers/xrRenderPC_R4/vk_collect_renderer.h), [backend installation and submission](https://github.com/Murzinio/OGSR-R5/blob/66a2d7097dcd62c5fb6d64c4e2c82eec475d0440/ogsr_engine/Layers/xrRenderPC_R4/vk_level_backend.cpp), [module exports](https://github.com/Murzinio/OGSR-R5/blob/66a2d7097dcd62c5fb6d64c4e2c82eec475d0440/tools/renderer_research/nativevk/game/game.cpp) |
| Scene collection and interface | [R4 host traversal](https://github.com/Murzinio/OGSR-R5/blob/33a51cd47a319d6c946d40403a7876a454ee3c3f/ogsr_engine/Layers/xrRenderPC_R4/r4_R_render.cpp), [native frame recording](https://github.com/Murzinio/OGSR-R5/blob/33a51cd47a319d6c946d40403a7876a454ee3c3f/ogsr_engine/Layers/xrRenderDX10/r5_native_live.h) | [CPU collection](https://github.com/Murzinio/OGSR-R5/blob/66a2d7097dcd62c5fb6d64c4e2c82eec475d0440/ogsr_engine/Layers/xrRenderPC_R4/level_collect_render.cpp), [module ABI](https://github.com/Murzinio/OGSR-R5/blob/66a2d7097dcd62c5fb6d64c4e2c82eec475d0440/ogsr_engine/Include/vk_game_api.h) |
| Surfaces and actor geometry | [Surface pass](https://github.com/Murzinio/OGSR-R5/blob/33a51cd47a319d6c946d40403a7876a454ee3c3f/ogsr_engine/Layers/xrRenderDX10/r5_native_surface.h) | [Resident level data](https://github.com/Murzinio/OGSR-R5/blob/66a2d7097dcd62c5fb6d64c4e2c82eec475d0440/tools/renderer_research/nativevk/game/level_gpu.cpp) |
| Lighting and shadows | [Deferred pass](https://github.com/Murzinio/OGSR-R5/blob/33a51cd47a319d6c946d40403a7876a454ee3c3f/ogsr_engine/Layers/xrRenderDX10/r5_native_deferred.h), [shadow pass](https://github.com/Murzinio/OGSR-R5/blob/33a51cd47a319d6c946d40403a7876a454ee3c3f/ogsr_engine/Layers/xrRenderDX10/r5_native_shadow_pass.h) | [Lighting stage](https://github.com/Murzinio/OGSR-R5/blob/66a2d7097dcd62c5fb6d64c4e2c82eec475d0440/tools/renderer_research/nativevk/game/light_stage.cpp), [sun shadows](https://github.com/Murzinio/OGSR-R5/blob/66a2d7097dcd62c5fb6d64c4e2c82eec475d0440/tools/renderer_research/nativevk/game/sun_shadow.cpp) |
| Forward passes and blending | [Forward draws](https://github.com/Murzinio/OGSR-R5/blob/33a51cd47a319d6c946d40403a7876a454ee3c3f/ogsr_engine/Layers/xrRenderDX10/r5_native_forward.h), [transparency](https://github.com/Murzinio/OGSR-R5/blob/33a51cd47a319d6c946d40403a7876a454ee3c3f/ogsr_engine/Layers/xrRenderDX10/r5_native_transparent.h) | [Forward draws](https://github.com/Murzinio/OGSR-R5/blob/66a2d7097dcd62c5fb6d64c4e2c82eec475d0440/tools/renderer_research/nativevk/game/forward.cpp), [transparency](https://github.com/Murzinio/OGSR-R5/blob/66a2d7097dcd62c5fb6d64c4e2c82eec475d0440/tools/renderer_research/nativevk/game/transparent.cpp) |
| Post-processing, UI and display | [Post process](https://github.com/Murzinio/OGSR-R5/blob/33a51cd47a319d6c946d40403a7876a454ee3c3f/ogsr_engine/Layers/xrRenderDX10/r5_native_post_pp.h), [native UI](https://github.com/Murzinio/OGSR-R5/blob/33a51cd47a319d6c946d40403a7876a454ee3c3f/ogsr_engine/Layers/xrRenderDX10/r5_native_ui.h), [fullscreen composition](https://github.com/Murzinio/OGSR-R5/blob/33a51cd47a319d6c946d40403a7876a454ee3c3f/ogsr_engine/Layers/xrRenderDX10/r5_compose.cpp) | [UI capture](https://github.com/Murzinio/OGSR-R5/blob/66a2d7097dcd62c5fb6d64c4e2c82eec475d0440/ogsr_engine/Layers/xrRenderPC_R4/vk_ui.cpp), [display chain](https://github.com/Murzinio/OGSR-R5/blob/66a2d7097dcd62c5fb6d64c4e2c82eec475d0440/tools/renderer_research/nativevk/game/display_chain.cpp) |
| Shader inputs and build entry | [Shader manifest](https://github.com/Murzinio/OGSR-R5/blob/33a51cd47a319d6c946d40403a7876a454ee3c3f/ogsr_engine/xr_3da/r5_shaders.txt) | [Module build and shader inputs](https://github.com/Murzinio/OGSR-R5/blob/66a2d7097dcd62c5fb6d64c4e2c82eec475d0440/tools/renderer_research/nativevk/yard/CMakeLists.txt) |
| Tests and replay | [Engine CPU suite](https://github.com/Murzinio/OGSR-R5/blob/33a51cd47a319d6c946d40403a7876a454ee3c3f/tests/run_tests.cmd), [replay contract](https://github.com/Murzinio/OGSR-R5/blob/b2a621e347978587fe9829620ee239c383684628/tools/immersion_test/CONTRACT.md) | [Engine CPU suite](https://github.com/Murzinio/OGSR-R5/blob/66a2d7097dcd62c5fb6d64c4e2c82eec475d0440/tests/run_tests.cmd), [offscreen harnesses](https://github.com/Murzinio/OGSR-R5/blob/66a2d7097dcd62c5fb6d64c4e2c82eec475d0440/tools/renderer_research/nativevk/offscreen/CMakeLists.txt) |

The Vulkan game module lives under `tools/renderer_research/nativevk/game/`. The `renderer_r5_vk` target identifies the shipping module inputs. That tree also contains shader generators and probes. The common tree provides [reference replay](https://github.com/Murzinio/OGSR-R5/blob/b2a621e347978587fe9829620ee239c383684628/ogsr_engine/xrGame/ImmersionReplay.cpp), [background window mode](https://github.com/Murzinio/OGSR-R5/blob/b2a621e347978587fe9829620ee239c383684628/ogsr_engine/Include/window_mode.h), and [R4 presentation and replay boundaries](https://github.com/Murzinio/OGSR-R5/blob/b2a621e347978587fe9829620ee239c383684628/ogsr_engine/Layers/xrRenderPC_R4/r4.cpp).

## Read the single CSV

Every added or modified path has one row per applicable backend, including documentation, vendor changes, tests and data; deleted paths and generator-created CSV output are excluded. `backend` identifies the DX12, Vulkan or main tree described by the row. `new or changed` is `new` for an added path and `changed` for a modified one. `description` comes from source comments at that pin: usually the file header, or an explicitly scoped contiguous comment immediately above a unique main type, namespace, function or shader-source declaration. Missing, ambiguous and non-adjacent anchors fail closed. No commit message, Git author, filename guess, same-stem header or arbitrary internal remark supplies a description.

`author` preserves source bylines and backend-proven public [CREDITS.csv](CREDITS.csv) credits: the credit's source commit must be an ancestor of the row pin, or its source blob must be byte-identical to the file blob at that pin. Roles and distinct identities are preserved; only proven duplicate display names are resolved. A Git commit author is never a fallback. The default credits input is `<repo>/docs/CREDITS.csv`; `--credits-csv` selects another public snapshot.

| Snapshot | Pin | New | Changed | Rows | Described | With byline | Without byline |
|---|---|---:|---:|---:|---:|---:|---:|
| [DX12](https://github.com/Murzinio/OGSR-R5/tree/33a51cd47a319d6c946d40403a7876a454ee3c3f/) | `33a51cd47a319d6c946d40403a7876a454ee3c3f` | 815 | 168 | 983 | 714 | 266 | 717 |
| [Vulkan](https://github.com/Murzinio/OGSR-R5/tree/66a2d7097dcd62c5fb6d64c4e2c82eec475d0440/) | `66a2d7097dcd62c5fb6d64c4e2c82eec475d0440` | 1,224 | 174 | 1,398 | 1,029 | 548 | 850 |
| [main](https://github.com/Murzinio/OGSR-R5/tree/b2a621e347978587fe9829620ee239c383684628/) | `b2a621e347978587fe9829620ee239c383684628` | 79 | 26 | 105 | 47 | 4 | 101 |
| **Total** | | **2,118** | **368** | **2,486** | **1,790** | **818** | **1,668** |

The baseline is [OGSR 49d57a775](https://github.com/Murzinio/OGSR-R5/tree/49d57a77563bdaa5ea3a8f43aa73673e3ad489e5/). Historical probes and dashboard artifacts remain indexed at their pinned revisions.

### Refresh and verify

From the public clone root, regenerate and verify with:

```text
python tools/generate_code_index.py --repo <repo> --out docs/CODE-INDEX.csv
python tools/generate_code_index.py --repo <repo> --out docs/CODE-INDEX.csv --check
python tools/generate_code_index.py --selftest
python -m unittest discover -s tests
```

The generator defaults use the published renderer heads. Regenerate the CSV after any credits refresh; pin overrides use `--upstream <sha> --main <sha> --dx12 <sha> --vulkan <sha>`. `--credits-csv` may select another public credits snapshot. Run `--check` and require byte-for-byte equality. See the [documentation index](INDEX.md) and [generator regression tests](../tests/test_generate_code_index.py).

## Historical source index and acceptance evidence

The earlier source index scanned filenames, includes, backend symbols, changed lines and untracked files. It listed 747 DX12 and 791 Vulkan files at its own snapshots. Its Gaps section records excluded and unmatched files. Resolve its historical Vulkan entries against the Vulkan research tree used for that read-only scan. The DX12 edition does not supply their path base. Marker-based classification could miss a file without an R5 marker, and renderer changes without an explicit marker needed dependency review. The current CSV starts with the complete Git diff and leaves unsupported descriptions empty. Historical research files and R4 diagnostic probes have no implied shipping status. [Archived source index](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/R5_SOURCE_INDEX.md) · [Gaps and exclusions](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/R5_SOURCE_INDEX.md#gaps-and-exclusions)

**Archived source index credits** — Claude Haiku 5.5 (claude-haiku-5-5), 21 December 2026. Coverage and classification updates by GPT-6.3 Astra (Codex), 21 December 2026.

- DX12 N8 closed at **36/36**. The owner played t2 and the final t3 package received the six-fix follow-up checks. The archived scope and failed rows apply to those builds. One m1 quickload frame measured **504 ms** against a **500 ms** limit. The final package's native-only HDR readiness had no verdict, and the assessed output was SDR. The archive preserves the debug-layer findings, overlay follow-up and untested actions. [DX12 acceptance and failed rows](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/N8_M4.md#failed-rows-and-gaps)
- Vulkan N7 M4 passed with **32/36 Cordon checks complete**. The owner session was about nine minutes against a 20–30 minute route. The record leaves unsupported action claims open and records the save thumbnail and distant portal cover omissions. See the evidence before reusing a result on another level or build. [Vulkan closure](https://github.com/Murzinio/OGSR-R5/blob/0d2cff9f89b1e5c98ceb712d85cc23c11b48df30/docs/renderer/vulkan/N7_CLOSED.md) · [V6 limits](https://github.com/Murzinio/OGSR-R5/blob/0d2cff9f89b1e5c98ceb712d85cc23c11b48df30/docs/renderer/vulkan/N7_V6_LIMITS.md)
