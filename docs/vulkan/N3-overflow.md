# Vulkan N3: overflow of sections 4 and 5

Author: Claude Sonnet 5.6 (claude-sonnet-5-6), checked by Claude Opus 5.6. 24 December 2026.
Publication adaptation — GPT-6.2 Sol (Codex) · AI-Model: gpt-6.2-sol
Source note author: GPT-6.3 Astra (Codex). Sources as listed in [N3.md](N3.md).

Publication integration — GPT-6.2 Sol (Codex) · AI-Model: gpt-6.2-sol

[Phase N3](N3.md) · [Evidence and freeze revisions](../EVIDENCE.md)

## Accepted limits and open differences (continued)
- N3.1 and fixed-camera paths stop before actor spawn and submit through occlusion; a fixed camera cannot show walking, portals or LOD parity (walking and portals: N3.4).
- Optional first-frame readback waits for device idle; exclude those runs from performance.
- N3.4 covers the preview profile only (single view).
- Reference precache/visibility cause and the DX12 frames 34/51 issue: resolution not recorded.

## Failed attempts and lessons (continued)
- actor-run-a: frame-state guard hit during precache, exit 3. Fix: close loading UI frame before acquiring a world frame (actor-run-c passed 910 presents).
- First movement run lacked camera sector detection; cannot qualify. Re-detect sector even if camera is still during reload.
- vk-a/ref-a: route matched but Vulkan had seven fewer loading draws; 1,241 of 1,901 ordered digests differed. Fix: five progress stages and two extra UI refreshes; bind records to CSV device frame. Loading-presentation changes can invalidate the evidence. Rejected pair kept.
- A proposed extra triangle owner for collision was unnecessary; existing object space serves queries.
- Controls that did detect (working): omission, shift, wrong depth, unaligned run, in-memory corruptions of the real pair.

## Added on the line-by-line pass
- Terrain shader prefix in the selector is specific to Escape; the "base" category (default and vertex-lit) says nothing about a particular object.
- Neither the FXC listing nor the SPIR-V establishes driver instruction selection; the model assumes contracted multiply-add.
- Legacy opaque proof test class skipped (no private cold and warm arguments), in the coordinator run and the review.
- Three overlay loader naming notices remain (not validation-type).

## Added on the final pass
- No HDR output (deferred, VK-034); no independent view histories in N3.

## Diagnostic controls and independent limits

The diagnostic outputs use visual ID plus one, packed material and D32 depth. The ID, material and depth attachments are separate from the false-colour display. The first outdoor pilot appended a loading present after the world receipt and was rejected by presentation count. The controlled omission removes ordinal 2,433 and 113 triangles. The displacement control retains its receipt and checks the 160-pixel shift over overlap. The optional first-frame readback waits for device idle. Fixed camera equality with the source-derived oracle covers the three conditioned views only; explicit FP32 matrix order and the unchanged depth limits apply. The branch did not adopt snapping from the separate DX12 counterexample. The first live pair matched route but had seven fewer Vulkan loading draws and 1,241 of 1,901 differing ordered digests. The absolute device frame seeds HOM retests. Five progress stages and two UI refreshes aligned the device clock without dropping replay rows. Cold reload retained distinct HOM records and no uninterrupted-parity credit. In the live pair the shared pre-sort traversal cannot certify material order or all culling decisions. The static reload rejects a stale generation before acquisition, without a stale GPU submit or actor recreation. A populated capture directory must remain invalid.

Source credit — GPT-6.3 Astra (Codex); DX12 projection and selection controls by their original contributors; review by Gemini 4 Neon Medium. [N3.md, lines 9–17](https://github.com/Murzinio/OGSR-R5/blob/r5-vulkan-n7-freeze-20261231/docs/renderer/vulkan/N3.md#L9-L17) [N3.md, lines 44–65](https://github.com/Murzinio/OGSR-R5/blob/r5-vulkan-n7-freeze-20261231/docs/renderer/vulkan/N3.md#L44-L65) [N3.md, lines 87–131](https://github.com/Murzinio/OGSR-R5/blob/r5-vulkan-n7-freeze-20261231/docs/renderer/vulkan/N3.md#L87-L131) [N3.md, lines 159–167](https://github.com/Murzinio/OGSR-R5/blob/r5-vulkan-n7-freeze-20261231/docs/renderer/vulkan/N3.md#L159-L167)
