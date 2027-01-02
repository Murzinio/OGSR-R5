# Lamp loop of the DX12 light pass (N9 candidate 9)

Author: Claude Sonnet 5.6 (claude-sonnet-5-6), 2 January 2027

`PSAccum` ([level_deferred_shader.h](../../ogsr_engine/Include/level_deferred_shader.h)) shades the whole screen. For each pixel it loops over the lamp rows of the batch (a shadowed point lamp is six rows).

## Lamp masks

The CPU writes, for every lamp batch, one bit per lamp row for each screen tile of 32 × 32 pixels and for each depth bin ([level_lamp_mask.h](../../ogsr_engine/Include/level_lamp_mask.h), no DX12 types). The shader ANDs the mask of the pixel's tile with the mask of its depth bin and visits the set bits from the lowest one, so the lamps that are left keep their order and the sum is the same.

- A lamp's volume is its ball (0.95 × range), a pyramid for each face of a shadowed point lamp, and the cone of a spot lamp up to about 75 degrees half angle. All are grown by the shader's normal offset and by rounding margins.
- The tile part is the volume's screen rectangle, found with the planes of the tile borders, so volumes behind the camera or across the near plane need no clipping.
- A depth bin covers an eighth of a doubling of the view depth, taken from the float's bits, so the CPU and the shader agree exactly.
- The block of all batches is in an upload buffer of 1 MiB per view and frame slot (root SRV t17). A batch that would not fit gets larger tiles.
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
| `-r5_fix_off lamp_masks`, console `r5_fix_off` | any time, per view | No masks are built, and the shader loops over every lamp, as before. Both pipelines are made at start, so this switches within one session ([r5_fix_switches.h](../../ogsr_engine/Include/r5_fix_switches.h)). |
| `-r5_zero_lamps`, console `r5_zero_lamps 1` | any time, per view | The loop gets no rows. Uploads, lamp shadows, cones and the sun stay. The `lights` time saved is the most any culling of lamps in the loop can save. The picture is wrong on purpose. |
| `-r5_lamp_mask_check` | start only | The masked loop runs over every lamp. A pixel where a lamp that reaches it (range and gate) is missing from the masks turns bright magenta in the light plane. It must never happen. Does nothing while `lamp_masks` is off. |
| `-r5_lamp_early_off` | start only | Compiles both loops without the early exits: the range test comes after `pow`, and the view vector (with its square root) before the range test. Same picture. The early exits have no switch inside a session. |

The last two change the shader text, so those variants are not in the built-in shader file and are compiled at start.

Under `-r5_diag` the log gets a line `R5LAMPMASK` every 600 light passes (main and scope view share the count): mean and largest CPU time of building and copying the masks; and of the last pass the lamp rows, batches, tile edge, tiles across and the mean number of rows a tile keeps (first batch, before the depth bins).

## Vulkan

Vulkan has its own copy of the shader ([n7_hlsl/level_deferred_shader.h](../../tools/renderer_research/nativevk/game/n7_hlsl/level_deferred_shader.h)) and does not use masks yet. The header that calculates them has no DX12 types; Vulkan needs one storage buffer per batch and the same shader lines.
