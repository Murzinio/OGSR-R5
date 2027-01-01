# Graphics diagnostics for OGSR R5

Original guide — GPT-6.3 Astra (Codex) · 20 December 2026
Step 6 refresh — GPT-6.2 Sol (Codex) · AI-Model: gpt-6.2-sol

Reproduce the symptom in a normal build before adding instrumentation. Use the [tool index](../TOOLS.md) for pinned validators and the [matched Cordon procedure](../TEST.md#cordon-matched-checks) for run setup.

## Choose a measurement

| Question | First check and follow-up |
|---|---|
| Did both runs render the same view? | Match the replay index, camera, projection, jitter, scene, draw IDs and coverage before comparing colour. [Test procedure](../TEST.md#cordon-matched-checks) |
| Where did this pixel change? | Compare corresponding attachment planes. Use RenderDoc for native R4 or Vulkan and PIX for R5 DX12. Inspect the first divergent draw, bound subresource, constants, sampler, depth test and blending. [Attachment comparison tool](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/attachments/README.md) |
| Is geometry, a material, light or shadow missing? | Compare the G-buffer, receivers, forward and particle draws, then the active shader permutation. Use the original unjittered terrain regression only with its recorded inputs and limits. [G-buffer](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/level_lighting/README.md) · [Frozen bunker findings](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/native/N7_OGSR_BUNKER.md#findings-and-fixes) |
| Did a highlight clip or a fade turn the screen black? | Trace FP16 scene colour through exposure, grade, post-processing, UI and Present. Compare like colour domains and check the game fade inputs. An all-black frame cannot establish detail parity. [Highlight witness](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/level_lighting/HIGHLIGHTS.md) |
| Why did a frame take longer? | Use PresentMon and Tracy, then Nsight Systems or WPR/WPA and GPUView for thread waits and queue gaps. Use timestamp queries for GPU intervals and Nsight Graphics GPU Trace and Shader Profiler for costly ranges on NVIDIA. Record which counters were available. [ETW tools](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/etw/README.md) · [Nsight Graphics](https://developer.nvidia.com/nsight-graphics/get-started) |
| Is a pipeline or binding invalid? | Preserve the actual target, defines and compiler flags. Use FXC for SM5, DXC for SM6, and the Vulkan validation layer and SPIR-V tools for Vulkan. Shader compilation and CPU-only inspection stay outside the device-test lease. [DXBC reflection](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/tools/renderer_research/native12/SHADER_CHECK.md) · [Vulkan SDK](https://vulkan.lunarg.com/doc/view/latest/windows/getting_started.html) |
| Did the renderer reject a frame or lose its device? | Preserve the first failing guard, HRESULT or Vulkan result, log and debug-layer messages. Use matching PDBs with CDB or WinDbg for CPU faults. Check for an Aftermath dump on NVIDIA. A clean process exit alone cannot establish that frames were rendered. [Tests and evidence](../TEST.md) |

## Capture a comparable pair

1. Match the vanilla Cordon install, save, route, build identity, settings, resolution, warm-up and view. Keep the R4 control on native D3D11. PIX shows translated D3D12 calls when used on D3D11On12, with resource and event differences from native D3D11. [PIX translation limits](https://learn.microsoft.com/en-us/windows/pix/gpu-captures/capture-d3d11-apps)
2. Follow the [shared host policy](../../CLAUDE.md#shared-windows-host-policy). Queue each device run through AgentMutex, including capture and GPU replay, and hold the lease through exit and cleanup. Use only the approved Cordon background harness on the shared desktop. Preserve its foreground and set the RTSS override only in the game child.
3. Choose replay indices and correlate them to device frames in that run's log. Re-establish the mapping for each profile. The R4 raw dump writes synchronous copies that perturb timing, so use the captured files for diagnosis and a clean run for frame times. [R4 dump arguments and limits](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/ogsr_engine/Layers/xrRenderPC_R4/r4_attachment_dump.h#L6-L15)
4. Use one graphics capturer per diagnostic run. Confirm the symptom survives instrumentation and the capture replays. Confirm the fix in an uninstrumented run. Keep debug-layer results separate from timing, retain warnings even when errors are zero, and record thresholds before claiming parity. An offline comparison without thresholds is a measurement.
5. Keep executable and input hashes, arguments, frame mapping, logs, controls and verifier revisions. Keep raw captures private. Archive retained evidence and verify its hashes and replay paths before cleaning your own scratch. [Evidence handling](../EVIDENCE.md)

## Tracy and workstation tools

Use `ReleaseTracyProfiler` only for the instrumented build environment and retain normal Release as the timing control. The engine properties enable on-demand tracing without frame images. Match the client protocol to the viewer and capture CLI and confirm the selected backend produces the expected zones. The dependency is cloned by the engine updater, so verify the actual linked client revision. [Engine properties](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/ogsr_engine/Engine_properties.props)

The 20 December 2026 workstation check recorded RenderDoc **1.47**, PIX **2612.15**, Nsight Graphics **2026.4.1**, Nsight Systems **2026.6.1**, and Vulkan SDK **1.4.363.0**. Treat these as dated tool observations. Presence and version metadata did not establish capture compatibility. The x64 Nsight Systems CLI version check passed. The Nsight Graphics install included host, target and Aftermath utilities, without samples or SDKs. Installation required neither a CUDA Toolkit install nor a driver update.

The local Tracy client reported **0.11.2**, protocol **72**. Mistral 5 Flash (High) built the unsigned Release viewer and capture CLI. All **21 common files** matched after normalizing line endings. Live connection remained unverified. [Tracy viewer source revision](https://github.com/wolfpld/tracy/tree/b9ee0d3b4c726c166977fb83969e98349423388e)

Use tool installations from the environment, such as `$env:ProgramFiles` and `$env:VULKAN_SDK\Bin`. Check the executable and version before use. Windows Performance Toolkit provides WPR, WPA, xperf and GPUView. Check the PresentMon CLI schema before parsing captures. Hardware monitors and overlays can affect runs. Use FFmpeg or ffprobe for saved recordings, and run CPU-only attachment analysis outside AgentMutex with the selected Python and NumPy environment.
