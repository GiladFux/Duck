# Duck • Shattered Realms — Handoff

**Checkpoint 2026-12-14** · UE 5.9.0 · Linux · Five champions, nine enemy types, three rotating bosses.

Canonical project rules live in [AGENTS.md](AGENTS.md). Detailed subsystem, map, boss, enemy, and asset-rebuild docs live in [Docs/ARCHITECTURE_NOTES.md](Docs/ARCHITECTURE_NOTES.md) (read only the sections needed for your task). Full automated verification history lives in [Tools/qa/IMPROVEMENTS.md](Tools/qa/IMPROVEMENTS.md).

## Current Status
The latest Linux Development editor and packaged builds passed automated QA (`Tools/qa/highlands.py`, `highlands.py --patrols`, `coop.py`, `package.py`) with zero runtime errors:
- **Co-op:** Two-player listen-server + client passed join, all 5 classes (including C++ fallbacks), Embark, timed stat/speed `SetByCaller` effects, expiry, restart, and menu return.
- **Highlands & patrols:** 20/20 layouts, exact Belfry GLB/UE bounds + 8 slots (`test_highlands.py` 8/8), and `W` arch traversal + off-screen patrol arrivals on seeds 32–35.
- **Packaged Linux:** 456/456 cooked assets (`DirectoriesToAlwaysCook` configured), 36/36 live `Data` catalog entries, clean menu/gameplay captures, 11.6–12.8 ms median frame time at 1280×720 Vulkan SM6 offscreen.

## Open Next Priorities
1. **Extended co-op:** Verify relic pickups, shrines, revive totems, and all three boss fights across listen-server + client.
2. **Unassisted balance & audio mix:** Play from Embark through all three bosses with sound enabled (automated checks use `-NoSound`) to evaluate melee/ranged balance, patrol pressure, quake escapes, 30% Warden barrier, and rapid-cast volume buildup.
3. **Interactive packaged & visual sign-off:** Human sign-off on reference captures (`opening.png`, `belfry.png`, packaged `menu.png`/`gameplay.png`) and interactive packaged play.

## Quick Runtime Reminders
- Both startup maps use `/Game/Duck/Maps/L_DuckArena`; `ADuckWorldBuilder` spawns scenery in PIE.
- Stop PIE before building; restart the editor on `Property size mismatch` or `Will not update class`.
- Use **Embark** for clean baseline runs (`F6` keeps equipment/relics). Playtest overrides must only be read through `UDuckPlaytestSettings::GetActive()`.
