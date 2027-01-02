# Tools

**Author — GPT-6.2 Sol (Codex) · AI-Model: gpt-6.2-sol**

Joined-tree note — Claude Sonnet 5.6 (claude-sonnet-5-6), 1 January 2027.

The tools of both R5 renderers are in one [tools](../tools) directory, at the paths named below. Source links still pin each tool to the DX12 or Vulkan revision that was audited, so the current file can differ. Where a tool has a DX12 and a Vulkan link, the current tree holds one file at that path. Usage and prerequisites live beside the tools.

Changes since the audited revisions:

- R4 launchers and the DX12 timing, yard and GA launchers pass `-r5_diag` where they use diagnostic switches. [run_r5.ps1](../tools/renderer_research/timing/run_r5.ps1) adds it only with `-Timeline`.
- Not every comparison launcher passes `-r4`. The saved renderer setting does not apply to a command line with test or diagnostic switches.
- [run_overhead.ps1](../tools/renderer_research/timing/run_overhead.ps1) is retired and stops at once. [run_dispatch.ps1](../tools/renderer_research/timing/run_dispatch.ps1) refuses `-Mode cpu-detail`.
- [make.cmd](../tools/r5_shaders/make.cmd) `check` verifies the DX12 shader pack, and [run_tests.cmd](../tests/run_tests.cmd) runs the one unit suite ([Build](BUILD.md), [Test](TEST.md)).
- DX12 frame times: [GPU pass timers and the frame CSV](dx12/GPU_TIMERS.md), `-r5_diag -r5_gpu_timers`.

## Renderer build and shared operations

- [DX12 shader pack build](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/r5_shaders/make.cmd) — Builds the native shader and R4 skin pack tooling.
- [Native Vulkan renderer build](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/renderer_research/nativevk/README.md) — Builds the Vulkan renderer module and its research targets.
- [Runtime shader compiler](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/renderer_research/nativevk/game/compile_runtime.py) — Builds the shader inputs for the Vulkan runtime module.
- [OGSR test launch helpers](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/common/OgsrTestLaunch.psm1) — Shared launch functions used by test scripts.

## Recording with Tracy

Added by Claude Sonnet 5.6 (claude-sonnet-5-6, Claude Code), 1 January 2027.

