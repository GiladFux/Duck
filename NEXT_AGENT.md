# Boss rework: state on 2027-01-01, about 18:15

## The task (user's words, shortened)
Improve all bosses and arenas: phases, animations, cool attacks, fast, unique, above all the last one; the first one's looks did not fit. "dont make them exactly like ror 2 and matrix, be unique, and also try to make them look better a bit". Match the game's style. Ask the user before pushing.

## Where everything is
- Combined work: `Saved/worktrees/boss-base`, branch `wip/boss`. Only on this PC, NOT pushed, NOT in the real project. Do not delete `Saved/worktrees`.
- Design and rules: `Saved/worktrees/BOSSES.md` (the last section overrides the rest). Pictures: `Saved/DuckQA/new-bosses/`.
- Helpers, run from the worktree: `../build.sh $PWD`, `../tests.sh Duck.Boss.Crow ...` (three run at once; env T = seconds, X = extra arguments).
- Code: `Boss/DuckBossBody` (jointed body), `Boss/DuckDuelBoss` (phases, timed attacks), one class per boss, `Stage/DuckArenas.cpp`.

## Done
| Stage | Boss | Arena |
|---|---|---|
| 1 | Sorrel: new looks, same fight | shrine garden; the call that changes it with her phases (DuckFoxBoss.cpp, after `BossPhase = ++TricksDone + 1`) was just added |
| 2 | Glacier Rook: 3 phases | frozen keep |
| 3 | Veil: new body, FIRST PHASE ONLY, its attacks repeat all fight | old arena |
| 4 | Caldera King: 3 phases | old arena |
| 5 | Malcor: 4 phases, new ending body | throne hall |

## Test results before the last merge (Malcor phases 3-4 + frozen keep)
Passed: Duck.Boss.Rook, .Veil, .Caldera, Duck.BossDuel stage 4 hero 0, Duck.FoxBoss (not reliable: fails about one run in four, also before this work), Duck.BossPressure. On the workers' copies: Duck.Boss.Crow, Duck.Ending, Duck.BossDuel stage 5 (75 s, one run), Duck.Arenas stage 2.
Fail, and failed before this work too: Duck.Campaign (the test hero dies), Duck.FoxLooks (paws slide 3-9 cm).
NOT tested: co-op or a guest, packaged build, frame cost.

## Final results on wip/boss 516bb8e
Passed: Duck.Boss.Crow, Duck.Ending, Duck.BossPressure, Duck.Arenas stage 1, Duck.PartyScaling, Duck.Highlands.Opening, and the co-op suite (lobby and run, late join, menus, Haven, jump pads, Comet Punch). The new boss fights themselves were not checked as a guest. origin/main has one newer commit, not merged. So steps 1 and the suite of step 2 are done.

## Next, in this order
1. Build wip/boss. Run Duck.Boss.Crow, Duck.Ending, Duck.BossPressure, Duck.PartyScaling, Duck.Arenas (X="-DuckStage=1", 2, 5).
2. Co-op: `python3 -B Tools/qa/coop.py`. Look at every boss as a guest.
3. `git fetch`, merge origin/main (Alon pushes too), ask the user, push, have Unreal closed, build the real project. The real project has one uncommitted line in DuckRockMapTest.cpp (Linux compile fix); the same fix is in wip/boss, so restore that file before merging there.
4. Veil phases 2 and 3 (DuckEclipseVeil.cpp; design in BOSSES.md).
5. Arena 3, moon dial: `SetDial` is empty and `IsInLight` only splits the arena in half. Floor shader with the dial angle and three pools of light, same formula on the server; pillars in act 1, black sun in act 2, giant crescent as pointer.
6. Arena 4, lava forge: ring channels at 15 m and 42 m plus four spokes, 80 cm deep with walkable slopes and bridges; lava rises to -50, then -12 cm; feet below it = deadly; iron duck head pouring lava behind the exit.
7. Small faults: snow in arena 2 is invisible (M_ArenaSnow); both Malcors can fill the camera in phase 3; shadow overflow warning on screen; old spell code in DuckBossCharacter.cpp is dead once stage 3 is done; update Docs/ARCHITECTURE_NOTES.md, HANDOFF.md, Tools/qa/IMPROVEMENTS.md.
Older: NEXT_AGENT_OLD_MAPS.md is about unfinished map work and is out of date.
