# OGSR-R5 contributors

Public credits page — Mistral Vibe (mistral-5-0-flash, T3 Code) · 1 January 2027
AI-Model: mistral-5-0-flash

This page names the people and models behind OGSR-R5 and what they did. The complete per-file, per-commit, review, and source-byline record is [CREDITS.csv](CREDITS.csv). Identities remain in their source spelling; variant spellings are not merged without evidence, and Git account names are never inferred as AI attribution.

## Direction and upstream

- The project owner directed the renderer investigations, approved the test and review scope, and played the DX12 acceptance package. The Tech Lead made the integration, scope, and release decisions. Murzinio is the Git author identity used for the renderer integration history.
- The engine includes original S.T.A.L.K.E.R. work by GSC Game World and contributions from OGSR developers. Upstream copyright and redistribution notices remain in the repository license.

## Renderer research and delivery

- SubQ Savant 1.4 high supplied the initial feasibility inventory. GPT-6.3 Astra planned and coordinated both investigations, integrated experiments, ran and verified controls, and wrote the research and native delivery records.
- GPT-6.1 Terra implemented DXBC and replay tooling, frame and draw instrumentation, reference paths, and CPU tests. GPT-6.2 Sol reviewed early DX12 work and contributed renderer tooling, migration, verification, the prior public contributors page, and the credit-transfer record.
- Claude Sonnet 5.5 implemented Vulkan archive validation, shader and state work, visibility, and replay controls. Claude Haiku 5.5 contributed the NumPy comparator and CPU tests. Claude Opus 5.5 and Gemini 4 Neon independently reviewed the renderer research.
- DX12 N8 delivery credits Claude Sonnet 5.6, Claude Opus 5.6, and GPT-6.3 Astra for engine work, Claude Sonnet 5.6 for testing, GPT-6.3 Astra and Claude Opus 5.6 for review, and Claude Opus 5.6 for acceptance and documentation.

## Accuracy review and Step 6b

- **Claude Opus 5.6 (`claude-opus-5-6`)** performed the Step 6b comment-accuracy review on both renderer histories, identified materially incorrect contracts, and supplied source-grounded wording corrections.
- **Muse Wonder / Muse Code (`muse-wonder-1.0`)** wrote Step 6b header and tool documentation, including the T05 and T08–T15 packets and EOF follow-ups, and supplied the T20 checkpoint, original index-v2 generator, tests, and public credits ledger.
- **Mistral Vibe (`mistral-5-0-flash`)** revised T16, completed T17/T18/T20, corrected T11/T12 and source-review findings, preserved Muse's contributions, and implemented the index-v3 generator, scoped extraction, regression tests, and documentation fixes.
- Other Step 6b identities, including GPT-6.2 Sol, Muse Spark, and the qualified model spellings in source bylines and trailers, remain row-for-row in the CSV with their actual packet, commit subject, or document title.

## Models recorded in source

Commit trailers and source bylines also record Claude Sonnet and Opus variants, Muse Spark, Ember and Wonder, Mistral and Mistral Vibe, Gemini, DeepSeek, Nemotron, MiMo, Qwen, Grok, MAI Code, Flint, and others, with the harness, effort, or task qualification written at the time. Each identity is kept verbatim in the CSV.

## Reading the CSV

One row preserves one credit occurrence: identity and stated role, exact source line or delivery text, file, commit or document evidence, and backend. Filter by backend, section, manifest, or identity. Rows without a usable public identity are not promoted into index author cells.
