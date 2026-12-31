# Build R5

Author — mistral-5-0-flash (Mistral Vibe)

Scope: command syntax was checked against the published objects at `20724de0f`, `f621ff1c6` and `ab47c22ea`. **No build was run for this batch.** Use a separate disposable checkout and build directory for each branch. These are placeholders, not paths to use literally:

```powershell
$R5 = 'D:\your-checkout\OGSR-R5'
$Build = 'E:\your-scratch\build'
```

## Engine solution on each branch

Requirements are Windows, Visual Studio Desktop C++ x64 tools and a Windows 10 SDK. The published properties select C++20, toolset `v143` by default and `v145` for Visual Studio 2026 ([OgsrBuildProps.props](https://github.com/Murzinio/OGSR-R5/blob/20724de0f5d94db934fe3f3c18b31ebaa96f0d7d/OgsrBuildProps.props)). `Engine.sln` contains `Release|x64` ([solution](https://github.com/Murzinio/OGSR-R5/blob/20724de0f5d94db934fe3f3c18b31ebaa96f0d7d/Engine.sln)).

If dependencies are missing, review [Update_Components.cmd](https://github.com/Murzinio/OGSR-R5/blob/20724de0f5d94db934fe3f3c18b31ebaa96f0d7d/Update_Components.cmd) first. It deletes and reclones every listed dependency directory and needs network access. Only then run it from the checkout root:

```bat
Update_Components.cmd
```

Build `Release|x64` from a Visual Studio developer prompt:

```bat
msbuild Engine.sln -m -nologo -v:m -p:Configuration=Release -p:Platform=x64 -nr:false
```

That syntax matches the published [DX12](https://github.com/Murzinio/OGSR-R5/blob/f621ff1c62941638bb402f153f13edbac52519b4/CLAUDE.md#L11) and [Vulkan](https://github.com/Murzinio/OGSR-R5/blob/ab47c22eaf33b4f5fd408c6d61c2dd58b151f09b/CLAUDE.md#L11) build instructions. No `build.bat` exists at the three verified pins; use the solution directly. Builds stay outside AgentMutex. Executing the produced tests can require the lock; see [TEST.md](TEST.md).

## Enabled CI on published branches

Configuration was checked at `origin/main` `81de1561a`, `origin/dx12-n7-interactive` `f0ad272e4`, and `origin/vulkan-native` `7af920d09`. This verifies the published workflows, not an Actions run result; no workflow was edited.

- **Triggers and docs-only pushes.** Both workflow editions trigger on `push`, `pull_request`, a created `release`, and `workflow_dispatch`. For `push` only, `paths-ignore` excludes `docs/**`, `**/*.md`, and `.github/workflows/pages.yml`. A docs-only push is excluded; a push containing both code and docs still runs. The filter does not remove the other triggers ([main](https://github.com/Murzinio/OGSR-R5/blob/81de1561a2ec5637af4ebcc6d99289dce6dd8ea0/.github/workflows/push.yml#L3-L11), [Vulkan](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/.github/workflows/push.yml#L3-L11)).
- **Unit tests.** Both have a separate `windows-2022` `tests` job running `tests\run_tests.cmd`. The script compiles the C++20 tests with MSVC `/W4 /WX` and runs `tests.exe --root`; the job label says no engine build and no third-party dependencies ([main script](https://github.com/Murzinio/OGSR-R5/blob/81de1561a2ec5637af4ebcc6d99289dce6dd8ea0/tests/run_tests.cmd#L22-L29), [Vulkan script](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tests/run_tests.cmd#L22-L29)). This is not a CPU-only guarantee: current DX12 tests include WARP device creation ([test_native_arena.cpp](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tests/test_native_arena.cpp#L18-L20)). Local device work remains under [TEST.md](TEST.md).
- **Release build.** Both `build` jobs use `windows-2022` and an x64 matrix of `Release` and `ReleaseTracyProfiler`; the include mapping sets `ConfigurationReal` to `Release` for both. After `Update_Components.cmd` and MSBuild setup, they run `msbuild Engine.sln /t:Rebuild` with the matrix configuration and platform ([main](https://github.com/Murzinio/OGSR-R5/blob/81de1561a2ec5637af4ebcc6d99289dce6dd8ea0/.github/workflows/push.yml#L32-L67), [Vulkan](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/.github/workflows/push.yml#L32-L67)).
- **The Vulkan module is branch-specific.** The current `vulkan-native` workflow adds Vulkan SDK `1.4.363.0` and an `R5 Vulkan module` step. With `RESEARCH_VULKAN=ON`, CMake includes `nativevk/yard` and defines the shared `renderer_r5_vk` target; the workflow builds it in Release and copies `renderer_r5_vk.dll` into `bin_x64` ([workflow](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/.github/workflows/push.yml#L68-L86), [research CMake](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/renderer_research/CMakeLists.txt#L34-L40), [nativevk CMake](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/renderer_research/nativevk/CMakeLists.txt#L31-L34), [yard CMake](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/tools/renderer_research/nativevk/yard/CMakeLists.txt#L137-L141)). The [main](https://github.com/Murzinio/OGSR-R5/blob/81de1561a2ec5637af4ebcc6d99289dce6dd8ea0/.github/workflows/push.yml) and [DX12](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/.github/workflows/push.yml) workflows share blob `e7871e871` and have no Vulkan step. Their shared [Engine.sln](https://github.com/Murzinio/OGSR-R5/blob/81de1561a2ec5637af4ebcc6d99289dce6dd8ea0/Engine.sln) also has no Vulkan project; the module comes from the separate CMake target. Do not read `main-docs` CI as building that module.

## DX12 shader pack only

`tools/r5_shaders/make.cmd` exists at the DX12 pin, not on the common or Vulkan pins. In a disposable DX12 checkout:

```bat
tools\r5_shaders\make.cmd
tools\r5_shaders\make.cmd check
```

The default mode writes `ogsr_engine/xr_3da/r5_shaders.bin` and `.txt`; `check` recompiles and compares them. Both need MSVC. The separate `pipelines` mode times pipeline creation on a real GPU and is not a CPU check; queue it through AgentMutex ([make.cmd](https://github.com/Murzinio/OGSR-R5/blob/f621ff1c62941638bb402f153f13edbac52519b4/tools/r5_shaders/make.cmd)).

## Standalone research builds on backend pins

The common pin has no `tools/renderer_research/CMakeLists.txt`. The research build needs CMake 3.20 or newer, Visual Studio 2022 Desktop C++ x64 and a Windows SDK. Python 3.10 or newer enables the registered Python tests ([DX12 CMake](https://github.com/Murzinio/OGSR-R5/blob/f621ff1c62941638bb402f153f13edbac52519b4/tools/renderer_research/CMakeLists.txt), [Vulkan CMake](https://github.com/Murzinio/OGSR-R5/blob/ab47c22eaf33b4f5fd408c6d61c2dd58b151f09b/tools/renderer_research/CMakeLists.txt)). Build outside AgentMutex.

Build the CPU-only fixture, replay and validation targets on either backend:

```powershell
cmake -S tools/renderer_research -B "$Build\research-cpu" -G 'Visual Studio 17 2022' -A x64 -DBUILD_TESTING=ON
cmake --build "$Build\research-cpu" --config Release --target fixture_tests replay_tests validation_tests
```

The target names and filtered execution command are published in the [CPU test guide](https://github.com/Murzinio/OGSR-R5/blob/ab47c22eaf33b4f5fd408c6d61c2dd58b151f09b/docs/renderer/vulkan/CPU_TESTS.md).

Build the DX12 graphics tools separately:

```powershell
cmake -S tools/renderer_research -B "$Build\research-dx12" -A x64 -DBUILD_TESTING=ON
cmake --build "$Build\research-dx12" --config Release --target native12_replay
cmake --build "$Build\research-dx12" --config Release --target reference11_replay
```

See the [native12](https://github.com/Murzinio/OGSR-R5/blob/f621ff1c62941638bb402f153f13edbac52519b4/tools/renderer_research/native12/README.md) and [reference11](https://github.com/Murzinio/OGSR-R5/blob/f621ff1c62941638bb402f153f13edbac52519b4/tools/renderer_research/reference11/README.md) guides before running them.

Build the Vulkan targets only on the Vulkan pin:

```powershell
cmake -S tools/renderer_research -B "$Build\research-vk" -A x64 -DRESEARCH_VULKAN=ON -DBUILD_TESTING=ON
cmake --build "$Build\research-vk" --config Release --target nativevk_fixture
cmake --build "$Build\research-vk" --config Release --target n7_offscreen
```

`RESEARCH_VULKAN=ON` requires Vulkan 1.3. The fixture also needs `glslc`, dynamic rendering and Khronos validation with synchronization validation ([nativevk guide](https://github.com/Murzinio/OGSR-R5/blob/ab47c22eaf33b4f5fd408c6d61c2dd58b151f09b/tools/renderer_research/nativevk/README.md)). `n7_offscreen` opens no window but still creates a GPU device ([offscreen guide](https://github.com/Murzinio/OGSR-R5/blob/ab47c22eaf33b4f5fd408c6d61c2dd58b151f09b/tools/renderer_research/nativevk/offscreen/README.md)). Do not run an unfiltered CTest set: [TEST.md](TEST.md) separates CPU execution from WARP and device execution.

## Archived research-probe toolchain limits

These are historical prerequisites for the linked archived probes, not new minimum requirements for `main-docs`. No probe or build was run for this batch. Use disposable copies and output directories; do not substitute edited shaders into a shipping tree.

- The [DX12 assessment](https://github.com/Murzinio/OGSR-R5/blob/f621ff1c62941638bb402f153f13edbac52519b4/docs/DX12_RENDERER_ASSESSMENT.md) used a VS 2022 x64 developer PowerShell, Windows Graphics Tools and SDK **10.0.26100.0** FXC on `PATH`. Its shader probe required a trusted local cache with one entry per shader folder, rejected ambiguous folders, reported missing cases as skipped with nonzero exit status, and intentionally returned 1 for the recorded cache on the first run. The **8/11** baseline and **11/11** result after two temporary `RDrops` overrides apply only to that targeted sample; no SM4.1 case was tested and the sample is not a mod failure-rate estimate.
- The [Vulkan assessment](https://github.com/Murzinio/OGSR-R5/blob/ab47c22eaf33b4f5fd408c6d61c2dd58b151f09b/docs/VULKAN_RENDERER_ASSESSMENT.md) used an x64 VS 2022 developer PowerShell, Python 3, Windows SDK FXC **10.0.26100.0**, Vulkan SDK **1.4.363.0** with validation layers, DXC **1.9.0.5512** (`01b62ad47`), SPIRV-Tools and SPIRV-Cross. PowerShell **7.4+** was specified there for preserving native binary pipelines. Use a fresh directory per run. Expected shader failures remain in `results.json` and per-stage logs even when the script exits successfully. Its edited control applied four file changes only in an extracted copy and used a fresh output folder.
- The [long-term strategy](https://github.com/Murzinio/OGSR-R5/blob/f621ff1c62941638bb402f153f13edbac52519b4/docs/RENDERER_LONG_TERM_STRATEGY.md) used a VS 2022 x64 Native Tools prompt and Vulkan SDK **1.4.363.0** for its capability probe. Recent Vulkan headers were needed for optional EXT queries. The probe asks for Vulkan 1.2, skips older physical devices, uses the installed D3D12 runtime, and permits LUID comparison only within that run.
- The archived [CPU test record](https://github.com/Murzinio/OGSR-R5/blob/ab47c22eaf33b4f5fd408c6d61c2dd58b151f09b/docs/renderer/vulkan/CPU_TESTS.md) identifies Visual Studio 2022 x64 Release, MSVC **19.44.35230.0** and Windows SDK **10.0.26100.0** for its historical **3/3** result. Those versions describe that record; they do not replace the current branch requirements above.

Archived probe credits: **GPT-6.3 Astra, high, via Codex** for the DX12 and Vulkan assessments; **Author and lead researcher — GPT-6.3 Astra (Codex, high reasoning)** for the strategy; **Author — gpt-6.1-terra (Codex, low reasoning)** for the CPU test record. Full source credits remain with the linked records and in [ARCHITECTURE.md](ARCHITECTURE.md) and [TEST.md](TEST.md).
