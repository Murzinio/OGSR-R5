# Immersion input replay

Capture replay CSV and desktop video, then compare mouse input, camera angles, zoom progress and images. Both builds must implement the replay contract in [CONTRACT.md](CONTRACT.md); prepare the same save, settings, weapon and install resources for both runs. The runner backs up and restores `user_ogsr.ltx`.

Requires Windows, PowerShell 7, Python 3 (standard library), ffmpeg with ddagrab, NVENC, libx264, signalstats and drawtext, and an NVIDIA GPU for capture. The game must run in a client rectangle entirely on one monitor. Desktop capture and the game need to remain visible. `-WhatIf` prints the planned launch and capture without changing files.

| Runner parameter | Meaning |
| --- | --- |
| `-Install` | Game directory; defaults to `OGSR_TEST_INSTALL`. |
| `-Exe` | Built engine executable; copied under a separate name. |
| `-Scenario` | Replay script path. |
| `-Label` | Output subdirectory name. |
| `-OutDir` | Parent output directory; each label must be new. |
| `-Save` | Save name; defaults to newest `_appdata_/savedgames/*.sav`. |
| `-Fps` | Capture frame rate, default 60. |
| `-TimeoutSec` | Overall timeout, default 120 seconds. |
| `-ExtraArgs` | Additional engine command line. |
| `-RepoRoot` | Checkout used for the install check. Defaults to the checkout containing the script. |
| `-StrictInstall` | Stop if install files differ from the checkout. |

Example, using paths for your own install and builds:

```powershell
pwsh tools/immersion_test/run_replay.ps1 -Install <install> -Exe <original-exe> -Scenario tools/immersion_test/scenarios/hip_flick.imr -Label A -OutDir <runs> -Save <save>
pwsh tools/immersion_test/run_replay.ps1 -Install <install> -Exe <branch-exe> -Scenario tools/immersion_test/scenarios/hip_flick.imr -Label B -OutDir <runs> -Save <save>
python -I tools/immersion_test/analyze.py <runs>/A <runs>/B --out <comparison>
```

**Use a separate install for each branch.** Give each its own `_appdata_` and the matching gamedata from its checkout. Pass `-RepoRoot` to check against a different checkout. The runner checks the loose `shaders/r3/3dss*` files even with `-WhatIf` and warns on differences. Use `-StrictInstall` to stop on a mismatch. A locally tuned config also counts as a difference. After capture, check `install_warnings.txt` for unknown replay commands in `game.log`.

Omit the second run for a single-run report. Run `pwsh tools/immersion_test/selftest/selftest.ps1` to regenerate synthetic runs and analyze them.

Each run contains `video.mp4`, the replay CSV, `game.log`, and `meta.json`. A comparison contains `report.html`, marker strips, `side_by_side.mp4` and `side_by_side_slow.mp4`. The report plots input, camera angles and weapon zoom over time. Videos align to the start of the brightest run of at least two consecutive bright frames (YAVG >= 230); inspect for false positives or a missed flash if the scene itself is bright. Frame capture rate and render rate differ, so the alignment is limited by capture sampling.

Scenarios are UTF-8 lines described in [CONTRACT.md](CONTRACT.md). Put `fixed_dt` and `settle` first, `marker` before each move, and `quit` last. Mouse deltas are raw counts; tune magnitudes in-game. Release held actions explicitly.

DXGI output index ordering can differ from Windows display enumeration, particularly with multiple adapters. Check that the video shows the game and includes the initial white flash. If capture starts late, increase the scenario's `settle` delay.

For A/B runs on the default engine clock, lock game FPS to `1/fixed_dt` and match the capture FPS. Physics and zoom progress follow engine time. For fixed engine timing, pass `-immersion_sim` in `-ExtraArgs`.

Additional scenarios: `ads_fine` covers small ADS movements and strafing; `ads_transition` covers zoom transitions; `fire` covers firing and weapon switches; `move_misc` covers sprinting, crouching and jumping. `ads_flick_30` and `ads_flick_144` repeat ADS flicks at 30 and 144 Hz. No 30 FPS lock token exists, so the 30 Hz scenario sets only `fixed_dt`; set an external 30 FPS cap for comparable real-time physics.

For a suite, group run folders by build with matching scenario names, such as `A/flick`, `B/flick`, `A/walk` and `B/walk`. Pass the two parent folders to the analyzer to generate an `index.html` linking the individual scenario reports.

*Generic replay update by GPT-6.2 Sol (Codex). Previous capture and install instructions by GPT-6.3 Astra.*
