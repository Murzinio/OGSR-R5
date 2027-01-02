# Lamp loop of the DX12 light pass (N9 candidate 9)

Author: Claude Sonnet 5.6 (claude-sonnet-5-6), 2 January 2027

`PSAccum` ([level_deferred_shader.h](../../ogsr_engine/Include/level_deferred_shader.h)) shades the whole screen. For each pixel it loops over the lamp rows of the batch (a shadowed point lamp is six rows).

## Lamp masks

The CPU writes, for every lamp batch, one bit per lamp row for each screen tile of 32 × 32 pixels and for each depth bin ([level_lamp_mask.h](../../ogsr_engine/Include/level_lamp_mask.h), no DX12 types). The shader ANDs the mask of the pixel's tile with the mask of its depth bin and visits the set bits from the lowest one, so the lamps that are left keep their order and the sum is the same.

- A lamp's volume is its ball (0.95 × range), a pyramid for each face of a shadowed point lamp, and the cone of a spot lamp up to about 75 degrees half angle. All are grown by the shader's normal offset and by rounding margins.
- The tile part is the volume's screen rectangle, found with the planes of the tile borders, so volumes behind the camera or across the near plane need no clipping.
- A depth bin covers an eighth of a doubling of the view depth, taken from the float's bits, so the CPU and the shader agree exactly.
- The block of all batches is in an upload buffer of 1 MiB per view and frame slot (root SRV t17), made when a view first needs it. A batch that would not fit gets larger tiles. Without memory or room for the masks, the view is drawn with the loop over every row.
- The light cones (volumetric light) do not read the masks; they take the batch's lamp rows as before.

## Choice of tile size and depth handling

Made-up scenes (a village street, a bunker corridor, 215 rows), 2560 x 1440; rows left per pixel on average, and CPU time of the calculation on this PC:

| Scene (rows, rows that reach a pixel) | 16 px | 32 px | 64 px | 32 px without depth bins |
|---|---|---|---|---|
| Village (45, 0.91) | 3.47, 0.11 ms | 3.52, 0.037 ms | 3.61, 0.017 ms | 8.39 |
| Bunker (36, 1.96) | 6.99, 0.18 ms | 7.06, 0.048 ms | 7.22, 0.021 ms | 13.33 |
| Many (215, 1.94) | 6.93, 0.37 ms | 7.09, 0.14 ms | 7.38, 0.086 ms | 19.81 |

Depth bins remove more than half of what the tiles alone keep. A further test of each tile's cone against the lamp's ball removed only 1 to 7 % more and, at 32 px, cost 4 to 9 times the CPU time of the masks, so it is not used.

## Switches

All need `-r5_diag`.

| Switch | When | Effect |
|---|---|---|
| `-r5_fix_off lamp_masks`, console `r5_fix_off` | any time, per view | No masks are built, allocated or bound, and the shader is the loop as it was before N9: every lamp row, without the early exits. Both pipelines are made at start, so this switches within one session ([r5_fix_switches.h](../../ogsr_engine/Include/r5_fix_switches.h)). |
| `-r5_zero_lamps`, console `r5_zero_lamps 1` | any time, per view (taken when the view is finished) | The loop gets no rows. Uploads, lamp shadows, cones and the sun stay. The `lights` time saved is the most any culling of lamps in the loop can save. The picture is wrong on purpose. |
| `-r5_lamp_mask_check` | start only | The masked loop runs over every lamp and counts, per view, the hits the masks miss: a lamp that reaches a pixel (range and gate) and is not in that pixel's masks. The picture is the same. The log says which views were not checked (`R5LAMPMASK unchecked`). |
| `-r5_lamp_mask_clear` | start only, with the check | Positive control: the masks of one lamp of the first batch are cleared, the one that lit the most pixels of the last checked view. It finds that lamp again by similarity (same kind, about the same position and direction in view space), so a turn of the camera can lose it or pick another. |
| `-r5_lamp_early_off` | start only | Compiles the masked loop without the early exits: the range test comes after `pow`, and the view vector (with its square root) before the range test. Same picture. |

The first and last of the start switches change the shader text, so those variants are not in the built-in shader file and are compiled at start.

## Reading the check

The shader counts into a buffer that is read when the frame slot is used again, whatever that frame draws, and before a resize, a reset or an unload; a failed read is logged. The log gets two lines for the first checked view, for the first one with a miss, then for every 600 views and for what is left at a reset or unload, the main and the scope view apart:

- `R5LAMPMASK check`: `missed_hits`, `max_in_view` and `views_with_misses` since the last line; of the last view the cleared row, the pixels that row lit, the rows of the first batch and how many of them lit a pixel.
- `R5LAMPMASK lit`: of the last view, `row:pixels` of the first batch.

With `-r5_lamp_mask_clear` the `check` line also has the control since the last line: `control_views` counts only views where the cleared row lit pixels, `control_caught` those of them with at least that many missed hits, and `control=` says `found`, `MISSED` or, without such a view, `inconclusive`.

The counters are 32 bit, one per batch, so a count may overflow when pixels times lamp rows is above 2^32; the log then says `may overflow` once, and the CSV columns stop at 2^32 - 1. At 2560 × 1440 the 1,024 rows stay below that.

The frame CSV (`-r5_gpu_timers`) has `lamp_checked` and `lamp_missed_hits` per view; a row without `lamp_checked` was not checked. Run the positive control first: with `-r5_lamp_mask_clear` it must say `found`, without it the count must be zero. The first views have no count to choose a lamp from, so nothing is cleared in them.

Under `-r5_diag` the log gets a line `R5LAMPMASK` every 600 light passes (main and scope view share the count): mean and largest CPU time of building and copying the masks; and of the last pass the lamp rows, batches, tile edge, tiles across and the mean number of rows a tile keeps (first batch, before the depth bins).

## Vulkan

Vulkan has its own copy of the shader ([n7_hlsl/level_deferred_shader.h](../../tools/renderer_research/nativevk/game/n7_hlsl/level_deferred_shader.h)) and does not use masks yet. The header that calculates them has no DX12 types; Vulkan needs one storage buffer per batch and the same shader lines.
