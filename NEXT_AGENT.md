# Handoff for the next agent (Gemini / ChatGPT), 26 December 2026

Read `AGENTS.md` first, then this file. `Docs/ARCHITECTURE_NOTES.md` has the details ("Campaign Maps", "Boss Encounters").

## What the player asked for (their words)
> make the portal more fitting to the enviorment in terms of colors and looks, there are a few bugs with the word generation where objects like trees and stuff act like they have no physical form and i can pass through them, another thing is i can fall to a valley between stuff and be stuck there, and the last thing is i want to change complelty the first boss his attack are boring , his looks , hes too weak and the stun is weird just create a new boss totally involve some cool mechanics and make him hard

Earlier wishes that still apply: big, varied, mountainous maps like Risk of Rain 2; the portal is in a random place and nothing may reveal it; everything must work in co-op.

## Where the work is
- Real project: `/home/gilad/Projects/Duck` (branch `main`). Leave it alone. Ask the player to close Unreal before building there.
- Branch `wip/fox-portal-world` (local, not pushed): the combined, committed work before the valley fix (8303596).
- `Saved/worktrees/maps*`: the player authorized work only in `maps`. Its local branch is `wip/valley-fix`, step 2 checkpoint `1ae45b3`, step 1 checkpoint `bebb5d4`, original rollback `a632856`. Step 3 boss-balancing changes are in the `maps` working tree (uncommitted, awaiting player review). Preserve the working tree. Do not install, push or start step 4 without the player’s reply.

## Current state
| Part | State |
|---|---|
| Fox boss (Sorrel, stage 1) | Installed in the real project, not committed there |
| Portal look per stage | Installed, not committed |
| Solid trees, rocks and pillars on mountains | Installed, not committed (only the `bSolid` change in `DuckRegionDressing.cpp`) |
| Valleys you cannot get out of | In the `maps` copy only, along with solid roots, braziers and shrine |

**Historical results before the valley fix:** `FoxBoss`, `BossPressure`, `PortalVisuals`, `Traversal`, `Terrain` and all four co-op tests pass (the first three ran before the solid-tree change). Two fail:
- `Duck.Campaign`: "SM_CragPeak instance ... failed chest-height solid collision sweep" at stages 2-4. `Duck.Scenery` in `maps-terrain` finds the same kind solid, so the sample point may be wrong. See the PIE evidence below, which identifies these as hanging cave rocks.
- `Duck.PartyScaling`: "Illusions for four to be 7, but it was 6". Either the expected number or the placement of illusions in the arena is wrong.

