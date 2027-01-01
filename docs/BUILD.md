# Build R5

Author — mistral-5-0-flash (Mistral Vibe)

Joined-tree update — Claude Sonnet 5.6 (claude-sonnet-5-6), 1 January 2027.

Development configuration section — Claude Sonnet 5.6 (claude-sonnet-5-6), 1 January 2027.

Scope: one source tree builds the engine (R4 and R5 DX12, plus the engine side of R5 Vulkan) and, in a second step, the Vulkan module `renderer_r5_vk.dll`. The commands were checked against the source at `05b616dfd`. **No build was run for this page.** These are placeholders, not paths to use literally:

```powershell
$R5 = 'D:\your-checkout\OGSR-R5'
$Build = 'E:\your-scratch\build'
```

## Engine solution

Requirements are Windows, Visual Studio Desktop C++ x64 tools and a Windows 10 SDK. The properties select C++20, toolset `v143` by default and `v145` for Visual Studio 2026 ([OgsrBuildProps.props](../OgsrBuildProps.props)). [Engine.sln](../Engine.sln) contains `Release|x64` and `Development|x64` (below).

If dependencies are missing, review [Update_Components.cmd](../Update_Components.cmd) first. It deletes and reclones every listed dependency directory and needs network access. Only then run it from the checkout root:

```bat
Update_Components.cmd
```

Build `Release|x64` from a Visual Studio developer prompt:

```bat
msbuild Engine.sln -m -nologo -v:m -p:Configuration=Release -p:Platform=x64 -nr:false
```

Builds stay outside AgentMutex. Executing the produced tests can require the lock; see [TEST.md](TEST.md).

## Development configuration

`Development|x64` is for quick rebuilds while coding:

```bat
msbuild Engine.sln -m -nologo -v:m -p:Configuration=Development -p:Platform=x64 -nr:false
```

It has the defines, static runtime and optimisation options of Release, but no `/GL` or link-time code generation and it links incrementally ([OgsrDevelopment.targets](../OgsrDevelopment.targets)). The output is `bin_x64_dev`, with its own intermediate, library and LuaJIT folders; the first build compiles everything. Don't build both configurations at the same time in one checkout: LuaJIT's temporary files and the build information header are shared. After a change to LuaJIT sources, delete `ogsr_engine/LuaJIT/bin_dev`, because the finished library is reused. Copy `renderer_r5_vk.dll` into `bin_x64_dev` yourself to use Vulkan. The build information holds the date and "Development" in place of the time, and is rewritten only when it changes.

**Do not use it for speed numbers, comparison pictures or packages.** Use Release for those. On 1 January 2027 a Development build loaded Cordon and exited cleanly with R4, R5 DX12 and R5 Vulkan.

A new project in `Engine.sln` needs a `Development|x64` configuration, and its Release conditions must test `$(OgsrBaseConfig)`, not `$(Configuration)`.

## Vulkan module

`Engine.sln` has no Vulkan project. The module is a separate CMake target. It needs CMake (3.21 or later for Visual Studio 2022), Python 3.10 or later (the shader generators fail on older versions, even if CMake configures) and the Vulkan SDK `1.4.363.0` (the version CI installs), with `VULKAN_SDK` set.

```powershell
cmake -S tools/renderer_research -B "$Build\vk" -A x64 -DRESEARCH_VULKAN=ON
cmake --build "$Build\vk" --config Release --target renderer_r5_vk
Copy-Item "$Build\vk\nativevk\yard\Release\renderer_r5_vk.dll" bin_x64
```

The build compiles the module's shaders and checks the N7 set against [n7_shaders.manifest.json](../tools/renderer_research/nativevk/game/n7_shaders.manifest.json); a different compiler version or changed shader output stops it. Keep the module and `xrEngine.exe` from matching revisions: the engine and module share an ABI ([vk_game_api.h](../ogsr_engine/Include/vk_game_api.h)). Without the module, R4 and R5 DX12 still start and the video options don't offer R5 Vulkan.

## Unit tests

One suite covers both R5 renderers. `tests\run_tests.cmd` needs only MSVC: it compiles `tests\*.cpp` into one executable with `/W4 /WX` and runs it. Part of the suite creates WARP devices, so on a shared host see [TEST.md](TEST.md) before running it.

## CI

[push.yml](../.github/workflows/push.yml) runs on `push`, `pull_request`, a created `release` and `workflow_dispatch`. A push that changes only `docs/**`, Markdown files or `.github/workflows/pages.yml` is skipped. This describes the workflow file, not an Actions run result.

- A `windows-2022` `tests` job runs `tests\run_tests.cmd`.
- A `build` job runs `Update_Components.cmd`, rebuilds `Engine.sln` for `Release` and `ReleaseTracyProfiler` (x64), installs the Vulkan SDK `1.4.363.0`, builds `renderer_r5_vk` and copies the DLL into `bin_x64` before packaging.

## DX12 shader pack

The pack is `ogsr_engine/xr_3da/r5_shaders.bin` with its listing `r5_shaders.txt`. After a change to DX12 shader text:

```bat
tools\r5_shaders\make.cmd
tools\r5_shaders\make.cmd check
```

