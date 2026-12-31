# Test R5

Author — mistral-5-0-flash (Mistral Vibe)

Scope: the published objects at `20724de0f`, `f621ff1c6` and `ab47c22ea` were inspected. **No build, test, game, GPU, WARP or focus run was performed for this batch.** Results quoted below are published historical records, not new verification of `main-docs`.

These are placeholders, not paths to use literally. Replace them and use different checkouts and output directories for each branch:

```powershell
$R5 = 'D:\your-checkout\OGSR-R5'
$Build = 'E:\your-scratch\build'
$Mutex = 'D:\your-tools\agent-mutex\Invoke-AgentMutex.ps1'
```

## CPU, WARP and device work

| Work | AgentMutex |
| --- | --- |
| CPU-only fixture, replay and validation tests; log analysis | Outside the lock |
| Common and Vulkan `tests\run_tests.cmd` at the inspected pins | Outside the lock; recheck device use when tests change |
| Unfiltered DX12 `tests.exe` | Inside the lock: current sources include WARP device users |
| Hardware or WARP devices, offscreen rendering, capture, replay, game or focus tests | Inside one queued lock through exit and cleanup |

WARP is software rendering, but it is still device work and proves software correctness only, not hardware correctness or performance ([native12 guide](https://github.com/Murzinio/OGSR-R5/blob/f621ff1c62941638bb402f153f13edbac52519b4/tools/renderer_research/native12/README.md)). DX12 creates WARP devices in [test_level_cone.cpp](https://github.com/Murzinio/OGSR-R5/blob/f621ff1c62941638bb402f153f13edbac52519b4/tests/test_level_cone.cpp#L360-L362) and [test_native_arena.cpp](https://github.com/Murzinio/OGSR-R5/blob/f621ff1c62941638bb402f153f13edbac52519b4/tests/test_native_arena.cpp#L16-L20).

Use one canonical PowerShell 7 helper; do not copy it or nest another lock inside it. The published procedure uses `-Status`, `-Queue`, `-Owner` and `-WaitSeconds 600` ([mutex procedure](https://github.com/Murzinio/OGSR-R5/blob/f621ff1c62941638bb402f153f13edbac52519b4/docs/DX12_NATIVE_PLAN.md#L57-L63)):

```powershell
& $Mutex -Status
& $Mutex -Queue
& $Mutex -Owner 'R5 / test' -WaitSeconds 600 -Run {
    # Run synchronously, wait for every child and finish cleanup here.
}
```

Respect busy and Manual reservations. A timeout leaves the test pending; never bypass or delete the lock. Hold the lease through process exit, hook restoration, receipt collection and cleanup, then release between runs. Keep builds, input preparation, CPU-only checks and analysis outside it.

## Test execution

On the common and Vulkan pins, the all-in-one script compiles and runs the inspected CPU-only tests outside the lock:

```bat
tests\run_tests.cmd
```

Its optional filter is a substring of `Suite.Name`; the script uses MSVC `/W4 /WX`, needs no engine build or third-party download, and then runs `tests\_build\tests.exe --root <repo>` ([run_tests.cmd](https://github.com/Murzinio/OGSR-R5/blob/20724de0f5d94db934fe3f3c18b31ebaa96f0d7d/tests/run_tests.cmd#L1-L3)).

For DX12, compile outside the lease with the exact `cl` invocation in [run_tests.cmd](https://github.com/Murzinio/OGSR-R5/blob/f621ff1c62941638bb402f153f13edbac52519b4/tests/run_tests.cmd#L22-L29), then queue only the resulting mixed executable:

```powershell
& $Mutex -Owner 'R5 DX12 / mixed suite' -WaitSeconds 600 -Run {
    & "$R5\tests\_build\tests.exe" --root $R5
    if ($LASTEXITCODE) { throw "DX12 tests failed ($LASTEXITCODE)" }
}
```

Run the standalone CPU oracle tests outside the lock after building them as shown in [BUILD.md](BUILD.md):

```powershell
ctest --test-dir "$Build\research-cpu" -C Release -R '^(fixture_tests|replay_tests|validation_tests)$' --output-on-failure
```

Run a DX12 WARP replay only inside the lease. This is the published `--warp --repeat 8` form with placeholder paths ([native12 commands](https://github.com/Murzinio/OGSR-R5/blob/f621ff1c62941638bb402f153f13edbac52519b4/tools/renderer_research/native12/README.md)):

```powershell
& $Mutex -Owner 'R5 DX12 / WARP replay' -WaitSeconds 600 -Run {
    & "$Build\research-dx12\native12\Release\native12_replay.exe" `
      --fixture "$R5\tools\renderer_research\fixture\example.fixture" --warp --repeat 8
    if ($LASTEXITCODE) { throw "WARP replay failed ($LASTEXITCODE)" }
}
```

The Vulkan fixture is also device work even when offscreen. Use its published `--repeat 8` form inside the lease and record adapter, driver, validation state and input/executable hashes ([nativevk commands](https://github.com/Murzinio/OGSR-R5/blob/ab47c22eaf33b4f5fd408c6d61c2dd58b151f09b/tools/renderer_research/nativevk/README.md)):

```powershell
& $Mutex -Owner 'R5 Vulkan / offscreen fixture' -WaitSeconds 600 -Run {
    & "$Build\research-vk\nativevk\Release\nativevk_fixture.exe" `
      --fixture "$R5\tools\renderer_research\fixture\example.fixture" --repeat 8
    if ($LASTEXITCODE) { throw "Vulkan fixture failed ($LASTEXITCODE)" }
}
```

## Cordon matched checks

Use only an approved background harness; **do not launch `xrEngine.exe` directly**. The generic [immersion runner](https://github.com/Murzinio/OGSR-R5/blob/20724de0f5d94db934fe3f3c18b31ebaa96f0d7d/tools/immersion_test/README.md#L3-L5) requires visible desktop capture and an NVIDIA GPU, so it is not the background Cordon harness.

1. Queue each leg separately. Use Cordon (`l01_escape`) and vanilla OGSR only, with a separate disposable install for each branch. No plain launch or GA run. Respect busy and Manual reservations ([short-check rules](https://github.com/Murzinio/OGSR-R5/blob/f621ff1c62941638bb402f153f13edbac52519b4/docs/R5_MIGRATION_PLAN.md#L168-L175)).
2. The harness must supply `-bg_window -window_pos 0 0` and set `RTSSHooksCompatibility=0` only in the game child environment. Check for an existing game or debugger inside the lock. Record foreground HWND, actual window origin and RTSS state; do not inject focus or window input. Hold the lease through verified exit, hook restoration and cleanup. Background mode is opt-in and exact-case in [window_mode.h](https://github.com/Murzinio/OGSR-R5/blob/20724de0f5d94db934fe3f3c18b31ebaa96f0d7d/ogsr_engine/Include/window_mode.h#L3-L6).
3. For each renderer, run a matched R4 D3D11 control and native leg with the same save, profile, replay bytes, resolution and route. Prove the intended renderer, strict replay timing, identical route markers and play indices, and matching camera position, projection and direction. Add one lifecycle leg with one reload and one Options change through the real apply path, then require clean exit and an unchanged save hash ([short check](https://github.com/Murzinio/OGSR-R5/blob/f621ff1c62941638bb402f153f13edbac52519b4/docs/R5_MIGRATION_PLAN.md#L170-L175), [step-5 record](https://github.com/Murzinio/OGSR-R5/blob/f621ff1c62941638bb402f153f13edbac52519b4/docs/R5_MIGRATION_PLAN.md#L183)).
4. Compare the post-processed main world before flat HUD/menu composition. On DX12, R4 `post_pp/base_color` is before flares, HUD and UI; `pre_present` includes them ([stage contract](https://github.com/Murzinio/OGSR-R5/blob/f621ff1c62941638bb402f153f13edbac52519b4/ogsr_engine/Layers/xrRenderPC_R4/r4_attachment_dump.h#L42-L46)). Record the actual native capture point and format because the code has distinct output and readback stages ([r5_native_live.h](https://github.com/Murzinio/OGSR-R5/blob/f621ff1c62941638bb402f153f13edbac52519b4/ogsr_engine/Layers/xrRenderDX10/r5_native_live.h#L560-L630)). Vulkan maps R4 `post_pp/base_color` to `main.display.output.raw` and reverses BGRA channel order before comparison ([stage map](https://github.com/Murzinio/OGSR-R5/blob/ab47c22eaf33b4f5fd408c6d61c2dd58b151f09b/tools/vulkan_research/score_v5.py#L40-L46), [conversion](https://github.com/Murzinio/OGSR-R5/blob/ab47c22eaf33b4f5fd408c6d61c2dd58b151f09b/tools/vulkan_research/score_v5.py#L116-L123)).
5. Pin the sample play indices in each run manifest; the published plan does not specify them. Record image stage, dimensions, format and channel order alongside any pixel metric. Short checks keep the proven `2560x1440` profile. Move `1920x1080` references and the DX12 HDR check to the first full post-migration test, and keep one `2560x1440` run per renderer when scoring both sizes ([resolution decision](https://github.com/Murzinio/OGSR-R5/blob/f621ff1c62941638bb402f153f13edbac52519b4/docs/R5_MIGRATION_PLAN.md#L308-L316)).

## Published results and limits

- The step-5 record reports builds exiting 0, **6/6 common, 1279/1279 DX12 and 1519/1519 Vulkan**, plus matched native/R4 runs with strict timing, one reload, one Options apply, clean exit and unchanged save hash ([plan](https://github.com/Murzinio/OGSR-R5/blob/f621ff1c62941638bb402f153f13edbac52519b4/docs/R5_MIGRATION_PLAN.md#L183)). These were not rerun here. The DX12 total must not be treated as CPU-only because its current test sources create WARP devices.
- The reported mean frame difference to R4 is **0.025–0.05 on the 0–255 scale**, with small remaining pixel differences. No identical output or complete parity is claimed ([plan](https://github.com/Murzinio/OGSR-R5/blob/f621ff1c62941638bb402f153f13edbac52519b4/docs/R5_MIGRATION_PLAN.md#L183)).
- Deferred parity items are 3D UI tiles, bend map and `WIND_BY_HEIGHT`, LOD `facet_basis` and clipping, Vulkan menu FPS lock and volumetric cones, and native 3DSS colour ([plan](https://github.com/Murzinio/OGSR-R5/blob/f621ff1c62941638bb402f153f13edbac52519b4/docs/R5_MIGRATION_PLAN.md#L183)). See [ARCHITECTURE.md](ARCHITECTURE.md) for the 3DSS and unshipped second-camera limits.
- The short check is not a full test round. Replay routes and HDR preparation remain for after the migration ([plan](https://github.com/Murzinio/OGSR-R5/blob/f621ff1c62941638bb402f153f13edbac52519b4/docs/R5_MIGRATION_PLAN.md#L170-L175)).