R4 has CPU zones and D3D11 GPU zones in the Tracy build. R5 DX12 has CPU zones, and GPU passes with `-r5_diag -r5_gpu_timers`. The build, the protocol version to match and the steps are in [GPU_TIMERS.md](dx12/GPU_TIMERS.md#steps-to-record); for R4 use the same steps without the two switches.

### Building the Tracy tools

`Update_Components.cmd` pins Tracy to `b657d87bf78ef349bf6fbb02f09ad0cc0764d7d5` of `https://github.com/xrSimpAI/tracy` (0.14.2 in development, protocol 83). Build the tools from the same revision, outside the checkout; nothing is installed:

```bat
git clone https://github.com/xrSimpAI/tracy.git tracy
git -C tracy checkout b657d87bf78ef349bf6fbb02f09ad0cc0764d7d5
set CPM_SOURCE_CACHE=%CD%\cpm
cmake -S tracy\capture -B build\capture -A x64 -DNO_ISA_EXTENSIONS=ON
cmake --build build\capture --config Release
```

Use `csvexport` and `profiler` in place of `capture` for the exporter and the window. CMake downloads their dependencies (capstone, zstd and others; for the window also glfw, freetype, ImGui and more) from their GitHub repositories, and applies patches with `patch`, which Git for Windows has in `usr\bin`: add it to `PATH`. When the pin moves, build the tools again.

## Operator entry points and offline validators

### `tools/dx12_research`

- [dxbc_probe.cpp](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/dx12_research/dxbc_probe.cpp) — Inspects DirectX bytecode from a trusted local OGSR shader cache.

### `tools/immersion_test`

- `analyze.py` · [DX12](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/immersion_test/analyze.py) · [Vulkan](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/immersion_test/analyze.py) — Write a report, marker strips and paired video for one scenario.
- [run_replay.ps1](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/immersion_test/run_replay.ps1) — Runs the immersion input replay and collects its results.

### `tools/renderer_research/attachments`

- `attachment_compare.py` · [DX12](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/attachments/attachment_compare.py) · [Vulkan](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/renderer_research/attachments/attachment_compare.py) — Offline A/B comparison of raw attachment dumps (r4_attachment_dump.h, schema 1).
- [calibrate_attachment_limits.py](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/renderer_research/attachments/calibrate_attachment_limits.py) — Derive attachment full-gate limits from diagnostic calibration reports.

### `tools/renderer_research/audit`

- [build_warp.cmd](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/audit/build_warp.cmd) — Builds the D3D12 WARP audit probe and its helper DLL.
- [caster_account.py](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/audit/caster_account.py) — Accounts for per-visual differences between caster receipts.
- [debug_layer_check.py](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/audit/debug_layer_check.py) — D3D12 debug-layer message gate for N8 M2 2H.
- [r5audit_check.py](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/audit/r5audit_check.py) — R5AUDIT checker for N8 M2.
- [reconcile.py](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/audit/reconcile.py) — External reconciliation of one R5AUDIT run against a CDB log.
- [sun_depth_compare.py](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/audit/sun_depth_compare.py) — Compares captured sun-cascade depth maps and receiver classifications.
- [vis_compare.py](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/audit/vis_compare.py) — Compares visibility digests across R4 and native captures or between repeats.
- [vis_r4_repeat.py](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/audit/vis_r4_repeat.py) — Checks native visibility against the variation observed across repeated R4 runs.
- [vis_repeat.py](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/audit/vis_repeat.py) — Which -r5_vis_digest fields one renderer already varies between its own runs.

### `tools/renderer_research/batch_inventory`

- [batch_inventory.py](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/batch_inventory/batch_inventory.py) — Validate TREEINV instanced-tree batches and R4SORTINV strict-sorted items.

### `tools/renderer_research/coverage`

- [coverage.py](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/coverage/coverage.py) — N8 M2 2F draw coverage: map every R4 pass-inventory scope onto native work.

### `tools/renderer_research/dynamic_inventory`

- `dynamic_inventory.py` · [DX12](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/dynamic_inventory/dynamic_inventory.py) · [Vulkan](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/renderer_research/dynamic_inventory/dynamic_inventory.py) — Validate DYNINV dynamic records in one frame of R4DRAW/R4CAST/LEVELINV logs.

### `tools/renderer_research/etw`

- [main.cpp](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/etw/main.cpp) — Exports scheduler events from a Windows ETL capture.
- [occupancy.py](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/etw/occupancy.py) — Conditional scheduler coverage of pre-qualified stationary sun captures.
- [verify_cpu.py](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/etw/verify_cpu.py) — Correlate a pre-qualified stationary sun log with an offline ETW CSV.

### `tools/renderer_research/frozen`

- `replay11.cpp` · [DX12](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/frozen/replay11.cpp) · [Vulkan](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/renderer_research/frozen/replay11.cpp) — Replays a frozen draw archive through D3D11.
- `replay12.cpp` · [DX12](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/frozen/replay12.cpp) · [Vulkan](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/renderer_research/frozen/replay12.cpp) — Replays a frozen draw archive through D3D12.
- [run_indirect.ps1](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/frozen/run_indirect.ps1) — Runs the frozen replay's indirect-draw comparisons.

### `tools/renderer_research/grouping`

- [main.cpp](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/grouping/main.cpp) — Groups draw records offline for renderer research.

### `tools/renderer_research/level_action`

- [level_action.py](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/level_action/level_action.py) — Offline torch interaction and identity verifier for -level_hands logs (N6 M3).

### `tools/renderer_research/level_actor`

- [level_actor.py](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/level_actor/level_actor.py) — Offline fail-closed validator for one actor registration lifecycle (LEVELACTOR).

### `tools/renderer_research/level_catalog`

- [check_level_probe.py](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/renderer_research/level_catalog/check_level_probe.py) — Validate two R4 LEVELCAT/VKGRAPH load cycles against private level files.
- [check_r4_selection.py](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/renderer_research/level_catalog/check_r4_selection.py) — Bind R4 LEVELINV selections to independently parsed private level sources.
- [level_catalog.py](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/level_catalog/level_catalog.py) — Portable offline validator for the LEVELCAT marker stream against level source files.

### `tools/renderer_research/level_draw`

- [level_draw.py](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/level_draw/level_draw.py) — Offline validator for N2 M2/M3/M4 per-view level diagnostic dumps and logs.

### `tools/renderer_research/level_inventory`

- `level_inventory.py` · [DX12](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/level_inventory/level_inventory.py) · [Vulkan](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/renderer_research/level_inventory/level_inventory.py) — Validate LEVELINV draw/caster inventories against the R4DRAW/R4CAST streams.

### `tools/renderer_research/level_life`

- [Invoke-WindowProbe.ps1](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/level_life/fixtures/Invoke-WindowProbe.ps1) — Bounded minimize/restore window probe for an already-running xrEngine.
- [level_life.py](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/level_life/level_life.py) — Offline fail-closed validator for N5 level-life telemetry (LEVELLIFE logs).

### `tools/renderer_research/level_lighting`

- [cascades.py](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/level_lighting/cascades.py) — Independent CPU checker for R4 sun72 shadow-cascade planes in one schema-1 r4_attachment_dump directory, with an optional strict A/B comparison.
- [deferred.py](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/level_lighting/deferred.py) — Independent CPU validator for the N7 M1 deferred-lighting live roots.
- `direct.py` · [DX12](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/level_lighting/direct.py) · [Vulkan](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/renderer_research/level_lighting/direct.py) — Independent offline CPU regression gate for the N7 M1 direct lighting.
- [forward.py](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/level_lighting/forward.py) — Offline validator for the N7 M4 priority-one static forward stream rows.
- [gbuffer.py](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/level_lighting/gbuffer.py) — Independent CPU decoder and validator for R4 G-buffer attachment planes.
- [gloss.py](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/level_lighting/gloss.py) — Independent CPU validator for the N7 M1 static gloss stream (LEVELGBGLOSS).
- [highlights.py](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/level_lighting/highlights.py) — Witness-only HDR-readiness checker for the N7 lighting stage planes.
- [inputs.py](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/level_lighting/inputs.py) — Independent offline validator for the N7 M1 lighting input log rows.
- [materials.py](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/level_lighting/materials.py) — Independent CPU validator for the N7 M1 static material stream.
- [model_cast.py](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/level_lighting/model_cast.py) — N7 M2 offline checker for one inventory play of dynamic model sun casters.
- [models.py](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/level_lighting/models.py) — Independent CPU verifier for the N7 M1 animated surface gate (LEVELMODEL).
- [pn.py](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/level_lighting/pn.py) — Independent CPU verifier for the N7 M1 deferred PN tessellation gate (LEVELMODELPN).
- [receiver.py](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/level_lighting/receiver.py) — Independent offline CPU regression gate for the N7 M4 level receiver.
- [sprites.py](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/level_lighting/sprites.py) — Independent offline validator for the N7 M4 C sprite particle log rows.
- [static_cast.py](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/level_lighting/static_cast.py) — N7 M2 offline checker for one inventory play of static sun-caster lists.
- [sun_control.py](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/level_lighting/sun_control.py) — Strict CPU checker for N7 M3 sun-depth controls at play 250.
- [sun_depth.py](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/level_lighting/sun_depth.py) — N7 M2 offline checker for native sun depth maps against pinned R4 references.
- [tree_cast.py](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/level_lighting/tree_cast.py) — N7 M2 offline checker for one inventory play of interleaved tree batches.

### `tools/renderer_research/level_live`

- `level_live.py` · [DX12](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/level_live/level_live.py) · [Vulkan](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/renderer_research/level_live/level_live.py) — Validates paired live-level renderer receipts, draw records and sampled attachments.

### `tools/renderer_research/level_projection`

- [level_projection.py](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/level_projection/level_projection.py) — Offline validator for N3 live main-view level draw receipts against level sources.

### `tools/renderer_research/level_texture`

- `level_texture.py` · [DX12](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/level_texture/level_texture.py) · [Vulkan](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/renderer_research/level_texture/level_texture.py) — Portable offline validator for the LEVELTEX marker stream against the raw level file.

### `tools/renderer_research/level_ui`

- [level_ui.py](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/level_ui/level_ui.py) — Offline -level_ui capture verifier (N6 M4 worker E).

### `tools/renderer_research/level_walk`

- `level_walk.py` · [DX12](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/level_walk/level_walk.py) · [Vulkan](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/renderer_research/level_walk/level_walk.py) — Offline cordon wall-push validator for immersion_route_capture route CSVs (N5 M1).

### `tools/renderer_research/n8_ui`

- [uicheck.py](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/n8_ui/uicheck.py) — N8 M2 2E offline UI checker.

### `tools/renderer_research/native12`

- [fence_tests.cmake](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/native12/fence_tests.cmake) — Included by native12/CMakeLists.txt; also run as a CTest subprocess checker.
- [replay.cpp](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/native12/replay.cpp) — Replays a fixture through the native D3D12 diagnostic path.
- [smoke.cpp](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/native12/smoke.cpp) — Checks D3D12 initialization and repeated rendering on WARP or hardware.

### `tools/renderer_research/nativevk`

- [fixture.cpp](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/renderer_research/nativevk/fixture.cpp) — Exercises Vulkan fixture replay and attachment output.
- [linked.cpp](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/renderer_research/nativevk/linked.cpp) — Replays linked draw captures through Vulkan.
- [host.cpp](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/renderer_research/nativevk/offscreen/host.cpp) — Runs the native Vulkan offscreen pass probes.
- [module_frames.cpp](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/renderer_research/nativevk/offscreen/module_frames.cpp) — Run under the shared test lock with R5_WINDOW_POS=x,y and -bg_window last.
- [module_level.cpp](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/renderer_research/nativevk/offscreen/module_level.cpp) — Checks the isolated Vulkan module's level interface.
- [opaque.cpp](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/renderer_research/nativevk/opaque.cpp) — Replays the Vulkan opaque-draw comparison workload.
- [main.cpp](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/renderer_research/nativevk/visibility/main.cpp) — Phase 4.2: standalone Vulkan GPU visibility compute and indirect draws.
- [yard_shaders.py](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/renderer_research/nativevk/yard/yard_shaders.py) — Offline SPIR-V generator for the Vulkan rail-yard draw (yardvk::Draw).

### `tools/renderer_research/overlap`

- [analyze.py](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/overlap/analyze.py) — Offline analysis of explicitly paired synthetic renderer submissions.
- [attachments.py](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/overlap/attachments.py) — Validate the measured GA attachment readback profile and full issue ledger.
- [candidates.py](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/overlap/candidates.py) — Freeze two-view static candidates and a separate geometric oracle.
- `casters.py` · [DX12](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/overlap/casters.py) · [Vulkan](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/renderer_research/overlap/casters.py) — Summarize one aligned R4DRAW and R4CAST diagnostic capture.
- `compute.py` · [DX12](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/overlap/compute.py) · [Vulkan](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/renderer_research/overlap/compute.py) — Validate the entire GPU mask before classifying original R4 slots.
- [coverage_range.py](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/overlap/coverage_range.py) — Check one positive frozen range and each final-draw omission on both APIs.
- `duplicate.py` · [DX12](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/overlap/duplicate.py) · [Vulkan](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/renderer_research/overlap/duplicate.py) — Validate duplicate or input-replacement probe evidence for a linked lens capture.
- [final.py](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/overlap/final.py) — Validate final-frame parity and optional compact binding-bank evidence.
- `freeze.py` · [DX12](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/overlap/freeze.py) · [Vulkan](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/renderer_research/overlap/freeze.py) — Validate a frozen draw archive against its legacy renderer capture.
- [indirect_report.py](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/overlap/indirect_report.py) — Verify GPU-generated argument diagnostics in addition to the depth controls.
- [indirect_slots.py](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/overlap/indirect_slots.py) — Bind a frozen static range to its original view and verified bounds.
- `issue.py` · [DX12](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/overlap/issue.py) · [Vulkan](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/renderer_research/overlap/issue.py) — Validate R4 issue records against the complete frame-local snapshot ledger.
- `motion.py` · [DX12](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/overlap/motion.py) · [Vulkan](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/renderer_research/overlap/motion.py) — Compare two ordered static-draw captures across a camera movement.
- `r4_draw.py` · [DX12](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/overlap/r4_draw.py) · [Vulkan](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/renderer_research/overlap/r4_draw.py) — Convert one diagnostic R4DRAW log block into offline research inputs.
- `selection.py` · [DX12](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/overlap/selection.py) · [Vulkan](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/renderer_research/overlap/selection.py) — Reconstruct and replay frame-local static-leaf selections from an issue log.
- `snapshot.py` · [DX12](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/overlap/snapshot.py) · [Vulkan](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/renderer_research/overlap/snapshot.py) — Validate and summarize ordered R4SNAP records in a diagnostic log.
- [survey.py](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/overlap/survey.py) — Find visible candidate ranges, never a substitute for pixel and skip tests.
- `transition.py` · [DX12](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/overlap/transition.py) · [Vulkan](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/renderer_research/overlap/transition.py) — Validate an opt-in R4 lens transition trace from a real replay.
- `twin.py` · [DX12](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/overlap/twin.py) · [Vulkan](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/renderer_research/overlap/twin.py) — Validate ordered attachment and twin comparison evidence from one frame.

### `tools/renderer_research/override`

- [verify.py](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/override/verify.py) — Validate marker counts alongside the ordered twin capture.

### `tools/renderer_research/pass_inventory`

- [pass_inventory.py](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/pass_inventory/pass_inventory.py) — Validate R4PASS pass-order and R4LAYOUT layout blocks in xray logs.

### `tools/renderer_research/probe`

- [report.py](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/probe/report.py) — Parse saved stdout from the unmodified dxbc_probe; never runs the probe.

### `tools/renderer_research/queries`

- [validation_tests.cpp](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/queries/validation_tests.cpp) — Validation tests diagnostic for queries.
- [warp_validation.cpp](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/queries/warp_validation.cpp) — Warp validation diagnostic for queries.

### `tools/renderer_research/reference11`

- [assert_fault.cmake](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/reference11/assert_fault.cmake) — Assert fault diagnostic for reference11.
- `replay.cpp` · [DX12](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/reference11/replay.cpp) · [Vulkan](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/renderer_research/reference11/replay.cpp) — Replay diagnostic for reference11.

### `tools/renderer_research/route`

- [Invoke-GaDiagnostic.ps1](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/route/Invoke-GaDiagnostic.ps1) — Keep only the engine command line short. Never create drive-root paths.
- `route_validator.py` · [DX12](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/route/route_validator.py) · [Vulkan](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/renderer_research/route/route_validator.py) — Offline validator and pair comparator for immersion_route_capture CSVs.

### `tools/renderer_research/runs`

- [run.py](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/runs/run.py) — Run the standalone renderer correctness replays serially.

### `tools/renderer_research/startup`

- [startup.py](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/startup/startup.py) — Startup diagnostic for startup.

### `tools/renderer_research/timing`

- [engine_timeline.py](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/timing/engine_timeline.py) — Validate R5TIME engine timeline rows against the R4 stationary window.
- [game_audit.py](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/timing/game_audit.py) — Audit historical same-input camera and PiP behaviour.
- `overhead.py` · [DX12](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/timing/overhead.py) · [Vulkan](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/renderer_research/timing/overhead.py) — Validate and summarize the fixed instrumentation-overhead series.
- [pressure.py](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/timing/pressure.py) — Measure repeated static submissions in the full R4 stationary workload.
- [r4_log.py](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/timing/r4_log.py) — Parse provisional R4CAP v1 records from mixed game logs.
- [r5_pairs.py](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/timing/r5_pairs.py) — Validate and compare the fixed R4 vs R5 serial series.
- [reconcile.py](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/timing/reconcile.py) — Reconcile synthetic timestamp intervals against an independent ordered schema.
- `run_dispatch.ps1` · [DX12](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/timing/run_dispatch.ps1) · [Vulkan](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/renderer_research/timing/run_dispatch.ps1) — Runs dispatch.
- `run_overhead.ps1` · [DX12](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/timing/run_overhead.ps1) · [Vulkan](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/renderer_research/timing/run_overhead.ps1) — Runs overhead.
- [run_r5.ps1](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/timing/run_r5.ps1) — Runs r5.
- `series.py` · [DX12](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/timing/series.py) · [Vulkan](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/renderer_research/timing/series.py) — Validate and summarize a complete stationary timing series.
- `stationary.py` · [DX12](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/timing/stationary.py) · [Vulkan](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/renderer_research/timing/stationary.py) — Validate an aligned stationary replay and its optional R4 capture.
- `sun_pairs.py` · [DX12](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/timing/sun_pairs.py) · [Vulkan](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/renderer_research/timing/sun_pairs.py) — Validate and compare five ordered sun-draw on/off pairs.
- [yard.py](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/timing/yard.py) — Validate and compare the R4 vs R5 yard benchmark series.
- [yard_images.py](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/timing/yard_images.py) — Check the two yard API paths at three predeclared camera frames.

### `tools/renderer_research/trace_audit`

- [audit.py](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/trace_audit/audit.py) — Audit Render containment in December 2026 Tracy GPU CSV exports.

### `tools/renderer_research/validation`

- [validation_tests.cpp](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/validation/validation_tests.cpp) — Validation tests diagnostic for validation.

### `tools/renderer_research/visibility`

- `run.ps1` · [DX12](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/visibility/run.ps1) · [Vulkan](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/renderer_research/visibility/run.ps1) — Runs the D3D visibility probes against previously frozen capture inputs.
- [visibility11.cpp](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/visibility/visibility11.cpp) — The program compiles cull.hlsl (entry CSMain, profile cs_5_0) and runs one.
- [visibility12.cpp](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/visibility/visibility12.cpp) — The program compiles cull.hlsl (entry CSMain, profile cs_5_0) and runs one.

### `tools/vulkan_research`

- [Compare-CordonInputs.ps1](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/Compare-CordonInputs.ps1) — Supply the original DX12 JSON. Mismatches are reported, an incomplete manifest is an error.
- [R5Game.ps1](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/R5Game.ps1) — Game hand-over shared by every launcher that takes the test lock: the lock is released only after our own.
- [Start-VulkanCollect.ps1](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/Start-VulkanCollect.ps1) — One -vk_collect reference replay run (N7 V3a). Coordinator only; takes the shared test lock.
- [Start-VulkanYard.ps1](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/Start-VulkanYard.ps1) — Interactive launch from the private Vulkan install. Press Escape to exit.
- [V6R4Fixed.ps1](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/V6R4Fixed.ps1) — The V6 role r4-fixed: R4 with one corrected line in accum_base.ps, swapped into the play folder for one run.
- [analyze_linked.py](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/analyze_linked.py) — Strict offline comparison of linked PiP RGBA16F readbacks.
- [audit_stationary.py](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/audit_stationary.py) — Reconcile the stationary R4 control with the published ledger.
- [census_r4.py](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/census_r4.py) — V6 frame scouting: class sizes of candidate frames from R4 captures alone, and the four frames the rule picks.
- [check_atmosphere_cordon.py](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/check_atmosphere_cordon.py) — Verify N4.4 atmosphere Cordon pairs (R4 vs Vulkan), sky background.
- [check_cordon_pair.py](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/check_cordon_pair.py) — Validates cordon pair.
- [check_cordon_poses.py](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/check_cordon_poses.py) — Cross-check native diagnostic submissions against actual R4 draws.
- [check_flat_cordon.py](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/check_flat_cordon.py) — Offline N6.3 flat UI Cordon pair verifier (R4 vs Vulkan).
- [check_foliage_cordon.py](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/check_foliage_cordon.py) — Verify N4.3 foliage Cordon pairs (R4 vs Vulkan), strict main view.
- [check_hands_cordon.py](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/check_hands_cordon.py) — Validates hands cordon.
- [check_inventory.py](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/check_inventory.py) — Offline N6.3 inventory UI interaction and state verifier (R4 vs Vulkan).
- [check_light_inputs.py](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/check_light_inputs.py) — Validates light inputs.
- [check_live_cordon.py](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/check_live_cordon.py) — Verify live N3 Cordon diagnostics.
- [check_loading.py](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/check_loading.py) — Verify a private Vulkan Cordon loading run.
- [check_material_gaps.py](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/check_material_gaps.py) — Verify N4.4 diagnostic material gap receipts for the Cordon live pair (R4 vs Vulkan).
- [check_reload_cycles.py](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/check_reload_cycles.py) — Verify N5 Vulkan 3-cycle level reload run (legacy game + N52Engine2 + UI slots).
- [check_reload_trace.py](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/check_reload_trace.py) — Validate N5.2 Vulkan reload API-dump traces for surface descriptor pool and level image lifetimes.
- [check_rigid_cordon.py](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/check_rigid_cordon.py) — Validates rigid cordon.
- [check_run.py](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/check_run.py) — Refuses a game run folder that did not do what it was launched to do.
- [check_save_slot.py](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/check_save_slot.py) — Offline N6.4 save-slot, BC3 thumbnail, and reload verifier (Vulkan live).
- [check_skin_cordon.py](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/check_skin_cordon.py) — Validates skin cordon.
- [check_static_world.py](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/check_static_world.py) — Bind N3 fixed-camera indexed submissions to the N1 Cordon inputs.
- [check_surface_cordon.py](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/check_surface_cordon.py) — Verify N4.2 unlit static Cordon surface pairs (R4 vs Vulkan).
- [check_texture_samples.py](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/check_texture_samples.py) — Validate VKMIP explicit-LOD texture-sample rows in an engine log.
- [check_v3_wind.py](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/check_v3_wind.py) — The lead's three V3 wind tests on R4 captures at frame 250, opaque and unlit separately.
- [check_v6_options.py](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/check_v6_options.py) — Validates v6 options.
- [check_validation.py](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/check_validation.py) — Require that the validation layer ran and reported nothing, per Vulkan run of V5.
- [check_walk_cordon.py](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/check_walk_cordon.py) — Verify N5 wall-push Cordon pairs (R4 vs Vulkan), strict main view.
- [check_walk_input.py](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/check_walk_input.py) — Verify a private N5.1 Vulkan live walk input run (-vk_walk, no replay).
- [check_world_planes.py](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/check_world_planes.py) — Offline validator for world-render plane capture directories (main view).
- [check_world_window.py](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/check_world_window.py) — Verify N5 Vulkan live-world resize, minimize/suspend, restore/resume, and 1440p recovery runs.
- [compare_fixture.py](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/compare_fixture.py) — Compare raw synthetic fixture attachments against a reference readback.
- [depth.cpp](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/vulkan_research/depth.cpp) — Standalone Vulkan 1.3 depth/stencil R4 probe. Run in sweep.py's 2018 directory.
- [highlight_check.py](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/highlight_check.py) — N7 V6 highlight range check: values above 1.0 in the encoded scene reach the display on both sides.
- [linked_bindings.py](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/linked_bindings.py) — Check linked shader interfaces and map reflected DXBC slots to SPIR-V bindings.
- [lower_motion.py](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/lower_motion.py) — Generate pinned opaque-PS motion arithmetic probes offline; no GPU required.
- [lower_terrain.py](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/lower_terrain.py) — RTX 3090 terrain experiment.
- [lower_transform.py](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/lower_transform.py) — Diagnostic VS lowering for the pinned R4 shader.
- [make_v6_options_script.py](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/make_v6_options_script.py) — Vanilla's actor update; the loose scripts of other installs keep this head.
- [moving.py](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/moving.py) — Offline survey and verification for two-frame moving R4 captures (Phase 3.3).
- [opaque_digest.cpp](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/opaque_digest.cpp) — Opaque digest diagnostic.
- [opaque_ledger.py](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/opaque_ledger.py) — Build the local opaque ledger without publishing attachments or paths.
- [opaque_vs11.cpp](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/opaque_vs11.cpp) — Diagnostic only. Observe the pinned DXBC vertex transform before clipping.
- [make_place_script.py](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/place/make_place_script.py) — GA's bind_stalker.script plus a one-time placement of the actor, and optionally the game time and weather, for the V5 sun and wall scouting.
- [reflect.cpp](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/reflect.cpp) — Reflect diagnostic.
- [run_fixture.ps1](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/run_fixture.ps1) — PowerShell 7, from the repository root. Builds and file comparisons stay outside the lock.
- [run_opaque_control.ps1](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/run_opaque_control.ps1) — Runs opaque control.
- [run_yard.ps1](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/run_yard.ps1) — PowerShell 7. One private-install launch, including cleanup under the shared lock.
- [scout_v5.py](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/scout_v5.py) — Numbers from the R4-only V5 scouting runs (Run-V5Scout.ps1).
- [terrain_ledger.py](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/terrain_ledger.py) — Audit terrain runs, repeats and skip controls without exporting private inputs.
- [translate_opaque.py](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/translate_opaque.py) — Translate pinned R4 shader stages offline.
- [trim_v6_replays.py](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/trim_v6_replays.py) — End each V6 replay 30 play frames after its last scored frame.
- [v6_freeze.py](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/v6_freeze.py) — V6 freeze diagnostic.
- [v6_pictures.py](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/v6_pictures.py) — V6 review pictures: what the lead looks at before signing the result.
- [v6_seal.py](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/v6_seal.py) — V6 run seal: what a run folder held when its run was accepted.
- [validate_capture.py](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/validate_capture.py) — Fail-closed offline validation of one measured Vulkan capture directory.
- [verify_deferred_shaders.py](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/verify_deferred_shaders.py) — Verify the deferred level-lighting shader build with real SDK tools.
- [verify_linked.py](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/verify_linked.py) — Verify a linked PiP producer and GS lens against the cold and warm captures.
- [verify_proof.py](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/verify_proof.py) — Offline gate for the paired R4 opaque capture.
- [visibility_inputs.py](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/visibility_inputs.py) — Freezes and verifies the Phase 4 oracle inputs from Git and pre-existing capture archives.

## Readers and launchers for historical evidence

The Phase 4 visibility capture command belongs to the original frozen research setup. The current offline reader uses the historical Git inputs and the retained DX12 results ledger. [Frozen command](https://github.com/Murzinio/OGSR-R5/blob/70c6f65feae4c2e9bc2b581af22bc88d80e84de5/tools/renderer_research/overlap/CANDIDATES.md#L9) · [Retained ledger](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/docs/renderer/evidence/2026-12-13-compute.csv)

- [compare_colour.py](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/frozen/compare_colour.py) — Compares raw colour attachments from two frozen replays. The DX12 and Vulkan sources are byte-identical.
- [water_pixels.py](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/pond/water_pixels.py#L3) — Counts water pixels against captured Vulkan depth using level geometry and saved per-frame receipts.
- [water_views.py](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/pond/water_views.py#L3) — Finds candidate Cordon water viewpoints from geometry, collision and recorded forward draw logs.

### `tools/dx12_research`

- [summarize.py](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/dx12_research/summarize.py) — Summarizes DX12 research probe results.

### `tools/renderer_research`

- [caps.cpp](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/caps.cpp) — Caps diagnostic.
- [intervals.py](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/intervals.py) — Partition PiP GPU timestamps by boundaries in the December 2026 Tracy exports.

### `tools/renderer_research/cutover`

- [verify6.py](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/cutover/verify6.py) — Judges saved logs from the DX12 2G and 2H cutover matrix.

### `tools/renderer_research/level_catalog`

- [catalog_crosscheck.cpp](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/renderer_research/level_catalog/catalog_crosscheck.cpp) — CPU-only independent cross-check of level_reader against level_catalog.

### `tools/renderer_research/n7_interactive`

- [Start-N7.cmd](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/n7_interactive/Start-N7.cmd) — Starts N7.

### `tools/renderer_research/native12`

- [shader_check.cpp](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/native12/shader_check.cpp) — Reads every per-permutation entry below an R4 `shaders_cache` directory.

### `tools/renderer_research/timing`

- [engine_evidence.py](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/timing/engine_evidence.py) — Summarize qualified engine series and retain enough data to redo every pairing.
- [legacy.py](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/timing/legacy.py) — Historical validator for original .bench.csv stationary replay archives.
- [run_pressure.ps1](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/timing/run_pressure.ps1) — Runs pressure.
- [run_yard.ps1](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/timing/run_yard.ps1) — Standalone R5 yard timing series. Adapted from the run_r5.ps1 serial.
- [sample_memory.ps1](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/timing/sample_memory.ps1) — Sample Windows per-process GPU memory in a dedicated diagnostic launch.
- [start_yard.ps1](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/timing/start_yard.ps1) — Interactive local launcher. Never replace xrEngine.exe. Keep the executable.

### `tools/renderer_research/velocity_fixture`

- [verify_motion.py](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/velocity_fixture/verify_motion.py) — Verifies motion.

### `tools/vulkan_research`

- [Invoke-VulkanLoadingWindow.ps1](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/Invoke-VulkanLoadingWindow.ps1) — Runs Vulkan Loading Window.
- [Invoke-VulkanWalkInput.ps1](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/Invoke-VulkanWalkInput.ps1) — Gemini 4 Hydrogen (Medium). PID, window ownership and fresh log checks adapted.
- [Invoke-VulkanWorldWindow.ps1](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/Invoke-VulkanWorldWindow.ps1) — Bounded live-world resize, minimize/suspend, restore/resume, and 1440p.
- [Run-V3R4.ps1](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/Run-V3R4.ps1) — Records the historical R4 controls for Vulkan V3 comparison.
- [Run-V4.ps1](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/Run-V4.ps1) — Runs the historical Vulkan V4 capture and comparison route.
- [Run-V5.ps1](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/Run-V5.ps1) — Runs the historical Vulkan V5 capture and scoring route.
- [Run-V5Scout.ps1](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/Run-V5Scout.ps1) — Runs V5Scout.
- [analyze_footprint.py](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/analyze_footprint.py) — Estimate texture-space footprint singular values from paired coarse gradients.
- [analyze_grid.py](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/analyze_grid.py) — Compare tagged mip samples at known, axis-aligned texture gradients.
- [analyze_mips.py](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/analyze_mips.py) — Check the mip-ID control independently of whole-draw parity.
- [analyze_opaque.py](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/analyze_opaque.py) — Offline diagnostic only.
- [analyze_yard.py](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/analyze_yard.py) — Check the yard swapchain captures.
- [audit_shadow.py](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/audit_shadow.py) — Check the inherited D3D11 cascade twin images and deliberate fault.
- [build_sampling.py](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/build_sampling.py) — Build paired diagnostic pixel shaders without accessing a graphics device.
- [check_cordon_history.py](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/check_cordon_history.py) — Validate R4 control history continuity in an accepted full attachment report.
- [compare_cut.py](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/compare_cut.py) — Revision 9 proof: a short-replay R4 run against the full-length R4 run of the same frames.
- [density.py](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/density.py) — Summarize paired L064 submission pressure.
- [lifetime_ledger.py](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/lifetime_ledger.py) — Extract and recheck both independent historical terrain stress processes.
- [light_ledger.py](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/light_ledger.py) — Audit captured lighting and skipped-draw controls.
- [linked_ledger.py](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/linked_ledger.py) — Audit the Phase 3.2 linked experiments.
- [lower_normal.py](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/lower_normal.py) — Test explicit arithmetic orders for the pinned terrain shaders.
- [lower_sun.py](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/lower_sun.py) — Use the terrain ordered FMA diagnostic on the single pinned shadow transform.
- [predict_casters.py](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/predict_casters.py) — Predicts sun-cascade caster contribution from captured geometry using the built rasterizer.
- [probe_transform.py](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/probe_transform.py) — Compare DXBC stream output against alternative dot product evaluation orders.
- [run_capture.ps1](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/run_capture.ps1) — Runs capture.
- [run_density.ps1](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/run_density.ps1) — Runs density.
- [run_edges.ps1](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/run_edges.ps1) — Runs edges.
- [run_light.ps1](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/run_light.ps1) — Runs light.
- [run_linked11.ps1](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/run_linked11.ps1) — Runs linked11.
- [run_linked_vk.ps1](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/run_linked_vk.ps1) — Runs linked vk.
- [run_materials.ps1](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/run_materials.ps1) — Runs materials.
- [run_moving.ps1](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/run_moving.ps1) — Runs moving.
- [run_opaque_vk.ps1](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/run_opaque_vk.ps1) — Runs opaque vk.
- [run_proof_replay.ps1](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/run_proof_replay.ps1) — R4 proof pair. CPU verification precedes each series. Never nest the shared lock.
- [run_sampling_probe.ps1](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/run_sampling_probe.ps1) — Runs sampling probe.
- [run_sun.ps1](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/run_sun.ps1) — Runs sun.
- [run_visibility.ps1](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/run_visibility.ps1) — Runs visibility.
- [score_v3_r4.py](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/score_v3_r4.py) — Gates Vulkan V3 G-buffer captures against R4 attachment dumps, split by pixel class.
- [score_v4.py](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/score_v4.py) — Gates Vulkan V4 lit colour against R4 captures of one viewpoint, by pixel class.
- [score_v5.py](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/score_v5.py) — Gates Vulkan V5 against ordinary R4 captures of one viewpoint, stage by stage.
- [sun_ledger.py](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/sun_ledger.py) — Audit stationary sun0 replays.
- `sweep.py` · [DX12](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/vulkan_research/sweep.py) · [Vulkan](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/sweep.py) — Compile a fixed slice of R4.
- [tree_stream_output.cpp](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/tree_stream_output.cpp) — Standalone D3D11 stream-output witness for the pinned VSTree.dxbc.
- [verify_cordon_faults.py](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/verify_cordon_faults.py) — Require real omission and transform controls, including pixel changes.
- [verify_flat_shaders.py](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/verify_flat_shaders.py) — Verify the flat HUD composition shader build with real SDK tools.
- [verify_lighting_shaders.py](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/verify_lighting_shaders.py) — Verify the lighting shader build with real SDK tools.
- [verify_loading_controls.py](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/verify_loading_controls.py) — Replay Cordon N2 negative controls offline, excluding private data from Git.
- [verify_rigid_shaders.py](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/verify_rigid_shaders.py) — Verify the rigid-body shader build with real SDK tools.
- [verify_skin_shaders.py](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/verify_skin_shaders.py) — Verify the skinned shader build with real SDK tools.
- [verify_sun.py](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/verify_sun.py) — Verify first-cascade depth captures against the R4 issue ledger and shader cache.
- [verify_surface_shaders.py](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/verify_surface_shaders.py) — Verify the surface shader build with real SDK tools.
- [yard_times.py](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/vulkan_research/yard_times.py) — Summarize paired yard host intervals, checking each launch and sample.
