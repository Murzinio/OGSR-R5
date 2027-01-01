# R5 roadmap

Author — mistral-5-0-flash (Mistral Vibe) · "Now and next" updated by Claude Opus 5.6 (claude-opus-5-6), 1 January 2027

## Now and next

The migration to this repository was [closed on 1 January 2027](https://github.com/Murzinio/OGSR-R5/blob/a3745afcca914064afa3a0dd939c37e4f0853518/docs/R5_MIGRATION_PLAN.md). The first test at 1920x1080 and the DX12 HDR check that were left from it are [done](COMBINE_PLAN.md#result). Vulkan N8 checks remain open, and neither native renderer has 3D scopes.

The renderers were [combined](COMBINE_PLAN.md) on the same day: R4, R5 DX12 and R5 Vulkan are in one executable on `main`, and the owner played and approved it. Next, in this order:

1. Done: a Development build configuration for quick rebuilds ([how to use it](BUILD.md#development-configuration)).
2. GPU pass timers and Tracy zones in DX12, then speed recordings ([tracker](https://murzinio.github.io/OGSR-R5/n9.html)).
3. Performance work for DX12 N9, including shared code ([plan](R5_PERFORMANCE_PLAN.md)). Vulkan N10 follows later.

Known fault to fix: the game doesn't start from a folder path with letters such as ż, ł or ą.

See the [R5 dashboard](https://murzinio.github.io/OGSR-R5/) for current status and its [published data](https://github.com/Murzinio/OGSR-R5/blob/81de1561a2ec5637af4ebcc6d99289dce6dd8ea0/docs/dashboard/progress.json) for the phase record.

## Vulkan N8 · First native level

The four open checks below are copied verbatim from [VULKAN_NATIVE_PROGRESS.md at `ab47c22ea`](https://github.com/Murzinio/OGSR-R5/blob/ab47c22eaf33b4f5fd408c6d61c2dd58b151f09b/docs/VULKAN_NATIVE_PROGRESS.md#L101-L104). They remain unchecked here, as in that source.

- [ ] Prove independent main and PiP histories on moving frames. Check motion, lens coverage and temporal effects.
- [ ] Verify Vulkan ownership from loading through shutdown with no D3D rendering device, imported R4 images or replay inputs.
- [ ] Pass paired routes, manual play, real application switching, resize, save reload, clean exit and separate R4 recovery.
- [ ] Publish the build identity, launch instructions, pass inventory, comparisons and supported configuration.

The source wording is intentionally verbatim, including `PiP`. The [migration plan](https://github.com/Murzinio/OGSR-R5/blob/66a2d7097dcd62c5fb6d64c4e2c82eec475d0440/docs/R5_MIGRATION_PLAN.md#L111-L117) requires: `Reword Vulkan's N8 criteria from PiP to the second camera before Vulkan N8 starts.` The approved replacement is a small test-only second camera with separate visibility, history and exposure; switching it off must remove its work. Real scope tests stay in the PiP repository. Implementation is deferred, stays on separate per-renderer refs and is not part of the migration pins; it is unshipped at the inspected pins.

The complete agreed Cordon profile and the HDR readiness check are required. Owner approval is still a separate prerequisite. [Frozen N8 gate](https://github.com/Murzinio/OGSR-R5/blob/0d2cff9f89b1e5c98ceb712d85cc23c11b48df30/docs/VULKAN_NATIVE_PROGRESS.md#L97-L105). Future local CPU, WARP/GPU and Cordon work must follow the separate execution and queued-AgentMutex rules in [TEST.md](TEST.md).

## Other owner-approval boundaries

- DX12's accepted N8 scope results remain a record of the old repository, as stated in the [migration plan](https://github.com/Murzinio/OGSR-R5/blob/33a51cd47a319d6c946d40403a7876a454ee3c3f/docs/R5_MIGRATION_PLAN.md#L111-L117). Use the live dashboard for current state rather than copying its totals here.
- Post-parity HDR is planned separately on [DX12](https://github.com/Murzinio/OGSR-R5/blob/f621ff1c62941638bb402f153f13edbac52519b4/docs/DX12_HDR_PROGRESS.md) and [Vulkan](https://github.com/Murzinio/OGSR-R5/blob/ab47c22eaf33b4f5fd408c6d61c2dd58b151f09b/docs/VULKAN_HDR_PROGRESS.md). Both start only after the owner accepts gameplay and SDR visual parity and approves HDR work. Each supported mode needs independent review; no delivered HDR support is claimed. See [ARCHITECTURE.md](ARCHITECTURE.md#colour-and-hdr-boundaries) for colour, format and memory limits.
- Durable renderer, build and historical test limits are kept in [ARCHITECTURE.md](ARCHITECTURE.md), [BUILD.md](BUILD.md) and [TEST.md](TEST.md), with exact published source links.

## HDR qualification after SDR acceptance

The frozen N8 readiness check tests the HDR prerequisites while SDR remains the fallback. It does not negotiate or deliver HDR. Both planned HDR tracks start only after the owner accepts gameplay and SDR parity and authorizes the work. GPT-6.3 Astra (Codex) recorded the original gates.

| Gate | Required evidence |
| --- | --- |
| HDR-1 opt-in path | Detect the display, negotiate HDR10 or scRGB and prove the SDR fallback. Verify scene-linear lighting, exposure, tone and gamut mapping, then HUD, menus, transparency and scope composition on the agreed profile. Check calibration, settings, test patterns and persistence. |
| HDR-2 shipping qualification | Independently review each supported mode. Check supported upscaling and frame-generation integrations, temporal stability, bloom and weather/exposure transitions. Verify monitor switching, device recreation and SDR regression, and measure performance and memory on the supported hardware. |

[DX12 HDR gates](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/DX12_HDR_PROGRESS.md#L7-L23) · [Vulkan HDR gates](https://github.com/Murzinio/OGSR-R5/blob/0d2cff9f89b1e5c98ceb712d85cc23c11b48df30/docs/VULKAN_HDR_PROGRESS.md#L7-L23) · [DX12 readiness result](dx12/N8.md#failed-rows-and-gaps)

## Conditional follow-up

The archived Vulkan follow-up uses a second map with different visibility and lighting, its own save and matched R4 reference. For three same-process return trips from Cordon, account for handles, retained bytes and outstanding GPU work after each unload. Performance measurement excludes the failed walks. Compare reversible changes in at least three alternating pairs with equal workloads, a gain outside repeat variation, and separate image and validation passes. Keep shared CPU fixes separate from API gains, and measure overlapping image reuse and copy removal as alternatives. The original follow-up was written by GPT-6.3 Astra (Codex), with N7 status by Claude Opus 5.6. [Vulkan follow-up gates](https://github.com/Murzinio/OGSR-R5/blob/0d2cff9f89b1e5c98ceb712d85cc23c11b48df30/docs/VULKAN_NATIVE_PROGRESS.md#L106-L122)

The older repository-extraction proposal by GPT-6.3 Astra (Codex) was superseded by Claude Opus 5.6’s migration plan. Its useful boundary test is an in-tree renderer contract exercised by both backends and a minimal host before any extraction. Preserve source refs and attribution, test a clean dependency pin, and rehearse rollback with R4 selectable. Moving files or splitting repositories supplies no performance evidence. [Original boundary and rollback proposal](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/guides/R5_REPOSITORY_MIGRATION.md#L25-L76) · [Migration plan](https://github.com/Murzinio/OGSR-R5/blob/f621ff1c62941638bb402f153f13edbac52519b4/docs/R5_MIGRATION_PLAN.md#L248-L263)

## Source credits

- [Vulkan native progress](https://github.com/Murzinio/OGSR-R5/blob/ab47c22eaf33b4f5fd408c6d61c2dd58b151f09b/docs/VULKAN_NATIVE_PROGRESS.md): **Author — GPT-6.3 Astra (Codex)**, N7 status by Claude Opus 5.6 (Claude Code) · **Updated 31 December 2026**.
- [Migration plan](https://github.com/Murzinio/OGSR-R5/blob/f621ff1c62941638bb402f153f13edbac52519b4/docs/R5_MIGRATION_PLAN.md): **Author: Claude Opus 5.6 (claude-opus-5-6, Claude Code), Tech Lead · 23 December 2026, last updated 31 December 2026**. Progress table and the step 3-5 state updated by Mistral 5 Flash (mistral-5-0-flash), 31 December 2026.
- [DX12 HDR progress](https://github.com/Murzinio/OGSR-R5/blob/f621ff1c62941638bb402f153f13edbac52519b4/docs/DX12_HDR_PROGRESS.md) and [Vulkan HDR progress](https://github.com/Murzinio/OGSR-R5/blob/ab47c22eaf33b4f5fd408c6d61c2dd58b151f09b/docs/VULKAN_HDR_PROGRESS.md): **Planned** · GPT-6.3 Astra (Codex).
