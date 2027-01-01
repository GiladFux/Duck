# Duck QA Runbook
Follow [AI_WORKFLOW.md](../../AI_WORKFLOW.md): fix criteria first, 1 owner/interface+binary, isolated worktrees (or serialize + read-only review), one editor operator. Run from repo root, PIE stopped, no other builds/imports. Start with `test_workflow.py`.

## Linux
```bash
python3 -B Tools/qa/test_workflow.py
python3 -B Tools/qa/highlands.py # --patrols
python3 -B Tools/qa/coop.py      # --visuals
python3 -B Tools/qa/package.py   # --smoke-only Saved/DuckQA/package-<id>
```
Defaults: Python 3.10+, UE 5.9 (`~/UnrealEngine/5.9.0`), Blender (`~/.local/bin/blender`, 4.2.23 LTS), GPU. Override `UE_ROOT`/`BLENDER_BIN`. MCP can stay closed.

## Windows
```powershell
$py = 'C:/Program Files/Blender Foundation/Blender 5.2/5.2/python/bin/python.exe'
& $py -B Tools/qa/test_workflow.py
& $py -B Tools/qa/highlands.py # --patrols
& $py -B Tools/qa/coop.py      # --visuals
& $py -B Tools/qa/package.py   # --smoke-only Saved/DuckQA/package-<id>
```
Defaults: `~/Epic Games/UE_5.9`, Blender 5.2, UBA `Saved/DuckQA/UBA`. `INCOMPLETE` = no verdict; check logs & prior exit.

## Check Coverage
| Script | Verifies |
|---|---|
| `test_workflow.py` | No editor. Session hook, AGENTS.md/AI_WORKFLOW.md rules, Linux/Win paths, simulated Win64 coop/package. |
| `highlands.py` | Builds DuckEditor Dev, checks SM_Belfry GLB in Blender, runs `Duck.Highlands.Opening` ([test](../../Source/Duck/Private/Tests/DuckHighlandsTest.cpp)) 1280x720 (-NoSound): 20 layouts (s2 16-31, s1 47-44), roads, spawn/rift <=1cm, 16-20 chests (4 large), 5-6 shrines, Embark c0 s32, Belfry bounds/slots/collision, opening/belfry.png. |
| `highlands.py --patrols` | `Duck.Highlands.Patrol` ([test](../../Source/Duck/Private/Tests/DuckPatrolTest.cpp)): W past arch on seeds 32-35; 7s grace, >=18m off-screen entry, road approach, patrol-{32..35}.png. |
| `coop.py (--visuals, --pads, --punch, --soak)` | 6 host+guest pairs (3 concurrent, [test](../../Source/Duck/Private/Tests/DuckCoopTest.cpp)): Lobby/run & Late join (-nullrhi: ready/start, host actions, classes, chest scale, gold, buffs, spectate/revive, catch-up); Menus/discovery (GPU+NIC) & Haven (GPU: fountain/shop/race/rift). Jump pads and Comet Punch with 90 ms lag (`--pads`, `--punch` run only one). `--soak`: 5-minute fight (GPU), fails if effects pile up or a teleport leaves the guest behind. `--visuals` adds guest 5-portal/fox captures. Never saves test names. |
| `package.py` | `RunUAT BuildCookRun` (host Dev -build -cook -stage -pak -package) -> Saved/DuckQA/package-<id>/, 1250-frame smoke (-NoSound): cook, MainMenu->Exploring, UDuckContentRegistry, AssetRegistry, HUD fonts/atlases, menu/gameplay.png, 600-frame CSV (500-1099). |

## Evidence & Diagnosis
- **Evidence (`Saved/DuckQA/<id>/`):** summary.json, game.log/{host,client}.log, report/index.json, captures (silhouette, materials, fonts, prompts, HUD overlap, sightlines).
- **Review:** hand independent reviewer criteria, diff, logs, captures (note if unavailable). Tech pass != visual sign-off; match camera/res/theme/HUD. Split scripted/unassisted/co-op/packaged; max 3 repairs; log infra edits + rollback in [IMPROVEMENTS.md](IMPROVEMENTS.md). `-NoSound` skips balance, audio, co-op bosses/shrines, multi-PC ([HANDOFF.md](../../HANDOFF.md)).
- **Failures:** start at first failing log (build/blender/uat/console/game/host/client). Missing test -> check target/UE; drift -> check generator & Tools/unreal/finish_highlands.py before reimport. Keep failed runs.
- **Timeouts:** Build.sh 20m | RunUAT 90m | Blender 90s | UE auto 5m | smoke 4m | co-op 145s.
- **Log scan** (exit 1 = issues; empty != test ran) **& verifier:**
```bash
python3 -B Tools/qa/highlands.py --scan-log Saved/Logs/Duck.log
python3 -B Tools/qa/test_highlands.py "Saved/DuckQA/<id>"
```
