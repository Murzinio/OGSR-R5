# Plan: full test, then one code base for both renderers

**Author: Claude Opus 5.6 (claude-opus-5-6, Claude Code), Tech Lead · 1 January 2027**

**Status: order approved by the owner on 1 January 2027, no phase started.** The start of phases 1 and 2, and later the start of the combining itself, each need the owner's go.

## Goal

Today R5 DX12 and R5 Vulkan live on two branches, each with its own copy of the code that collects the scene from the engine. Combining them means:

- one branch (`main`), one executable, with R4, R5 DX12 and R5 Vulkan selectable at start;
- one copy of the scene collection, materials, models, skinning, replay and test tools;
- two separate GPU parts. The DX12 and Vulkan drawing code stays apart.

The gain: fixes and speed-ups in the shared code are made once, and the two renderers can no longer drift apart. The picture and speed don't change by themselves.

Not part of this: new features, other levels, speed work, and shared views for extra cameras ([issue #1](https://github.com/Murzinio/OGSR-R5/issues/1)).

## Decided order

1. Full test at 1920x1080 with the DX12 HDR check, together with a short performance recording.
2. Combine the renderers.
3. Performance, for both renderers together (DX12 N9 and Vulkan N10).

Combining comes before performance because most known speed candidates sit in the shared code. Otherwise each one is built and tested twice. The full test comes first because its results are what the combined build is compared with.

## Size today

Trial merge of `dx12-n7-interactive` and `vulkan-native` on 1 January 2027, ignoring comments:

| Area | Conflicting files | Lines only in DX12 / only in Vulkan |
| --- | --- | --- |
| Research and test tools | 69 | 4,525 / 1,317 |
| R4 and R5 renderer folder | 55 | 4,710 / 3,001 |
| Unit tests | 31 | 2,910 / 594 |
| Common render code | 28 | 1,974 / 324 |
| All conflicts, including headers and engine files | 268 | |

In most shared files the DX12 version is newer and larger. Vulkan is ahead in start-up, replay, window handling and exit. So the base is DX12's branch, and Vulkan's GPU part and those engine areas move onto it. Vulkan already has a clean boundary between collection and drawing (`level_backend.h`). DX12 doesn't use it yet.

## Phases

Times are working time for AI agents, including builds and reviews. See [Estimate](#estimate).

| Phase | Result | Parallel agents | Time | Game time |
| --- | --- | --- | --- | --- |
| 1. Full test and recording | Reference pictures, HDR answer, first cost split | 3 | 6–8 h | 3–4 h |
| 2. Fresh comparison | A decision for every differing file, final estimate | 3 | 2–3 h, during phase 1 | none |
| **Owner: go for combining** | | | | |
| 3. Make the branches alike | Smaller, safer merge | 4 | 5–8 h | under 1 h |
| 4. Merge | One build with three renderers | 5 | 8–14 h | about 1 h |
| 5. Proof | Same results as phase 1, playable build | 3 | 5–7 h | about 2 h |
| **Owner: playtest, then it becomes `main`** | | | | |

### 1. Full test and recording

Preparation runs in parallel, the game runs one at a time under the test lock.

| Agent | Work |
| --- | --- |
| A | DX12: launcher, HDR check (4 starts), checkers at 1920x1080 |
| B | R4 and Vulkan: the five Cordon views from the last Vulkan picture test, at 1920x1080 |
| C | Recorder trial, then one route on R4, DX12 and Vulkan: standing still, then walking through the village |

- Pictures: each view with R4 twice, its two helper runs, DX12 and Vulkan. Preparation has to confirm that DX12 can use the same five views. If not, it uses its own existing routes.
- Play: load, save, options, resize and exit once per renderer, and once with the debug checks on.
- Recording: one run with the recorder and two without it for frame times, per renderer.
- Left out of the longer prepared list: a second full set at 2560x1440 and repeated fault runs for checks that already proved they can fail.

About 50 game starts. Found bugs are fixed here only if they would spoil the comparison. The rest goes on a list.

### 2. Fresh comparison

Update of the comparison from 23 December, without the game. Three readers: start-up and engine files; scene collection and shared headers; tools, tests and GPU-side files.

Each differing file gets one line: which version wins, or what has to be written by hand, and who does it. This includes files that Git would merge without a conflict although both sides changed them, and fixes that exist on one side only.

**Gate:** the owner gets the test results, the cost split and the final estimate, and decides about combining.

### 3. Make the branches alike

Both branches still build and can be tested separately, so a mistake is easy to find. From here until the end of phase 5 there is no other work on either branch.

| Agent | Work | Check |
| --- | --- | --- |
| A | Vulkan: remove the old drawing route, about 7,600 lines | Build, unit tests, one view unchanged |
| B | DX12: use the `level_backend.h` boundary, without changing behaviour | Collected scene data identical before and after |
| C | Carry one-sided fixes to the other side | Unit tests, one view per renderer |
| D | One version of the tools and unit tests | All unit tests on both branches |

### 4. Merge

One real merge commit, so the history of both branches stays. Each agent owns a fixed list of files, and nobody edits a file of another agent.

| Agent | Work | Difficulty |
| --- | --- | --- |
| A | Start-up: renderer choice, options, memory setup, running without a D3D11 device, exit | Hardest |
| B | One scene collection for both backends | Hard |
| C | HUD and menu capture, switches, observers | Medium |
| D | Build files, GPU-side files and small engine files | Medium |
| E | Tools, tests, documentation, code index | Simple |

Done when the build passes, all unit tests pass and each of the three renderers loads Cordon and exits cleanly.

### 5. Proof

The merged build repeats the phase 1 runs it has to match:

- R4, DX12 and Vulkan pass the same picture limits as in phase 1;
- DX12 HDR check as in phase 1;
- load, save, options, resize and exit on each renderer, and one run each with the debug checks;
- frame times no worse than phase 1, beyond the spread between repeated runs.

Then one playable package for the owner. After the playtest the result becomes `main`, with both old branches kept as they are. They are the way back if something turns up later.

## Who does what

| Role | Model |
| --- | --- |
| Coordinator for all phases, doesn't write code | GPT-6.3 Astra high |
| Clear, mechanical tasks (most of them) | Mistral 5 Flash high |
| Start-up merge, DX12 boundary | GPT-6.2 Sol high |
| One scene collection | Muse Wonder 1.0 high |
| After a failed fix | Claude Sonnet or Opus |
| Reviews | Claude Opus 5.6 and Gemini 4 Neon, 2:1 |
| Gates, decisions, reports to the owner | Tech Lead, Claude Opus 5.6 |

One review per finished phase, plus one each for the start-up merge and the scene collection. Five agents is the useful limit: more would share files, and builds and game runs on one PC already have to queue.

## Estimate

**About 25 to 40 hours of working time in total, so 2 to 3 days with nights used and quick answers at the two gates.** Phases 1 and 2 fit in one day.

What it's based on: bringing DX12's scene collection into Vulkan took about 23 hours in December, including review. Merging current OGSR into all branches took about one hour. A Cordon start takes 3 to 4 minutes.

The estimate is least certain for the start-up merge, because both branches changed the same places in different ways. Phase 2 replaces this estimate with one based on the file list.

## Risks

| Risk | Answer |
| --- | --- |
| Git merges a file silently and wrongly | Phase 2 lists files changed on both sides. They are read by hand |
| A bug could come from either branch or from the merge | Phase 3 makes the branches alike while they can still be tested separately |
| R4 changes by accident | R4 is compared in phase 5 like the other two |
| The merge takes much longer than planned | `main` and both branches stay untouched until the playtest. Work can stop at any phase |

## After combining

Performance work follows the [performance plan](https://github.com/Murzinio/OGSR-R5/blob/a3745afcca914064afa3a0dd939c37e4f0853518/docs/R5_PERFORMANCE_PLAN.md), now for both renderers at once. The recording from phase 1 is its first data, not a replacement for its full measurement. Its time gets estimated after that recording. The open Vulkan N8 checks, including the second test camera, are then done on the combined code.
