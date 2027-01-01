# Handoff, 2026-12-27 23:55: rebuilding the maps
Read AGENTS.md, this file, then `Saved/worktrees/LAND.md` (goal, limits, rules) and Docs/MAPS.md.

## What the user wants
Maps like Risk of Rain 2: not flat, not a round disc, no empty areas, no same obstacles side by side, everything placed for a reason. They asked to finish quickly and push, then stopped the workers because usage ran out.

## State
- **GitHub main and the real project: 11ea93b**, built 22:44. Has places, ravines, land bridges. Still the old flat, round land.
- **NOT pushed: branch `wip/land`** (copy `Saved/worktrees/maps-base`). Last built and tested at about 33c65fd. Has:
  - Stage 1 new land: 4 height levels, cliffs, bays, 3 round hills (`DuckRegionLevels.cpp`).
  - 15 buildings to walk into, 3 a stage (`DuckSites.h/.cpp`, `SM_Site_*`, `Tools/blender/build_site_props.py`, test `Duck.Sites` passes on flat ground).
  - Stage 1 scenery round them (`DuckSceneryLand.cpp`), new sea without the dot grid, new checks in `Duck.Places`.
- **Unfinished, last commit of each is WIP, not built or tested:**
  - `wip/l-terrain` (maps-terrain): stages 2 and 4 in levels (c6e8ed7, work in progress), pads kept clear of buildings.
  - `wip/l-scenery` (maps-play): yards and approaches for buildings of all stages, no empty ground on 2-5 (d929834), fuller woods on stage 1.
- Not started: new land for stages 5 and 3.

## Next steps
1. In maps-base: merge wip/l-terrain, then wip/l-scenery. If their WIP commits break, merge c6e8ed7 and d929834 instead.
2. `../build.sh $PWD`, then `../tests.sh Duck.Terrain Duck.Places Duck.Scenery Duck.Traversal Duck.HighGround Duck.WildMap Duck.Campaign` and `python3 -B Tools/qa/coop.py`. If stage 2 or 4 is not fully reachable, turn it back to its old land.
3. Look at pictures (`X="-DuckShots -DuckChapter=1"`), fetch, merge main, push `wip/land:main`.
4. Real project: Unreal closed, `git pull`, build. Alon must pull and rebuild too.
5. Then stages 5 and 3.

## Known faults
- Pads threw heroes into buildings (1-1 Watch, w-1 Abbey, w-3 Watch and Abbey). Fix is in wip/l-terrain, unchecked.
- Stage 1 misses two limits: coast .05-.08 (wanted .10), sight .33-.44 (wanted .50). Do not lower the limits.
- 1-1: 17 gaps (limit 15), one place a hero cannot use. w-2: crag on a way up at 1423,12555. Thin woods on 1-0, 1-1.
- From before, on main: `Duck.Terrain` 5-1 had 495 scenery (wants 500), `Duck.HeroKits` hook (a gate stands in the test lane), `Duck.PartyScaling` (chest distances), `Duck.Enemies` miniboss-lasts not rerun; `coop.py --pads/--visuals` not finished.
- Not measured: frame rate, map build time and co-op with the new land and buildings.

## Pictures
`Saved/DuckQA/new-land/` in the real project: stage1-now.png, buildings-*.png.

## Do not delete `Saved/worktrees`: the unpushed work is there.
