# Duck Handoff
**2027-01-01** | `main` (base `3eaa3dd`) | UE 5.9.0 | Linux | 5 champions, 5 stages.
[AGENTS](AGENTS.md) | [QA](Tools/qa/README.md) | [Arch](Docs/ARCHITECTURE_NOTES.md) | [Log](Tools/qa/IMPROVEMENTS.md)

## January 1, late: GUI pass (base a29f474)
Layout, hierarchy and movement of every screen, sandbox **Fight boss**. Details, checks and open points: first entry of Tools/qa/IMPROVEMENTS.md. New screens: use `Ease`/`Arrive` (DuckHUD.h) and `DuckHUDMenuKit.h`, smallest lettering 13 units, no boxes in boxes. First open point: does the Haven race depend on the frame rate above 90 fps?

## January 1 follow-up — Arena 4 Lava Forge, boss/shadow/snow fixes, co-op bosses & Carved Slate GUI

All work is uncommitted in the main checkout (base `3eaa3dd`). Do not merge or push `Saved/worktrees` or `/tmp` snapshots. The older `NEXT_AGENT.md` is historical.

- **Veil >100 FPS livelock & distinct boss attacks:** Replaced the `FMath::Max(Entrance, .01f)` livelock in `ADuckDuelBoss::TickFight` (`DuckDuelBoss.h/.cpp`) with `bEnteringPhase`, fixing permanent soft-locks at >100 FPS across Rook, Veil, Caldera, and Malcor. Anchored Malcor's Phase 3 Shade (`TickShade`/`Perch`/`EndDuet` in `DuckCrowKing.cpp`) to a forward flank wedge when targeting the same player, synced `SetCrowned(this)` in `BeginPhase(3)`, fixed Rook `Spit` flank perpendicular spread (`DuckGlacierRook.cpp`), and removed ~1,500 lines of unused `EDuckBossMove` legacy spell code from `DuckBossCharacter.h/.cpp`.
- **Stage 4 Lava Forge & Arena 2 Snow:** Added `BuildLavaForge()` (`DuckArenas.cpp`, `DuckArena.h`, `DuckWorldBuilder.h`, `HasOwnArena(4) = true`) with 10 Blender meshes (`Tools/blender/build_arenas.py`, `arena_palette.py`, `Tools/unreal/import_arenas.py`): `EXACT`-collision basalt floor with 15 m / 42 m sunken ring channels (`-80 cm`), 4 diagonal spokes, 4 cardinal bridges, walkable islands, anvils, iron duck head furnace + molten pour behind the exit, catenary foundry chains, rising embers (`MI_ArenaEmbers`), and rising `ForgeLava` (`-105` -> `-50` -> `-12 cm`) driving `IsArenaDeadly`. Fixed `M_ArenaSnow` & `M_ArenaWater` in `Tools/unreal/import_arenas.py` (`ActorPositionWS` -> `ObjectPositionWS`, `WorldPos` for banner sway), making Arena 2 snow & blizzard visible.
- **VSM overflow eliminated (CSM):** Switched `Config/DefaultEngine.ini` to `r.Shadow.Virtual.Enable=0` (all Duck meshes & procedural terrain are non-Nanite) and disabled shadow casting on massive non-Nanite floor/backdrop/WPO arena pieces (`DuckWorldBuilder.cpp`, `DuckArenas.cpp`, `DuckMoonDial.cpp`). Verified 0 VSM/Overflow warnings and razor-sharp CSM shadows on Sorrel's Masquerade and Veil's Moon Dial.
- **Guest-side co-op boss verification:** Added `--bosses` (`-DuckCoopBosses`) to `Tools/qa/coop.py` and `DuckCoopTest.cpp` verifying Stages 2–5 on Host + Guest (Rook Spit multi-player targeting, Veil Moon Dial act parity, Caldera boulders & Lava Forge deadly parity, Malcor split/crown swap/separate targets/Dawn). Fixed a pre-existing worldgen timestamp race in `DuckDifficultyTest.cpp`.
- **Carved Slate & Burnished Brass GUI (`Source/Duck/UI/**`):** Replaced the flat 2007 bottle-green rectangular boards with 45° chamfered octagonal stone-slate plaques (`DuckHudGeom`), soft drop shadows, top-lit bevels, brass-ruled headers, beveled health/barrier/XP/boss bars, sleek dark-slate ability keycaps, and a left-scrim aligned Main Menu across all 12+ screens.
- Check the latest entry in `Tools/qa/IMPROVEMENTS.md` for all verified QA IDs, captures, and rollback instructions. Run tests from repo root with `bash Saved/worktrees/tests.sh <Test>` (or `X="-nullrhi"` / `X="-DuckStage=4 -DuckShots"`), checking exact `Test Completed. Result={...}` lines.