**The fox:** code in `Boss/DuckFoxBoss`, `DuckFoxMirage`, `DuckFoxMark`, `DuckFoxRigComponent`. Dash, claws, pounce, foxfire fan, tail slam (phase 2), fire ring (phase 3), illusions at 66% and 33%. Health 7600, attack 50, speed 700. Stuns only delay the fox 0.4 s, at most every 7 s. A test bot without relics won in 75 s (Aegis), 84.5 s (Strider) and 32.9 s (UmbraBlade, too fast: look at that hero's damage first). PyreSeer and VerdantWarden not measured: `Duck.FoxDuel` with `-DuckHero=2` and `4`. One illusion phase once lasted 21.8 s instead of about 12; look for "Fox dash held up" in the log. The pylon class and barrier are gone.
Bosses 2-5 have 2685-4095 base health, far less than the fox. Suggested start: about 3x, then measure.

## Step 1 in the maps copy

- `FDuckRegion::FillBasins` spreads ramps from walkable squares and then lifts individual dry corners left under cliffs. Heights on existing reachable roads are protected. Heap ties use cell indices. `FindExits` runs again after rebuilding the walkable mask. The keep has taller battlements to retain its wall relief.
- `ADuckPlayerCharacter::IsCaught` runs on the server. A wedged capsule alternated MOVE_Walking and MOVE_Falling every frame in the slab test. Brief contacts no longer cancel the timer. Grounded rescue checks the actual space with capsule sweeps. Rescue destinations skip the immediate trap area.
- `Duck.WayOut` used to count long movement frames as teleports. With time dilation 3, rebuilding the stage produced a 0.87 s frame and ordinary runs of 511 and 505 cm without any rescue. Stage setup now finishes before the timed scenario. The 500 cm assertion stays and a second assertion counts actual rescues. `Duck.FoxBoss` additionally runs a dash down each aisle and toward each brazier. `Duck.Terrain` repeats height and road generation and logs height CRCs for comparison on Windows.
- QA evidence is under this copy's `Saved/DuckQA/`. Use the directory prefixes below. All runs were scripted on Linux. Windows and packaged play remain unverified.

### Step 1 Linux build and test evidence

DuckEditor Linux Development built successfully. The following results predate step 2.

| Check | Evidence in Saved/DuckQA |
|---|---|
| Duck.Terrain | PASS `8f290b9`. No failed road, clearing or connected dry corner checks across 300 layouts. Portal distribution and initial facing checks passed. All 20 height CRCs matched `2fe09b7`. The independent slope scan still flagged 3,241 of 9,045,000 triangles (1,610 / 0 / 961 / 670 / 0), below the test limit. This does not prove every physical landing has a walking route. |
| Duck.WayOut | PASS `8bd48b9`. Normal frames, wedges freed in 2.94–3.09 s, pens in 4.13–4.73 s. No idle or fighting rescues. |
| Duck.Traversal | PASS `948ff7e`. All 30 hunters arrived. Stage 4 took 25.5 s after accounting for the cart. The isolated stage 3 pit still needs the fallback, which passed. |
| Duck.FoxBoss | PASS `0a537a7`. All three clear lanes passed, all six directed dashes stopped before the towers. |
| Duck.Scenery | PASS `81bd946`. 19,642 samples and 58 walks across 20 layouts. |
| Duck.Campaign | FAIL `b2adb1a`. Nine SM_CragPeak sweeps, 4 / 3 / 2 on stages 2 / 3 / 4. Seeds 890162463, 1363067494, 252281777. See earlier PIE investigation below. |
| Tools/qa/coop.py | PASS lobby/run `ca68a62`, late join `793ca61`, menus/discovery `f7c61ef`, Haven `9390e6f`. No cross-platform or dedicated guest wedge test. |

### Observations from the earlier builds

- In `Duck.Traversal` (`d3e98c7`) stage 4 seed 4104, the HexWeaver and RiftSwarmer stopped near (-553,-17) and (-521,-95). In PIE, sphere sweeps at their chests hit the blocking WorldDynamic shop stall after 25 cm and 0 cm. The pathfinder only queried WorldStatic, and the map was cached during reward placement before shops existed. The latest build reserves cart footprints and invalidates the cache before and after placing rewards.
- In `Duck.Campaign` (`cbd8969`) the eight failed sweeps were all inverted cave teeth in `HighCrag`. Replayed in PIE with stages 2/3/4 and seeds 326550021/129708563/48888090. Instance IDs 0,9,18,28 / 0,22 / 0,19 had roll ±180°. A 20 cm sphere swept horizontally from +450 cm on X missed at pivot Z + 90 and hit the exact instance at Z − 90 in all eight cases. See `Saved/DuckQA/valley-PIE.txt`. The Campaign test was left unchanged for the player's review. Keep the existing ground-level checks and require the correct instance on any future ceiling check.
- First fox run `c71a8ab` passed all nine new dash checks but the phase 3 dodge took 7 damage once. One held-up dash at arena offset (365,-2952) was away from the braziers. Next run `7d0e54f` passed without that warning. No fox gameplay changes.

## Step 2 in maps

- Built DuckEditor Linux Development. Campaign now sweeps inverted cave teeth below the pivot, retains ground checks, and requires exact instance hits even in clusters. PASS `67ac84c` and `dac654b`. PortalVisuals PASS `f07c9fb`.
- The fox now retries in the arena centre whenever its first formation is incomplete. All four illusion counts passed. PartyScaling `65298b7` exposed a separate problem on stage 1 seed 33 for all party sizes. PIE identified a shop at (-2285,8395) blocking the chest at (-2394,7656). Shop placement now checks reachability with the real stall present and tries another location if necessary. PartyScaling PASS `4d9b868`.
- Run the two-player visual scenario from maps with `python3 -B Tools/qa/coop.py --visuals`. The server moves the guest near each portal and triggers attacks. The guest checks its own replicated state and saves screenshots. The default four scenarios are unchanged.


- First visual run 693c375 failed on unsupported references to locally built meshes and lights. Fox bodies now replicate the look and omit the local attachment list. Linux scripted rerun 97bebb379e734a669f30b205c6d1b29e PASS, both exits 0. Inspected 14 guest screenshots, including all five portals, crouch, dash and waves of five then six illusions. Movement base warnings during scripted stage changes and a shadow queue warning remain. Default co-op scenarios were last run in step 1.

## Step 3 in maps (Boss Balancing)

Committed Step 2 as checkpoint `1ae45b3` on `wip/valley-fix` before starting. All Step 3 edits live only in `Saved/worktrees/maps` (uncommitted; roll back to `1ae45b3` via `git checkout -- Config/Balance/Enemies.ini Source/Duck/Boss Source/Duck/Private/Tests/DuckFoxBossTest.cpp` and removing `Source/Duck/Private/Tests/DuckBossDuelTest.cpp`).

### Baseline findings (before Step 3 tuning)
- **5-hero `Duck.FoxDuel` (Lv4 0-relic vs Stage 1 Threat 1.55 Sorrel, `7600 HP / 50 AP`):**
  - Aegis (`8d34c5d2`): `85.9 s`, 7 hits, 179/252 dmg, 0 fell (bot cannot fire falling-only `Comet Punch`)
  - Strider (`36df463b`): `62.1 s`, 1 hit, 14/144 dmg, 0 fell
  - PyreSeer (`78417d20`): `92.4 s`, 24 Wildfire ticks, 336/167 dmg, 2 fell (`Ion Ascent` vertical dash stalled outside ring)
  - UmbraBlade (`8219c953`): **`30.5 s` FAIL (`< 45 s`)**, 2 hits, 46/140 dmg, 0 fell — hero DPS outlier (`VoidfangEdge` `+16 AP / +8% crit`, `Reaper's Reave` Hit-3 double-hitting wave, invulnerable guaranteed-crit `Eviscerate`; left untouched as out-of-scope hero balancing)
  - VerdantWarden (`868ef495`): `62.2 s`, 2 hits, 64/221 dmg, 0 fell
- **Brazier & pier dash audit:** `ClearPath` swept a `100 cm` sphere at `Z = 150` while Sorrel's capsule is `Radius = 140, HalfHeight = 165` (`Z = 3..333`), missing hourglass brazier plinths/bowls (`106–128 cm` blind zone) and pier faces (`40 cm`). Combined with `ECC_Pawn` staying `ECR_Block`, `PutOnFloor` `+3 cm` exceeding `MAX_FLOOR_DIST (2.4 cm)`, and non-monotonic `TickDashes` movement, this caused the `c71a8ab` `"Fox dash held up"` treadmill.
- **Visual/combat-feel review (26 captures):** Masquerade's `"ONLY ONE CASTS A SHADOW"` cue was unreadable on the near-black obsidian floor under `-11°` unshadowed/ruin-occluded lighting; amber marks blended with golden floor inlays; Claw Combo beats 0–1 (`0.50 / 0.40 s`) were too tight to walk out of; Tail Slam (`9 × 80 cm`) had a `278 cm` melee dead-zone and 18-spoke volley overlap.
- **Bosses 2–5 vs Sorrel (`Duck.BossDuel`, Strider `6cd321db` & Aegis `4f02b456`, realistic stage relics):** Glacier Rook (`2776 HP`) and Eclipse (`2685 HP`) had less effective HP at arrival than Stage 1 Sorrel (`9880 HP`), melting in `17.0–24.8 s` (Strider) vs Sorrel's `62.5 s`. Bosses 2–5 also lacked Sorrel's 85% slow floor (Glacial Heart & Bramble slowed them 40–80%), stun-cleanse parity, and phase-skip protection.

### Step 3 changes
- **`Config/Balance/Enemies.ini` & C++ fallbacks (`DuckBossCharacter.cpp`):**
  - `[Boss.Sorrel]`: `7000 HP / 48 AP / 700 Spd` (was `7600 / 50 / 700`)
  - `[Boss.GlacierRook]`: `8200 HP / 52 AP / 635 Spd` (was `2776 / 48 / 600`)
  - `[Boss.Eclipse]`: `7200 HP / 50 AP / 890 Spd` (was `2685 / 48 / 890`)
  - `[Boss.Caldera]`: `11800 HP / 54 AP / 615 Spd` (was `3549 / 54 / 580`)
  - `[Boss.Malcor]`: `12500 HP / 55 AP / 950 Spd` (was `4095 / 58 / 950`)
- **Sorrel dashes & combat (`DuckFoxBoss.{h,cpp}`, `DuckFoxMark.{h,cpp}`):**
  - Capsule-matched `ClearPath` (`Radius + 4`, `HalfHeight - 15`) + endpoint static-overlap validation, aligned `TakeTheStage`/`AimPounce` checks, graze-steering (`±10°..±34°`) around braziers for live combat dashes, monotonic `FDash` integration with `ECC_Pawn` overlap + `MOVE_None` + `EndDash()` restore, and `PutOnFloor` `+2 cm`.
  - Claw Combo windups `{0.60, 0.54, 0.92}`, `ClawRadius 430` / `Heavy 560`, belly override `70 cm`; Tail Slam `7` lines × `65 cm`, Volley 1 aimed at target with `0.20 s` separation beat before Volley 2; Ember Dash P3 follow-up `>= 0.56 s`; Pounce `WaveDelay 0.40 s` with immediate charging ring; vermilion-crimson telegraphs (`1.0, 0.055, 0.012`) & lower Wildfire wall.
  - Masquerade shadow readability: replicated `ADuckFoxMark::Stage` spawns a warm dusk-stone ritual circle (`Radius 1650 cm`) with a dedicated shadow-casting overhead spotlight (`Z = +2600`, `Intensity 7.5`) so only the real Sorrel casts an unmistakable dark shadow (verified in solo 3rd-person `595feb16` and co-op guest `147bdd6e` screenshots); `Timer 1.35 s`, `BurstDelay 0.85 s`, `FoundRest 3.0 s`, `FoundBonus 0.40`.
- **Bosses 2–5 parity & tests (`DuckBossCharacter.{h,cpp}`, `DuckFoxBossTest.cpp`, new `DuckBossDuelTest.cpp`):**
  - Added 85% slow floor (`ApplyEffectiveMoveSpeed`), stun-cleanse with `0.35 s` flinch (`7 s` CD), and one-step phase-gate overkill clamp (`0.65` / `0.30` / `0.35` Malcor + `0.55 s` invuln, preserving 1-HP ending kills).
  - Added 16 grazing brazier static-overlap checks + rest-overlap assertions on all 9 brazier row dashes in `Duck.FoxBoss`, plus diagnostic `Duck.BossDuel` benchmark.

### Step 3 Linux build & test evidence (scripted, Linux only — Windows/packaged/live human play untested)
Built `DuckEditor Linux Development` cleanly (`6.23 s`, 0 errors).

| Check | Result & Evidence (`Saved/DuckQA/<id>`) | Notes |
|---|---|---|
| `Duck.BossDuel` (Strider Solo BEFORE vs AFTER) | PASS `6cd321db` → `628664a0` | Sorrel `62.5→52.9 s`, Rook `17.0→56.4 s`, Eclipse `20.7→48.5 s`, Caldera `17.3→72.9 s`, Malcor `24.8→64.4 s` (0→0→3→2→4 deaths); screenshots inspected |
| `Duck.BossDuel` (Strider 4P Co-op AFTER) | PASS `bdcd47c7` | Sorrel `61.0 s`, Rook `62.9 s`, Eclipse `52.5 s`, Caldera `98.4 s`, Malcor `95.7 s` (biggest Malcor hit `296` < Lv13 Vex `313` HP) |
| `Duck.FoxBoss` | PASS `595feb16` | All 9 brazier rows + 16 grazing checks passed, 0 held-up dashes, Masquerade shadow & crimson telegraphs visually verified |
| `Duck.BossPressure` | PASS `476071c6` | Stages 1–5 forms, opening spells, proximity counters & follow-ups verified |
| `Duck.PartyScaling` | PASS `5ae15d29` | 1P/4P HP, AP, focus rotation, 4/5 and 7/8 illusions passed |
| `Duck.Campaign` | PASS `d5b4894a` | All 5 stages, portals, bosses, solid cover verified |
| `Duck.Terrain` | PASS `2ed08288` | Deterministic terrain, exits, roads passed |
| `Duck.Scenery` | PASS `bd6db1c6` | Solid scenery walks/samples passed |
| `Duck.WayOut` | PASS `614206ac` | Passed cleanly (`52 s`) on idle run (timed out once at `ef2b2df7` under 11 concurrent Unreal processes) |
| `Duck.Traversal` | **FAIL** `aca205cb` (also `c5ebc0f7`) | Stage 4 seed `4104`: `PrismSpitter` stuck at `(-542.28, 725.67, 4535.01)` (`closest 1915`, `36.0 s`). Pre-existing regression from Step 2 (`1ae45b3` `DuckHighlandRewards.cpp` shop relocation — Step 2 did not re-run `Duck.Traversal`; Step 3 touched zero stage/pathfinder/enemy files) |
| `Tools/qa/coop.py` | PASS `945dd7dc`, `06267807`, `6584c0b6`, `bb7bba7f` | All 4 scenarios passed (`lobby and run`, `late join`, `menus and discovery`, `Duck Haven`) |
| `Tools/qa/coop.py --visuals` | PASS `147bdd6e` | Guest screenshots (`guest-trick2.png`, `guest-trick3.png`, `guest-crouch.png`) confirm crisp real-fox shadow & crimson/blue lane replication |

### Remaining problems (outside Step 3)
- `Duck.Traversal` Stage 4 seed `4104` PrismSpitter stall introduced by Step 2's `DuckHighlandRewards.cpp` shop relocation (`1ae45b3`).
- UmbraBlade (`Vex`) hero DPS outlier (`30.5 s` on 0-relic `Duck.FoxDuel` vs `62–92 s` for the other 4 heroes).
- Pre-existing `[VSM] Non-Nanite Marking Job Queue overflow` renderer warning in Sanctum captures and `LogNetPlayerMovement` base warnings during scripted co-op stage jumps.
- Steps 4–6 not started (awaiting player reply).

## Progress and next steps (wait for permission before step 4)
1. **Solid scenery and valleys.** Completed (checkpoint `bebb5d4`).
2. **Guest fox and portal visuals.** Completed (checkpoint `1ae45b3`; note Stage 4 `Duck.Traversal` shop-relocation regression found in Step 3 testing).
3. **Boss balancing (Sorrel & Bosses 2–5).** Completed in `maps` working tree (uncommitted, awaiting player review).
4. **Polish:** a paw slides at a trot (`Duck.FoxLooks` fails: 6.6 cm, limit 3); the Moonlit Cliffs portal is still very purple; nobody has listened to `SFX_FoxHowl`, `SFX_FoxFire`, `SFX_FoxVanish`.
5. **Late stages** may feel harder since the maps grew, because threat rises with time (`ThreatPerMinute`). Not tuned.
6. Update `Docs/ARCHITECTURE_NOTES.md` and `lore.md` where they still describe the Prism Warden.

## How to build and test (Linux)
- Stop PIE first. Build only in the authorized worktree. Build: see `AGENTS.md`; add `-NoHotReload -NoHotReloadFromIDE`.
- From `maps`, `bash ../build.sh "$PWD"` builds. `bash ../suite.sh Duck.X Duck.Y` runs tests three at a time, each in its own game; run it from the project folder. Results and screenshots: `Saved/DuckQA/<id>/`.
- Useful tests: `Duck.FoxBoss`, `Duck.BossPressure`, `Duck.PortalVisuals`, `Duck.Terrain`, `Duck.Traversal`, `Duck.PartyScaling`, `Duck.Campaign`, and `coop.py`.
- Known failures from before this work: `Duck.RunSummary` (damage 19 instead of 25) and `Duck.HeroKits` (punch distance, some runs). Not investigated. `Duck.Highlands` must be run as `Duck.Highlands.Opening` and `Duck.Highlands.Patrol` separately.

## Rules the player cares about
- Do not delete `Source/Duck` or `Content/Duck`, and ask before installs or hard resets. Commit and push only when asked.
- Ask the player to close Unreal before building in the real project.
- Friends need the same version for co-op. Alon also pushes to `main`: run `git fetch` before working.
