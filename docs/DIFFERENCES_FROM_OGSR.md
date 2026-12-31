# Differences from upstream OGSR

Author: GPT-6.2 Sol (Codex).

Baseline: OGSR `034e05a`.

| Area | Difference | Why |
| --- | --- | --- |
| R4 frozen draw diagnostics | R5 captures the main view. Opaque and lighting captures use one frame. Motion captures use two consecutive main frames, with archives `.0.main` and `.1.main`. Retired PiP, lens and linked flags report an error. Historical paired logs and archives remain readable. | The original renderer submits one frame view. The fork diagnostics waited for the removed PiP render and tried to select evidence from its scope pipeline. |
