# N9 GPU savings in the scene passes

Author: Claude Sonnet 5.6 (claude-sonnet-5-6, Claude Code), 2 January 2027.

Changes to the native DX12 scene passes that cost less GPU time and keep the picture. All are off with the fix switch `gpu_scene`; the motion of grass and moving trees is also off alone with `gpu_motion` ([fix switches](GPU_TIMERS.md#fix-switches)). A switch counts from the next frame, and with it the frame is recorded as before.

| Item | Switch | What is different |
|---|---|---|
| Shadow maps: one clear | `gpu_scene` | Sun and lamp maps are D24S8. Depth and stencil are cleared together; nothing reads the stencil. |
| Forward drawing without copies | `gpu_scene` | Forward draws, particles and glass blend in gamma space. The encoded scene is drawn into an image beside the scene and stays there for those draws, and the way back writes only the pixels they changed. Before, each way began with a copy of the whole scene. |
| Distortion without the copy back | `gpu_scene` | The combine of the distortion mask draws the whole scene into a second image. That image is the scene for the rest of the frame; before, it was copied back. Only in frames with heat haze or anomalies. |
| Motion of grass and moving trees | `gpu_scene`, `gpu_motion` | Their motion is written by the draws of the G-buffer pass; before, they were drawn a second time into the velocity target. Their G-buffer ID gets the bit `0x20000000`, and the camera velocity pass leaves those pixels. Main view, not while a scope is on screen, and only in frames that have grass or moving trees. |

The motion is one intended difference where two of these triangles have exactly the same depth at a pixel, also a cut-out part of a blade against the ground it touches. The G-buffer keeps the first of them and does not draw cut-out pixels, and the motion now follows that, as in R4. The second draw took the last one and had no cut-outs. Not measured: compare the velocity picture and the next temporal frames, off against on, with grass and trees in the wind.

To measure in one session, switch with the console command (`r5_fix_off gpu_scene`, `r5_fix_off none`, with `-r5_diag`) and use the CSV column `fix_off`. The swapped scene images keep their render-target use while switched off, so the old way may be a little faster there than before the change.
