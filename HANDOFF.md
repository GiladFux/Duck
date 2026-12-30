# Duck Handoff
**2026-12-26** | `main` (`b0a680d`) | UE 5.9.0 | Linux | 5 champions, 5 stages.
[AGENTS](AGENTS.md) | [QA](Tools/qa/README.md) | [Arch](Docs/ARCHITECTURE_NOTES.md) | [Log](Tools/qa/IMPROVEMENTS.md)

## Merged State (main, Steps 1-3 complete)
- **Step 1 (bebb5d4) Scenery & valleys:** Solid trees/rocks/pillars/roots/braziers/shrine (DuckRegionDressing.cpp); FillBasins ramps/dry-corner lift keeping roads + CRCs; server IsCaught wedge/pen rescue; cart footprints & pathfinder cache reset.
- **Step 2 (1ae45b3) Portals & guest fox:** 5 environment-matched random portals; exact-instance cave-tooth sweeps (Duck.Campaign); shop reachability check; replicated fox look + `coop.py --visuals`.
- **Step 3 (b0a680d) Sorrel & Bosses 2-5:** Sorrel replaces Prism Warden (Boss/DuckFox*); capsule-matched brazier/pier dashes (ClearPath, graze-steer, monotonic FDash), vermilion telegraphs, tuned Claw/Tail Slam/Pounce; replicated Masquerade dusk-stone stage + shadow spotlight (ADuckFoxMark::Stage); Bosses 2-5 stats + parity (85% slow floor, 0.35s stun-cleanse/7s CD, phase-gate clamp); Duck.BossDuel.

- **Step 4 Minibosses, difficulty, achievements:** 4 minibosses (Enemies/DuckMiniboss*, acts replicated; own director timer, `[Minibosses]` in Stages.ini; meshes from Tools/blender/build_minibosses.py); Easy/Normal/Hard (`[Difficulty.*]` in Progression.ini, host only, `DuckScaling::DifficultyRules`); 21 multi-run achievements with lifetime totals (Docs/SKINS.md); hero moves stepped at 1/60 s; steering probes see carts (Traversal fixed); Vex nerfed (FoxDuel ~60 s); RunSummary, HeroKits and moth-outrun tests repaired.

- **Maps from rock, 2026-12-29 (read [Docs/MAPS.md](Docs/MAPS.md) before touching a map):** every map of a run is now a solid 3D land (`FDuckRock`: `Stage/DuckRock*.cpp`, `DuckRegionRock.cpp`, `DuckSceneryHalls.cpp`): overhangs, great halls, floors above floors, one kind of land per stage. Every floor is a node of the pathfinder. **A place needs its height**: `SampleNear`, `IsReachable(FVector)`, `FloorUnder`, never only XY. Test: `Duck.RockMap` (`-DuckShots`, `-DuckLand`, `-DuckChapter=N`, `-DuckSeed=N`). `DuckRegionWild.cpp` and what only it uses is no longer played.

- **Older maps (played with `[R] OLD MAPS (TEST)`):** 5 stages x 3 drawn variants (`Stage/DuckRegionPlans.cpp`); hills with a long road and short ledges, a second floor (islands, bridges, ramparts), jump pads, chests on high places first (`PlaceHigh`); pathfinder and spawns know both floors. From 2026-12-27 to 29 every stage of a run was invented by `DuckRegionWild.cpp` with an outline of its own; `[R] OLD MAPS (TEST)` plays the drawings, no achievements. Since 2026-12-28 the ground itself has levels in the way of its stage, blocks of rock with caves, slopes, three map sizes and one great climb per map, 50-90 m from the lowest to the highest clearing (`RaiseHubs`, `DuckRegionLay.cpp`), and big things in open country (`DuckSceneryOpen.cpp`). Never measure a stage from its middle: `FDuckRegion::Inland`, `PickLand`, `ADuckWorldBuilder::IsOnStage`.

- **Places (read Docs/MAPS.md):** `DuckRegionPlaces.cpp` divides a map into places; `DuckRegionRelief.cpp` shapes their ground; `DuckDresser` holds the placing tools; `DuckSceneryHighlands.cpp` (stages 1, 2, invented maps) and `DuckSceneryDeep.cpp` (3-5) hold the set pieces. `Duck.Places` checks that things stand in groups and nowhere they block; `-DuckShots` takes pictures. `Duck.FrameCost` measures drawing.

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
- Pre-campaign 2026-12-14 highlands.py/--patrols/package.py (456/456 cooked) passed; not re-run.

## Open Items
1. **Balance to try with people:** minibosses (2300-2600 HP, one per 75-110 s) on stages 2-5 and as elites, Easy/Hard, achievement run counts (estimates).
2. **Achievement loophole:** F6 keeps gear and counts as a new run, so commander totals can be farmed. Owner's call.
3. **Pre-existing warnings/flakes:** VSM non-Nanite overflow (Sanctum), LogNetPlayerMovement base warnings on co-op stage jumps.
4. **Untested:** Windows, post-campaign package.py, live 2-4P multi-PC co-op ([Party] Progression.ini), human play/audio mix (-NoSound QA).

## Next Steps
- **Step 5 (Polish):** Fix fox trot paw slide (Duck.FoxLooks 6.6 vs 3 cm); tone down purple Moonlit Cliffs portal; review SFX_FoxHowl/Fire/Vanish.
- **Step 6 (Pacing):** Tune ThreatPerMinute for larger mountainous stages.
- **Step 7 (Lore/docs):** Clean remaining Prism Warden refs in Docs/ARCHITECTURE_NOTES.md & lore.md.

## Notes
- `git fetch` first (Alon pushes main); ask user to close Unreal before building in main; commit/push only when asked; co-op needs matching builds.
- Run Highlands.Opening & Highlands.Patrol separately; campaign tests: Duck.{RockMap,Places,FoxBoss,BossDuel,BossPressure,PortalVisuals,Terrain,HighGround,WildMap,Scenery,WayOut,Traversal,PartyScaling,Campaign,Enemies,Minibosses,Difficulty,Profile}.
