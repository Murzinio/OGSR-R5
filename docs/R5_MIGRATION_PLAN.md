# R5 migration plan: a clean OGSR fork for the renderers

**Author: Claude Opus 5.6 (claude-opus-5-6, Claude Code), Tech Lead · 23 December 2026, last updated 31 December 2026**

Progress table and the step 3-5 state updated by Mistral 5 Flash (mistral-5-0-flash), 31 December 2026. AI-Model: mistral-5-0-flash

Rows 2, 6b and 6c, the status text and the decisions table updated by mistral-5-0-flash, 31 December 2026, recording the approved step 6 decisions. AI-Model: mistral-5-0-flash

Author — GPT-6.2 Sol (Codex) · AI-Model: gpt-6.2-sol · Branch publication refresh. Step 6 coordination recorded by GPT-6.3 Astra (Codex) from Tech Lead decisions.

**Closed on 1 January 2027.** Every step is done. Both renderers live here on original OGSR `49d57a775`, and the owner played both and found that they match the old repository. The builds the owner played are published as [R5 DX12](https://github.com/Murzinio/OGSR-R5/releases/tag/r5-dx12-20261231) and [R5 Vulkan](https://github.com/Murzinio/OGSR-R5/releases/tag/r5-vulkan-20261231). This page is now a record. Current plans are in the [roadmap](https://github.com/Murzinio/OGSR-R5/blob/main/docs/ROADMAP.md). Closing text by Claude Opus 5.6 (claude-opus-5-6, Claude Code).

## Goal

One repository, forked from the original [OGSR Engine](https://github.com/OGSR/OGSR-Engine), containing only:

- R5 DX12 and R5 Vulkan, with R4 kept as the default renderer and the reference;
- the engine changes, autotests, CI and documentation they need;
- the full commit history, with unchanged commit IDs.

PiP scopes, body cam and weapon motion effects, DLSS-G and scope content stay in the current repository.

## Names

| Name | Meaning |
|---|---|
| **R5** | The whole project: both backends and the shared code |
| **R5 DX12** | The Direct3D 12 backend. Documents before this plan often call it just "R5" |
| **R5 Vulkan** | The Vulkan backend |

Use these in new documents, thread titles and releases. Do not rewrite historical documents. Do not rename `-r5` flags, `r5_*` files or branches before step 7, because that would add churn to work in progress.

## When

**The owner approves the start (28 December 2026).** Meeting the two conditions below does not start the migration by itself.

Ask for that approval when **both** are true:

1. R5 DX12 has closed N8, including the owner's playtest, the independent review and a pass of the final build on vanilla OGSR for everything N8 claims that vanilla OGSR contains.
2. R5 Vulkan has closed N7, including V6 on vanilla OGSR.

If one track finishes first, it does not start its next phase (DX12 N9, Vulkan N8) in the current repository. It can work on the [preparation](#preparation-allowed-now) instead.

### State on 31 December 2026

| Condition | State |
|---|---|
| R5 DX12 N8 | Closed on 30 December (36 of 36 criteria) and published as [n8-vanilla-20261230](https://github.com/MaartenVaanThomm/OGSR-Engine-Dlssg-Pip-scopes/releases/tag/n8-vanilla-20261230) |
| R5 Vulkan N7 | Closed on 31 December (32 of 36 criteria) after a quick owner playtest, and published as [vulkan-n7-vanilla-20261231](https://github.com/MaartenVaanThomm/OGSR-Engine-Dlssg-Pip-scopes/releases/tag/vulkan-n7-vanilla-20261231). Result branch `vulkan-n7-v6-c3`, `dab916d06` |
| Owner's approval to start | Given on 31 December |
| Before step 3 | Rehearsed on the closed branches; step 3 is pushed (see [Progress](#progress)) |

**The two branches have drifted further apart since 23 December**, mostly because both finished a phase: 235 merge conflicts instead of 96, and 44 of 84 shared `level_*` headers now differ ([numbers](#watch-item-renderer-drift)). The migration handles each renderer alone, so it is not affected. Combining them is now [separate work after the migration](#after-the-migration). It is larger than the five or six batches estimated on 23 December and needs a new audit and estimate before it starts.

### Progress

| Step | State |
|---|---|
| 1. Freeze | Tags `r5-dx12-n8-freeze-20261231` (`8dcacd865`) and `r5-vulkan-n7-freeze-20261231` (`0d2cff9f8`) pushed. Bundle of all refs restored and verified in cold storage (same refs, connectivity clean, both tags checked out without differences, SHA-256 beside the bundle); uncommitted work of all worktrees saved beside it. The evidence archive copy to cold storage finished on 1 January 2027. Every folder with files of its own was copied and verified. Four on the list had none: three were empty and one only links into the archive |
| 2. Create the repository | Done. [https://github.com/Murzinio/OGSR-R5](https://github.com/Murzinio/OGSR-R5). Issues on, Actions on — enabled 31 December 2026; documentation-only pushes skip the engine build (CI commits `1588944a3` on `dx12-n7-interactive`, `5267bbbc1` on `vulkan-native`) |
| 3. Remove the unrelated features | Done and pushed: `r5-strip` `0cdcf05db`, `vulkan-native` `569bde42c`, `dx12-n7-interactive` `ab56bf99b` (pushed by commit ID, verified by ls-remote). Known limit on both: OGSR's own 3D scopes have no native colour drawing |
| 4. Re-test each renderer | Dropped as a separate step by the owner. A short check per renderer replaces it after step 3 and after the OGSR update: build, CPU tests, one Cordon run against R4, reload, Options, clean exit. The replay routes and HDR preparation are kept for after the migration; new references at 1920x1080 and the DX12 HDR check move to the first full test after the migration |
| 5. Update to current OGSR | Done and pushed by the Tech Lead on 31 December. Pins: `r5-strip` `20724de0f`, `dx12-n7-interactive` `a91eec107`, `vulkan-native` `eafde91ab`, all on OGSR `49d57a775` (remote tips verified by ls-remote). Builds and CPU suites pass (6/6 common, 1279/1279 DX12, 1519/1519 Vulkan); the short Cordon check passed per renderer (matched view and R4 runs, one reload and one Options change, clean exit). The three review findings — LOD join on both branches, Vulkan shadow bounds, Vulkan UI alpha — are corrected. Limitations: mean frame difference to R4 0.025-0.05 of 255, no claim of identical output; native 3DSS colour not drawn on either renderer |
| 6b. Document the code | Done. Engine, tests and tools on both branches, `33a51cd47` (DX12) and `66a2d7097` (Vulkan). One Claude Opus 5.6 review, all 55 findings corrected. A comparison without comments found no code changes, and both builds are green |
| 6c. Clean up the existing documentation | Done. The common pages, the code index and the credits are on `main` (`2db64b41b`). Replaced pages were removed from the branches and stay readable at the freeze tags |
| 7. Move the project setup | Done. CI, the [progress page](https://murzinio.github.io/OGSR-R5/), issues #1 and #2, README and agent files. Not moved: the Google Drive uploader, which needs its secrets set up again |
| 8. Close the old location | Done. The old renderer branches and progress pages say that the work moved here. Nothing was deleted. Pull request #17 in the old repository is still open on purpose: closing it deletes its Google Drive folder with the old preview kits, so the owner decides |

## Starting point

Measured on 23 December 2026 with trial merges that changed no branch. Repeat them on the accepted revisions.

| Fact | Value |
|---|---|
| OGSR revision the current fork is based on | `034e05a791f6c3d19debe24b40ac141eb9e6b609` |
| Fork revision both renderer branches grew from | `d023920dfb2d46fdd849715adb1f136cb0996006` |
| Fork commits between those two | 82, touching 186 files |
| Renderer commits after `d023920df` | 974 on `dx12-n7-interactive`, 561 on `vulkan-native` (some shared) |
| Files changed by both the fork and the renderer | 34 for DX12, 26 for Vulkan |
| Conflicts when undoing the fork's changes | 18 for DX12, 17 for Vulkan |
| Conflicts when merging the two renderers | 96 |
| OGSR `main` ahead of `034e05a` | 51 commits; at least 43 of its changed files are also changed by DX12 (GitHub's list stops at 300 files) |

Step 5 has since merged OGSR `49d57a775` onto both renderer branches; the table above remains the record of the pre-migration state.

## Why the history is not rewritten

Replaying the renderer commits onto original OGSR would change every commit ID. The DX12 documents alone cite about 500 of them as evidence. Many old versions would also stop building, because they were written against the fork's code.

So the branches move unchanged and the unrelated features are removed in new commits. The code ends up clean. The log still shows the earlier PiP and body cam commits with their original authors.

## What stays and what goes

First pass, to be completed file by file in the preparation step.

| Item | Decision | Note |
|---|---|---|
| `ImmersionReplay.*`, `immersion_replay_script.h`, `immersion_sim_clock.h`, related tests and `tools/immersion_test` runners | Keep | The renderer autotests and many engine files depend on replay and its fixed clock. Rename later if wanted |
| `tests/` framework (`main.cpp`, `mini_test.h`, `run_tests.cmd`, `test_env.h`) | Keep | |
| Renderer code, `tools/renderer_research`, `tools/vulkan_research`, renderer documents | Keep | |
| `ImmersionMotion.*` and its hooks in weapon, HUD and actor code | Remove | Replay refers to it, so separate the two first |
| PiP: second scope render, eyecup, `pip_*` shaders, `pip_scopes.ltx`, `s3dss.script`, scope optimizations | Remove | Replaced in tests by the [second camera](#second-camera) |
| `pip_bench.*` | Remove or reduce | Replay, `r2_R_calculate.cpp` and level loading refer to it. Check what the renderer tests use |
| `pip_dlssg_math.h` | Split | Shared code uses it. Keep only the helpers the renderers need |
| DLSS-G bridge (`dx11_dlssg_bridge.*`, `dlssg_ngx_wrapper.*`) | Remove | Skipped when R5 is active |
| 3DSS shaders that already exist in OGSR | Restore OGSR's version | |
| Scope, SWR and GA documents, tools and profiling reports | Remove | They stay in the current repository |

Step 3 executed this list; the pushed pins are the record. Follow-ups named at the push: rename the old helper names (`pip_dlssg_math.h`, `level_pip_wind.h`, `level_pip_cutout.h`) and work through the reviewers' non-blocking lists in the step 3 record.

## Second camera

**Decided by the owner on 23 December 2026.** Both renderers support a second view with its own culling, targets and history, and PiP is what exercises it today. The new repository gets a small test-only second camera instead. Real scope tests stay in the PiP repository.

- It must be able to prove separate visibility, history and exposure, and that switching it off removes its work.
- Reword Vulkan's N8 criteria from PiP to the second camera before Vulkan N8 starts.
- DX12's accepted N8 scope results stay valid as a record of the old repository.

The design is approved by the Tech Lead. Implementation is deferred, stays on separate refs, and is not part of the migration pins; it goes per renderer after its scope removal has passed.

## Steps

### Preparation (allowed now)

None of this needs the game lock or touches active checkouts. Use a separate clone on D:.

1. Complete the keep/remove list for all 186 fork files.
2. Rehearse step 3 on both branches and record the real conflicts and compile errors.
3. List which autotests and evidence need PiP or OGSR + GA.
4. Done: the PiP repository receives renderer updates as [pull requests](#updates-to-the-pip-repository).

**Finished DX12 work that is not in the final N8 build (list for later, not part of the move).** Branch `n8-ga-track` (`2b563dc19`, local record, not published), made for Gunslinger (GA) content: left-hand HUD attachments and the detector screen (`d8b23a748`), scripted HUD overrides and skinned consumables (`a8e3cc476`), R4 packing for malformed GA skin normals (`08c230b4c`), launcher UV words (`5e316bc83`), the source-colour blend for one artefact (`2b563dc19`), the animated detector numbers (part of `b40ec29d3`), and uncommitted bullet tracers in the scope image (not validated). The branch, bundle and patch are local records, not published.

### 1. Freeze

- Commit all accepted work, then tag both branches in the current repository.
- Create a Git bundle of all branches and tags on V: and prove it restores into an empty folder.
- Each lead lists where the evidence for every accepted phase is, and copies evidence held only on active storage to the cold archive. The initial inventory did not find an archive copy for Vulkan N0-N2 or DX12 N0-N6 (local archive inventory, not published).
- Record tags, commit IDs, executable hashes and evidence locations in this file.

State: tags pushed, bundle restored and verified, uncommitted work saved, evidence inventory done and corrected. The cold archive copy to cold storage runs detached and the step closes when it reports all done with no failures. Five old N7 preview tags were refused by GitHub's email privacy check and stay in the old repository on purpose; their commits are in the DX12 history.

### 2. Create the repository

- The owner's archived fork `Murzinio/OGSR-Engine-Dlssg-Pip-scopes` was deleted on 23 December 2026. All four of its branches are contained in `origin`. GitHub users report a limit of one fork per account in a fork network, so it could have blocked the new one.
- Fork `OGSR/OGSR-Engine` as `OGSR-R5`.
- Push both renderer branches and their tags unchanged.
- **Set the default repository for `gh` in every checkout.** In a fork, pull requests target the parent by default, so an agent could open one on the original OGSR by mistake.
- Enable issues and Actions, which GitHub turns off in forks. The initial CI hold lasted until the step 3 builds were ready (superseded: GitHub Actions is now fully on for both renderer branches).
- A fork of a public repository is public from the start. Rehearse locally, not there.

State: done — [https://github.com/Murzinio/OGSR-R5](https://github.com/Murzinio/OGSR-R5), both branches pushed unchanged at creation. Issues and Actions are enabled. See progress row 2.

### 3. Remove the unrelated features once

- Create `r5-strip` from `d023920df`. Restore OGSR's files from `034e05a` and keep the exceptions above. Use small commits per feature.
- Build it and run the CPU tests and an R4 smoke run.
- Merge `r5-strip` into both renderer branches. Fix the conflicts and the renderer code that still calls removed functions.

**Result of the DX12 rehearsal, 30 December 2026** (Release build and 1,307 CPU tests passed, no game run; report local rehearsal report, not published):

- Before restoring OGSR's files on `r5-strip`, make the replay tool independent of the scope and frame generation code. Keep the helpers it shares with them: screenshot, exposure, frustum and token helpers, back-buffer guards and replay timing.
- Expect about 16 merge conflicts for DX12, and changes in about ten files outside the 186-file list, five of them test routes.
- The old timing reader needs the output of the removed bench. Replace it before measuring routes.
- The rehearsal didn't build `r5-strip` on its own. That still has to be proven in the real step.
- The Vulkan rehearsal follows after N7 closes.

Working from the common starting point means the removal is written once and Git applies most of it to both branches.

**Result, 31 December 2026 — done and pushed.** Pushed pins, verified by ls-remote before step 5 started: `r5-strip` `0cdcf05db`, `vulkan-native` `569bde42c`, `dx12-n7-interactive` `ab56bf99b`. All three `Game` trees equal original OGSR `034e05a`. CPU suites pass on all three (6/6 on the strip; 1279/1279 DX12 including two software WARP cases run through the queued mutex; 1516/1516 Vulkan). Four clean Cordon exits with no game focus; DX12 frames byte-identical to the `8dcacd865` freeze control, Vulkan frames to the pre-removal control. Reviews: Gemini Neon found no vanilla blocker; Claude Opus 5.6 cleared the common strip and Vulkan and blocked the earlier DX12 pin on dormant optics, which were removed before the push (the final pack changed only the reticle shaders, WARP-verified 248 entries with zero differences). **Known limit on both renderers: OGSR's own 3D scopes have no native colour drawing**; R4 stock assets remain. The scope proof with a private GA copy on Cordon is deferred (owner's rule: GA for scope tests, no GA run during the migration), and camera work stays separate.

### 4. Re-test each renderer

**Dropped as a separate step by the owner on 31 December 2026.** The frozen versions passed the full tests, so the migration carries no full test round. Instead:

- After step 3 and after the OGSR update (step 5), each renderer gets a **short check**: build, CPU tests, one Cordon run against R4, reload, Options and clean exit — about ten game starts in total. The short-check record defines the exact legs: matched R4/native replay pairs, plus one lifecycle leg per renderer with one reload and one Options change through the real apply path.
- The replay routes and the HDR tool preparation are **kept for after the migration**.
- New references at 1920x1080 and the DX12 HDR check move to the **first full test after the migration** (see [Test resolution](#test-resolution)).
- Game runs stay queued through the shared mutex, Cordon only, `-bg_window`, game-only `RTSSHooksCompatibility=0`, respecting busy and Manual reservations.

The original step text, kept for the record: full CPU tests, replay routes with existing thresholds, planted-fault controls, debug or validation layers, reload, resize and exit against R4 from the same build on vanilla OGSR, plus the replay-clock fix note and the two carried-over DX12 checks (HDR readiness in the native-only mode; the debug-layer start with `RTSSHooksCompatibility=0` had 0 errors, 0 warnings and 0 live objects on 30 December).

### 5. Update to current OGSR

A separate change after the removal, so a regression can be traced to either the removal or the update. Resolve the update once on `r5-strip`, then merge it into both renderer branches. Repeat the short check.

**State, 31 December 2026 — done and pushed by the Tech Lead.** Both renderers are on current OGSR `49d57a775`. Pushed pins: `r5-strip` `20724de0f`, `dx12-n7-interactive` `a91eec107`, `vulkan-native` `eafde91ab` (republished with two commits' author addresses corrected to noreply; trees identical, remote tips verified by ls-remote). The update resolved once on the common strip: OGSR `49d57a775` merged at `5b346f268`, then the three general fixes `cef4aebd5` (physics sleep flag), `13edbc3a0` (start without a registered mouse) and `20724de0f` (patrol path callback, cherry-picked from `ea1cb18c2` with original credits preserved and a noreply committer). The common tip merged into both renderer branches: DX12 merge `cf41b1a5e` (parents `ab56bf99b` + `20724de0f`), Vulkan merge `620fa2af8` (parents `569bde42c` + `20724de0f`). Both `Game` trees equal `49d57a775`. Checked before the push: builds exit 0 on both branches; CPU suites 6/6 on the common strip, 1279/1279 on DX12 and 1519/1519 on Vulkan; the short Cordon check passed per renderer — matched native and R4 runs with strict timing, one reload and one Options change through the real apply path, clean exit, save hash unchanged. An independent Neon review of the earlier pins found three blockers — the missing LOD join before the native LOD list read on both branches, the Vulkan local shadow bounds, and the missing UI alpha multiply on Vulkan — all corrected before the push. **Limitations:** the frame comparison against R4 shows a mean difference of 0.025-0.05 of 255 with small remaining pixel differences; no identical output or complete parity is claimed. Known limit on both renderers: OGSR's own 3D scopes have no native colour drawing. Deferred parity as agreed: 3D UI tiles, bend map and WIND_BY_HEIGHT, LOD facet_basis + clipping, Vulkan menu FPS lock and volumetric cones, native 3DSS colour. The differences pages for both branches are updated in the same series.

### 6b. Document the code

**Decided by the owner on 29 December 2026.** **Confirmed as part of the migration on 31 December 2026.** Runs after step 5, on both renderer branches, and finishes before performance work starts.

**The renderers are still separate then, so:**

- Shared files that are identical on both branches are documented once, and the same text goes into both.
- For shared files that differ, one worker does both versions together. The same function gets the same description, and a real difference is named.
- This also produces the list of shared files whose meaning differs, which the later combination needs.

**Who:** a GPT-6.3 Astra coordinator with Muse workers. Start with Muse Spark 1.3 Medium, and use High for the hardest files (frame order, GPU memory lifetime, scene collection). The owner allowed Muse Wonder for difficult tasks on 31 December. Check Muse's remaining usage before the start.

**What:** all code we added or changed for R5 DX12, R5 Vulkan and the shared part. Original OGSR code stays as it is.

- Every class, struct and function gets a short description: what it does and, where it matters, who owns the data, which thread calls it, what has to happen first and what a failure does. One line is enough for simple ones. Overloads and trivial accessors can share one.
- Lines that aren't obvious get a comment that says why: formulas, fixed numbers, barriers, ordering, and intended differences from R4 with the R4 source named.
- No comments that only repeat the code.
- Notes about phases, batches and workers ("N7 M4, Worker L") are replaced by what the code does. Author credits move to a contributors page and are not lost.
- One short, current architecture page per renderer, as the approved documentation layout already plans.

**How:**

1. Astra writes a one-page comment style with examples and tries it on three files of different kinds. The Tech Lead reviews them before the rest starts.
2. Work goes by module, one worker per file. The worker reads the callers and the R4 counterpart first.
3. Only comments change. A script compares every file with comments removed before and after; any difference fails.
4. Shader source inside C++ strings needs care: a comment there changes the text that shader hashes and the prebuilt shader table can depend on. Put comments above the string unless it is shown that the hash ignores them.
5. Astra checks a fresh random sample of every module against the code and sends the module back if a description is materially wrong. In the first pass of the code index, 29 of 35 sampled automatic descriptions were wrong, so this check is required.
6. A script lists classes and functions without a description. It has to report none, apart from a named list of exceptions, and runs in CI afterwards.
7. At the end: build, CPU tests and one smoke run per renderer.

Splitting very large files such as `r5_native_live.h` (about 11,000 lines) is separate work with its own tests and is not part of this step.

State: the Tech Lead approved COMMENT-STYLE.md and the fail-closed check-comments.py. The five engine batches are published at DX12 `744033b953fa9f7814867f3503378d6342826d47` and Vulkan `a7d19c6ea3d3755630640a9de61cbc7b7cfc0ec8`. Tests and tools comment batches are completed locally on both step5 branches. One requested Opus review of the integrated comments was completed and all findings were corrected locally on both branches. Some files were held from the batches. Keep original bylines in the contributor record. Final publication and the credits page on main remain pending; no signoff is claimed. Comments still leave directives, literals and shader bytes intact.

### 6c. Clean up the existing documentation

**Part of the migration.** The owner approved the layout on 29 December 2026: the internal layout proposal and its index, rules and code-map drafts.

- One current page per topic on `main`, for both renderers: architecture, build, test, tools, rules, roadmap, evidence. One design page per renderer.
- An agent reads only the start page, the rules and the one page it needs. The proposal sets the size limit.
- Tool instructions stay beside their tool.
- Of 474 different documents, 135 stay, 91 are merged into the current pages, 191 are kept only at the archive tags and 56 stay in the PiP repository. One is undecided. These are the numbers of 30 December; refresh them after the freeze.
- Before a page is removed, check that its original can be opened at a frozen tag. Limits, failed tests and author credits are never dropped in a merge.
- Refresh the Vulkan drafts first, because they were written before N7 closed.
- At the end: every link and cited commit resolves, and no private path or name is left on a public page.

**State, 31 December 2026 — underway, recording the approved step 6 decisions.** The removal list was refreshed against the two freeze tags and the published tips, and these refreshed counts supersede the 30 December numbers above: the Tech Lead approved **114 ARCHIVE and 42 MERGE** and accepted the proposed Markdown leans with overrides — `N7_CLOSED`, `N7_V6_LIMITS` and `N7_V6_OMISSIONS` fold into `docs/vulkan/N7.md`, `N8_M4` folds into `docs/dx12/N8.md`, then archive; both NATIVE_PROGRESS pages archive after the four open Vulkan N8 checks are copied verbatim to ROADMAP; `0009-sun-dispatch` is checked against live code before merge or archive; notes for live tools are kept. Replacements are written and verified first; every MERGE limit, failure, evidence link and credit is carried to its target; unique archive limits and failures are preserved too; **no deletions until checked**. Legacy references in engine, tools and tests are updated to a live page or freeze link before removal (lead counted 30 DX12, 52 Vulkan). Of the 346 non-Markdown data files, what current tools, tests or pages read or cite is retained and the rest archives at tags. The inventory pins [R (726b7ab44cf3)](https://github.com/MaartenVaanThomm/OGSR-Engine-Dlssg-Pip-scopes/commit/726b7ab44cf3935a57e8d542457f5f87c5017440), [S (17402f79ed81)](https://github.com/MaartenVaanThomm/OGSR-Engine-Dlssg-Pip-scopes/commit/17402f79ed812a2a4ccc673a289182322a1960d5), [P (85a4ca79a8e2)](https://github.com/MaartenVaanThomm/OGSR-Engine-Dlssg-Pip-scopes/commit/85a4ca79a8e2c696d5fa887fe46c19d787af0722) are public historical commits in the old repository. The six n8-ga-track pins and Vulkan cycle 2 pin `42ea14b84` carry the label "local record, not published". Keep those references as text and retain the original evidence without imports or redirect stubs. `EVIDENCE.md` explains the freeze tag + path verification and the archival procedure once. main-docs work bases on origin/main `81de1561a2ec5637af4ebcc6d99289dce6dd8ea0`; the new docs/dashboard, workflows, `.github/README` and all other step 7 work stay with the lead, and ROADMAP links the dashboard without repeating numbers. One fresh Opus review of all 6c follows when ready, checking every link and the preservation of limits, failures and credits. No push or removal is part of this offline preparation. Keep one short handoff per branch. Retire the old docs/renderer dashboard.py, dashboard.html, dashboard_view.html and progress.py and their obsolete tests only after reader checks. The new dashboard, workflows and .github/README stay with the Tech Lead. After any authorized removal, run both CPU suites and search for dead readers, including build inputs. Main-docs replacements and guide links were checked against `18b61127c5ae85ea6b1613361ed32fda45c590c1`. Publication and independent 6c review remain pending.

### 7. Move the project setup

The two renderers stay on their own branches and have separate builds until they are combined. `main` holds the cleaned OGSR code with R4, the project pages and links to both branches.

- One dashboard for both renderers, without the closed research views. The current public pages stay as the record.
- CI, release packaging and the Drive uploader with its secrets.
- Open R5 issues (#18, and the R5 parts of #12), recreated with links to the originals.
- `README`, `CLAUDE.md`, `AGENTS.md` and a short architecture page that uses the new names.
- Links that point to `main` or to moved files. Links to a commit in the current repository keep working.
- T3 project, agent memories, worktrees and test installs.
- Old releases stay where they are, with a link from the new `README`.

### 8. Close the old location

- Mark the renderer branches in the current repository as moved. Do not delete them.
- Close pull request #17 once its replacement download exists.

## After the migration

**Decided by the owner on 31 December 2026:** the renderers are not combined during the migration. Step 6 keeps its number, because other documents refer to it, but it is separate work that starts after step 8. Documentation (6b and 6c) stays in the migration.

**Order recommended by the Tech Lead, not decided yet:** combine first, then performance work. Shared repairs are then written and tested once instead of twice.

### 6. Combine the renderers

- Remove Vulkan's old collection route first.
- Merge both into one `main` with R4, R5 DX12 and R5 Vulkan selectable at startup.
- Use one copy of the shared scene collection, behind the small backend interface that Vulkan V3 introduces.
- Prove that each renderer still matches its result from step 5.
- Until then, a fix to shared code goes into both branches, with its comments, and the drift numbers are checked at every phase close.
- **Before starting:** repeat the drift audit on the closed N7 and N8 revisions and estimate the step again.

This is the largest piece of work here. It gets its own batch plan and needs the owner's separate approval.

## Risks

| Risk | Handling |
|---|---|
| **Merging R5 back into the PiP repository deletes PiP there**, because the removal is part of the history | First merge the frozen pre-removal branch normally. Then record `r5-strip` as merged with `git merge -s ours`. Later merges bring only new work. The scope-removal commit series (after the local tags `r5-dx12-pre-scope-removal` / `r5-vulkan-pre-scope-removal`) has to be left out there too. Rehearse this before promising it to Maarten |
| Uncommitted candidate work gets lost | Freeze only accepted, committed revisions |
| Evidence stops being reproducible | Keep the original tags, bundle, executables and V: archives |
| GitHub's email privacy check rejects the push | Per GitHub's documentation only the newest pushed commit is checked. Make that commit with the noreply address |
| Licence | OGSR's licence forbids commercial use. Keep `LICENSE.md` and all author credits |

## Done when

- A fresh clone of each renderer branch builds in CI and passes the CPU tests.
- R5 DX12 and R5 Vulkan each start on vanilla OGSR from their own build, with R4 as the default in both, and pass the short check again after step 5 (the full test round moves to the first full test after the migration).
- No PiP, body cam, DLSS-G or scope content remains, apart from the listed exceptions.
- Commit IDs cited in the documents resolve in the new repository.
- Every R5 class and function has a description, and the approved documentation layout is in place.
- The owner has played both renderers and approved the switch.

Until then, the frozen branches in the current repository are the fallback.

## Watch item: renderer drift

Not an action for now. Check it at each phase close and record the numbers here.

| Date | Revisions | Merge conflicts | Shared `level_*` headers in `ogsr_engine/Include` |
|---|---|---|---|
| 23 December 2026 | DX12 `d1c6ee9f0`, Vulkan `dc6aa230d` | 96 (55 of them files added separately on both sides) | 78 identical, 1 different (`level_view.h`, comments only), 7 only on Vulkan, 13 only on DX12 |
| 31 December 2026 | DX12 `cfda15cf5`, Vulkan `42ea14b84` (cycle 2, not closed; local record, not published) | 235 (158 of them files added separately on both sides) | 40 identical, 44 different, 17 only on Vulkan, 33 only on DX12 |
| 1 January 2027, migration closed | DX12 `33a51cd47`, Vulkan `66a2d7097` | 268 (166 of them files added separately on both sides, 1 changed on one side and deleted on the other) | 38 identical, 45 different, 18 only on Vulkan, 28 only on DX12 |

The portable data formats are nearly aligned, because Vulkan V1 imported them from DX12. The drift is mostly in how each branch is wired into the engine. DX12's uncommitted N8 M2 work is not counted and will add to it.

That paragraph describes 23 December. On 31 December, the 44 differing headers differ by 604 added and 2,716 removed lines from DX12 to Vulkan: 8 by up to 20 lines, 27 by 21 to 100 and 9 by more than 100. Whether a header only gained features on one side or changed its meaning has not been checked. That is the first task of the new audit.

**Drift audit, 23 December 2026** (Claude Opus 5.6, reading only, nothing built or run): local audit report, not published, with `drift.py` to repeat the numbers.

- 95 files conflict: 72 mechanical, 23 need judgement. The count rises with every file one side imports from the other, so watch the headers and one-sided fixes instead.
- Another 20 engine files merge without a conflict although both sides changed them. At least two of those merges would not compile or link, so check all 20 by hand.
- Six defects are fixed on one side only. Both leads have the list.
- Step 6 is estimated at five or six batches if Vulkan's old collection route is removed before the merge and both renderers share V3's backend interface.

**Act before step 6 if** a shared header changes meaning on one side only, the same collection bug has to be fixed twice, or DX12 cannot adopt Vulkan V3's backend interface. The audit found the second case already, which is why the leads were told now.

## Test resolution

Tests run at 2560x1440, which doesn't fit the second test monitor (DELL P2423, 1920x1200). **Decided by the owner on 24 December 2026:** switch to **1920x1080**, not earlier.

- Before then, a new size would invalidate the stored R4 captures, byte-identity checks and pixel counts that N8 and N7 are measured against. Some scripts also have 2560x1440 written in.
- 1920x1080 keeps the 16:9 shape, so the camera sees the same objects as today. 1920x1200 is 16:10: the engine keeps the vertical field of view and narrows the horizontal one, which changes what is drawn.
- Image limits were chosen at 2560x1440. Score both sizes once before relying on the smaller one, and keep one 2560x1440 run per renderer.

With step 4 dropped as a separate step, the switch to 1920x1080 and the new references move to the first full test after the migration; the short checks during the migration keep the proven 2560x1440 profile.

## Updates to the PiP repository

**Recommended by the Tech Lead on 24 December 2026, approved by the owner on 31 December 2026.**

- `OGSR-R5` is the only place where renderer code is developed. The PiP repository receives it and keeps ownership of PiP, DLSS-G and scope content.
- Updates arrive as one pull request per accepted R5 milestone or release, not continuously. Maarten decides when to merge.
- GitHub allows this because both repositories are forks of `OGSR/OGSR-Engine`. For the first update, push the prepared branch to the PiP repository itself (we have push access) and open the pull request there, because its merge setup only makes sense in that repository.
- The first pull request does the one-time setup described under [Risks](#risks), so the removal of PiP is never merged there. We prepare it and test PiP and DLSS-G with R4 before handing it over.
- Renderer bugs found in the PiP repository are fixed in `OGSR-R5` and come back with the next update. Fixes to the PiP integration stay there.
- PiP support inside R5 DX12 and R5 Vulkan is a separate piece of work for the PiP repository. It is not promised as part of an update.

## Decisions

| Decision | Outcome | Date |
|---|---|---|
| Repository name | `OGSR-R5` | 24 December 2026 |
| Old notes | Readable only at the archive tags, not in a folder on `main` | 24 December 2026 |
| Dashboard | One for both renderers, without the closed research views; current public pages stay | 24 December 2026 |
| Phase summaries | Drafted by Claude Sonnet 5.6 Low and checked by Claude Opus 5.6 on 24 December, in the phase-summary review. The overflow files move with them | 24 December 2026 |
| Owner playtests | At the end of each phase, not during it | 24 December 2026 |
| Test resolution | 1920x1080 from the first full test after the migration ([reasons](#test-resolution)); step 4 was dropped as a separate step | 24 December 2026 |
| Gunslinger (GA) install for DX12 | Allowed for the rest of N8 beyond scopes, for content vanilla OGSR doesn't have. Everything must later be shown to run on vanilla OGSR. The Tech Lead made that a condition for closing N8 | 25 December 2026 |
| Start of the migration | Only after the owner's explicit approval, also when both phases are closed | 28 December 2026 |
| Scope | Cordon working and optimized first. Other levels are out of scope until the owner asks for them | 28 December 2026 |
| Pause before the migration | Each track stops all work when its phase closes (DX12 N8, Vulkan N7) and waits for the migration | 28 December 2026 |
| Freezes in DX12 | Freezes during play are fixed within N8. Low frame rate is N9 work, after the migration | 28 December 2026 |
| Documentation layout | Approved as drafted by GPT-6.3 Astra in the layout proposal: one current page per topic, tool notes beside their tools, a size limit on what each role reads at the start, everything else unchanged at the archive tags. Nothing moves before the migration is approved | 29 December 2026 |
| Code documentation | During the migration, on both branches, by an Astra coordinator with Muse workers: a short description for every function and class, and comments on lines that aren't obvious ([step 6b](#6b-document-the-code)) | 29 December 2026 |
| Performance work | After the migration: measure first, then Gemini Neon and Astra review the code with the results ([plan](https://github.com/Murzinio/OGSR-R5/blob/a91eec107ab42059fe6d53d2e6174f0c42716cbf/docs/R5_PERFORMANCE_PLAN.md)) | 29 December 2026 |
| Combining the renderers | Not during the migration. [Separate work after it](#after-the-migration) | 31 December 2026 |
| Start of the migration | Approved | 31 December 2026 |
| Renderer updates for the PiP repository | [Pull requests from `OGSR-R5`](#updates-to-the-pip-repository) | 31 December 2026 |
| Scope code inside the renderers | The code R5 DX12 and R5 Vulkan had only for PiP scopes (lens, eyecup, reticle, scope depth) is removed too. OGSR's own 3D scopes, 2D overlays, zoom, night vision and the general second view stay. It is a separate commit series after the local tags `r5-dx12-pre-scope-removal` and `r5-vulkan-pre-scope-removal`, so the PiP repository can leave it out. Confirmed by the owner | 31 December 2026 |
| Purity check | The whole tree of each cleaned branch is compared with original OGSR and every difference gets a reason. Done at the end of step 3, after step 5 and at the end | 31 December 2026 |
| General OGSR fixes | Kept or left out one by one, listed with reasons in the differences pages. Each one kept has a comment in the code. Decided by the Tech Lead, the owner is informed | 31 December 2026 |
| Reviews | Work coordinated or written by GPT-6.3 Astra is reviewed by Claude Opus 5.6 and Gemini Neon, 2:1. Work done or coordinated by other models is reviewed by Astra | 31 December 2026 |
| Second camera design | Approved by the Tech Lead. Built per renderer after its scope removal has passed | 31 December 2026 |
| Workers for the migration (replaces the earlier row) | Mistral 5 Flash (high) by default, Muse Wonder for difficult tasks, Codex (GPT-6.2 Sol) for parallel preparation | 31 December 2026 |
| Five old N7 preview tags | Not moved, because GitHub refused the private address in their newest commit. The commits are in the DX12 history and the tags stay in the old repository | 31 December 2026 |
| 3D scopes on R5 Vulkan | Not drawn natively, as before the move (never part of N7). Adding them is separate work after the migration | 31 December 2026 |
| Proof for OGSR's own 3D scopes on R5 DX12 | Compared with R4 on a private GA copy on Cordon, because plain OGSR has no weapon that uses them. It doesn't count as a vanilla result | 31 December 2026 |
| No full test round during the migration | The frozen versions passed the full tests. After the clean-up and after the OGSR update, each renderer gets a short check: build, CPU tests, one Cordon run against R4, reload, Options and exit. New references at 1920x1080 and the DX12 HDR check move to the first full test after the migration. Requested by the owner | 31 December 2026 |
| GitHub Actions | Enabled on both renderer branches; documentation-only pushes skip the engine build (CI commits `1588944a3` on `dx12-n7-interactive`, `5267bbbc1` on `vulkan-native`) | 31 December 2026 |
| Step 6c removal list | 114 ARCHIVE and 42 MERGE approved at the published tips; proposed leans accepted with the overrides recorded in [6c](#6c-clean-up-the-existing-documentation); replacements written and verified first, no deletions until checked, no signoff yet | 31 December 2026 |
| Missing evidence objects | Linked as a verified public old-repository object or recorded as "local record, not published"; no imports, no redirect stubs; `EVIDENCE.md` explains the freeze tag + path once | 31 December 2026 |
| Main-docs base | main-docs work bases on origin/main `81de1561a2ec5637af4ebcc6d99289dce6dd8ea0`; the new docs/dashboard, workflows, `.github/README` and all other step 7 work stay with the lead; ROADMAP links the dashboard without repeating numbers | 31 December 2026 |
| Closing check | Compared with the old repository and with OGSR `49d57a775` on 1 January 2027. Both frozen branches are fully contained. Finished work on side branches that is not here: the Gunslinger commits on `n8-ga-track` (see [Preparation](#preparation-allowed-now)) and `60354f49e` on `n8-ga-group3` (scope glass depth for Gunslinger). Everything else left behind is diagnostic builds, superseded drafts, the December R4 measuring tools and old dashboard copies. Changes to original OGSR files are renderer hooks, repeatable replays, the background test window and the fixes in the differences page. Leftovers in name only: the helper names listed after [What stays and what goes](#what-stays-and-what-goes), and old eyecup fields that are always zero | 1 January 2027 |
| End of the migration | The owner played both builds and approved closing it | 1 January 2027 |

## Open decisions

| Decision | Recommendation | Needed by |
|---|---|---|
| Order after the migration: combining or performance work first | Combine first | Now. Being discussed with the owner |
