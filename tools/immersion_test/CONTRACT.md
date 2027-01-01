# Immersion replay contract

The interface between the engine replay code (`ogsr_engine/xrGame/ImmersionReplay.cpp`) and the scripts in this folder.

*Timing clarification by GPT-6.3 Astra. Generic replay update by GPT-6.2 Sol (Codex).*

## Replay script (`.imr`, UTF-8 text, one command per line, `#` starts a comment)

| Command | Meaning |
|---|---|
| `fixed_dt <seconds>` | Optional, first line(s) only. Replay input step in seconds (0 = real frame delta). |
| `settle <ms>` | Optional. Wait after the level is loaded and the actor exists before the flash (default 3000). |
| `cmd <console command...>` | Run a console command (e.g. `cmd r_fps_lock fpslock60`). |
| `wait <ms>` | Do nothing for this long. |
| `mouse <dx> <dy> <ms>` | Inject this total raw mouse delta (same units as `IR_OnMouseMove`), spread linearly over `<ms>`; carry the remainder so the per-frame integer deltas sum exactly to dx/dy. `<ms>` 0 = all in one frame. |
| `mouse_smooth <dx> <dy> <ms>` | Same, with a smoothstep velocity profile (ease in/out). |
| `action <name> down\|up` | Press/release a game action by its key-binding action name (e.g. `wpn_zoom`, `forward`, `back`, `lstrafe`, `rstrafe`, `sprint`, `crouch`, `wpn_1`..`wpn_6`). Goes through the normal actor input path, as if the bound key was pressed. |
| `marker <label>` | Write `<label>` into the CSV `marker` column for this frame and a log line. |
| `quit` | Stop the replay, flush the CSV, write the done line, quit the game. |

Execution: leading `cmd` lines run when settling starts, once the level and actor are ready; later commands run in order; `mouse*` and `wait` take time, everything else is instant. All held actions are released when the replay ends or is aborted.

## Start

- Console: `immersion_replay <file> [csv_out]`; `immersion_replay_stop` aborts.
- Command line: `-immersion_replay <file>` arms it; it starts once a level is loaded, the actor exists and `settle` ms passed. Use `-start server(<save>/single/alife/load) client(localhost)` last.
- `<file>` relative paths resolve against `$app_data_root$` (`_appdata_`). Default CSV: `_appdata_\immersion_replay\<script-name>_<yyyymmdd_hhmmss>.csv`.

With `-immersion_sim`, a positive `fixed_dt` also drives the engine clock after the level is playable. Settle and flash are counted in frames. With `-immersion_reference` and `fixed_dt 0.01`, the clock starts at a constant base before the level loads.

## Log lines (game log, exact prefixes)

- `immersion_replay: start <script> csv=<absolute csv path>`
- `immersion_replay: flash frame=<n>`
- `immersion_replay: marker <label> frame=<n>`
- `immersion_replay: done frames=<n> csv=<absolute csv path>`
- `immersion_replay: error <message>`
- `immersion_timing: done frames=<n> csv=<absolute timing csv path>`
- `immersion_timing: error <message>`

## Sync flash

On replay start, after leading `cmd` lines: at least 3 consecutive presented frames and 100 ms with a full-screen solid white overlay (drawn on top of everything, HUD included). CSV rows for those frames have `marker` = `flash`. Remaining commands start on the frame after the flash.

## CSV (comma-separated, header row, `.` decimal point, one row per rendered frame from the first flash frame to the end)

Fixed columns, in this order:

`frame,t_ms,dt,zoom,z,pip,in_dx,in_dy,cam_yaw,cam_pitch,actions,marker`

- `frame`: 0-based from the first flash frame. `t_ms`: elapsed milliseconds since the first flash frame — the simulated clock (`Device.dwTimeGlobal`) under `-immersion_sim`, wall time otherwise. `dt`: replay input step in seconds (`fixed_dt` when positive, else the real frame delta).
- `zoom`: weapon zoom progress from 0 to 1. `z`, `pip`: the scope-view columns, always 0 — the scope view query is constant false and there is no second camera since the R5 scope removal (the lens contract is dormant).
- `in_dx,in_dy`: mouse delta injected this frame. `cam_yaw,cam_pitch`: actor camera angles (radians). `actions`: held actions joined with `+` (empty if none). `marker`: label or empty.

`cmd immersion_route_capture 1` enables an additional `<replay.csv>.route.csv` with actor and camera state, renderer sector, weather, matrices and nearby static geometry ranges. Legacy PiP columns in this file contain zero.

## Timing CSV

Every replay also writes `<stem>.timing.csv` beside the replay CSV (`<stem>` is the replay CSV path without its `.csv` extension), with the fixed header
`engine_frame,replay_frame,play_frame,frame_ms,seg_name,marker,flash,zoomed,last_sample` and one row per presented frame (CRLF line endings; string fields use the replay CSV's RFC 4180 escaping). `frame_ms` is a genuine measured frame time, never the fixed-step simulation dt: a presented frame's row is written on the next frame with that frame's `Device.fTimeDeltaReal` (previous-frame delta), and the final row (`last_sample=1`) uses the QPC span from that frame's start through its present. `seg_name` and `marker` carry the `seg:`/`seg_end` markers, `flash` and `zoomed` are 0/1, and `play_frame` is -1 on flash rows. Completion is explicit: the `last_sample=1` row plus the `immersion_timing: done` log line after a successful flush and close, independent of the simulation dt.

*Combined from the DX12 and Vulkan copies by claude-sonnet-5-6.*
