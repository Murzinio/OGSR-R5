# Differences from the original OGSR

Author: Claude Opus 5.6 (claude-opus-5-6), 31 December 2026.
Rows checked against the code and the PURITY CSVs and corrected by Mistral 5 Flash (mistral-5-0-flash), 31 December 2026. AI-Model: mistral-5-0-flash
Collision, exit-code, sound-order and level-folder rows by Mistral 5 Flash (mistral-5-0-flash), 31 December 2026. AI-Model: mistral-5-0-flash

This repository holds the original OGSR and the R5 renderers with their tests, tools and documentation. This page lists the deliberate changes to OGSR code or build files that aren't part of a renderer, and general changes that were left out on purpose. Every such change in the code has a short comment that says why it is there.

Step 5 merge by gpt-6.2-sol (Codex). AI-Model: gpt-6.2-sol

Add a row in the same commit as the change. Base revision: `49d57a775`.

## Kept

| Change | File | Why | Commit |
|---|---|---|---|
| Start value for the physics sleep flag | `ogsr_engine/xrGame/PHDisabling.cpp` | OGSR reads `m_disabled` before it is ever set, so the first wake or sleep decision after a load could differ between runs. Replays have to repeat exactly for the comparisons with R4. This applies to R4 as well (evidence: `git show 10d9128b7:docs/renderer/native/N6_GAMEPLAY.md`, the `r5-dx12-n8-freeze-20261231` DX12 freeze copy; this tree has no `docs/renderer/native/N6_GAMEPLAY.md`) | `dd3582fdd`, source `06b78850d`, common `cef4aebd5` |
| Start without a registered mouse | `ogsr_engine/xr_3da/Xr_input.cpp` | Windows can have no registered mouse while a wireless one sleeps. OGSR's Release build ignores the error and then uses a null device. The game now starts with the keyboard only and writes a line to the log. A mouse that wakes up later is not picked up until the next start | `0c4b5ed7d`, source `ec14c2163`, common `13edbc3a0` |
| Patrol path replaced by its own callback | `ogsr_engine/xrGame/patrol_path_manager.cpp`, `ogsr_engine/xrGame/movement_manager_patrol.cpp` | A script can give a creature a new path from the callback that reports a reached point. OGSR then reads a point that doesn't exist and crashes, seen at the Cordon pond. The creature now picks a point on the new path in the next frame. Applies to every renderer | `ea1cb18c2` (Vulkan), `e3ceb9f67` (DX12), common `20724de0f` |
| Fixed sound clock during reference replays | `ogsr_engine/xrSound/SoundRender_Core.h`, `ogsr_engine/xrSound/SoundRender_Core_Processor.cpp` | Sounds follow the replay's fixed clock and start from the same value every time. The first version could still start from the PC's uptime, which the later fix corrects. Only active with `-immersion_reference` | `73432778e`, fix `274fc798e` |
| `-bg_window` background mode | `ogsr_engine/Include/window_mode.h` and its callers | Lets tests run without taking focus or input from the desktop. Off unless the flag is given | `0cdcf05db` |
| Long path support when cloning the FidelityFX SDK | `Update_Components.cmd` | On long checkout paths the clone silently skipped two headers and the build failed later | `8bd37bd0` |
| Collision-model early cancel: teardown wait and launch fallback | `ogsr_engine/xrCDB/cdb_build_wait.h`, `ogsr_engine/xrCDB/xrCDB.cpp` | Upstream `MODEL::~MODEL` calls `syncronize()`, which waits even when no build thread was ever started, so a load cancelled early can spin at teardown. The model now publishes its build request before the thread exists; `launchPendingBuild` returns the status to idle if the launch throws, so nothing waits for a thread that will never run; `build()` claims the model before copying input; the destructor waits only for a launched or running build. Header credit: Claude Sonnet 5.6 (Claude Code) | `f9c366a56`, ported from DX12 `d5be6a74e` |
| Exit code propagates from startup | `ogsr_engine/xr_3da/x_ray.cpp`, `ogsr_engine/xr_3da/vk_level_probe.h` | Upstream returns 0 from `WinMain_impl` and `WinMain` unconditionally. Here `Startup()` returns 3 when the Vulkan game path failed and `WinMain` propagates the status. The opt-in `-vk_level_probe` exits 0 (ok), 2 (bad command line or level), 3 (read, decode or repeat failure) or 4 (copy failure), fail-closed: any failure is a non-zero exit with no `LEVELPROBE ok` line | `071634eb3`, `a83c3e504`, `bdf92f56e` |
| Sound init order | `ogsr_engine/xr_3da/x_ray.cpp` (`Startup`) | Upstream runs `InitSound1()`, `execUserScript()`, `InitSound2()`, then the `-start`/`-load` auto-start. Here `InitSound2()` runs after the test-switch logging and the R4 option processing (`OGSR_VK_NO_GRASS` is read after the user script, so no ltx line can set the flag again), and the `-start`/`-load` auto-start is skipped when the Vulkan game path is selected: the Vulkan load command runs after the game app services have started | `15a026ca1`, `0e5ecf108` |
| Level folder strings owned by the application destructor | `ogsr_engine/xr_3da/x_ray.cpp` (`CApplication::~CApplication`, `OnEvent`) | Upstream frees the scanned level folder names in the `eQuit` event handler. Here `CApplication::~CApplication` frees them, so they are released exactly once when the application object is destroyed, however the quit happens. On the Vulkan path the quit and disconnect events set `vk_game::closing` and post the quit message so the level ends in order; a pending live reload is the exception. The fail-closed guards in `CApplication::Level_Scan` and `IGame_Level::Load` set the same failed flag when folders or level files are missing. The DX12 branch keeps upstream's arrangement | `a83c3e504`, `0b43721bc` |
| Opt-in level probe before device creation | `ogsr_engine/xr_3da/vk_level_probe.h` | `-vk_level_probe <folder>` runs from `WinMain` before any device, window or renderer exists: it validates the folder name (letters, digits, `_` and `-` only), lists `$game_levels$` with the same list `CApplication::Level_Scan` uses, binds `$level$` for the rest of the process (never restored; safe because the probe then exits before any device exists), and runs two independent load cycles with the exit codes above | `bdf92f56e` |
| Main-view LOD task lifetime | `ogsr_engine/Layers/xrRenderPC_R4/r2_R_calculate.cpp`, `r4.cpp`, `r4_loader.cpp`, `level_collect_render.cpp` | Join LOD preparation before native harvest, graph reuse, reset, level unload and renderer shutdown. The task publishes the sorted impostor list and can still be active after a skipped render. | Step 5 Vulkan review |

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
