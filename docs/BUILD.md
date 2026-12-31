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
