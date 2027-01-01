# Lamp loop of the DX12 light pass (N9 candidate 9)

Author: Claude Sonnet 5.6 (claude-sonnet-5-6), 2 January 2027

`PSAccum` ([level_deferred_shader.h](../../ogsr_engine/Include/level_deferred_shader.h)) shades the whole screen and loops over every lamp row of the batch. These switches need `-r5_diag`.

| Switch | Effect |
|---|---|
| `-r5_zero_lamps` | The loop gets no rows. Uploads, lamp shadows, cones and the sun stay. The `lights` time saved is the most any culling of lamps in the loop can save. The picture is wrong on purpose. |
| `-r5_lamp_early_off` | Compiles the loop without the early exits: the range test comes after `pow`, and the view vector (with its square root) before the range test, as before N9. Same picture. |

A variant switched off this way is not in the built-in shader file and is compiled at start.
