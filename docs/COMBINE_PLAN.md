# Plan: one code base for both renderers

**Author: Claude Opus 5.6 (claude-opus-5-6, Claude Code), Tech Lead · 1 January 2027**

**Status: finished on 1 January 2027, except for the speed recording. All three renderers are in one executable, the owner played the build and approved it, and the combined source is `main`. The recording moves to the start of the performance work. See [Result](#result).**

## Goal

Today R5 DX12 and R5 Vulkan live on two branches, each with its own copy of the code that collects the scene from the engine. Combining them means:

- one branch (`main`), one executable, with R4, R5 DX12 and R5 Vulkan selectable at start;
- one copy of the scene collection, materials, models, skinning, replay and test tools;
- two separate GPU parts. The DX12 and Vulkan drawing code stays apart.

The gain: fixes and speed-ups in the shared code are made once, and the two renderers can no longer drift apart. The picture and speed don't change by themselves.

Not part of this: new features except the renderer setting below, other levels, speed work, and shared views for extra cameras ([issue #1](https://github.com/Murzinio/OGSR-R5/issues/1)).

## Renderer setting

Added by the owner on 1 January 2027, for the playtest build. The video options get their old "Render" list back, with R4 (DX11), R5 DX12 and R5 Vulkan. The choice is saved and takes effect at the next start. R4 stays the default, and a renderer given on the command line wins. If a chosen renderer doesn't start, the next start uses R4, so nobody gets locked out. A console command does the same for mods with their own options menu. It is joined after the three starts of phase 2 and adds one or two starts.

## Decided order

1. Reference pictures of today's builds at 1920x1080.
2. Combine the renderers, then check the result, including the DX12 HDR check and a short performance recording.
3. Performance, for both renderers together (DX12 N9 and Vulkan N10).

Combining comes before performance because most known speed candidates sit in the shared code. Otherwise each one is built and tested twice. The pictures come first because the combined build is compared with them.

## Size today

Trial merge of `dx12-n7-interactive` and `vulkan-native` on 1 January 2027, ignoring comments:

| Area | Conflicting files | Lines only in DX12 / only in Vulkan |
| --- | --- | --- |
| Research and test tools | 69 | 4,525 / 1,317 |
| R4 and R5 renderer folder | 55 | 4,710 / 3,001 |
| Unit tests | 31 | 2,910 / 594 |
| Common render code | 28 | 1,974 / 324 |
| All conflicts, including headers and engine files | 268 | |

Only 127 of the 268 files have real changes on both sides, 89 of them in the engine. In about 20 engine files both sides changed a lot. In most others one side has only a few lines of its own.

In most shared files the DX12 version is newer and larger. Vulkan is ahead in start-up, replay, window handling and exit. So the base is DX12's branch, and Vulkan's GPU part and those engine areas move onto it. Vulkan already has a clean boundary between collection and drawing (`level_backend.h`). DX12 doesn't use it yet.

## Phases

Times are working time for AI agents, including builds and reviews.

| Phase | Result | Parallel agents | Time | Game starts |
| --- | --- | --- | --- | --- |
| 1. Make the branches alike, take reference pictures | Smaller, safer merge | 5 | 3–5 h | 8 |
| 2. Merge and get it running | One build with three renderers | 5 | 3–6 h | 3 |
| 3. Check | Same pictures as before, playable build | 2 | 1–2 h | 13 |
| **Owner: playtest, then it becomes `main`** | | | | |

About 24 game starts, or 1.5 hours, in total.

### Tests

The owner asked on 1 January 2027 for the 20 % of tests that give 80 % of the information.

| Test | When | Starts |
| --- | --- | --- |
| Shooting by day and a night view, on R4, DX12 and Vulkan | Phase 1, today's builds | 6 |
| One view on DX12 and Vulkan, after all changes of phase 1 | End of phase 1 | 2 |
| Each renderer loads Cordon and exits cleanly | End of phase 2 | 3 |
| The same six pictures, with the debug checks on for DX12 and Vulkan | Phase 3 | 6 |
| DX12 HDR check | Phase 3 | 4 |
| Performance recording: standing still, then walking through the village | Phase 3 | 3 |

Each picture is compared with the same renderer's picture from before. A difference gets a second run before anyone looks for a bug. The unit tests run with every build and don't need the game.

Left out:

- scores against R4, and the lamp, evening and plain day views. So there is no new measured proof that the picture matches R4 at 1920x1080;
- a game run after each single change in phase 1. One run covers them all, and only a difference leads to more;
- scripted saving, options and resizing. The owner's playtest covers them;
- a recording of today's builds. If the combined build looks slow, the old builds are measured then.

### 1. Make the branches alike, take reference pictures

Both sides still build and can be tested separately, so a mistake is easy to find. The work happens on two working branches, `combine-dx12` and `combine-vulkan`, which start at today's `dx12-n7-interactive` and `vulkan-native`. Those two stay as they are. The merged code goes to the branch `combine`. The pictures use builds of today's branches and run while the code work goes on.

| Agent | Work | Check |
| --- | --- | --- |
| A | Vulkan: remove the old drawing route, about 7,600 lines | Build, unit tests |
| B | DX12: use the `level_backend.h` boundary, without changing behaviour | Collected scene data identical before and after, from the run at the end of the phase |
| C | Shared headers: one version on both branches, including fixes that only one side has | Build, unit tests |
| D | One version of the tools and unit tests | All unit tests on both branches |
| E | Launchers and the six reference pictures | Pictures complete and readable |

There is no separate comparison phase. Each agent decides about its own files and writes one line per file: which version won, or that it was combined by hand.

### 2. Merge and get it running

One real merge commit, so the history of both branches stays. Each agent owns a fixed list of files, and nobody edits a file of another agent. The list includes files that Git merges without a conflict although both sides changed them. Those are read by hand.

| Agent | Work | Difficulty |
| --- | --- | --- |
| A | Start-up: renderer choice, options, memory setup, running without a D3D11 device, exit | Hardest |
| B | One scene collection for both backends | Hardest |
| C | HUD and menu capture, switches, observers | Medium |
| D | Build files, GPU-side files and small engine files | Medium |
| E | Remaining tools and tests, documentation, code index | Simple |

Done when the build passes, all unit tests pass and each of the three renderers loads Cordon and exits cleanly.

### 3. Check

One agent runs the tests above, the other builds the playable package and updates the documentation. After the playtest the result becomes `main`, with both old branches kept as they are. They are the way back if something turns up later.

## Result

Checked on 1 January 2027 at 1920x1080 on Cordon, on the test PC (RTX 3090). The checked source is `20b2a3a9d`; the picture and HDR runs used `724e75481`, which differs in the program only by the camera fix below.

| Check | Result |
|---|---|
| Unit tests on the joined tree | 2,056 of 2,056 passed (at `88a1672d5`) |
| GitHub build of `20b2a3a9d` | passed |
| Pictures against the builds from before combining, and against R4 | No difference traced to combining. The build from before the merge (`e70b769d2`) differs no more from the combined one than two runs of the combined one differ from each other |
| DX12 HDR check | Every condition within one start passes. Byte equality between two starts fails, because characters stand differently in each run; accepted |
| DX12 debug layer, Vulkan validation | no errors or warnings |
| New game on DX12 and Vulkan | through the intro into the level, clean exit |
| Owner's playtest | DX12 for about 7 minutes from a new game, then Vulkan for about a minute from a save made on DX12, with the renderer picked in the options both times. No faults noticed, clean exits. R4 was only opened in the menu; its level was covered by the automatic starts |
| Speed recording | not done. The recording script turned the camera too far, and the tool that reads the trace failed. Both are fixed first, as part of the performance work |

Old R4 day pictures had a haze that new ones lack. The likely reason is that the replays now use fixed random seeds; no run of the old build was made to prove it.

Fixed on the way: background test windows no longer take the focus, and Vulkan no longer shifts its camera every frame when anti-aliasing is selected, because it has no anti-aliasing pass yet.

Found and left for later: the game exits at once when its folder path contains letters such as ż, ł or ą.

## First step after the playtest: faster small builds

Approved by the owner on 1 January 2027. Before the performance work starts, the project gets a separate Development build configuration for quick rebuilds while coding. It keeps the defines, runtime and `/O2` of Release, but links incrementally and without link-time optimisation, and it writes the build information header only when its content changes. Small Release rebuilds were reported at about 105 to 120 seconds, most of it linking; that is not measured under controlled conditions yet, so the work starts with a measurement (nothing changed, one file, a shared header, clean). Release stays the only configuration for speed numbers, comparison pictures and packages.

## Who does what

Staffing set by the owner on 1 January 2027: Claude and Codex workers 2:1, starting low and stepping up only after a failure. Changed by the owner later that day, during phase 2: only Claude workers from then on. Reviews of their code stay with Astra.

| Role | Model |
| --- | --- |
| Coordinator for the five tasks of phase 1, doesn't write code | GPT-6.3 Astra high |
| Coordinator from then on, doesn't write code (owner, 1 January 2027) | Tech Lead, Claude Opus 5.6 |
| Workers, two of three tasks | Claude Sonnet 5.6 low |
| Workers, one of three tasks | GPT-6.2 Sol low |
| Reviews of code written by Claude | GPT-6.3 Astra |
| Reviews of code written by Codex | Claude Opus 5.6 |
| Decisions, reports to the owner | Tech Lead, Claude Opus 5.6 |

Steps after a failure, counted per task:

| | Claude | Codex |
| --- | --- | --- |
| Start | Sonnet 5.6 low | GPT-6.2 Sol low |
| Start of the two hardest tasks | Sonnet 5.6 high | |
| After the 1st failure | Sonnet 5.6 high | GPT-6.2 Sol high |
| After the 2nd failure | Opus 5.6 medium | GPT-6.3 Astra medium |
| After the 3rd failure | Stop, the Tech Lead decides | Stop, the Tech Lead decides |

The two hardest tasks are the start-up merge and the one scene collection. They go straight to Opus 5.6 medium if the first try fails.

A failure means the task's own check doesn't pass or the review finds that the task isn't solved. A busy test lock, a usage limit or small review remarks don't count.

The 12 worker tasks split into 8 for Claude and 4 for Codex. Codex gets the reference pictures and the DX12 boundary (phase 1), the HUD and menu merge (phase 2) and the test runs (phase 3). Until the reset in the night to 2 January, Claude may be used down to 5 % left of the week (owner, 1 January 2027). If it gets there, Codex takes over waiting tasks. After the reset the normal pause at 80 % applies again.

Each finished task is reviewed straight away by the other model family, so mistakes show up early (owner, 1 January 2027). The reviewer starts fresh, without the coordinator's opinion. The start-up and the scene collection get the closest look. Five agents is the useful limit: more would share files, and builds and game runs on one PC already have to queue.

## Estimate

**About 7 to 13 hours from start to a playable build.** The merge itself takes most of it, not the tests.

What it's based on: the sorted conflict list above, and December's work. Bringing DX12's scene collection into Vulkan took about 23 hours then, as new code and with far more testing. Merging current OGSR into all branches took about one hour. A Cordon start takes 3 to 4 minutes.

The start-up merge is the least certain part, because both branches changed the same places in different ways. If it fails twice, add several hours.

## Risks

| Risk | Answer |
| --- | --- |
| Git merges a file silently and wrongly | The file lists include files changed on both sides. They are read by hand |
| A bug could come from either branch or from the merge | Phase 1 makes the branches alike while they can still be tested separately |
| R4 changes by accident | R4 is compared in phase 3 like the other two |
| The merge takes much longer than planned | `main` and both branches stay untouched until the playtest. Work can stop at any phase |

## After combining

Performance work follows the [performance plan](https://github.com/Murzinio/OGSR-R5/blob/a3745afcca914064afa3a0dd939c37e4f0853518/docs/R5_PERFORMANCE_PLAN.md), now for both renderers at once. The recording from phase 3 is its first data, not a replacement for its full measurement. Its time gets estimated after that recording. The open Vulkan N8 checks, including the second test camera, are then done on the combined code.
