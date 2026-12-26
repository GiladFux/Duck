# Handoff for the next agent (Gemini / ChatGPT), 26 December 2026

Read `AGENTS.md` first, then this file. `Docs/ARCHITECTURE_NOTES.md` has the details ("Campaign Maps", "Boss Encounters").

## What the player asked for (their words)
> make the portal more fitting to the enviorment in terms of colors and looks, there are a few bugs with the word generation where objects like trees and stuff act like they have no physical form and i can pass through them, another thing is i can fall to a valley between stuff and be stuck there, and the last thing is i want to change complelty the first boss his attack are boring , his looks , hes too weak and the stun is weird just create a new boss totally involve some cool mechanics and make him hard

Earlier wishes that still apply: big, varied, mountainous maps like Risk of Rain 2; the portal is in a random place and nothing may reveal it; everything must work in co-op.

## Where the work is
- Real project: `/home/gilad/Projects/Duck` (branch `main`). Leave it alone. Ask the player to close Unreal before building there.
- Branch `wip/fox-portal-world` (local, not pushed): the combined, committed work before the valley fix (8303596).
- `Saved/worktrees/maps*`: the player authorized work only in `maps`. Its local branch is `wip/valley-fix`, step 1 checkpoint `bebb5d4`, original rollback `a632856`. The step 1 commit includes the changes from `maps-terrain` commit `80ff967` and further repairs. Preserve the working tree. Do not install, push or start step 3 without the player’s reply.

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

## Progress and next steps (wait for permission before step 3)
1. **Solid scenery and valleys.** Keep the changes in `Saved/worktrees/maps` only. Wait for the player before further work. Goals:
   - Everything a player can reach and expects to be solid blocks them. Cause of the bug: `DuckRegionDressing.cpp` built `HighTree`, `HighMaple`, `HighCrag`, `HighAccent` and `Root` with `bSolid=false`.
   - No closed valleys: every land cell needs a way out on foot (`FDuckRegion`, after the reachable flood). The rescue in `ADuckPlayerCharacter::UpdateFallRescue` is only the fallback. It must also work when wedged and still in falling mode, and never move a player who is fine.
   - Map generation must give the same result on Windows and Linux: never two random stream calls in one argument list.
2. **Guest fox and portal visuals.** Completed above.
3. **Play the fox fight** and tune `[Boss.Sorrel]` in `Config/Balance/Enemies.ini`. Then compare bosses 2-5: they may now be easier than the first boss.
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
