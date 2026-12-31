# R5 architecture

Author — mistral-5-0-flash (Mistral Vibe)

Scope: `r5-strip` at `20724de0f`, `dx12-n7-interactive` at `f621ff1c6`, and `vulkan-native` at `ab47c22ea`. These are separate branches, not a combined renderer; combining them is later work with its own approval ([migration plan](https://github.com/Murzinio/OGSR-R5/blob/f621ff1c62941638bb402f153f13edbac52519b4/docs/R5_MIGRATION_PLAN.md#L248-L263)).

## Branch boundaries

| Branch | Contents at the verified pin |
| --- | --- |
| `r5-strip` (`20724de0f`) | Shared OGSR R4 renderer, replay support and three common fixes. No DX12 or Vulkan native entry points and no native research-tool tree. |
| `dx12-n7-interactive` (`f621ff1c6`) | R4 plus the separate R5 DX12 renderer, shader pack and research tools. |
| `vulkan-native` (`ab47c22ea`) | R4 plus the separate R5 Vulkan module and research tools. |

Git object comparison confirmed that all three `Game` trees equal OGSR `49d57a775`; the published step-5 record says the same ([plan](https://github.com/Murzinio/OGSR-R5/blob/f621ff1c62941638bb402f153f13edbac52519b4/docs/R5_MIGRATION_PLAN.md#L179-L183)). Native files linked below are absent from `main-docs`, so their links use exact published blobs.

## Shared R4 and common code

The common branch keeps R4 as the renderer and carries the physics-sleep, missing-mouse and patrol-callback fixes. Their reasons and source commits are listed in [differences from OGSR](https://github.com/Murzinio/OGSR-R5/blob/20724de0f5d94db934fe3f3c18b31ebaa96f0d7d/docs/DIFFERENCES_FROM_OGSR.md).

These pages change no code. Any future general OGSR change needs a why-comment and a row in `docs/DIFFERENCES_FROM_OGSR.md` in the same commit. Renderer-specific work stays on its backend branch; shared fixes go to both branches until the renderers are combined ([plan](https://github.com/Murzinio/OGSR-R5/blob/f621ff1c62941638bb402f153f13edbac52519b4/docs/R5_MIGRATION_PLAN.md#L254-L263)).

## R5 DX12

Renderer selection fails closed on invalid or conflicting requests rather than silently falling back ([renderer_selection.h](https://github.com/Murzinio/OGSR-R5/blob/f621ff1c62941638bb402f153f13edbac52519b4/ogsr_engine/Include/renderer_selection.h)). The device interface separates compatibility, hybrid-native and native-only creation. It defines one direct queue and fence, main-thread submission and presentation, and fence retirement before resource reuse ([ownership](https://github.com/Murzinio/OGSR-R5/blob/f621ff1c62941638bb402f153f13edbac52519b4/ogsr_engine/Layers/xrRenderDX10/r5_device.h#L9-L13), [creation modes](https://github.com/Murzinio/OGSR-R5/blob/f621ff1c62941638bb402f153f13edbac52519b4/ogsr_engine/Layers/xrRenderDX10/r5_device.h#L59-L75)). R4 remains the default in the [DX12 architecture record](https://github.com/Murzinio/OGSR-R5/blob/f621ff1c62941638bb402f153f13edbac52519b4/docs/renderer/native/NATIVE_ARCHITECTURE.md).

## R5 Vulkan

The engine loads `renderer_r5_vk.dll` beside the executable and refuses the planted-fault test module ([vk_startup.h](https://github.com/Murzinio/OGSR-R5/blob/ab47c22eaf33b4f5fd408c6d61c2dd58b151f09b/ogsr_engine/xr_3da/vk_startup.h#L15-L43)). The module API is version 17 at this pin ([vk_game_api.h](https://github.com/Murzinio/OGSR-R5/blob/ab47c22eaf33b4f5fd408c6d61c2dd58b151f09b/ogsr_engine/Include/vk_game_api.h#L31-L33)). Its arrays, HWND and callback are borrowed, calls use one render thread, and no exceptions or allocator ownership cross the DLL boundary ([API contract](https://github.com/Murzinio/OGSR-R5/blob/ab47c22eaf33b4f5fd408c6d61c2dd58b151f09b/ogsr_engine/Include/vk_game_api.h)).

Vulkan owns startup, uploads, descriptors, synchronization, retirement, swapchain, resize and teardown. R4 remains the default; standalone research executables do not register an engine renderer ([Vulkan engineering record](https://github.com/Murzinio/OGSR-R5/blob/ab47c22eaf33b4f5fd408c6d61c2dd58b151f09b/docs/renderer/vulkan/NATIVE.md), [research architecture](https://github.com/Murzinio/OGSR-R5/blob/ab47c22eaf33b4f5fd408c6d61c2dd58b151f09b/docs/renderer/vulkan/ARCHITECTURE.md)).

## Second camera and scope limits

- The test-only second camera is approved but **unshipped at these pins**. It must prove separate visibility, history and exposure, and that switching it off removes its work. Implementation is deferred to separate per-renderer refs ([plan](https://github.com/Murzinio/OGSR-R5/blob/f621ff1c62941638bb402f153f13edbac52519b4/docs/R5_MIGRATION_PLAN.md#L107-L115)).
- OGSR's own 3D scopes have **no native colour drawing on either renderer**; R4 stock assets remain ([step-3 record](https://github.com/Murzinio/OGSR-R5/blob/f621ff1c62941638bb402f153f13edbac52519b4/docs/R5_MIGRATION_PLAN.md#L166), [step-5 limits](https://github.com/Murzinio/OGSR-R5/blob/f621ff1c62941638bb402f153f13edbac52519b4/docs/R5_MIGRATION_PLAN.md#L183)). DX12 logs `native_3dss_colour_requires_depth_test` ([bridge](https://github.com/Murzinio/OGSR-R5/blob/f621ff1c62941638bb402f153f13edbac52519b4/ogsr_engine/Layers/xrRenderPC_R4/level_reticle_bridge.h#L916-L920)); its shader keeps a separate scope-depth path until 3DSS colour can be depth-tested ([shader](https://github.com/Murzinio/OGSR-R5/blob/f621ff1c62941638bb402f153f13edbac52519b4/ogsr_engine/Include/level_reticle_shader.h#L3-L6)). Vulkan also logs scope and lens omissions ([backend](https://github.com/Murzinio/OGSR-R5/blob/ab47c22eaf33b4f5fd408c6d61c2dd58b151f09b/ogsr_engine/Layers/xrRenderPC_R4/vk_level_backend.cpp#L198-L213)). Do not claim native 3DSS colour parity.

See [BUILD.md](BUILD.md) for build commands and [TEST.md](TEST.md) for execution locks and matched comparisons.