The default mode writes both files. `check` recompiles the shaders and compares them with `r5_shaders.bin` (every shader and the count), checks that the shader call sites are covered, and fails on any difference. It does not read `r5_shaders.txt`; regenerate and review the listing separately. It also checks the R4 shader files: a skinned model must get the same bytes from every stage but the vertex shader. Both need MSVC only. The separate `pipelines` mode times pipeline creation on a real GPU and is not a CPU check; queue it through AgentMutex ([make.cmd](../tools/r5_shaders/make.cmd)).

## Standalone research builds

The research build needs CMake 3.20 or newer (3.21 for the Visual Studio 17 2022 generator used below), Visual Studio 2022 Desktop C++ x64 and a Windows SDK. Python 3.10 or newer enables the registered Python tests ([DX12 CMake](https://github.com/Murzinio/OGSR-R5/blob/f621ff1c62941638bb402f153f13edbac52519b4/tools/renderer_research/CMakeLists.txt), [Vulkan CMake](https://github.com/Murzinio/OGSR-R5/blob/ab47c22eaf33b4f5fd408c6d61c2dd58b151f09b/tools/renderer_research/CMakeLists.txt)). Build outside AgentMutex.

Build the CPU-only fixture, replay and validation targets:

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

Build the Vulkan targets:

```powershell
cmake -S tools/renderer_research -B "$Build\research-vk" -A x64 -DRESEARCH_VULKAN=ON -DBUILD_TESTING=ON
cmake --build "$Build\research-vk" --config Release --target nativevk_fixture
cmake --build "$Build\research-vk" --config Release --target n7_offscreen
```

`RESEARCH_VULKAN=ON` requires Vulkan 1.3. The fixture also needs `glslc`, dynamic rendering and Khronos validation with synchronization validation ([nativevk guide](https://github.com/Murzinio/OGSR-R5/blob/ab47c22eaf33b4f5fd408c6d61c2dd58b151f09b/tools/renderer_research/nativevk/README.md)). `n7_offscreen` opens no window but still creates a GPU device ([offscreen guide](https://github.com/Murzinio/OGSR-R5/blob/ab47c22eaf33b4f5fd408c6d61c2dd58b151f09b/tools/renderer_research/nativevk/offscreen/README.md)). Do not run an unfiltered CTest set: [TEST.md](TEST.md) separates CPU execution from WARP and device execution.

## Archived research-probe toolchain limits

These are historical prerequisites for the linked archived probes, not new minimum requirements for the current tree. No probe or build was run for this batch. Use disposable copies and output directories; do not substitute edited shaders into a shipping tree.

- The [DX12 assessment](https://github.com/Murzinio/OGSR-R5/blob/f621ff1c62941638bb402f153f13edbac52519b4/docs/DX12_RENDERER_ASSESSMENT.md) used a VS 2022 x64 developer PowerShell, Windows Graphics Tools and SDK **10.0.26100.0** FXC on `PATH`. Its shader probe required a trusted local cache with one entry per shader folder, rejected ambiguous folders, reported missing cases as skipped with nonzero exit status, and intentionally returned 1 for the recorded cache on the first run. The **8/11** baseline and **11/11** result after two temporary `RDrops` overrides apply only to that targeted sample; no SM4.1 case was tested and the sample is not a mod failure-rate estimate.
- The [Vulkan assessment](https://github.com/Murzinio/OGSR-R5/blob/ab47c22eaf33b4f5fd408c6d61c2dd58b151f09b/docs/VULKAN_RENDERER_ASSESSMENT.md) used an x64 VS 2022 developer PowerShell, Python 3, Windows SDK FXC **10.0.26100.0**, Vulkan SDK **1.4.363.0** with validation layers, DXC **1.9.0.5512** (`01b62ad47`), SPIRV-Tools and SPIRV-Cross. PowerShell **7.4+** was specified there for preserving native binary pipelines. Use a fresh directory per run. Expected shader failures remain in `results.json` and per-stage logs even when the script exits successfully. Its edited control applied four file changes only in an extracted copy and used a fresh output folder.
- The [long-term strategy](https://github.com/Murzinio/OGSR-R5/blob/f621ff1c62941638bb402f153f13edbac52519b4/docs/RENDERER_LONG_TERM_STRATEGY.md) used a VS 2022 x64 Native Tools prompt and Vulkan SDK **1.4.363.0** for its capability probe. Recent Vulkan headers were needed for optional EXT queries. The probe asks for Vulkan 1.2, skips older physical devices, uses the installed D3D12 runtime, and permits LUID comparison only within that run.
- The archived [CPU test record](https://github.com/Murzinio/OGSR-R5/blob/ab47c22eaf33b4f5fd408c6d61c2dd58b151f09b/docs/renderer/vulkan/CPU_TESTS.md) identifies Visual Studio 2022 x64 Release, MSVC **19.44.35230.0** and Windows SDK **10.0.26100.0** for its historical **3/3** result. Those versions describe that record; they do not replace the current requirements above.

Archived probe credits: **GPT-6.3 Astra, high, via Codex** for the DX12 and Vulkan assessments; **Author and lead researcher — GPT-6.3 Astra (Codex, high reasoning)** for the strategy; **Author — gpt-6.1-terra (Codex, low reasoning)** for the CPU test record. Full source credits remain with the linked records and in [ARCHITECTURE.md](ARCHITECTURE.md) and [TEST.md](TEST.md).
