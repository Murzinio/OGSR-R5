# Differences from the original OGSR

Author: Claude Opus 5.6 (claude-opus-5-6), 31 December 2026.
Rows checked against the code and the PURITY CSVs and corrected by Mistral 5 Flash (mistral-5-0-flash), 31 December 2026. AI-Model: mistral-5-0-flash

This repository holds the original OGSR and the R5 renderers with their tests, tools and documentation. This page lists the deliberate changes to OGSR code or build files that aren't part of a renderer, and general changes that were left out on purpose. Every such change in the code has a short comment that says why it is there.

Add a row in the same commit as the change. Base revision: `034e05a`.

## Kept

| Change | File | Why | Commit |
|---|---|---|---|
| Start value for the physics sleep flag | `ogsr_engine/xrGame/PHDisabling.cpp` | OGSR reads `m_disabled` before it is ever set, so the first wake or sleep decision after a load could differ between runs. Replays have to repeat exactly for the comparisons with R4. This applies to R4 as well (evidence: `git show 10d9128b7:docs/renderer/native/N6_GAMEPLAY.md`, the `r5-dx12-n8-freeze-20261231` DX12 freeze copy; this tree has no `docs/renderer/native/N6_GAMEPLAY.md`) | `dd3582fdd` |
| Start without a registered mouse | `ogsr_engine/xr_3da/Xr_input.cpp` | Windows can have no registered mouse while a wireless one sleeps. OGSR's Release build ignores the error and then uses a null device. The game now starts with the keyboard only and writes a line to the log. A mouse that wakes up later is not picked up until the next start | `0c4b5ed7d` |
| Patrol path replaced by its own callback | `ogsr_engine/xrGame/patrol_path_manager.cpp`, `ogsr_engine/xrGame/movement_manager_patrol.cpp` | A script can give a creature a new path from the callback that reports a reached point. OGSR then reads a point that doesn't exist and crashes, seen at the Cordon pond. The creature now picks a point on the new path in the next frame. Applies to every renderer | `ea1cb18c2` |
| Fixed sound clock during reference replays | `ogsr_engine/xrSound/SoundRender_Core.h`, `ogsr_engine/xrSound/SoundRender_Core_Processor.cpp` | Sounds follow the replay's fixed clock and start from the same value every time. The first version could still start from the PC's uptime, which the later fix corrects. Only active with `-immersion_reference` | `73432778e`, fix `274fc798e` |
| `-bg_window` background mode | `ogsr_engine/Include/window_mode.h` and its callers | Lets tests run without taking focus or input from the desktop. Off unless the flag is given | `0cdcf05db` |
| Long path support when cloning the FidelityFX SDK | `Update_Components.cmd` | On long checkout paths the clone silently skipped two headers and the build failed later | `8bd37bd0` |
| Measured replay pacing evidence | `ogsr_engine/xrGame/ImmersionReplay.cpp` | Records pacing at each measured replay present so validation can catch a limiter or VSync enabled during the replay. Native Vulkan present mode is checked against the WSI log. | `42c0d763f` (cap31 stack) |

## Left out

| Change | Why | Commit |
|---|---|---|
| Building from a short `subst` drive in CI | Check in migration step 7 whether it is still needed with the shorter repository name | `d1a7eb4e` |
| Release upload with retries and checksum checks | Possible template for migration step 7 | `8c5bf3bf` |
| Early second call of `init_reshade()` | Only frame generation needed it. OGSR's own call stays | `ebec46a7` |
| Mouse buffer of 4096 entries | Only the frame pacer needed it. Back to OGSR's 64 | `ebec46a7` |

## Known OGSR fault, not changed

Starting with `-load <save>` crashes, because the load command runs before the script allocator exists. Tests use `-start` instead. The cause was read from the code and an earlier report. It was not reproduced during the migration.

## R4 and R5 renderer diagnostics

Author: GPT-6.2 Sol (Codex).

| Area | Difference | Why |
| --- | --- | --- |
| R4 frozen draw diagnostics | R5 captures the main view. Opaque and lighting captures use one frame. Motion captures use two consecutive main frames, with archives `.0.main` and `.1.main`. Retired PiP, lens and linked flags report an error. Historical paired logs and archives remain readable. | The original renderer submits one frame view. The fork diagnostics waited for the removed PiP render and tried to select evidence from its scope pipeline. |
| R5 HUD shader classification | The HUD classifier recognizes `3dss_base` as the 3DSS base pass, and retains the `3dss_reticle` distortion classification. | The baseline binds those pixel shaders in `3dss.s`. Its light-plane pass binds `base_lplanes`, while the removed `3dss_lplanes` pixel shader came from the fork. |
