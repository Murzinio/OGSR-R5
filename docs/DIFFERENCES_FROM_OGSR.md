# Differences from the original OGSR

Author: Claude Opus 5.6 (claude-opus-5-6), 31 December 2026.
Rows checked against the code and the PURITY CSVs and corrected by Mistral 5 Flash (mistral-5-0-flash), 31 December 2026. AI-Model: mistral-5-0-flash
Grass history row by GPT-6.2 Sol (Codex, T3 Code), following the restoration by Muse Wonder (T3 Code).

This repository holds the original OGSR and the R5 renderers with their tests, tools and documentation. This page lists the deliberate changes to OGSR code or build files that aren't part of a renderer, and general changes that were left out on purpose. Every such change in the code has a short comment that says why it is there.

Add a row in the same commit as the change. Current upstream base: `49d57a775` (original base: `034e05a`).

The three common fixes were carried onto the current upstream base by gpt-6.2-sol (Codex) in `c25b5a6b8`, `1f3572bb8` and `2a70a0083`.

## Kept

| Change | File | Why | Commit |
|---|---|---|---|
| Start value for the physics sleep flag | `ogsr_engine/xrGame/PHDisabling.cpp` | OGSR reads `m_disabled` before it is ever set, so the first wake or sleep decision after a load could differ between runs. Replays have to repeat exactly for the comparisons with R4. This applies to R4 as well ([evidence](renderer/native/N6_GAMEPLAY.md)) | `06b78850d` |
| Start without a registered mouse | `ogsr_engine/xr_3da/Xr_input.cpp` | Windows can have no registered mouse while a wireless one sleeps. OGSR's Release build ignores the error and then uses a null device. The game now starts with the keyboard only and writes a line to the log. A mouse that wakes up later is not picked up until the next start | part of `ec14c2163` |
| Patrol path replaced by its own callback | `ogsr_engine/xrGame/patrol_path_manager.cpp`, `ogsr_engine/xrGame/movement_manager_patrol.cpp` | A script can give a creature a new path from the callback that reports a reached point. OGSR then reads a point that doesn't exist and crashes, seen at the Cordon pond. The creature now picks a point on the new path in the next frame. Applies to every renderer | `ea1cb18c2` (Vulkan) and `e3ceb9f67` (DX12) |
| Fixed sound clock during reference replays | `ogsr_engine/xrSound/SoundRender_Core.h`, `ogsr_engine/xrSound/SoundRender_Core_Processor.cpp` | Sounds follow the replay's fixed clock and start from the same value every time. The first version could still start from the PC's uptime, which the later fix corrects. Only active with `-immersion_reference` | `c8db5252f`, fix `0cd95c08b` |
| `-bg_window` background mode | `ogsr_engine/Include/window_mode.h` and its callers | Lets tests run without taking focus or input from the desktop. Off unless the flag is given | `0cdcf05db` |
| Long path support when cloning the FidelityFX SDK | `Update_Components.cmd` | On long checkout paths the clone silently skipped two headers and the build failed later | `8bd37bd0` |
| Native grass velocity after the bend-map update | `ogsr_engine/Layers/xrRenderPC_R4/r2_R_calculate.cpp` and the grass/live bridges | Save the prior packed frame before upstream writes the next one. Native shaders consume 16 pairs. Reset and level unload clear history and skip copying the stale upstream pack on the next frame. | Step 5 DX12 compatibility |
| Native local shadow-array sizing | `ogsr_engine/Include/level_local.h`, `ogsr_engine/Layers/xrRender/light.cpp` and the local shadow bridge | Use the upstream projected allocator and the same configured min/max for validation. The native array still uses 1536- or 2048-pixel slices and rejects tiles outside the effective configured interval. The temporary legacy `ssfx_shadows` command was removed. | Step 5 DX12 compatibility |
| D3D11 UI tiles and HOM overlay in DX12 native-only mode | `ogsr_engine/Layers/xrRenderPC_R4/r4_ui_models.cpp`, `ogsr_engine/Layers/xrRender/HOM.cpp` | Keep the UI fallback and CPU culling without trying to allocate D3D11-only tiles or draw the D3D11 debug overlay. | Step 5 DX12 compatibility |
| Native rain splash visibility | `ogsr_engine/Layers/xrRenderPC_R4/level_storm_bridge.h` | Apply the same cabin bounds as R4 after upstream removes the camera-radius settings. | Step 5 DX12 compatibility |
| Native vegetation bindings with R4 bend maps | `ogsr_engine/Layers/xrRenderPC_R4/level_grass_bridge.h`, `level_gloss_loader.h` and `level_shadow_bridge.h` | Validate the actual reflected bend-map names and slots for grass and branch shadows. Accept the bumped grass variant’s declared material pair while native meadow retains its base-only shading and 16-pair benders. | Step 5 DX12 compatibility |
| Join LOD preparation before list reuse and teardown | `ogsr_engine/Layers/xrRenderPC_R4/r2_R_calculate.cpp` and renderer lifecycle callers | A skipped view can leave its R4 LOD worker active. Join it on the caller before the static worker clears the list or teardown frees its visuals. Native meadow builds its own LODs from traversal order, so its static worker omits the R4 sort and preparation. | Step 5 DX12 compatibility |

## R5 diagnostics

R4 frozen draw cleanup documented by GPT-6.2 Sol (gpt-6.2-sol), 31 December 2026.

| Change | File | Why |
|---|---|---|
| R4 frozen draw capture uses the main view | `ogsr_engine/Layers/xrRenderPC_R4/r4_freeze_bridge.cpp`, `ogsr_engine/Layers/xrRenderPC_R4/r4.cpp` | DX12 captures generic indexed draws and the fullscreen lighting draw from the original renderer. The fork's PiP capture and lens shader probes depended on scope passes that were removed. |
| R4 frozen draw graph bound | `ogsr_engine/Layers/xrRenderPC_R4/r4_draw_capture.cpp` | Accept the main view's static graph followed by its dynamic graph, matching Vulkan. Reject any third graph before indexing the two capture slots. |

## Left out

| Change | Why | Commit |
|---|---|---|
| Building from a short `subst` drive in CI | Check in migration step 7 whether it is still needed with the shorter repository name | `d1a7eb4e` |
| Release upload with retries and checksum checks | Possible template for migration step 7 | `8c5bf3bf` |
| Early second call of `init_reshade()` | Only frame generation needed it. OGSR's own call stays | `ebec46a7` |
| Mouse buffer of 4096 entries | Only the frame pacer needed it. Back to OGSR's 64 | `ebec46a7` |

## Known OGSR fault, not changed

Starting with `-load <save>` crashes, because the load command runs before the script allocator exists. Tests use `-start` instead. The cause was read from the code and an earlier report. It was not reproduced during the migration.
