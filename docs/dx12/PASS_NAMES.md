# R5 pass names and their R4 passes

Author: Claude Sonnet 5.6 (claude-sonnet-5-6), 1 January 2027

The R5 names are those of the [performance plan](../R5_PERFORMANCE_PLAN.md#timers-and-zones-first). They may change with the timer work; adjust this table then. R4 names are its `PIX_EVENT` scopes, which are Tracy GPU zones in the Tracy build and rows of `-r4_pass_inventory`. Paths are under `ogsr_engine/Layers/`; `R4/` means `xrRenderPC_R4/`, `XR/` means `xrRender/`. "Partner" means the same work, not the same cost or the same boundaries.

## R5 names

| R5 name | R4 passes | Where | Note |
|---|---|---|---|
| `sun_near`, `sun_mid`, `sun_far` (shadow maps) | `dsgraph_render_graph` on the cascade's deferred context | `XR/r__dsgraph_render.cpp:441`; recorded from `R4/render_phase_sun.cpp` | No own scope in R4's list; the Tracy build has a GPU zone per cascade |
| `sun_near`, `sun_mid`, `sun_far` (sun light) | `SE_SUN_NEAR`, `SE_SUN_MIDDLE`, `SE_SUN_FAR`, inside `render_sun_cascade_0/1/2` | `R4/render_phase_sun.cpp:396`, `:403`, `:410`, `:362`, `:366`, `:370` | R5 names may put this in `lights` or in the cascade name |
| `lamp_shadows` | `SHADOWED_LIGHTS` plus the `dsgraph_render_static` / `_dynamic` rows on the lamp contexts | `R4/r2_R_lights.cpp:264` | `SHADOWED_LIGHTS` only submits; the draws are in the unnamed-parent rows |
| `gbuffer_static` | `DEFER_PART0_SPLIT` → `dsgraph_render_static`; `dsgraph_render_lods`; `DetailManager_Render` (grass) | `R4/r4_R_render.cpp:701`; `XR/r__dsgraph_render.cpp:64`; `XR/r__dsgraph_render_lods.cpp:183`; `xrRenderDX10/dx10DetailManager_VS.cpp:28` | LOD and grass sit in `DEFER_PART1_SPLIT` (`r4_R_render.cpp:844`) |
| `gbuffer_models` | `dsgraph_render_dynamic`, `dsgraph_render_hud` | `XR/r__dsgraph_render.cpp:283`, `:654` | |
| `lights` | `SPOT_LIGHTS_ACCUM_VOLUMETRIC`, `POINT_LIGHTS_ACCUM`, `SPOT_LIGHTS_ACCUM` | `R4/r2_R_lights.cpp:287`, `:325`, `:343` | The first also draws each lamp's cone (`accum_volumetric`) |
| `cones` | inside `SPOT_LIGHTS_ACCUM_VOLUMETRIC`, then `phase_combine_volumetric` | `R4/r2_R_lights.cpp:287`; `R4/r4_rendertarget_phase_combine.cpp:612` | R4 has no separate cone scope |
| `sun_volumetric` | `accum_direct_volumetric` | `R4/r4_rendertarget_accum_direct.cpp:242` | Only with the volumetric sun-shaft modes |
| `resolve` | `combine_1` | `R4/r4_rendertarget_phase_combine.cpp:178` | Deferred result, fog and ambient |
| `forward` | `render_forward` with `dsgraph_render_sorted` | `R4/r4_rendertarget_phase_combine.cpp:277`; `XR/r__dsgraph_render.cpp:724` | Also rain streaks, puddles, particles |
| `post_temporal` | `TAA` | `XR/RenderTargetPhaseAA.cpp:19` | R4 runs it after tonemapping, DX12 before the grade |
| `post_bloom` | `phase_ssfx_bloom` | `R4/r4_rendertarget_phase_bloom.cpp:99` | |
| `post_exposure` | `phase_bloom`, with `phase_luminance` inside it | `R4/r4_rendertarget_phase_bloom.cpp:18`, `:88` | With SSFX bloom on, `phase_bloom` still draws its threshold pass; don't count it under `post_bloom` too |
| `post_shafts` | `phase_ss_ss` → `phase_SS_SS_MANOWAR` or `phase_SS_SS_OGSE` | `R4/r4_rendertarget_phase_combine.cpp:417`; `XR/RenderTargetPhaseSSSS.cpp:91`, `:114` | |
| `post_grade` | `CAS` (`XR/RenderTargetPhaseAA.cpp:617`) when the DX12 grade does the sharpening (`xrRenderDX10/r5_native_live.h:2714`), `combine_tonemap`, `PHASE_BLUR`, `phase_DOF`, `phase_LUT`, `combine_2`, `phase_pp` | `R4/r4_rendertarget_phase_combine.cpp:335`, `:481`, `:520`; `XR/rendertarget_phase_blur.cpp:5`; `XR/rendertarget_phase_dof.cpp:9`; `R4/r4_rendertarget_phase_lut.cpp:8` | DX12 may time the blur and depth of field apart |
| `lens` | `phase_3DSSReticle` (scope lens, only with scope HUD geometry); `RenderFlares` (with these settings the environment gradient) | `R4/r4_rendertarget_phase_combine.cpp:427`, `:511` | `RenderFlares` drew nothing indoors |
| `ui` | `dsgraph_render_hud_ui` (3D screens) and the 2D draws outside every scope | `XR/r__dsgraph_render.cpp:686`; view `frame` in the inventory | R4's 2D UI has no scope |
| `final_copy` | none | | R4 writes the back buffer in `phase_pp` and presents it |
| `frame` | none (`CRender_Render` covers the scene only) | `R4/r4_R_render.cpp:360` | UI and present are outside it |

## DX12 work without a separate R4 partner

Camera and object velocity. R4 binds its velocity target during sky and G-buffer rendering (`R4/r4_R_render.cpp:677`, `R4/r4_rendertarget_phase_scene.cpp:32`). DX12 fills camera motion in a pass of its own and draws active rigid, skinned, hands and equipment models, and optionally moving grass and trees, again with the previous frame's data (`xrRenderDX10/r5_native_live.h:2126`, `:2131`, `:4940`). Include this cost in the gap.

## R4 passes without an R5 name

| R4 pass | Where | Note |
|---|---|---|
| `SKY_RENDER`, `CLOUDS_RENDER` | `R4/r4_R_render.cpp:668`; `R4/r4_rendertarget_phase_combine.cpp:169` | DX12 draws sky and clouds |
| `phase_benders_map` | `R4/r4_rendertarget_phase_benders.cpp:59` | DX12 has no such pass |
| `phase_scene_prepare` | `R4/r4_rendertarget_phase_scene.cpp:6` | Clears |
| `DEFER_TEST_LIGHT_VIS`, `DEFER_FLUSH_OCCLUSION` | `R4/r4_R_render.cpp:824`, `:954` | Lamp occlusion queries; DX12 has none |
| `copy_zbuffer`, `copy_zbuffer_scope`, `copy_zbuffer_scope_depth` | `R4/r4_R_render.cpp:878`, `:858`, `:870` | Depth copies |
| `DEFER_WALLMARKS` | `R4/r4_R_render.cpp:885` | DX12 draws wallmarks |
| `DEFER_RAIN`, `RAIN`, `RainApply` | `R4/r4_R_render.cpp:893`; `R4/r4_R_rain.cpp:236`, `:272` | Rain shadow map and wet surfaces |
| `accum_direct_blend` | `R4/r4_rendertarget_accum_direct.cpp:235` | Bookkeeping, no draws |
| `dsgraph_render_emissive` (`DEFER_SELF_ILLUM`) | `XR/r__dsgraph_render.cpp:776` | DX12 draws glowing materials |
| `PHASE_SSR_BLUR` | `R4/r4_rendertarget_phase_combine.cpp:247` | Wet surfaces only |
| `render_distort_objects`, `combine_distort` | `R4/r4_rendertarget_phase_combine.cpp:305`, `:316` | Only with distortion particles |
| `phase_heatvision`, `phase_nightvision`, `phase_gasmask_dudv`, `phase_rain_drops`, `SMAA`, `DLSS`, `FSR` | `XR/rendertarget_phase_*.cpp`, `XR/RenderTargetPhaseAA.cpp` | Off with the equal settings |
| Fluid passes (`render_fluid` and others) | `xrRenderDX10/3DFluid/dx103DFluidManager.cpp:632` | Off with the equal settings |
| 3D item icons (`ui3d_*`) | `R4/r4_ui_models.cpp:635` | Inventory screen only |
