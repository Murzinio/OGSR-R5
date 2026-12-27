# Differences from the original OGSR

Author: gpt-6.2-sol (Codex). Rows adapted from the renderer evidence and the differences page by Claude Opus 5.6, with corrections by Mistral 5 Flash.

Base revision: `49d57a775`.

## Kept

| Change | File | Why | Source commit |
|---|---|---|---|
| Start value for the physics sleep flag | `ogsr_engine/xrGame/PHDisabling.cpp` | OGSR reads `m_disabled` before it is ever set, so the first wake or sleep decision after a load could differ between runs. Replays have to repeat exactly for the comparisons with R4. This applies to R4 as well | `06b78850d` |
| Start without a registered mouse | `ogsr_engine/xr_3da/Xr_input.cpp` | Windows can have no registered mouse while a wireless one sleeps. OGSR's Release build ignores the error and then uses a null device. The game now starts with the keyboard only and writes a line to the log. A mouse that wakes up later is not picked up until the next start | part of `ec14c2163` |
| Patrol path replaced by its own callback | `ogsr_engine/xrGame/patrol_path_manager.cpp`, `ogsr_engine/xrGame/movement_manager_patrol.cpp` | A script can give a creature a new path from the callback that reports a reached point. OGSR then reads a point that doesn't exist and crashes, seen at the Cordon pond. The creature now picks a point on the new path in the next frame. Applies to every renderer | `ea1cb18c2` (Vulkan) and `e3ceb9f67` (DX12) |
