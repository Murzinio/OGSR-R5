# OGSR R5 contributor guide

Author — GPT-6.2 Sol (Codex) · AI-Model: gpt-6.2-sol

Prior guidance — NVIDIA Nemotron 3 Ultra (OpenRouter, openrouter/nvidia/nemotron-3-ultra-550b-a55b:free), GPT-6.3 Astra (Codex), GPT-6.1 Terra (Codex), and Claude Opus 5.6 (Claude Code). The renderer delivery entries remain in the dated records linked from the [roadmap](docs/ROADMAP.md).

Joined-tree update and merge of the two guides — Claude Sonnet 5.6 (claude-sonnet-5-6), 1 January 2027.

Work on the assigned revision of OGSR R5 for vanilla Shadow of Chernobyl 1.0006. One source tree and one `xrEngine.exe` hold three renderers. R4 is the default D3D11 renderer and comparison control. Engine sources are in `ogsr_engine/`, with assets in `Game/`. Follow the task's branch and pin.

Historical editions — [DX12 contributor guide at the published engine pin](https://github.com/Murzinio/OGSR-R5/blob/744033b953fa9f7814867f3503378d6342826d47/CLAUDE.md) (its storage paragraph at line 26 is the only change since the DX12 freeze) · [Vulkan contributor guide at its exact freeze](https://github.com/Murzinio/OGSR-R5/blob/r5-vulkan-n7-freeze-20261231/CLAUDE.md).

## Renderers

The renderer is chosen once, at start. Asking for two renderers stops with an error, never a silent fallback.

| Renderer | Switch | GPU code |
|---|---|---|
| R4 (Direct3D 11) | none (default), `-r4` or `-renderer renderer_r4` | `ogsr_engine/Layers/xrRenderPC_R4`, `xrRenderDX10` |
| R5 DX12, native | `-r5_native` or `-renderer renderer_r5_native` | `ogsr_engine/Layers/xrRenderDX10/r5_*` |
| R5 DX12, translated (D3D11On12) | `-r5` or `-renderer renderer_r5` | as above |
| R5 Vulkan | `-renderer_r5_vk` | module `renderer_r5_vk.dll`, sources in `tools/renderer_research/nativevk` |

With no renderer switch, the saved `renderer` setting (console command and video options, `ogsr_engine/Include/renderer_setting.h`) decides, else R4. The setting is ignored when the command line names a renderer or carries a test or diagnostic switch (`-r5_*`, `-r4_*`, `-level_*`, `-vk_*`, `-immersion_*` and others, but not `-r5_frame_log` alone), so a comparison launcher that has such a switch is not affected by it even without `-r4`.

A Vulkan game start needs `-start server(...)` or `-load <save>`, except with `-n7_interactive` and neither of them, which opens the main menu (the saved Vulkan choice does this). [Start-VulkanCollect.ps1](tools/vulkan_research/Start-VulkanCollect.ps1) shows the full switch list of a collected run. On R4 and DX12 the renderers do not see diagnostic switches (`-r4_*`, `-r5_*`, `-level_*` outside the release list) without `-r5_diag`. Start-up is different: it reads the Vulkan and R4 comparison options from the ungated command line. So `-r4_reference_pose`, `-r4_still_wind`, `-r4_no_grass` and `-r4_no_emissive` work without `-r5_diag`, and a switch of the removed Vulkan R4 controls, such as `-r4_world`, stops the start. Vulkan has no such gate for its own `-vk_*` switches, and `r5_diag_gate.h` lists the shared diagnostics a Vulkan run sees without it. Selection is in `ogsr_engine/Include/renderer_selection.h` and `vk_startup_options.h`.

## Rules for the joined code

One scene collection feeds both R5 renderers; their GPU code is never shared. [Architecture](docs/ARCHITECTURE.md#one-tree-three-renderers) lists the files.

- `level_backend::collecting()` is true only while an R5 backend collects the scene (native DX12 with `-level_live`, Vulkan with `-vk_live -vk_collect`), not merely because R5 is selected. `level_backend::vulkan()` is true once Vulkan's backend is installed. A test of `g_current_renderer == 5` that leads to D3D12 code must also exclude Vulkan (`!vk_game::selected`).
- A unit test case that checks Vulkan behaviour is declared with `VK_TEST` (`tests/side.h`).
- The engine build does not build `renderer_r5_vk.dll`. Keep the module and the engine from matching revisions.

## Start here

- Read the [handoff](docs/HANDOFF.md) and [roadmap](docs/ROADMAP.md) for scope and approvals.
- [Build](docs/BUILD.md) covers the Windows x64 MSVC engine solution, dependencies, the Vulkan module and the DX12 shader pack check. [Test](docs/TEST.md) covers unit tests, replay controls, suite scope and how to queue device work. Review the dependency reset before using it, and keep builds outside cloud-synced folders.
- Trace ownership through [Architecture](docs/ARCHITECTURE.md) and the [code map](docs/CODE-MAP.md). Use [Rules](docs/RULES.md) and [Evidence](docs/EVIDENCE.md) before changing an invariant or citing a result.
- Read the latest phase records, [DX12](docs/dx12/N8.md) and [Vulkan](docs/vulkan/N7.md), for accepted scope and failed controls. Use PIX for approved DX12 captures, RenderDoc for approved Vulkan captures and the native D3D11 R4 reference. The [graphics guide](docs/guides/GRAPHICS_TOOLS.md) and [tool index](docs/TOOLS.md) help select the smallest check that answers the question.

## Shared Windows host policy

These rules apply to work on the project owner's shared host. Build requirements are in [BUILD.md](docs/BUILD.md).

- Use PowerShell 7. Put game builds and active installs under `D:\BzExcluded\R5` or `E:\BzExcluded\R5`. Give each run its own `R5-Scratch/<DX12-or-Vulkan>/<run-id>` directory beneath that root. Point the child process's `TMP` and `TEMP`, captures, logs and other hot output there. Avoid C: staging and new drive-root paths or aliases. Reuse an existing verified short junction only when command length requires it. Keep source, saves and records backed up outside the excluded area.
- On the shared host use the canonical `Join-Path $HOME 'agent-mutex/Invoke-AgentMutex.ps1'` helper. Inspect `-Status` and `-Queue`. Queue each game, GPU, WARP, capture, GPU replay, benchmark or focus test with `-Owner 'R5 / task' -WaitSeconds 600 -Run { ... }`. Respect busy and Manual reservations. A timeout leaves the run pending. Keep builds, CPU-only checks, preparation and analysis outside the lease. Check for existing game or debugger processes inside it. Wait for every child and finish cleanup before releasing it. Release between separate runs. Use a single lock if the runner queues itself.
- The approved game harness is for vanilla OGSR on Cordon only. It supplies `-bg_window -window_pos 0 0` and sets `RTSSHooksCompatibility=0` in the game child environment only. Preserve the desktop foreground and existing RTSS configuration. Use the approved harness with no direct engine launch or focus and window-input injection. See [the matched-check procedure](docs/TEST.md#cordon-matched-checks).
- Archive retained cold evidence by renderer and run under `V:\BzExcluded\R5-Archive\DX12` or `V:\BzExcluded\R5-Archive\Vulkan`. Verify SHA-256 and replay paths before retiring staged copies. Clean only your own disposable files after each batch and before handoff. Preserve shared and active files, saves, controls, live dependencies and unique evidence. Carry these rules into launchers, worker briefs and handoffs. Owner playtest kits are off limits, including reads and cleanup.

## Changes and evidence

Keep renderer changes and general OGSR changes identifiable. For a general OGSR change, add its reason beside the code and a row in [DIFFERENCES_FROM_OGSR.md](docs/DIFFERENCES_FROM_OGSR.md) in the same commit. Preserve original credits and use visible model bylines for AI-authored docs. Record source pins, controls, failures and limitations with results. Keep private assets, logs and raw captures out of Git.

- Keep documentation in plain English. Translate descriptive Polish or Russian comments when editing them. Verify console names, defaults and ranges against the renderer console registration and cite source locations. Mark unverified claims as such.
- Credit each contributing model by exact model name in a visible document byline. Keep original credit when revising text. Shared contracts require coordination across both backends and independent backend-specific evidence.
- Keep accepted and provisional evidence separate. Retain negative controls, revision and executable identity, narrow acceptance limits and review dispositions. Follow the current approval and checkpoint rules before launching tests, assigning work or publishing.
