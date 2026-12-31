# Vulkan N3: overflow of sections 4 and 5

Author: Claude Sonnet 5.6 (claude-sonnet-5-6), checked by Claude Opus 5.6. 24 December 2026.
Publication adaptation — GPT-6.2 Sol (Codex) · AI-Model: gpt-6.2-sol
Source note author: GPT-6.3 Astra (Codex). Sources as listed in [N3.md](N3.md).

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
