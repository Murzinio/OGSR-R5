# Settings for the performance runs

Author: Claude Sonnet 5.6 (claude-sonnet-5-6), 1 January 2027

| File | For | Contents |
|---|---|---|
| `default_equal.ltx`, `extreme_equal.ltx` | R4 and DX12 | The preset with every effect DX12 doesn't draw switched off |
| `default_full.ltx`, `extreme_full.ltx` | R4 only | The preset as it is; what it doesn't set is the engine default |

All four set 2560x1440, windowed, V-sync off, no frame limit (`r_fps_lock nofpslock`; `0` is not a valid value and would be ignored), TAA and native render size.

## Applying a file

No typing in the console is needed. Use only binding commands in the base config, and rebuild the run's config from it for each start: the game writes the config back, and a setting these files don't name would otherwise carry over. Add the settings file at the end (later lines win) and start with `-ltx`:

```powershell
(Get-Content base.ltx) + (Get-Content tools/performance/extreme_equal.ltx) | Set-Content _appdata_/R5.ltx
.\xrEngine.exe -ltx R5.ltx ...
```

Settings that need a restart (shader options such as tessellation, ambient occlusion and sun quality) are covered, because the file is read at start. The game writes the config back when it quits, so the saved file shows what was active.

Each file starts with `_preset`, which loads the `rspec_*.ltx` of the install. For Extreme the log then has `Invalid syntax in call to 'r2_ssao'`: see below.

## What differs between R4 and DX12

Paths are under `ogsr_engine/`. "Registration" lines are in `Layers/xrRender/xrRender_console.cpp`. DX12's own report of an omission is the `R5OMIT` row written by `Layers/xrRenderPC_R4/level_live_bridge.h` (`logSettingRows`, from line 826).

| Setting (registration) | Default / Extreme preset | R4 | DX12 | Equal files |
|---|---|---|---|---|
| `r2_ssao` (915) | `st_opt_off` / `st_ssdo` | `st_ssdo` is not a value (tokens at 108), so the command is rejected and the value before it stays. On a new config that is off. A config that had AO on keeps it on under Extreme (`r4.cpp:893`) | Not drawn (`level_live_bridge.h:867`) | `st_opt_off`, restart. The full files set it too: this is what the preset gives on a new config |
| `r4_enable_tessellation` (917) | off / **on** | `r4.cpp:118`. No extra pass or draw seen in the test view | Not drawn. Stock content is said to use none (N8) | off, restart |
| `r3_volumetric_smoke` (952) | not set (default on) | Fog volumes, `xrRenderDX10/3DFluid/dx103DFluidVolume.cpp:46`. None in the test view | Not drawn (`r4_loader.cpp:1086`) | off |
| `ssfx_wpn_dof_2` (1029) | not set (default 0.5) | Weapon depth of field, `r4_rendertarget_phase_combine.cpp:42` | Not applied (`level_live_bridge.h:877`) | 0 |
| `ssfx_inter_branches` (1048) | not set (default on) | Bushes bend, shader option `r4.cpp:968` | Not bent (`level_live_bridge.h:883`) | off, restart |
| `r2_mblur_enable` (866), `r2_mblur` | not set (off, 0) | `r4.cpp:889` | Not drawn | off, 0 |
| `ssfx_sky_debanding` (1040), `ssfx_indirect_light` (1041) | not set (off) | `r4.cpp:954`, `:956` | Not applied | off, restart |
| `ssfx_shadows_enable` (1044), `ssfx_sss_enable` (1045) | not set (off) | `r4.cpp:962`, `:964` | Not drawn | off, restart |
| `ssfx_lut` (999) | not set (0) | `r4_rendertarget_phase_lut.cpp:5` | Not applied | 0 |
| `r_pnv_mode` (956), `r2_mask` (824), `r2_visor_refl` (926), `r2_rain_drops` (819) | not set (off) | `r4_rendertarget_phase_combine.cpp` after `phase_dof` | Not drawn | off |
| `r2_sun_quality` (923) | not set (low) | Softens sun and lamp shadows | Sun: follows. Lamps: always hard (`level_live_bridge.h:866`) | `st_opt_low`, restart |
| `r_aa_mode` (931) | not set (DLSS) | DLSS, FSR 3, TAA, SMAA | TAA only; vendor upscalers do nothing, SMAA not applied | `st_opt_taa` |
| `ssfx_pom_refine` (1055) | not set (off) | Refines steep parallax | Not refined | off, restart |

Also set, because the presets leave them to the config: detail density, radius and scale, saturation and flora values (Extreme), shadow map sizes, anisotropy, mip bias, LOD and field of view.

`rs_detail` (grass on or off) is registered in Debug builds only (`xr_3da/xr_ioc_cmd.cpp:535`), so the files can't set it and a config can't change it in Release. It is on by default (`xr_3da/defines.cpp:11`).

## Differences left in on purpose

**Hidden lamps.** R4 skips lamps that a GPU occlusion query found hidden (`r2_R_lights.cpp:142`, `:329`). DX12 uses the view frustum and the CPU occlusion map only (`level_lighting_bridge.h:606`), so it draws more where lamps are hidden and looks slower there. `r_occ_enable off` would remove the difference (`Layers/xrRender/r__occlusion.cpp`, `Layers/xrRenderPC_R4/light_vis.cpp`). All four files keep it `on`: this is an optimisation that DX12 lacks, not an effect, so it belongs in the gap. The number of lamps each renderer draws is recorded in the run outdoors. GPU lamp rejection is a possible DX12 improvement. The indoor proof view had equal lamp counts.

## Differences no setting removes

| Difference | Who does more work | Effect on the comparison |
|---|---|---|
| Velocity. R4 binds its velocity target while it draws the sky and the G-buffer (`r4_R_render.cpp:677`, `r4_rendertarget_phase_scene.cpp:32`). DX12 fills camera motion afterwards and draws the active rigid, skinned, hands and equipment models again with the previous frame's data, and moving grass and trees when there is wind motion (`r5_native_live.h:2126`, `:2131`, `recordObjectVelocity` from line 4940) | DX12 | DX12 looks slower. It belongs in the gap. Equal static draw counts don't show this work |
| DX12 copies every finished picture (`r5_device.cpp`, plan candidate 7) | DX12 | DX12 looks slower. Our own waste, part of what N9 removes |
| DX12 hashes and copies rigid meshes several times (plan candidates 1 and 2) | DX12, CPU | Same |
| R4 draws a bend map pass (`phase_benders_map`); DX12 bends grass in its vertex shader | R4 one small pass | Negligible |
| DX12 samples UI, puddle, rain and reticle textures with a fixed sampler | neither | Picture only |
| DX12 leaves out parts of some models and HUD lists (`R5OMIT hud_sorted`, `hud_emissive`, `skinned_model`, `dynamic_priority1`), see [N8](../../docs/dx12/N8.md) | R4 | DX12 looks slightly faster where it happens. None logged in the test view |
| `r_terrain_parallax_enable` on: DX12 omits near puddles | R4 | Kept off in all files |
