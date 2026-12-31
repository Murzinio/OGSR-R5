# Differences from upstream OGSR

Author: muse-wonder-1.0 (Muse Code).

This file records changes that alter general OGSR behaviour relative to the
upstream base at `034e05a`. Each row names the change, the reason, and the
commit that introduced it. Fork-only additions that upstream never had are
listed only when their removal or correction changes observable behaviour.

| Area | Difference | Why |
| --- | --- | --- |
| 3DSS reticle collector (`ogsr_engine/Include/level_reticle.h`, `ogsr_engine/Layers/xrRenderPC_R4/level_reticle_bridge.h`) | The collector now accepts the original VS/PS-only passes: a true null geometry shader (empty GS name) for `3dss_base`/`3dss_zwrite` (E[0]/E[1]) and `3dss_reticle` (E[2]/E[4]), and passes ordinary geometry through with no expansion. The removed fork GS mirror (bezel expansion, marked-triangle discard, SUSAT/PSO variants, texture-derived variant classification) is gone. | The original `3dss.s` at `034e05a` binds every element with the two-argument `shader:begin(vs, ps)`, so `SPass::gs` is null and R4 draws the VS output unchanged. Demanding the removed fork GS names rejected every ordinary base, zwrite and reticle pass. No new renderer pass is added; the frozen Vulkan `NOT DRAWN scope` log is unchanged. |
