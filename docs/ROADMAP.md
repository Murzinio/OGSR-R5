# R5 roadmap

Author — mistral-5-0-flash (Mistral Vibe)

Current accepted, blocked and awaiting-approval state is owned by the [live dashboard](https://murzinio.github.io/OGSR-R5/) and its [docs/dashboard source](dashboard/progress.json). This page deliberately repeats no phase totals or completion numbers. The dashboard files and Step-7 material remain unchanged.

## Vulkan N8 · First native level

The four open checks below are copied verbatim from [VULKAN_NATIVE_PROGRESS.md at `ab47c22ea`](https://github.com/Murzinio/OGSR-R5/blob/ab47c22eaf33b4f5fd408c6d61c2dd58b151f09b/docs/VULKAN_NATIVE_PROGRESS.md#L101-L104). They remain unchecked here, as in that source.

- [ ] Prove independent main and PiP histories on moving frames. Check motion, lens coverage and temporal effects.
- [ ] Verify Vulkan ownership from loading through shutdown with no D3D rendering device, imported R4 images or replay inputs.
- [ ] Pass paired routes, manual play, real application switching, resize, save reload, clean exit and separate R4 recovery.
- [ ] Publish the build identity, launch instructions, pass inventory, comparisons and supported configuration.

The source wording is intentionally verbatim, including `PiP`. The [migration plan](https://github.com/Murzinio/OGSR-R5/blob/f621ff1c62941638bb402f153f13edbac52519b4/docs/R5_MIGRATION_PLAN.md#L107-L115) requires: `Reword Vulkan's N8 criteria from PiP to the second camera before Vulkan N8 starts.` The approved replacement is a small test-only second camera with separate visibility, history and exposure; switching it off must remove its work. Real scope tests stay in the PiP repository. Implementation is deferred, stays on separate per-renderer refs and is not part of the migration pins; it is unshipped at the inspected pins.

The live dashboard labels this phase `Open` and says: `The full Cordon profile still needs checks for second views, presentation, play and recovery.` The [archived native record](https://github.com/Murzinio/OGSR-R5/blob/ab47c22eaf33b4f5fd408c6d61c2dd58b151f09b/docs/VULKAN_NATIVE_PROGRESS.md#L9-L9) also says N8 awaits owner approval. No launch is authorized by this page. Future local CPU, WARP/GPU and Cordon work must follow the separate execution and queued-AgentMutex rules in [TEST.md](TEST.md).

## Other owner-approval boundaries

- DX12's accepted N8 scope results remain a record of the old repository, as stated in the [migration plan](https://github.com/Murzinio/OGSR-R5/blob/f621ff1c62941638bb402f153f13edbac52519b4/docs/R5_MIGRATION_PLAN.md#L113-L115). Use the live dashboard for current state rather than copying its totals here.
- Post-parity HDR is planned separately on [DX12](https://github.com/Murzinio/OGSR-R5/blob/f621ff1c62941638bb402f153f13edbac52519b4/docs/DX12_HDR_PROGRESS.md) and [Vulkan](https://github.com/Murzinio/OGSR-R5/blob/ab47c22eaf33b4f5fd408c6d61c2dd58b151f09b/docs/VULKAN_HDR_PROGRESS.md). Both start only after the owner accepts gameplay and SDR visual parity and approves HDR work. Each supported mode needs independent review; no delivered HDR support is claimed. See [ARCHITECTURE.md](ARCHITECTURE.md#colour-and-hdr-boundaries) for colour, format and memory limits.
- Durable renderer, build and historical test limits are kept in [ARCHITECTURE.md](ARCHITECTURE.md), [BUILD.md](BUILD.md) and [TEST.md](TEST.md), with exact published source links.

## Source credits

- [Vulkan native progress](https://github.com/Murzinio/OGSR-R5/blob/ab47c22eaf33b4f5fd408c6d61c2dd58b151f09b/docs/VULKAN_NATIVE_PROGRESS.md): **Author — GPT-6.3 Astra (Codex)**, N7 status by Claude Opus 5.6 (Claude Code) · **Updated 31 December 2026**.
- [Migration plan](https://github.com/Murzinio/OGSR-R5/blob/f621ff1c62941638bb402f153f13edbac52519b4/docs/R5_MIGRATION_PLAN.md): **Author: Claude Opus 5.6 (claude-opus-5-6, Claude Code), Tech Lead · 23 December 2026, last updated 31 December 2026**. Progress table and the step 3-5 state updated by Mistral 5 Flash (mistral-5-0-flash), 31 December 2026.
- [DX12 HDR progress](https://github.com/Murzinio/OGSR-R5/blob/f621ff1c62941638bb402f153f13edbac52519b4/docs/DX12_HDR_PROGRESS.md) and [Vulkan HDR progress](https://github.com/Murzinio/OGSR-R5/blob/ab47c22eaf33b4f5fd408c6d61c2dd58b151f09b/docs/VULKAN_HDR_PROGRESS.md): **Planned** · GPT-6.3 Astra (Codex).
