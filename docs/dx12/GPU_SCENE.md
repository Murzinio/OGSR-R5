# N9 GPU savings in the scene passes

Author: Claude Sonnet 5.6 (claude-sonnet-5-6, Claude Code), 2 January 2027.

Changes to the native DX12 scene passes that cost less GPU time and keep the picture. Each has an off switch behind `-r5_diag`; with the switch the frame is recorded as before. The switches are listed in `ogsr_engine/Include/r5_gpu_scene.h`.

| Item | Off switch | What is different |
|---|---|---|
| Shadow maps: one clear | `-r5_no_stencil_clear` | Sun and lamp maps are D24S8. Depth and stencil are cleared together; nothing reads the stencil. |
| Forward drawing without copies | `-r5_no_forward_swap` | Forward draws, particles and glass blend in gamma space. The encoded scene is drawn into an image beside the scene and stays there for those draws, and the way back writes only the pixels they changed. Before, each way began with a copy of the whole scene. |
| Distortion without the copy back | `-r5_no_distortion_swap` | The combine of the distortion mask draws the whole scene into a second image. That image is the scene for the rest of the frame; before, it was copied back. Only in frames with heat haze or anomalies. |
| Motion of grass and moving trees | `-r5_no_gbuffer_motion` | Their motion is written by the draws of the G-buffer pass; before, they were drawn a second time into the velocity target. Their G-buffer ID gets the bit `0x20000000`, and the camera velocity pass leaves those pixels. Main view, not while a scope is on screen, and only in frames that have grass or moving trees. |

The motion is one intended difference where two of these triangles have exactly the same depth at a pixel, also a cut-out part of a blade against the ground it touches. The G-buffer keeps the first of them and does not draw cut-out pixels, and the motion now follows that, as in R4. The second draw took the last one and had no cut-outs. Not measured: compare the velocity picture and the next temporal frames, off against on, with grass and trees in the wind.

`-r5_gpu_scene_cycle` measures all items in one session: blocks of 128 frames, each item off, on, on, off on its own while the others stay on. The block of a frame is `(frame / 128) % (4 * items)`, with `frame` the frame column of the timer CSV. Leave the first frames of each block out of an analysis.
