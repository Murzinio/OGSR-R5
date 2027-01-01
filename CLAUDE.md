# OGSR R5 contributor guide

Author — GPT-6.2 Sol (Codex) · AI-Model: gpt-6.2-sol

Prior guidance — NVIDIA Nemotron 3 Ultra (OpenRouter, openrouter/nvidia/nemotron-3-ultra-550b-a55b:free), GPT-6.3 Astra (Codex), GPT-6.1 Terra (Codex), and Claude Opus 5.6 (Claude Code).

Joined-tree update — Claude Sonnet 5.6 (claude-sonnet-5-6), 1 January 2027.

Work on the assigned revision of OGSR R5 for vanilla Shadow of Chernobyl 1.0006. One source tree and one `xrEngine.exe` hold three renderers. R4 is the default D3D11 renderer and comparison control. Engine sources are in `ogsr_engine/`, with assets in `Game/`.

Historical editions — [DX12 contributor guide at the published engine pin](https://github.com/Murzinio/OGSR-R5/blob/744033b953fa9f7814867f3503378d6342826d47/CLAUDE.md) (its storage paragraph at line 26 is the only change since the DX12 freeze) · [Vulkan contributor guide at its exact freeze](https://github.com/Murzinio/OGSR-R5/blob/r5-vulkan-n7-freeze-20261231/CLAUDE.md).

## Renderers

The renderer is chosen once, at start. Asking for two renderers stops with an error, never a silent fallback.

| Renderer | Switch | GPU code |
|---|---|---|
| R4 (Direct3D 11) | none (default), `-r4` or `-renderer renderer_r4` | `ogsr_engine/Layers/xrRenderPC_R4`, `xrRenderDX10` |
| R5 DX12, native | `-r5_native` or `-renderer renderer_r5_native` | `ogsr_engine/Layers/xrRenderDX10/r5_*` |
| R5 DX12, translated (D3D11On12) | `-r5` or `-renderer renderer_r5` | as above |
| R5 Vulkan | `-renderer_r5_vk` | module `renderer_r5_vk.dll`, sources in `tools/renderer_research/nativevk` |

With no renderer switch, the saved `renderer` setting (console command and video options, `ogsr_engine/Include/renderer_setting.h`) decides, else R4. Comparison launchers pass `-r4` so the setting cannot change them.

Vulkan gameplay also needs `-start server(...)` or `-load <save>`; [Start-VulkanCollect.ps1](tools/vulkan_research/Start-VulkanCollect.ps1) shows the full switch list of a collected run. On R4 and DX12, diagnostic switches (`-r4_*`, `-r5_*`, `-level_*` outside the release list) are ignored without `-r5_diag`, except the R4 comparison options `-r4_reference_pose`, `-r4_still_wind`, `-r4_no_grass` and `-r4_no_emissive`, which the start-up reads from the ungated command line. Vulkan has no such gate for its own `-vk_*` switches, and `r5_diag_gate.h` lists the shared diagnostics a Vulkan run sees without it. Selection is in `ogsr_engine/Include/renderer_selection.h` and `vk_startup_options.h`.

## Building the Vulkan module

The engine build (`Engine.sln`) does not build it. With the Vulkan SDK installed:

```bat
cmake -S tools/renderer_research -B <build dir> -A x64 -DRESEARCH_VULKAN=ON
cmake --build <build dir> --config Release --target renderer_r5_vk
copy <build dir>\nativevk\yard\Release\renderer_r5_vk.dll bin_x64
```

The CI steps are in [push.yml](.github/workflows/push.yml). Keep the module and the engine from matching revisions.

## Scene collection

One collection feeds both R5 renderers. GPU code is never shared between them.

| Part | Where |
|---|---|
| Scene traversal | `ogsr_engine/Layers/xrRenderPC_R4/level_collect_dsgraph.cpp` |
| Bridges and loaders | `ogsr_engine/Layers/xrRenderPC_R4/level_*_bridge.h`, `level_*_loader.h` |
| Portable frame data and rules | `ogsr_engine/Include/level_*.h` |
| Backend selection | `ogsr_engine/Include/level_backend.h`; `dx12_level_backend.cpp`, `vk_level_backend.cpp` |
| Per-renderer input limits | `ogsr_engine/Include/level_rules.h`: DX12's by default, Vulkan's once Vulkan is selected (each module has its own flag) |
| Shader text | DX12 `ogsr_engine/Include/level_*_shader.h`; Vulkan copies where they differ in `tools/renderer_research/nativevk/game/n7_hlsl` |

`level_backend::collecting()` is true for both R5 backends; `level_backend::vulkan()` only for Vulkan. A test of `g_current_renderer == 5` that leads to D3D12 code must also exclude Vulkan (`!vk_game::selected`).

## Start here

- Read the [handoff](docs/HANDOFF.md) and [shared roadmap](https://github.com/Murzinio/OGSR-R5/blob/main/docs/ROADMAP.md) for scope and approvals.
- Use [Build](https://github.com/Murzinio/OGSR-R5/blob/main/docs/BUILD.md) and [Test](https://github.com/Murzinio/OGSR-R5/blob/main/docs/TEST.md). Build the engine with the Windows x64 MSVC solution. The DX12 shader pack has its own compile-and-check path (`tools/r5_shaders/make.cmd`), and the Vulkan module its own CMake build (above). Unit tests: `tests\run_tests.cmd`; a case that checks Vulkan behaviour is declared with `VK_TEST` (`tests/side.h`). Pipeline timing is device work. Review the dependency reset before using it, and keep builds outside cloud-synced folders.
- Trace ownership through [Architecture](https://github.com/Murzinio/OGSR-R5/blob/main/docs/ARCHITECTURE.md) and [Code map](https://github.com/Murzinio/OGSR-R5/blob/main/docs/CODE-MAP.md). Use [Rules](https://github.com/Murzinio/OGSR-R5/blob/main/docs/RULES.md) and [Evidence](https://github.com/Murzinio/OGSR-R5/blob/main/docs/EVIDENCE.md) before changing an invariant or citing a result.
- Read the latest phase records, [DX12](https://github.com/Murzinio/OGSR-R5/blob/main/docs/dx12/N8.md) and [Vulkan](https://github.com/Murzinio/OGSR-R5/blob/main/docs/vulkan/N7.md), for accepted scope and failed controls. Use PIX for approved DX12 captures, RenderDoc for approved Vulkan captures and the native D3D11 R4 reference. Use the [graphics guide](https://github.com/Murzinio/OGSR-R5/blob/main/docs/guides/GRAPHICS_TOOLS.md) and [tool index](https://github.com/Murzinio/OGSR-R5/blob/main/docs/TOOLS.md) for diagnostics.

## Shared Windows host policy

These rules apply to work on the project owner's shared host. Build requirements are in [BUILD.md](https://github.com/Murzinio/OGSR-R5/blob/main/docs/BUILD.md).

- Use PowerShell 7. Use D: or E: under `BzExcluded/R5` for builds, active installs and hot output. Put each run in `R5-Scratch/RENDERER/unique-run` beneath that root, with `RENDERER` set to DX12 or Vulkan. Set `TMP` and `TEMP` to that run’s scratch and clean only your own disposable output after the run. Keep C: free of R5 staging and avoid new drive-root paths or aliases. Store retained evidence on V: under `BzExcluded/R5-Archive/RENDERER`. Verify SHA-256 hashes and replay paths before retiring staged copies. Preserve shared and active evidence, saves and live dependencies, and keep source, saves and records backed up outside excluded storage. Reuse an existing verified short junction only when command length requires it.
- On the shared host use the canonical `Join-Path $HOME 'agent-mutex/Invoke-AgentMutex.ps1'` helper. Inspect `-Status` and `-Queue`. Queue each game, GPU, WARP, capture, GPU replay, benchmark or focus test with `-Owner 'R5 / task' -WaitSeconds 600 -Run { ... }`. Respect busy and Manual reservations. A timeout leaves the run pending. Keep builds, CPU-only checks, preparation and analysis outside the lease. Check for existing game or debugger processes inside it. Wait for every child and finish cleanup before releasing it. Release between separate runs. Use a single lock if the runner queues itself.
- The approved game harness is for vanilla OGSR on Cordon only. It supplies `-bg_window` and sets `RTSSHooksCompatibility=0` in the game child environment only. Preserve the desktop foreground and existing RTSS configuration. Use the approved harness with no direct engine launch or focus and window-input injection. See [the matched-check procedure](https://github.com/Murzinio/OGSR-R5/blob/main/docs/TEST.md#cordon-matched-checks).
- Carry the storage and cleanup rules into launchers, worker briefs and handoffs. Owner playtest kits are off limits, including reads and cleanup.

## Changes and evidence

Keep renderer changes and general OGSR changes identifiable. For a general OGSR change, add its reason beside the code and a row in [DIFFERENCES_FROM_OGSR.md](https://github.com/Murzinio/OGSR-R5/blob/main/docs/DIFFERENCES_FROM_OGSR.md) in the same commit. Preserve original credits and use visible model bylines for AI-authored docs. Record source pins, controls, failures and limitations with results. Keep private assets, logs and raw captures out of Git.

- Keep documentation in plain English. Translate descriptive Polish or Russian comments when editing them. Verify console names, defaults and ranges against the renderer console registration and cite source locations. Mark unverified claims as such.
- Credit each contributing model by exact model name in a visible document byline. Keep original credit when revising text. Shared contracts require coordination across both backends and independent branch-specific evidence.
- Keep accepted and provisional evidence separate. Retain negative controls, revision and executable identity, narrow acceptance limits and review dispositions. Follow the current approval and checkpoint rules before launching tests, assigning work or publishing.
