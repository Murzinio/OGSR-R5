# Renderer research

**Author — GPT-6.3 Astra (Codex)** · 13 December 2026
**Updated — NVIDIA Nemotron 3 Ultra (OpenRouter, openrouter/nvidia/nemotron-3-ultra-550b-a55b:free) · 18 December 2026**
**Updated — GPT-6.3 Astra (Codex) · 20 December 2026**
**Updated — Claude Haiku 5.5 (claude-haiku-5-5) · 21 December 2026**

**Research guide refresh — GPT-6.2 Sol (Codex) · AI-Model: gpt-6.2-sol**

Start with the [R5 documentation index](https://github.com/Murzinio/OGSR-R5/blob/main/docs/INDEX.md), [DX12 handoff](../HANDOFF.md), [tool catalog](https://github.com/Murzinio/OGSR-R5/blob/main/docs/TOOLS.md), and [graphics diagnostics](https://github.com/Murzinio/OGSR-R5/blob/main/docs/guides/GRAPHICS_TOOLS.md). R4 is the default D3D11 renderer and comparison control. The [roadmap](https://github.com/Murzinio/OGSR-R5/blob/main/docs/ROADMAP.md) records current approval gates. [Frozen original guide](https://github.com/Murzinio/OGSR-R5/blob/r5-dx12-n8-freeze-20261231/docs/renderer/README.md)

## Choose the comparison

- **Native Cordon.** Use the [build guide](https://github.com/Murzinio/OGSR-R5/blob/main/docs/BUILD.md) and [matched test procedure](https://github.com/Murzinio/OGSR-R5/blob/main/docs/TEST.md#cordon-matched-checks) for the authorized vanilla Cordon run. Follow the [shared-host policy](../../CLAUDE.md#shared-windows-host-policy), including AgentMutex through cleanup for each device run. The harness keeps the game in the background. The migrated renderer has no native 3D scope colour.
- **Historical N8.** GPT-6.1 Terra recorded M1 qualification at engine revision `df79b3167` for the frozen OGSR-only and separate OGSR + GA scope paths (33/36). Claude Opus 5.6 recorded M2 at 34/36, M3 at 35/36 for plain OGSR on Cordon and the Agroprom water view, and M4 closure at 36/36 for Cordon. Read the failed rows, acceptance limits and distinct fixture controls in the [M1](https://github.com/Murzinio/OGSR-R5/blob/r5-dx12-n8-freeze-20261231/docs/renderer/native/N8_M1.md), [M2](https://github.com/Murzinio/OGSR-R5/blob/r5-dx12-n8-freeze-20261231/docs/renderer/N8_M2_TRACKER.md#integrated-acceptance), [M3](https://github.com/Murzinio/OGSR-R5/blob/r5-dx12-n8-freeze-20261231/docs/renderer/N8_M3.md), [M4](https://github.com/Murzinio/OGSR-R5/blob/r5-dx12-n8-freeze-20261231/docs/renderer/N8_M4.md) and [phase summary](https://github.com/Murzinio/OGSR-R5/blob/main/docs/dx12/N8.md).
- **Historical yard and translated gameplay.** The [Phase 4B rail yard](https://github.com/Murzinio/OGSR-R5/blob/r5-dx12-n8-freeze-20261231/docs/renderer/phases/PHASE_4B.md#runnable-scene) uses a native procedural scene after D3D11On12 startup. Historical R5 gameplay in [Phase 5](https://github.com/Murzinio/OGSR-R5/blob/r5-dx12-n8-freeze-20261231/docs/renderer/phases/PHASE_5.md) used translated R4 draws with native final composition. Those results leave native gameplay throughput and distinct-object density open. The [production estimate](https://github.com/Murzinio/OGSR-R5/blob/r5-dx12-n8-freeze-20261231/docs/renderer/phases/PRODUCTION_ESTIMATE.md) and [follow-up register](https://github.com/Murzinio/OGSR-R5/blob/r5-dx12-n8-freeze-20261231/docs/renderer/phases/RETROSPECTIVE.md#follow-up-register) retain the original qualifications.
- **Detached replay.** Use the synthetic WARP controls below to compare bindings, draw identity, attachment contents and error handling. The tools run in separate Windows processes and share no GPU objects. They do not load R4, create a window or present a game frame. The [frozen checkpoint](https://github.com/Murzinio/OGSR-R5/blob/r5-dx12-n8-freeze-20261231/docs/DX12_CHECKPOINT.md) records original revisions and hashes.

The Phase 1A record documents trace coverage, rejection rules and native timestamp prototypes. Treat it as historical measurement guidance. [Phase 1A](https://github.com/Murzinio/OGSR-R5/blob/r5-dx12-n8-freeze-20261231/docs/renderer/phases/PHASE_1A.md)

## Historical R4 control

The following frame walk describes the measured Phase 2 issue and attachment diagnostics. For a current game run use the matched Cordon procedure above. The [Phase 2 run guide](https://github.com/Murzinio/OGSR-R5/blob/r5-dx12-n8-freeze-20261231/docs/renderer/phases/PHASE_2.md) and [issue-point decision](https://github.com/Murzinio/OGSR-R5/blob/r5-dx12-n8-freeze-20261231/docs/renderer/decisions/0010-live-issue.md) record the original profiles and context ownership.

1. [Scene rendering](https://github.com/Murzinio/OGSR-R5/blob/r5-dx12-n8-freeze-20261231/ogsr_engine/Layers/xrRenderPC_R4/r4_R_render.cpp) selects the priority-zero static and dynamic graphs. [Scene setup](https://github.com/Murzinio/OGSR-R5/blob/r5-dx12-n8-freeze-20261231/ogsr_engine/Layers/xrRenderPC_R4/r4_rendertarget_phase_scene.cpp) trims the PiP motion and heat targets in the measured profile.
2. [Backend submission](https://github.com/Murzinio/OGSR-R5/blob/r5-dx12-n8-freeze-20261231/ogsr_engine/Layers/xrRenderDX10/dx10R_Backend_Runtime.h) applies state, checks eligibility and either issues one [snapshot packet](https://github.com/Murzinio/OGSR-R5/blob/r5-dx12-n8-freeze-20261231/ogsr_engine/Layers/xrRenderPC_R4/r4_snapshot.cpp) or takes the existing draw path. History and mutable bindings stay on that context.
3. [Sun recording and playback](https://github.com/Murzinio/OGSR-R5/blob/r5-dx12-n8-freeze-20261231/ogsr_engine/Layers/xrRenderPC_R4/render_phase_sun.cpp) uses independent cascade selections. Worker completion precedes each list submission. [Attachment reads](https://github.com/Murzinio/OGSR-R5/blob/r5-dx12-n8-freeze-20261231/ogsr_engine/Layers/xrRenderPC_R4/r4_attachment.h) use the immediate context after the opaque graphs and after each cascade submission.
4. The end-of-frame export joins the opaque and caster records by frame-local leaf identity. Validate the [issued arguments](../../tools/renderer_research/overlap/ISSUE.md) separately from the [attachment observations](../../tools/renderer_research/overlap/ATTACHMENTS.md).
5. The [final comparison](https://github.com/Murzinio/OGSR-R5/blob/r5-dx12-n8-freeze-20261231/docs/renderer/decisions/0012-output-boundaries.md) mirrors output draws from the prepared postprocess quad to the last immediate back-buffer draw. Validate the [three modes](https://github.com/Murzinio/OGSR-R5/blob/r5-dx12-n8-freeze-20261231/docs/renderer/phases/PHASE_2.md#three-issue-paths-and-final-colour) and exercise the final fault switch.

## Run the experiment

Use PowerShell 7 from the repository root with CMake 3.20+, VS 2022 Desktop C++ x64, Windows SDK, WARP and the D3D11 and D3D12 debug layers. Use Python 3.10+ for full coverage. CMake registers the seven offline Python suites when it finds the interpreter. The [ETW reader](../../tools/renderer_research/etw/README.md) builds on Windows x64. Its offline unit tests use synthetic records. No game installation or shader cache is needed for these commands. Run preparation and CPU-only checks outside AgentMutex. The CTest graphics cases, WARP replays and recorder runs need device access. Run each authorized device command separately under the shared-host lock and retain the serial CTest setting. Set `$researchRunRoot` to an assigned disposable run directory under the project scratch root, set `TMP` and `TEMP` to its scratch storage, and retain results before cleanup.

```powershell
$out = Join-Path $researchRunRoot 'build'
$src = 'tools/renderer_research'
$fixture = "$src/fixture/example.fixture"
cmake -S $src -B $out -G "Visual Studio 17 2022" -A x64 &&
    cmake --build $out --config Release --parallel 3
if ($LASTEXITCODE) { throw 'Configure or build failed' }
# Run this CTest invocation under the shared-host lock.
ctest --test-dir $out -C Release -j 1 --output-on-failure --no-tests=error
if ($LASTEXITCODE) { throw 'CTest failed' }
python -B -m unittest discover -s "$src/probe" -p 'test_*.py' -v
if ($LASTEXITCODE) { throw 'Probe report tests failed' }
git rev-parse HEAD
Get-FileHash $fixture
foreach ($api in 'reference11','native12') {
    $exe = "$out/$api/Release/${api}_replay.exe"
    Get-FileHash $exe
    # On the shared host queue this replay separately under AgentMutex.
    & $exe --fixture $fixture --warp --repeat 32
    if ($LASTEXITCODE) { throw "$api replay failed" }
}
```

Check that both executables report WARP and debug validation, skip the unsupported material and complete both frames per repetition. Keep stdout, stderr, exit status, revision and hashes together. A hash identifies the specific build or fixture bytes. Rebuilding or converting line endings can change it.

For a hardware check, use the [RTX 3090 replay procedure](https://github.com/Murzinio/OGSR-R5/blob/r5-dx12-n8-freeze-20261231/docs/DX12_CHECKPOINT.md#d3d12-hardware-replay-at-698bd4cc9). The native executable selects the first eligible hardware adapter. Verify the printed name on multi-GPU systems. D3D11 still uses WARP. Each pass waits for readback, so elapsed time includes forced synchronization and CPU validation.

## Record a run and check grouping

With the Release build above, run these from the repository root. The recorder drives the replay devices, so hold AgentMutex through its children and cleanup on the shared host. Add `--hardware` to the recorder only when the GPU is available. It appends a native D3D12 run after the two WARP runs.

```powershell
$evidence = Join-Path $researchRunRoot 'evidence'
python -B -m unittest discover -s "$src/runs" -p 'test_*.py' -v
if ($LASTEXITCODE) { throw 'Recorder tests failed' }
python -B "$src/runs/run.py" --build $out --output $evidence
if ($LASTEXITCODE) { throw "Inspect $evidence" }
& "$out/grouping/Release/renderer_grouping.exe" "$src/grouping/example.txt"
if ($LASTEXITCODE) { throw 'Invalid draw export' }
```

Keep the [manifest and logs](../../tools/renderer_research/runs/README.md) together outside the worktree. Check the adapter, driver, command, executable and fixture hashes before comparing runs. Supply driver details separately. A clean checkout at launch cannot prove that the executable was built from it.

The [ordered draw example](../../tools/renderer_research/grouping/README.md) is a separate CPU input. Expect 12 eligible draws, nine compatible batches, six material runs and one fallback across 13 records. The [evidence decision](https://github.com/Murzinio/OGSR-R5/blob/r5-dx12-n8-freeze-20261231/docs/renderer/decisions/0004-evidence.md) explains how to interpret these outputs.

## Follow one frame

```text
example.fixture -> read + validate -> decode -> Scene (CPU values)
                                                 |
                         +-----------------------+----------------------+
                         v                                              v
              reference11 process                              native12 process
              immediate context                                direct queue
              copy to staging                                  copy to readback
              Map synchronizes                                 signal -> retire -> Map
                         |                                              |
                         v                                              v
                 FrameResult -> compare                      FrameResult -> compare
                                  ^                                           ^
                         expected_frame(0)                           expected_frame(0)
```

1. The [fixture reader](../../tools/renderer_research/fixture/README.md) checks ordered records and references. The [decoder](../../tools/renderer_research/replay/README.md) selects the fixed profile. Frame 0 has no history. Frame 1 checks its previous matrices before submission.
2. Each backend's `run` traverses shadow, main and PiP. It clears the active attachments, records visited identities and submits the opaque quad. The exotic material records a skip. The [D3D11 guide](../../tools/renderer_research/reference11/README.md) and [D3D12 guide](../../tools/renderer_research/native12/README.md) describe binding and readback.
3. For main in frame 0, the first red pixel is (8,16), with object ID 11 and depth 0.25. PiP starts at (32,16) in green with ID 22. The [oracle](../../tools/renderer_research/validation/README.md) computes these independently. It can catch an error common to both APIs.
4. Reuse starts only after the pass results have reached CPU memory. D3D12 serializes every pass through [fence retirement](../../tools/renderer_research/native12/FENCE.md). This deliberately eliminates overlap and makes these runs unsuitable for timing.

```text
attachment      shadow           main             PiP            next frame
depth           clear/draw/copy  clear/draw/copy  clear/draw/copy   reuse
main_id         unused           clear/draw/copy  clear/draw/copy   reuse
main_color      unused           clear/draw/copy  preserve          reuse
pip_color       unused           unused           clear/draw/copy   reuse
```

## Diagnose a failure

- For `fixture:` errors, check record order, resource names and attachment roles. For `replay:` errors, inspect the supported profile and the prior frame. Reproduce with the CPU tests before debugging a GPU command.
- For device creation or info queue failures, check Windows Graphics Tools and the reported HRESULT. A missing required layer invalidates the run. The smoke clear can emit an optimized clear value warning when alternating colours. Preserve all debug output.
- To reproduce a pixel failure, copy the fixture outside the checkout, replace `255 0 0 255 11 draw` with `127 0 0 255 11 draw` and pass that path to each replay with `--warp --repeat 1`. Expect exit 1 and a frame 0, pass 1 mismatch at (8,16). If coverage shifts, check row pitch, viewport mapping and matrix order before changing tolerances.
- The [DXBC pipeline probe](../../tools/renderer_research/probe/README.md) is a separate experiment using cached shaders. A parsed report may contain failed pipelines. The synthetic replays compile their own shaders and cannot validate the cache.

## Extend the experiment

For another backend, add a separate target to the [CMake project](../../tools/renderer_research/CMakeLists.txt), consume the same scene, populate observed results and run the same positive and negative controls. Keep the CPU expectations independent. For a new pass, version incompatible record changes, define its attachments, history and fallback rules, update the reader, decoder, pass enum, oracle and both backends together. Add a hand-calculated image and a failing case that would expose a missed binding. Retain the v1 tests.

Read the decisions on [scope](https://github.com/Murzinio/OGSR-R5/blob/r5-dx12-n8-freeze-20261231/docs/renderer/decisions/0001-standalone.md), [observable work](https://github.com/Murzinio/OGSR-R5/blob/r5-dx12-n8-freeze-20261231/docs/renderer/decisions/0002-observability.md), [retirement](https://github.com/Murzinio/OGSR-R5/blob/r5-dx12-n8-freeze-20261231/docs/renderer/decisions/0003-retirement.md), [capture evidence](https://github.com/Murzinio/OGSR-R5/blob/r5-dx12-n8-freeze-20261231/docs/renderer/decisions/0004-evidence.md) and [GPU interval accounting](https://github.com/Murzinio/OGSR-R5/blob/r5-dx12-n8-freeze-20261231/docs/renderer/decisions/0005-timing.md). For main and PiP submission comparisons, see [draw overlap](https://github.com/Murzinio/OGSR-R5/blob/r5-dx12-n8-freeze-20261231/docs/renderer/decisions/0006-overlap.md). Record new evidence and credits using [Evidence](https://github.com/Murzinio/OGSR-R5/blob/main/docs/EVIDENCE.md) and [Credits](https://github.com/Murzinio/OGSR-R5/blob/main/docs/CREDITS.md). The [frozen contributor record](https://github.com/Murzinio/OGSR-R5/blob/r5-dx12-n8-freeze-20261231/docs/renderer/CONTRIBUTORS.md) preserves the original credits.
