# Duck Handoff
**2026-12-26** | `main` (`b0a680d`) | UE 5.9.0 | Linux | 5 champions, 5 stages.
[AGENTS](AGENTS.md) | [QA](Tools/qa/README.md) | [Arch](Docs/ARCHITECTURE_NOTES.md) | [Log](Tools/qa/IMPROVEMENTS.md)

## Merged State (main, Steps 1-3 complete)
- **Step 1 (bebb5d4) Scenery & valleys:** Solid trees/rocks/pillars/roots/braziers/shrine (DuckRegionDressing.cpp); FillBasins ramps/dry-corner lift keeping roads + CRCs; server IsCaught wedge/pen rescue; cart footprints & pathfinder cache reset.
- **Step 2 (1ae45b3) Portals & guest fox:** 5 environment-matched random portals; exact-instance cave-tooth sweeps (Duck.Campaign); shop reachability check; replicated fox look + `coop.py --visuals`.
- **Step 3 (b0a680d) Sorrel & Bosses 2-5:** Sorrel replaces Prism Warden (Boss/DuckFox*); capsule-matched brazier/pier dashes (ClearPath, graze-steer, monotonic FDash), vermilion telegraphs, tuned Claw/Tail Slam/Pounce; replicated Masquerade dusk-stone stage + shadow spotlight (ADuckFoxMark::Stage); Bosses 2-5 stats + parity (85% slow floor, 0.35s stun-cleanse/7s CD, phase-gate clamp); Duck.BossDuel.

## Boss Balance & Verification (`Saved/DuckQA/<id>`, Linux scripted)
`Config/Balance/Enemies.ini` & `DuckBossCharacter.cpp` (DuckEditor Dev 6.23s, 0 errors):

| Stage / Boss | HP/AP/Spd (was) | 1P 628664a0 (6cd321db) | 4P bdcd47c7 |
|---|---|---|---|
| 1 Highlands / Sorrel | 7000/48/700 (7600/50) | 52.9s (62.5) | 61.0s |
| 2 Mire / Glacier Rook | 8200/52/635 (2776/48/600) | 56.4s (17.0) | 62.9s |
| 3 Cliffs / Eclipse | 7200/50/890 (2685/48) | 48.5s (20.7) | 52.5s |
| 4 Caldera / Caldera King | 11800/54/615 (3549/54/580) | 72.9s (17.3) | 98.4s |
| 5 Spire / Malcor | 12500/55/950 (4095/58) | 64.4s (24.8) | 95.7s (hit 296<313) |

- **PASS:** FoxBoss 595feb16 (9 brazier rows + 16 graze, 0 stuck, shadow ok), BossPressure 476071c6, PartyScaling 5ae15d29, Campaign d5b4894a, Terrain 2ed08288, Scenery bd6db1c6, WayOut 614206ac, coop.py 4/4 (945dd7dc, 06267807, 6584c0b6, bb7bba7f), --visuals 147bdd6e.
- **FAIL:** Traversal aca205cb/c5ebc0f7. Pre-campaign 2026-12-14 highlands.py/--patrols/package.py (456/456 cooked) passed; not re-run.

## Open Items
1. **Duck.Traversal S4 seed 4104 (aca205cb):** PrismSpitter stalls at (-542,726,4535) (36s) - Step 2 1ae45b3 DuckHighlandRewards.cpp shop relocation regression.
2. **UmbraBlade (Vex) DPS outlier:** 0-relic FoxDuel 30.5s (8219c953, FAIL <45s) vs 62-92s other 4 heroes (VoidfangEdge, Reaper's Reave Hit-3 double hit, Eviscerate).
3. **Pre-existing warnings/flakes:** VSM non-Nanite overflow (Sanctum), LogNetPlayerMovement base warnings on co-op stage jumps; older RunSummary (19 vs 25 dmg) & HeroKits punch distance.
4. **Untested:** Windows, post-campaign package.py, live 2-4P multi-PC co-op ([Party] Progression.ini), human play/audio mix (-NoSound QA).

## Next Steps (Steps 4-6)
- **Step 4 (Polish):** Fix fox trot paw slide (Duck.FoxLooks 6.6 vs 3 cm); tone down purple Moonlit Cliffs portal; review SFX_FoxHowl/Fire/Vanish.
- **Step 5 (Pacing):** Tune ThreatPerMinute for larger mountainous stages.
- **Step 6 (Lore/docs):** Clean remaining Prism Warden refs in Docs/ARCHITECTURE_NOTES.md & lore.md.

## Notes
- `git fetch` first (Alon pushes main); ask user to close Unreal before building in main; commit/push only when asked; co-op needs matching builds.
- Run Highlands.Opening & Highlands.Patrol separately; campaign tests: Duck.{FoxBoss,BossDuel,BossPressure,PortalVisuals,Terrain,Scenery,WayOut,Traversal,PartyScaling,Campaign}.
