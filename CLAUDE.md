# OGSR R5 contributor guide

Author — GPT-6.2 Sol (Codex) · AI-Model: gpt-6.2-sol

Prior guidance — NVIDIA Nemotron 3 Ultra (OpenRouter), GPT-6.3 Astra (Codex), GPT-6.1 Terra (Codex), and Claude Opus 5.6 (Claude Code). The renderer delivery entries remain in the dated records linked from the roadmap.

OGSR R5 adds native DX12 and Vulkan renderers for vanilla Shadow of Chernobyl 1.0006. R4 is the default D3D11 renderer and comparison control. Engine sources live under `ogsr_engine/`, with assets under `Game/`. Follow the task's branch and pin.

## Find the relevant guide

- [Builds and CI](docs/BUILD.md) covers the Windows x64 MSVC engine solution, dependencies, and separate Vulkan module target.
- [Tests and matched Cordon checks](docs/TEST.md) covers replay controls, suite scope, and how to queue device work.
- [Architecture](docs/ARCHITECTURE.md) and [code map](docs/CODE-MAP.md) identify renderer and collection entry points.
- [Roadmap](docs/ROADMAP.md), [rules](docs/RULES.md), and [evidence](docs/EVIDENCE.md) record approvals, acceptance limits, and immutable references.
- [Tool index](docs/TOOLS.md) and [graphics diagnostics](docs/guides/GRAPHICS_TOOLS.md) help select the smallest check that answers the question.

## Shared Windows host policy

These rules apply to work on the project owner's shared host. Build requirements are in [BUILD.md](docs/BUILD.md).

- Use PowerShell 7. Put game builds and active installs under `D:\BzExcluded\R5` or `E:\BzExcluded\R5`. Give each run its own `R5-Scratch/<DX12-or-Vulkan>/<run-id>` directory beneath that root. Point the child process's `TMP` and `TEMP`, captures, logs and other hot output there. Avoid C: staging and new drive-root paths or aliases. Reuse an existing verified short junction only when command length requires it. Keep source, saves and records backed up outside the excluded area.
- On the shared host use the canonical `Join-Path $HOME 'agent-mutex/Invoke-AgentMutex.ps1'` helper. Inspect `-Status` and `-Queue`. Queue each game, GPU, WARP, capture, GPU replay, benchmark or focus test with `-Owner 'R5 / task' -WaitSeconds 600 -Run { ... }`. Respect busy and Manual reservations. A timeout leaves the run pending. Keep builds, CPU-only checks, preparation and analysis outside the lease. Check for existing game or debugger processes inside it. Wait for every child and finish cleanup before releasing it. Release between separate runs. Use a single lock if the runner queues itself.
- The approved game harness is for vanilla OGSR on Cordon only. It supplies `-bg_window -window_pos 0 0` and sets `RTSSHooksCompatibility=0` in the game child environment only. Preserve the desktop foreground and existing RTSS configuration. Use the approved harness with no direct engine launch or focus and window-input injection. See [the matched-check procedure](docs/TEST.md#cordon-matched-checks).
- Archive retained cold evidence by renderer and run under `V:\BzExcluded\R5-Archive\DX12` or `V:\BzExcluded\R5-Archive\Vulkan`. Verify SHA-256 and replay paths before retiring staged copies. Clean only your own disposable files after each batch and before handoff. Preserve shared and active files, saves, controls, live dependencies and unique evidence. Carry these rules into launchers, worker briefs and handoffs.

## Changes and evidence

Keep renderer changes and general OGSR changes identifiable. For a general OGSR change, add its reason beside the code and a row in [DIFFERENCES_FROM_OGSR.md](docs/DIFFERENCES_FROM_OGSR.md) in the same commit. Preserve original credits and use visible model bylines for AI-authored docs. Record source pins, controls, failures and limitations with results. Keep private assets, logs and raw captures out of Git.
