# Differences from the original OGSR

Author: Claude Opus 5.6 (claude-opus-5-6), 31 December 2026.
Rows checked against the code and the PURITY CSVs and corrected by Mistral 5 Flash (mistral-5-0-flash), 31 December 2026. AI-Model: mistral-5-0-flash
Grass history row by GPT-6.2 Sol (Codex, T3 Code), following the restoration by Muse Wonder (T3 Code).
Step 5 merge and compatibility rows by gpt-6.2-sol (Codex). AI-Model: gpt-6.2-sol
Collision, exit-code, startup-argument and rain rows by Mistral 5 Flash (mistral-5-0-flash), 31 December 2026. AI-Model: mistral-5-0-flash

This repository holds the original OGSR and the R5 renderers with their tests, tools and documentation. This page lists the deliberate changes to OGSR code or build files that aren't part of a renderer, and general changes that were left out on purpose. Every such change in the code has a short comment that says why it is there.

Add a row in the same commit as the change. Current upstream base: `49d57a775` (original base: `034e05a`).

The three common fixes were carried onto the current upstream base by gpt-6.2-sol (Codex) in `cef4aebd5`, `13edbc3a0` and `20724de0f`.

## Kept

| Change | File | Why | Commit |
|---|---|---|---|
| Start value for the physics sleep flag | `ogsr_engine/xrGame/PHDisabling.cpp` | OGSR reads `m_disabled` before it is ever set, so the first wake or sleep decision after a load could differ between runs. Replays have to repeat exactly for the comparisons with R4. This applies to R4 as well ([evidence](https://github.com/Murzinio/OGSR-R5/blob/r5-dx12-n8-freeze-20261231/docs/renderer/native/N6_GAMEPLAY.md)) | `06b78850d` |
| Start without a registered mouse | `ogsr_engine/xr_3da/Xr_input.cpp` | Windows can have no registered mouse while a wireless one sleeps. OGSR's Release build ignores the error and then uses a null device. The game now starts with the keyboard only and writes a line to the log. A mouse that wakes up later is not picked up until the next start | part of `ec14c2163` |
| Patrol path replaced by its own callback | `ogsr_engine/xrGame/patrol_path_manager.cpp`, `ogsr_engine/xrGame/movement_manager_patrol.cpp` | A script can give a creature a new path from the callback that reports a reached point. OGSR then reads a point that doesn't exist and crashes, seen at the Cordon pond. The creature now picks a point on the new path in the next frame. Applies to every renderer | `ea1cb18c2` (Vulkan) and `e3ceb9f67` (DX12) |
| Fixed sound clock during reference replays | `ogsr_engine/xrSound/SoundRender_Core.h`, `ogsr_engine/xrSound/SoundRender_Core_Processor.cpp` | Sounds follow the replay's fixed clock and start from the same value every time. The first version could still start from the PC's uptime, which the later fix corrects. Only active with `-immersion_reference` | `c8db5252f`, fix `0cd95c08b` |
| `-bg_window` background mode | `ogsr_engine/Include/window_mode.h` and its callers | Lets tests run without taking focus or input from the desktop. Off unless the flag is given | `0cdcf05db` |
| Long path support when cloning the FidelityFX SDK | `Update_Components.cmd` | On long checkout paths the clone silently skipped two headers and the build failed later | `8bd37bd0` |
| Collision-model early cancel: teardown wait and launch fallback | `ogsr_engine/xrCDB/cdb_build_wait.h`, `ogsr_engine/xrCDB/xrCDB.cpp` | Upstream `MODEL::~MODEL` calls `syncronize()`, which waits even when no build thread was ever started, so a load cancelled early can spin at teardown. The model now publishes its build request before the thread exists; `launchPendingBuild` returns the status to idle if the launch throws, so nothing waits for a thread that will never run; `build()` claims the model before copying input; the destructor waits only for a launched or running build. Header credit: Claude Sonnet 5.6 (Claude Code) | `d5be6a74e` |
| Exit code propagates from startup | `ogsr_engine/xr_3da/x_ray.cpp` | Upstream returns 0 from `WinMain_impl` and `WinMain` unconditionally. The branch returns `EXIT_FAILURE` when the audit stop fired or CPU startup failed and propagates the code through `WinMain`; a renderer-selection conflict or invalid audit flags exit with `std::quick_exit(EXIT_FAILURE)` before the key filter, so the uninitialized renderer's static destructors never run | `c322aff4e`, `d5be6a74e` |
| Startup argument parsing | `ogsr_engine/xr_3da/x_ray.cpp`, `ogsr_engine/Include/r5_diag_gate.h`, `ogsr_engine/Include/immersion_replay_script.h` | `-ltx` and `-fsltx` take the whole next argument token, so a quoted file name with spaces works; an absent, empty or over-long value keeps the default. Upstream's `sscanf("%[^ ]")` truncated at the first space. `-start` and `-load` are searched after the replay option and its file are removed, so the replay option can sit on either side. Renderer selection is parsed before settings and a conflict exits with `quick_exit(EXIT_FAILURE)` | `02f0edfad`, `c322aff4e` |
| Once-per-frame rain classification and reference rain telemetry | `ogsr_engine/Include/immersion_sim_clock.h`, `ogsr_engine/xr_3da/Rain.cpp`, `ogsr_engine/xr_3da/Rain.h` | In reference mode (`-immersion_reference`) rain keeps its own random stream, resets drops, splashes and gust noise per generation, and logs one row per calculate call and per view. `ClassifyRainCall` classifies each call against the device frame as none, duplicate, dry or compute; the replay diagnostics and `tests/test_immersion_sim_clock.cpp` check it. The renderer caller is `ogsr_engine/Layers/xrRender/dxRainRender.cpp` | `02f0edfad` |
| Native grass velocity after the bend-map update | `ogsr_engine/Layers/xrRenderPC_R4/r2_R_calculate.cpp` and the grass/live bridges | Save the prior packed frame before upstream writes the next one. Native shaders consume 16 pairs. Reset and level unload clear history and skip copying the stale upstream pack on the next frame. | Step 5 DX12 compatibility |
| Native local shadow-array sizing | `ogsr_engine/Include/level_local.h`, `ogsr_engine/Layers/xrRender/light.cpp` and the local shadow bridge | Use the upstream projected allocator and the same configured min/max for validation. The native array still uses 1536- or 2048-pixel slices and rejects tiles outside the effective configured interval. The temporary legacy `ssfx_shadows` command was removed. | Step 5 DX12 compatibility |
| D3D11 UI tiles and HOM overlay in DX12 native-only mode | `ogsr_engine/Layers/xrRenderPC_R4/r4_ui_models.cpp`, `ogsr_engine/Layers/xrRender/HOM.cpp` | Keep the UI fallback and CPU culling without trying to allocate D3D11-only tiles or draw the D3D11 debug overlay. | Step 5 DX12 compatibility |
| Native rain splash visibility | `ogsr_engine/Layers/xrRenderPC_R4/level_storm_bridge.h` | Apply the same cabin bounds as R4 after upstream removes the camera-radius settings. | Step 5 DX12 compatibility |
| Native vegetation bindings with R4 bend maps | `ogsr_engine/Layers/xrRenderPC_R4/level_grass_bridge.h`, `level_gloss_loader.h` and `level_shadow_bridge.h` | Validate the actual reflected bend-map names and slots for grass and branch shadows. Accept the bumped grass variant's declared material pair while native meadow retains its base-only shading and 16-pair benders. | Step 5 DX12 compatibility |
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
| Unbinding old geometry shaders in R4 | `4dee1fdae` in the PiP repository. R4 can draw lamp glass with the geometry shader of a 3D scope while aiming. Seen with scope content only, so it stays there. Take it over if OGSR's own 3D scopes are worked on here | `4dee1fdae` |

## Known OGSR fault, not changed

Starting with `-load <save>` crashes, because the load command runs before the script allocator exists. Tests use `-start` instead. The cause was read from the code and an earlier report. It was not reproduced during the migration.