## January 1 distinct boss attacks (earlier pass, kept)
- Rook keeps the direct charge; four Spit volleys target living players plus two randomized flanks. Caldera sends eruptions toward a locked crater. Sorrel's Ember Bloom bounds sideways and detonates three warnings.
- Veil's approach takes 0.27 s; `DuckMoonDial.cpp` switches halves -> quadrants (66%) -> three light pools (33%) with fixed boundaries per act, plus Orbit, blink backhand, and Eclipse.
- Malcor opens with three converging flocks; king presses with his blade while his double perches and fires at its own target; regular Lunge became a sidestepping volley.

## Boss pacing, January 1

The boss branch is already merged through `dea550e`. Work in the main checkout. The boss section of the architecture notes describes the live classes. Use K for the boss fight and L for loot in the development build.

- Tune the opening delay and recovery per boss with `RecoveryScale` in `Config/Balance/Enemies.ini`. Veil now closes during her two teaching casts. Malcor skips a missing second feather and can repeat a move when all alternatives are unavailable.
- Malcor splits at 45% health. The double appears about 11 m away in open space. The crown changes hands after two paired attacks. The throw takes 0.4 s and neither body can be hit during the 0.55 s flight. At 18%, the four beams now light during a 2.05 s transition.
- Remaining work from the earlier boss handoff (guest-side verification, Veil dial/moves, Arena 4 Lava Forge, Arena 2 snow visibility, Malcor Phase 3 offscreen flanking, and VSM shadow queue overflow) is now implemented and verified in Linux scripted + local co-op QA; human playtesting, multi-PC co-op, audio mix, and packaged builds remain untested.

## Earlier merged state (December 26)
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
2. **Achievement loophole (closed 2026-12-31):** F6/"Try again" starts a clean run like Embark.
3. **Pre-existing warnings/flakes:** VSM non-Nanite overflow (Sanctum), LogNetPlayerMovement base warnings on co-op stage jumps.
4. **Untested:** Windows, post-campaign package.py, live 2-4P multi-PC co-op ([Party] Progression.ini), human play/audio mix (-NoSound QA).

## Next Steps
- **Step 5 (Polish):** Fix fox trot paw slide (Duck.FoxLooks 6.6 vs 3 cm); tone down purple Moonlit Cliffs portal; review SFX_FoxHowl/Fire/Vanish.
- **Step 6 (Pacing):** Tune ThreatPerMinute for larger mountainous stages.
- **Step 7 (Lore/docs):** Clean remaining Prism Warden refs in Docs/ARCHITECTURE_NOTES.md & lore.md.

## Notes
- `git fetch` first (Alon pushes main); ask user to close Unreal before building in main; commit/push only when asked; co-op needs matching builds.
- Run Highlands.Opening & Highlands.Patrol separately; campaign tests: Duck.{RockMap,Places,FoxBoss,BossDuel,BossPressure,PortalVisuals,Terrain,HighGround,WildMap,Scenery,WayOut,Traversal,PartyScaling,Campaign,Enemies,Minibosses,Difficulty,Profile}.
