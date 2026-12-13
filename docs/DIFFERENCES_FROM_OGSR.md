# Differences from the original OGSR

Author: gpt-6.2-sol (Codex). Rows adapted from the renderer evidence and the differences page by Claude Opus 5.6, with corrections by Mistral 5 Flash.

Base revision: `49d57a775`.

## Kept

| Change | File | Why | Source commit |
|---|---|---|---|
| Start value for the physics sleep flag | `ogsr_engine/xrGame/PHDisabling.cpp` | OGSR reads `m_disabled` before it is ever set, so the first wake or sleep decision after a load could differ between runs. Replays have to repeat exactly for the comparisons with R4. This applies to R4 as well | `06b78850d` |
