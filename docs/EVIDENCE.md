# Evidence for R5 claims

Author — mistral-5-0-flash (Mistral Vibe)

Scope: read-only verification on 31 December 2026 at the full commits below. No build, test, game, GPU, WARP, capture, replay or focus run was performed. Branch names move; cite a full commit or annotated tag, not a tip name alone. Relative links are checked in the `main-docs` tree containing this page. Their public availability depends on publication of that tree, not on local Git object existence.

## Immutable revision manifest

The branch and tag refs below were read with `git ls-remote origin` on 31 December 2026. The full object IDs are the checked snapshots; this is not a promise that branch tips will stay unchanged.

| Role | Immutable reference | Public object |
| --- | --- | --- |
| Current common base | `main` at `81de1561a2ec5637af4ebcc6d99289dce6dd8ea0` | [commit](https://github.com/Murzinio/OGSR-R5/commit/81de1561a2ec5637af4ebcc6d99289dce6dd8ea0) |
| Shared R4-only common tree | `r5-strip` at `20724de0f5d94db934fe3f3c18b31ebaa96f0d7d` | [commit](https://github.com/Murzinio/OGSR-R5/commit/20724de0f5d94db934fe3f3c18b31ebaa96f0d7d) |
| Separate DX12 renderer and research tree | `dx12-n7-interactive` at `f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1` | [commit](https://github.com/Murzinio/OGSR-R5/commit/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1) |
| Separate Vulkan renderer and research tree | `vulkan-native` at `7af920d095ec4a2ac08038ff403b23a7f0207f42` | [commit](https://github.com/Murzinio/OGSR-R5/commit/7af920d095ec4a2ac08038ff403b23a7f0207f42) |
| DX12 N8 freeze | Annotated tag `r5-dx12-n8-freeze-20261231`; tag object `10d9128b7c5ebea18946f4976a82a1cb6e21644b`; commit `8dcacd8657a1213a164e18bab9aaa69302b977c0` | [freeze commit](https://github.com/Murzinio/OGSR-R5/commit/8dcacd8657a1213a164e18bab9aaa69302b977c0) |
| Vulkan N7 freeze | Annotated tag `r5-vulkan-n7-freeze-20261231`; tag object `4dd7ba8649d690175c87e51b788c867ddebf135f`; commit `0d2cff9f89b1e5c98ceb712d85cc23c11b48df30` | [freeze commit](https://github.com/Murzinio/OGSR-R5/commit/0d2cff9f89b1e5c98ceb712d85cc23c11b48df30) |
| Earlier DX12 delivery record | Commit `7c81ec52d6d23bfdb8801165beee1854c24b2782` | [commit](https://github.com/Murzinio/OGSR-R5/commit/7c81ec52d6d23bfdb8801165beee1854c24b2782) |
| Vulkan reference-seed fix | Commit `f96853d642ac0f4ea3cc2f2e9e3126f1380aa3c2`; reachable from the checked Vulkan history, not from the checked main or DX12 histories | [commit](https://github.com/Murzinio/OGSR-R5/commit/f96853d642ac0f4ea3cc2f2e9e3126f1380aa3c2) |

### Checked source editions and blobs

| Source and edition | Commit | Git blob SHA-1 | Published source |
| --- | --- | --- | --- |
| Migration plan; identical on both backend tips | `f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1` and `7af920d095ec4a2ac08038ff403b23a7f0207f42` | `29c8e55482d8b8090483b20962950c896dc34f49` | [DX12 plan](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/docs/R5_MIGRATION_PLAN.md), [Vulkan plan](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/docs/R5_MIGRATION_PLAN.md) |
| Earlier DX12 `N8_M4.md` delivery edition | `7c81ec52d6d23bfdb8801165beee1854c24b2782` | `ea67a856308a9c34d4dae1237433676271ab3be4` | [earlier edition](https://github.com/Murzinio/OGSR-R5/blob/7c81ec52d6d23bfdb8801165beee1854c24b2782/docs/renderer/N8_M4.md) |
| DX12 `N8_M4.md` freeze edition; identical at the checked DX12 tip | `8dcacd8657a1213a164e18bab9aaa69302b977c0` | `997116f64e013df6eed739b911e1122521789033` | [freeze edition](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/N8_M4.md#L1-L6) |
| Vulkan `N7_BATCHES.md` freeze edition; identical at the checked Vulkan tip | `0d2cff9f89b1e5c98ceb712d85cc23c11b48df30` | `1064c6a170814f9ea0990342191390acf8677f2e` | [freeze edition](https://github.com/Murzinio/OGSR-R5/blob/0d2cff9f89b1e5c98ceb712d85cc23c11b48df30/docs/renderer/vulkan/N7_BATCHES.md#L29-L35) |

The two DX12 `N8_M4.md` blobs differ. They are separate editions; neither may be silently substituted for the other.

## Commit, tag, blob and file digests

- A **commit SHA-1** identifies a revision. An **annotated tag object SHA-1** identifies the tag object; `<tag>^{commit}` identifies the commit it points to. They are not interchangeable.
- A **Git blob SHA-1** identifies Git's blob object for one path at a revision, including Git's `blob <length>\0` framing. It is not a raw-file SHA-256.
- A **raw-file digest**, such as SHA-256 over the file bytes only, answers a different question. Line endings and clean filters can make a working file's raw digest differ from its Git blob identity.
- Uppercase names in the command block are placeholders, not literal paths. Set them only for the intended read-only check.

```bash
git rev-parse "$COMMIT:$PATH_IN_REPO"
git cat-file -t "$OBJECT"
git rev-parse "$TAG"
git rev-parse "${TAG}^{commit}"
git hash-object --path="$PATH_IN_REPO" "$FILE"
git ls-remote origin "$REF"
sha256sum "$FILE"
```

`git cat-file` and `git hash-object` prove local object type or bytes only. Use `git ls-remote` for advertised public refs and open the immutable GitHub URL for public blob availability. If public availability is not verified, write **“local record, not published”** and do not invent an old-repository link or redirect stub.

## Archive access and replacement procedure

This procedure is defined once; topic pages link their immutable sources directly.

1. Locate the original at a freeze tag or reachable full commit. Record its path and blob SHA-1.
2. Compare the intended current edition with the preserved edition. If they diverge, hold the row, name the divergence and reconcile it; do not silently replace one edition with another.
3. Verify the ref and public object as above. Local `git cat-file` success alone is not a public-link check.
4. Write and verify the replacement first. Carry every relevant limit, failure, evidence link and author credit to the target. No removal happens until that check passes.
5. Keep old notes readable at **freeze tag + path + blob**, without redirect stubs. A tag cannot preserve an untracked local file; such material needs a hashed snapshot with freeze evidence or the label **“local record, not published”**.

## Dated snapshots are not current status

| Dated source snapshot | Recorded result | Boundary |
| --- | --- | --- |
| DX12 N8, 30 December 2026 | **N8 closed at 36/36** ([acceptance](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/N8_M4.md#L1-L6)). The same edition records a **35 to 45 ms stutter every 0.6 s** in native and R4 on the test PC, with the cause open ([limits](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/N8_M4.md#L103-L107)). | Historical freeze record, not current branch status, a universal performance limit or approval for new work. The blob is unchanged at the checked DX12 tip, but the result date remains 30 December 2026. |
| Vulkan N7, 31 December 2026 | **N7 closed at 32/36 Cordon checks**, with independent review and the owner's quick playtest recorded ([final results](https://github.com/Murzinio/OGSR-R5/blob/0d2cff9f89b1e5c98ceb712d85cc23c11b48df30/docs/renderer/vulkan/N7_BATCHES.md#L29-L35)). | Historical freeze record, not current Vulkan N8 status. The four open N8 checks are kept separately in [ROADMAP.md](ROADMAP.md). The blob is unchanged at the checked Vulkan tip, but the result date remains 31 December 2026. |
| Migration step 5, 31 December 2026 | The reported mean frame difference to R4 is **0.025–0.05 on the 0–255 scale**, with small remaining pixel differences; no identical output or complete parity is claimed ([DX12 record](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/docs/R5_MIGRATION_PLAN.md#L183-L183), [Vulkan record](https://github.com/Murzinio/OGSR-R5/blob/7af920d095ec4a2ac08038ff403b23a7f0207f42/docs/R5_MIGRATION_PLAN.md#L183-L183)). | Published historical record, not a new run for this batch. The short check is not a full test round. |

At the checked backend tips, the same plan blob records that **OGSR's own 3D scopes have no native colour drawing on either renderer**, including native 3DSS colour. Short checks keep **2560x1440**; **1920x1080** references and the DX12 HDR check move to the first full post-migration test ([short checks](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/docs/R5_MIGRATION_PLAN.md#L168-L175), [resolution](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/docs/R5_MIGRATION_PLAN.md#L308-L316), [step-5 limits](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/docs/R5_MIGRATION_PLAN.md#L183-L183)). The second camera is separate from the migration pins; the archived native pins record the test-only design as unshipped ([plan](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/docs/R5_MIGRATION_PLAN.md#L107-L115), [ARCHITECTURE.md](ARCHITECTURE.md#second-camera-and-scope-limits), [ROADMAP.md](ROADMAP.md)). See [TEST.md](TEST.md#cordon-matched-checks) for matched Cordon controls and queued AgentMutex. These are published limits, not new measurements or launch authorization.

## Local-only and missing objects

The table distinguishes historical commits served by the old public repository from citations that remain local records. The public links use full commit IDs.

| Citation | Status |
| --- | --- |
| DX12 lead log and numbered-rule inventory: **431 entries**, cited blob `bd1f236a62a9740cf361b74c00e8852df6505928` | **Local record, not published.** The selection exists locally; the cited public object was not verified. |
| `n8-ga-track` citations `2b563dc19`, `d8b23a748`, `a8e3cc476`, `08c230b4c`, `5e316bc83`, `b40ec29d3` | **Local record, not published.** The old public repository returned HTTP 404 for all six commits. |
| Vulkan cycle 2 citation `42ea14b84` | **Local record, not published.** The old public repository returned HTTP 404 for this commit. |
| Historical inventory R [`726b7ab44cf3`](https://github.com/MaartenVaanThomm/OGSR-Engine-Dlssg-Pip-scopes/commit/726b7ab44cf3935a57e8d542457f5f87c5017440), S [`17402f79ed81`](https://github.com/MaartenVaanThomm/OGSR-Engine-Dlssg-Pip-scopes/commit/17402f79ed812a2a4ccc673a289182322a1960d5), and P [`85a4ca79a8e2`](https://github.com/MaartenVaanThomm/OGSR-Engine-Dlssg-Pip-scopes/commit/85a4ca79a8e2c696d5fa887fe46c19d787af0722) | The old public repository serves all three commits. Untracked inputs remain separate local records. |

No content was imported from private locations. A local digest or local object would not by itself change these labels.

## Reading the frozen qualification record

Use a phase page for its acceptance, failures and named limits. Use the original snapshot to reproduce the exact workload, inspect variant failures or find a source byline. Source links identify the published Markdown and its claims. Captures that the note describes as private remain local records, not published.

| Evidence | Published summary | Frozen checkpoint and progress |
| --- | --- | --- |
| DX12 R4 control and native stages | [N0 reference](dx12/N0.md#failed-attempts-and-lessons), [N7 lighting and effects](dx12/N7.md#failed-attempts-and-lessons), [N8 qualification](dx12/N8.md#failed-rows-and-gaps) | [Native checkpoint](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/DX12_NATIVE_CHECKPOINT.md) · [Native progress](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/DX12_NATIVE_PROGRESS.md) |
| Vulkan level load and native presentation | [N0 reference](vulkan/N0.md), [N2 cancellation and lifetime](vulkan/N2.md#accepted-limits-and-open-differences-from-r4), [N6 fresh-slot checks](vulkan/N6.md#evidence), [N7 qualification](vulkan/N7.md#qualification-and-preview) | [Native checkpoint](https://github.com/Murzinio/OGSR-R5/blob/0d2cff9f89b1e5c98ceb712d85cc23c11b48df30/docs/VULKAN_NATIVE_CHECKPOINT.md) · [Native progress](https://github.com/Murzinio/OGSR-R5/blob/0d2cff9f89b1e5c98ceb712d85cc23c11b48df30/docs/VULKAN_NATIVE_PROGRESS.md) |
| Earlier DX12 and Vulkan research | [Historical tests](TEST.md#archived-cpu-and-replay-evidence), [architectural limits](ARCHITECTURE.md#preserved-research-limits) | [DX12 research checkpoint](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/DX12_CHECKPOINT.md) · [DX12 gates](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/DX12_PROGRESS.md) · [Vulkan research checkpoint](https://github.com/Murzinio/OGSR-R5/blob/0d2cff9f89b1e5c98ceb712d85cc23c11b48df30/docs/VULKAN_CHECKPOINT.md) · [Vulkan gates](https://github.com/Murzinio/OGSR-R5/blob/0d2cff9f89b1e5c98ceb712d85cc23c11b48df30/docs/VULKAN_PROGRESS.md) |

### Where the earlier controls failed

- **A matching replay hid an incorrect draw.** The unsupported geometry duplicated an opaque draw at equal depth, and expected skip counts could mask the mistake. Moving skip accounting into the actual submission branch and giving the deliberately submitted draw visible coverage made it fail at pixel (8,16). The detached hardware bring-up also rejected an undersized stencil row, then used the queried footprint and a padded-row regression. Release tests stopped relying on assertions that optimized builds remove. [Observable controls](https://github.com/Murzinio/OGSR-R5/blob/0d2cff9f89b1e5c98ceb712d85cc23c11b48df30/docs/renderer/phases/RETROSPECTIVE.md#L20-L25) · [Detached hardware controls](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/phases/RETROSPECTIVE.md#L74-L81)
- **Repeatability and scheduling were separate checks.** Nominally identical launches disagreed on poses, view membership and images. A timing difference without attribution to the game queue could not settle the sun-dispatch question. Settled scope samples missed the brief return to formula bounds during zoom. A final-image corruption could still pass intermediate checks, so review kept the first differing attachment and the shared upstream stages visible. [Timing and launch review](https://github.com/Murzinio/OGSR-R5/blob/0d2cff9f89b1e5c98ceb712d85cc23c11b48df30/docs/renderer/phases/RETROSPECTIVE.md#L26-L37) · [Scope and output control](https://github.com/Murzinio/OGSR-R5/blob/0d2cff9f89b1e5c98ceb712d85cc23c11b48df30/docs/renderer/phases/RETROSPECTIVE.md#L48-L57)
- **Keep the original failure beside the passing diagnostic.** A replacement exposure sample passed on a new launch at offset 319 but failed when substituted into the original failure. Valid indirect arguments and masks also failed to guarantee the intended draw order. Separate ordered receipts, history, intermediate images and final output before granting overlap, timing or parity credit. [Exposure comparison](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/phases/RETROSPECTIVE.md#L118-L134) · [Counted draw controls](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/phases/RETROSPECTIVE.md#L135-L153)
- **A runnable yard or compatibility bridge did not qualify real gameplay.** Procedural two-view output, reduced replay and serialized resource tests answer bounded questions. Linked lens, independent temporal output and global switching remained open in the research record. Later native validation belongs to the phase pages above. In particular, DX12 N8 retains its raw failures and native-only HDR gap, and Vulkan N7 retains the initial cycle failure and the shipped R4 weapon residuals. [Runnable build scope](https://github.com/Murzinio/OGSR-R5/blob/8dcacd8657a1213a164e18bab9aaa69302b977c0/docs/renderer/phases/RETROSPECTIVE.md#L221-L262) · [DX12 M4 gaps](dx12/N8.md#failed-rows-and-gaps) · [Vulkan weapon comparison](vulkan/N7.md#corrected-weapon-reference-and-shipped-r4-failures)

The shared retrospective and native checkpoints credit GPT-6.3 Astra (Codex) for coordination and evidence, GPT-6.1 Terra (Codex) for original research implementation and timing, Claude Opus 5.5 for the ordered control review, and Gemini 4 Neon Medium for native phase reviews. Claude Opus 5.6 recorded the Vulkan N7 progress status and DX12 N8 acceptance. Original contributions and experimental bylines remain with each linked phase and freeze record.

### Additional frozen research records

- [N8 M1 velocity integration design](https://github.com/Murzinio/OGSR-R5/blob/r5-dx12-n8-freeze-20261231/N8_M1_1C_VELOCITY_DESIGN.md) — NVIDIA Nemotron 3 Ultra (OpenRouter), original design. GPT-6.3 Astra (Codex), historical note.
- [N8 M1 batches 1A–1C checkpoint](https://github.com/Murzinio/OGSR-R5/blob/r5-dx12-n8-freeze-20261231/docs/renderer/checkpoints/N8_M1_1ABC_CHECKPOINT_WONDER.md) — Muse Wonder (muse-wonder-1.0), coordinator record.
- [N8 M1 remaining-half checkpoint](https://github.com/Murzinio/OGSR-R5/blob/r5-dx12-n8-freeze-20261231/docs/renderer/checkpoints/N8_M1_REMAINING_SPLIT_WONDER.md) — Muse Wonder (muse-wonder-1.0), coordinator record.
- [DX12 overnight research decisions](https://github.com/Murzinio/OGSR-R5/blob/r5-dx12-n8-freeze-20261231/docs/renderer/phases/OVERNIGHT.md) — The organization commit `ef1fc47a3` credits Claude Haiku 5.5 and GPT-6.3 Astra (Codex).
- [Vulkan native delivery prompt](https://github.com/Murzinio/OGSR-R5/blob/r5-vulkan-n7-freeze-20261231/docs/VULKAN_NATIVE_PROMPT.md) — GPT-6.3 Astra (Codex, high reasoning).

## Source credits

- Approved layout proposal and index (**local record, not published**): **Author — gpt-6.3-astra (Codex)**; **N8 migration update — GPT-6.2 Sol (Codex) · 30 December 2026**.
- [Migration plan](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/docs/R5_MIGRATION_PLAN.md#L1-L5): **Author: Claude Opus 5.6 (claude-opus-5-6, Claude Code), Tech Lead · 23 December 2026, last updated 31 December 2026**. **Progress table and the step 3-5 state updated by Mistral 5 Flash (mistral-5-0-flash), 31 December 2026. AI-Model: mistral-5-0-flash**.
- DX12 `N8_M4.md`, earlier delivery and freeze editions: **Acceptance and text — Claude Opus 5.6 (lead) · 30 December 2026**; **Evidence tables — Claude Sonnet 5.6 (coordinator and workers) · Thermal sights and last fixes — GPT-6.3 Astra · Code review findings — GPT-6.3 Astra**.
- Vulkan `N7_BATCHES.md` freeze edition: **Author: Claude Opus 5.6 (Claude Code), Vulkan lead through 28 December · Resumption by GPT-6.3 Astra (Codex), Vulkan lead · Updated 31 December 2026**.
