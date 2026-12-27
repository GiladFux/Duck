# Development improvement log

Older entries (2026-12-14 to 2026-12-25) live in [IMPROVEMENTS_ARCHIVE.md](IMPROVEMENTS_ARCHIVE.md).

## 2026-12-27 Maps divided into places, ravines with land bridges

**Hypothesis.** Objects placed by dice, each for itself, look like clutter. If the map is first divided into places that each have a kind, a middle and a reason, and ground and scenery both follow the place, it reads as a landscape. ([MAPS.md](../../Docs/MAPS.md))

| Area | Before (9eaa21e) | After |
|---|---|---|
| Scenery | one die per grid spot | places (warped Voronoi) of 5 kinds: open, wood, stone, ruin, hollow, each with composed set pieces |
| Uneven spread of things, limit 1.2 (`Duck.Places`, 19 maps) | 0.47-0.77, all fail | 1.23-3.98, all pass |
| Layers | hills, islands, bridges | also ravines with a walkable floor, crossed by land bridges with trees on them |
| Meshes | shared by all stages | 34 new props (`Tools/blender/build_place_props.py`) |
| Frame, GPU ms (`Duck.FrameCost`, old best of 3, new best of 6) | st. 1 7.70, st. 2 6.56, st. 4 6.23 | 7.64, 6.57, 6.52 |

**Fixed on the way.** Starting shrine on a road, pocket at collapsed walls that held enemies, chests inside hollow rocks, crags on hill ledges, roots through islands, mixed logical operators that Linux refuses.
**Enemy steering.** On a known way an enemy keeps to one side of a broad obstacle for 5 s before it tries the other. That alone was not enough for the L of two walls on 5-1 (1 of 3 runs); with the corners of the house shells open `Duck.Traversal` stage 5 passes 5 of 5.
**Changed check.** `Duck.Campaign` sweeps fallen and low scenery at the middle of its body instead of 90 cm above its foot; it still has to be solid.
**Chests up high** are skipped where hardly any ground (420 cells or fewer) is within an enemy's walk.
**Still failing at the push (owner asked to wrap up).** (1) `Duck.Terrain`: 5-1 has 495 pieces of scenery, the test wants 500; rubble at house walls did not change the number, cause not found. (2) `Duck.HeroKits` hook cases: `DuckTestLane::Find` finds no free lane and falls back to the start, where a gate stands in front of the target; so the hook is unproven on these maps. (3) `Duck.PartyScaling`: on the last run stage 2 seed 33 and stage 5 seed 98767 have a little too much ground far from any chest, and one stop on stage 5 seed 1234 has 323 cells around it (limit 400). `Duck.Enemies` passed only for the cases charger-far and borer after the lane change; miniboss-lasts failed in the full run and was not rerun. `coop.py --pads` and `--visuals` were stopped before they finished.
**Not measured.** Frame cost of stages 3 and 5 against the old maps, two PCs, a packaged build, play by people. **Rollback.** Restore Source/Duck, Content/Duck, Docs and Tools from 9eaa21e.

## 2026-12-27 Guest jump pads, Ricochet's six, Bramble's three, golden glow

