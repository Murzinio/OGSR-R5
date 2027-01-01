# N9 GPU savings in the scene passes

Author: Claude Sonnet 5.6 (claude-sonnet-5-6, Claude Code), 2 January 2027.

Changes to the native DX12 scene passes that cost less GPU time and keep the picture. Each has an off switch behind `-r5_diag`; with the switch the frame is recorded as before. The switches are listed in `ogsr_engine/Include/r5_gpu_scene.h`.

| Item | Off switch | What is different |
|---|---|---|
| Shadow maps: one clear | `-r5_no_stencil_clear` | Sun and lamp maps are D24S8. Depth and stencil are cleared together; nothing reads the stencil. |

`-r5_gpu_scene_cycle` measures all items in one session: blocks of 128 frames, each item off, on, on, off on its own while the others stay on. The block of a frame is `(frame / 128) % (4 * items)`, with `frame` the frame column of the timer CSV. Leave the first frames of each block out of an analysis.
