# OGSR R5 DX12 contributor guide

Author — GPT-6.2 Sol (Codex) · AI-Model: gpt-6.2-sol

Prior guidance — NVIDIA Nemotron 3 Ultra (OpenRouter, openrouter/nvidia/nemotron-3-ultra-550b-a55b:free), GPT-6.3 Astra (Codex), GPT-6.1 Terra (Codex), and Claude Opus 5.6 (Claude Code).

Work on the assigned `dx12-n7-interactive` revision of OGSR R5 for vanilla Shadow of Chernobyl 1.0006. R4 is the default D3D11 renderer and comparison control. Engine sources are in `ogsr_engine/`, with assets in `Game/`.

Historical edition — [DX12 contributor guide at the published engine pin](https://github.com/Murzinio/OGSR-R5/blob/744033b953fa9f7814867f3503378d6342826d47/CLAUDE.md). Its storage paragraph at line 26 is the only change since the DX12 freeze.

## Start here

- Read the [branch handoff](docs/HANDOFF.md) and [shared roadmap](https://github.com/Murzinio/OGSR-R5/blob/main/docs/ROADMAP.md) for scope and approvals.
- Use [Build](https://github.com/Murzinio/OGSR-R5/blob/main/docs/BUILD.md) and [Test](https://github.com/Murzinio/OGSR-R5/blob/main/docs/TEST.md). For engine builds use the shared Windows x64 MSVC solution. The DX12 shader pack has its own compile-and-check path. Pipeline timing is device work. Review the dependency reset before using it, and keep builds outside cloud-synced folders.
- Trace ownership through [Architecture](https://github.com/Murzinio/OGSR-R5/blob/main/docs/ARCHITECTURE.md) and [Code map](https://github.com/Murzinio/OGSR-R5/blob/main/docs/CODE-MAP.md). Use [Rules](https://github.com/Murzinio/OGSR-R5/blob/main/docs/RULES.md) and [Evidence](https://github.com/Murzinio/OGSR-R5/blob/main/docs/EVIDENCE.md) before changing an invariant or citing a result.
- Read the [latest phase record](https://github.com/Murzinio/OGSR-R5/blob/main/docs/dx12/N8.md) for accepted scope and failed controls. Use PIX for approved DX12 captures and RenderDoc for the native D3D11 R4 reference. Use the [graphics guide](https://github.com/Murzinio/OGSR-R5/blob/main/docs/guides/GRAPHICS_TOOLS.md) and [tool index](https://github.com/Murzinio/OGSR-R5/blob/main/docs/TOOLS.md) for diagnostics.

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