| Area | Before | After |
|---|---|---|
| Guest (Bramble, 90 ms lag) on 5 pads | 0 of 5 reach the goal, one pull each | 5 of 5, within 26 cm, no pulls |
| Held trigger after a roll, fast attack speed | heavy rounds between the six | six, then the normal pause; the six also speed up with attack speed |
| Venom Spore-Volley | 4 spores every 0.4 s | 3 spores every 0.4 s (user's choice, 25% less damage per second) |
| Picking up a relic | gold body glow, stuck when an attack cut it off | no glow: gold only means invulnerable |

**Cause of the pads.** The server looked for pads with 45 cm more reach, took off before the guest, was put back on the ground by the guest's next move and then refused the real flight. Now the owner reports the flight (`ServerPadFlight`).
**Open.** One crash in a packaged run after 38 min: Niagara sprite render data freed a bad pointer (0x0000040000000000). Not reproduced, no cause found, nothing changed for it.
**Verified.** `coop.py --pads` (new; fails on the old code), Duck.HeroKits cases roll, deadeye-rolled and spores, Duck.HighGround. The glow was not looked at on screen. **Rollback.** Restore Source/Duck and Tools/qa from 90642cb.

## 2026-12-27 Maps remade, random map test

**Hypothesis.** The stages feel like one flat maze because high ground is only a wall beside the road. Hills that can be climbed, two ways up, a second floor and chests on top give jumps and dashes a use, and one clear idea per stage tells them apart ([MAPS.md](../../Docs/MAPS.md)).

| Area | Before | After |
|---|---|---|
| Drawings | 4 per stage, same kind of road net | 3 per stage, each stage with its own big feature |
| High places to climb | none by design | 6-28 per map, each with a road up and a fast side |
| Second floor | none | islands, chain bridges, aqueduct, ramparts; enemies and spawns use it |
| Jump pads | none | 4-11 per map |
| Large chests | beside roads | 4 of 4 on high places on all 15 maps |
| Random map | none | `[R] RANDOM MAP (TEST)`, first stage only |
| Frame rate (editor, scripted) | st. 1 140-151, st. 4 179-188, st. 5 179-191 | st. 1 164-170, st. 4 183-211, st. 5 166-196 |

**Found by tests on the way.** Hilltops cut off by one-point-wide passes, chains with no firm end, aqueduct piers on hill roads, a shop on a pad's landing, crags wider than their distance to the road.
**Verified.** Duck.Terrain, HighGround, Scenery, Traversal, WayOut, StageEvents, WildMap and Campaign pass. Changed in the tests: Campaign samples SM_ChainLink at its middle (its pivot is not its foot), Scenery skips SM_JumpPad (made to be stepped on). **Not tested:** two real players online, the host's random map button on screen, play by hand.
**Rollback.** Restore Source/Duck, Docs, AGENTS.md and HANDOFF.md from 135014b; delete the new files `DuckDecks.cpp`, `DuckRegionPlan.h`, `DuckRegionPlans.cpp`, `DuckRegionWild.cpp`, `DuckStageSurface.h`, the tests `DuckHighGroundTest.cpp` and `DuckWildMapTest.cpp`, and SM_{JumpPad,ChainLink,GreatRing}.

## 2026-12-26 Minibosses, difficulty, multi-run achievements, older failures

| Area | Before | After |
|---|---|---|
| Stage 4 flyer (Traversal) | stuck on a shop cart: probes only saw WorldStatic | probes see everything that blocks the body |
| Vex vs Sorrel, no relics | 24-28 s (fixed 60 fps) | 57-61 s |
| Ironbeak moves at 20 fps | up to 7% off | same distance at 60/20/10 fps |
| Achievements | best of one run | lifetime totals or several runs |
| Difficulty | one | Easy, Normal (unchanged), Hard |
| Minibosses | none | 4, each with its own mechanic |

**Rollback.** Revert the merge of `wip/integrate`, or restore Source, Config, Content/Duck and AssetsStaging from f7cdefb. Old profiles load in the new version; the new totals are lost when going back.

## 2026-12-26 Guest portal and fox visuals

The four default co-op scenarios did not capture the guest's view. The opt-in `python3 -B Tools/qa/coop.py --visuals` checks five stages and both illusion waves with a rendered guest. Run 693c375 caught unsupported references to locally built fox components. To roll back the extra scenario, restore Tools/qa/coop.py and Source/Duck/Private/Tests/DuckCoopTest.cpp from bebb5d4.

## 2026-12-26 Wave 3 doc organization & token reduction

**Hypothesis.** Restoring missing `SELF_IMPROVMENT_PROMPT.md`, tightening always-on/QA/`Docs/` markdown files, merging stale `HANDOFF.md` + `NEXT_AGENT.md` into one current `HANDOFF.md`, dropping obsolete checklists (`Docs/TASKS.md`, `Docs/SandboxFollowup.md`) and the duplicate 40-relic catalog from `Docs/RelicSynergies.md`, and archiving pre-2026-12-26 log entries will restore `test_workflow.py` 4/4 pass and cut active doc overhead without losing rules, paths, commands, or QA evidence.

**Changes & byte counts (all active docs: `87,759 B -> 34,560 B`, `-53,199 B` / `-60.6%`, ~13,300 tokens saved):**
- Root & QA (`42,595 -> 12,592 B`): restored `SELF_IMPROVMENT_PROMPT.md` (`0 -> 627 B`); tightened `AGENTS.md` (`2,712 -> 2,174 B`), `GEMINI.md` (`128 -> 117 B`), `AI_WORKFLOW.md` (`485 -> 388 B`), `Tools/qa/README.md` (`6,554 -> 3,576 B`); consolidated `HANDOFF.md` (`6,790 B`) + removed `NEXT_AGENT.md` (`18,026 B`) into `HANDOFF.md` (`3,507 B`); archived 2026-12-19..2026-12-25 entries from `Tools/qa/IMPROVEMENTS.md` (`7,900 -> ~2,200 B`) to `Tools/qa/IMPROVEMENTS_ARCHIVE.md` (`24,144 -> 31,489 B`).
- `Docs/` (`45,164 -> 21,968 B`, `-51.4%`): tightened & updated `ARCHITECTURE_NOTES.md` (`21,219 -> 11,449 B`, all 5 bosses), `RelicSynergies.md` (`13,114 -> 5,786 B`, dropped 40-relic duplicate table), `MULTIPLAYER.md` (`2,297 -> 1,555 B`), `SKINS.md` (`2,488 -> 1,810 B`), `RUN_FEATURES.md` (`1,947 -> 1,368 B`); removed obsolete `TASKS.md` (`3,121 B`) and `SandboxFollowup.md` (`978 B`).

**Verification.** `python3 -B Tools/qa/test_workflow.py` 4/4 PASS; `Tools/duck_hooks.py` SessionStart `< 250` chars; zero broken links; removed files verified unreferenced.

**Rollback.** `git checkout b0a680d -- AGENTS.md GEMINI.md AI_WORKFLOW.md HANDOFF.md NEXT_AGENT.md Docs Tools/qa/README.md Tools/qa/IMPROVEMENTS.md Tools/qa/IMPROVEMENTS_ARCHIVE.md` and `rm -f SELF_IMPROVMENT_PROMPT.md`.

- 2026-12-27 DuckEditor Linux Development failed on mixed logical operators in DuckRegionWild.cpp line 534. Removed redundant emptiness check. Rebuild linked successfully. Rollback restores `!Loops.IsEmpty() &&` before `Loops.Num() > 6`.
