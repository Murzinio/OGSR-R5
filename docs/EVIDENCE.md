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

No public old-repository object was verified for the following citations on 31 December 2026. They are named without links and must retain the label **“local record, not published”**. Abbreviated IDs are reproduced only as recorded; they are not expanded or guessed.

| Citation | Status |
| --- | --- |
| DX12 lead log and numbered-rule inventory: **431 entries**, cited blob `bd1f236a62a9740cf361b74c00e8852df6505928` | **Local record, not published.** The selection exists locally; the cited public object was not verified. |
| `n8-ga-track` citations `2b563dc19`, `d8b23a748`, `a8e3cc476`, `08c230b4c`, `5e316bc83`, `b40ec29d3` | **Local record, not published.** No public object verified. |
| Other missing citations `42ea14b84`, R `726b7ab44cf3`, S `17402f79ed81`, P `85a4ca79a8e2` | **Local record, not published.** No public object verified. |

No content was imported from private locations. A local digest or local object would not by itself change these labels.

## Source credits

- Approved layout proposal and index (**local record, not published**): **Author — gpt-6.3-astra (Codex)**; **N8 migration update — GPT-6.2 Sol (Codex) · 30 December 2026**.
- [Migration plan](https://github.com/Murzinio/OGSR-R5/blob/f0ad272e4ca3cb72e3fa38566090c39a33b3bbc1/docs/R5_MIGRATION_PLAN.md#L1-L5): **Author: Claude Opus 5.6 (claude-opus-5-6, Claude Code), Tech Lead · 23 December 2026, last updated 31 December 2026**. **Progress table and the step 3-5 state updated by Mistral 5 Flash (mistral-5-0-flash), 31 December 2026. AI-Model: mistral-5-0-flash**.
- DX12 `N8_M4.md`, earlier delivery and freeze editions: **Acceptance and text — Claude Opus 5.6 (lead) · 30 December 2026**; **Evidence tables — Claude Sonnet 5.6 (coordinator and workers) · Thermal sights and last fixes — GPT-6.3 Astra · Code review findings — GPT-6.3 Astra**.
- Vulkan `N7_BATCHES.md` freeze edition: **Author: Claude Opus 5.6 (Claude Code), Vulkan lead through 28 December · Resumption by GPT-6.3 Astra (Codex), Vulkan lead · Updated 31 December 2026**.
