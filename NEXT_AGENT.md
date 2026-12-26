# Handoff for the next agent (Gemini / ChatGPT), 26 December 2026

Read `AGENTS.md` first, then this file. `Docs/ARCHITECTURE_NOTES.md` has the details ("Campaign Maps", "Boss Encounters").

## What the player asked for (their words)
> make the portal more fitting to the enviorment in terms of colors and looks, there are a few bugs with the word generation where objects like trees and stuff act like they have no physical form and i can pass through them, another thing is i can fall to a valley between stuff and be stuck there, and the last thing is i want to change complelty the first boss his attack are boring , his looks , hes too weak and the stun is weird just create a new boss totally involve some cool mechanics and make him hard

Earlier wishes that still apply: big, varied, mountainous maps like Risk of Rain 2; the portal is in a random place and nothing may reveal it; everything must work in co-op.

## Where the work is
- Real project: `/home/gilad/Projects/Duck` (branch `main`). Only open this one in Unreal.
- Branch `wip/fox-portal-world` (local, not pushed): the combined, committed work.
- `Saved/worktrees/maps*`: temporary git worktrees. `maps` is the combined copy, `maps-terrain` holds the solid-scenery and valley work.

## Current state
| Part | State |
|---|---|
| Fox boss (Sorrel, stage 1) | Installed in the real project, not committed there |
| Portal look per stage | Installed, not committed |
| Solid trees, rocks and pillars on mountains | Installed, not committed (only the `bSolid` change in `DuckRegionDressing.cpp`) |
| Valleys you cannot get out of | **NOT installed.** Unfinished in `Saved/worktrees/maps-terrain`, commit `80ff967` |

**Tests on the combined copy:** `FoxBoss`, `BossPressure`, `PortalVisuals`, `Traversal`, `Terrain` and all four co-op tests pass (the first three ran before the solid-tree change). Two fail:
- `Duck.Campaign`: "SM_CragPeak instance ... failed chest-height solid collision sweep" at stages 2-4, for crags high on mountains that are now solid. `Duck.Scenery` in `maps-terrain` finds the same kind solid, so the sample point may be wrong. Unproven: walk into those crags to settle it.
- `Duck.PartyScaling`: "Illusions for four to be 7, but it was 6". Either the expected number or the placement of illusions in the arena is wrong.

**The fox:** code in `Boss/DuckFoxBoss`, `DuckFoxMirage`, `DuckFoxMark`, `DuckFoxRigComponent`. Dash, claws, pounce, foxfire fan, tail slam (phase 2), fire ring (phase 3), illusions at 66% and 33%. Health 7600, attack 50, speed 700. Stuns only delay the fox 0.4 s, at most every 7 s. A test bot without relics won in 75 s (Aegis), 84.5 s (Strider) and 32.9 s (UmbraBlade, too fast: look at that hero's damage first). PyreSeer and VerdantWarden not measured: `Duck.FoxDuel` with `-DuckHero=2` and `4`. One illusion phase once lasted 21.8 s instead of about 12; look for "Fox dash held up" in the log. The pylon class and barrier are gone.
Bosses 2-5 have 2685-4095 base health, far less than the fox. Suggested start: about 3x, then measure.

**The unfinished valley work (`80ff967`):** `FDuckRegion::FillBasins` turns closed basins into ramps, `FindExits` and `CanLeave` find ways out, `IsCaught` in `DuckPlayerCharacter.cpp` and `UDuckPathfinder::CanGetOut` do the rescue. Last results: `Scenery` passes; `Terrain`, `Traversal` and `WayOut` fail. Open problems:
- A hero wedged between two slabs is never freed ("freed after -1.0 s"). Log the movement mode first.
- The rescue may move players who are fine on ledges ("left alone to be 0, but it was 1").
- `Terrain` reported ground without a way out on many seeds, probably beaches under cliffs.
- Nobody checked that the roads stayed intact. In an earlier run 53 of 570 heroes dropped at random did not get home in time.
- Until this lands, the older rescue still applies: about 6 s in a pit, only when standing on the ground.
- Its `DuckRegionDressing.cpp` also makes roots, arena braziers and the start shrine solid. Check the fox's dashes against the braziers.

## What to do next, in order
1. **Solid scenery and valleys.** Mountain trees and rocks are done. Finish the valleys and the rest in `Saved/worktrees/maps-terrain`, merge into `maps`, test, then install. Goals:
   - Everything a player can reach and expects to be solid blocks them. Cause of the bug: `DuckRegionDressing.cpp` built `HighTree`, `HighMaple`, `HighCrag`, `HighAccent` and `Root` with `bSolid=false`.
   - No closed valleys: every land cell needs a way out on foot (`FDuckRegion`, after the reachable flood). The rescue in `ADuckPlayerCharacter::UpdateFallRescue` is only the fallback. It must also work when wedged and still in falling mode, and never move a player who is fine.
   - Map generation must give the same result on Windows and Linux: never two random stream calls in one argument list.
2. **Co-op look at the fox and portals:** the co-op tests pass, but nobody has yet checked that a guest sees the fox's poses, illusions and the per-stage portals.
3. **Play the fox fight** and tune `[Boss.Sorrel]` in `Config/Balance/Enemies.ini`. Then compare bosses 2-5: they may now be easier than the first boss.
4. **Polish:** a paw slides at a trot (`Duck.FoxLooks` fails: 6.6 cm, limit 3); the Moonlit Cliffs portal is still very purple; nobody has listened to `SFX_FoxHowl`, `SFX_FoxFire`, `SFX_FoxVanish`.
5. **Late stages** may feel harder since the maps grew, because threat rises with time (`ThreatPerMinute`). Not tuned.
6. Update `Docs/ARCHITECTURE_NOTES.md` and `lore.md` where they still describe the Prism Warden.

## How to build and test (Linux)
- Close Unreal first. Build: see `AGENTS.md`; add `-NoHotReload -NoHotReloadFromIDE`.
- `Saved/worktrees/build.sh <project dir>` builds. `Saved/worktrees/suite.sh Duck.X Duck.Y` runs tests three at a time, each in its own game; run it from the project folder. Results and screenshots: `Saved/DuckQA/<id>/`.
- Useful tests: `Duck.FoxBoss`, `Duck.BossPressure`, `Duck.PortalVisuals`, `Duck.Terrain`, `Duck.Traversal`, `Duck.PartyScaling`, `Duck.Campaign`, and `coop.py`.
- Known failures from before this work: `Duck.RunSummary` (damage 19 instead of 25) and `Duck.HeroKits` (punch distance, some runs). Not investigated. `Duck.Highlands` must be run as `Duck.Highlands.Opening` and `Duck.Highlands.Patrol` separately.

## Rules the player cares about
- Do not delete `Source/Duck` or `Content/Duck`, and ask before installs or hard resets. Commit and push only when asked.
- Ask the player to close Unreal before building in the real project.
- Friends need the same version for co-op. Alon also pushes to `main`: run `git fetch` before working.
