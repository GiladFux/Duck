# Duck automated verification runbook

Follow [AI_WORKFLOW.md](../../AI_WORKFLOW.md). The manager fixes scope and acceptance criteria before implementation. Assign one owner per shared interface or binary and use separate worktrees for parallel edits. If worktrees are unavailable, serialize edits and limit concurrent workers to read-only review. Use the host's available worker tools for these roles. One editor operator runs builds, imports and play sessions.

Run from the Duck project root with PIE stopped and no other builds or imports in progress. Start with the local workflow tests. Select the relevant gameplay checks below.

## Windows

```powershell
$py = 'C:/Program Files/Blender Foundation/Blender 5.2/5.2/python/bin/python.exe'
& $py -B Tools/qa/test_workflow.py
& $py -B Tools/qa/highlands.py
& $py -B Tools/qa/highlands.py --patrols
& $py -B Tools/qa/coop.py
& $py -B Tools/qa/package.py
```

Windows defaults to `~/Epic Games/UE_5.9` and Blender 5.2 under Program Files. The editor build uses a shared accelerator cache under `Saved/DuckQA/UBA`. A run marked `INCOMPLETE` has no final verdict. Check the logs and confirm the previous process stopped before retrying.

## Linux

```bash
python3 -B Tools/qa/test_workflow.py
python3 -B Tools/qa/highlands.py
python3 -B Tools/qa/highlands.py --patrols
python3 -B Tools/qa/coop.py
python3 -B Tools/qa/package.py
```

Use Python 3.10+, UE 5.9 and a rendering GPU. Linux defaults are `~/UnrealEngine/5.9.0` and `~/.local/bin/blender` (tested with Blender 4.2.23 LTS). Override with `UE_ROOT` and `BLENDER_BIN`. Both MCP services can stay closed. All runs write unique ignored evidence under `Saved/DuckQA/`.

## Review and checkpoint

Give an independent reviewer the criteria, diff, logs and captures. Record unavailable reviews explicitly. Keep scripted, unassisted, co-op and packaged results separate. Retest against unchanged criteria after repairs and stop after three unsuccessful attempts. Record evidence, issues and next steps. For infrastructure, include baseline and rollback in [IMPROVEMENTS.md](IMPROVEMENTS.md). Human review decides art direction and fun.

## What each check covers

- **`test_workflow.py`** checks the session instructions and platform paths, including simulated Windows co-op and packaging commands. It launches no editor.

- **`highlands.py`** builds `DuckEditor` Development, inspects staged `SM_Belfry` in a fresh background Blender process, and runs [DuckHighlandsTest.cpp](../../Source/Duck/Private/Tests/DuckHighlandsTest.cpp) (`Duck.Highlands.Opening`) in offscreen game mode at 1280×720 (`-NoSound`). It verifies 20 layouts (stage two seeds 16–31 and stage one seeds 47–44), road continuity, spawn/rift terrain offsets within 1 cm, 16–20 chests (four vaults), 5–6 shrines, Embark with class zero on seed 32, Belfry bounds/slots/complex collision against the GLB, and captures `opening.png` and `belfry.png`.
- **`highlands.py --patrols`** builds `DuckEditor` and runs [DuckPatrolTest.cpp](../../Source/Duck/Private/Tests/DuckPatrolTest.cpp) (`Duck.Highlands.Patrol`), driving `W` movement past the spawn arch across all four stage-one openings (seeds 32–35) and checking the 7 s grace period, >= 18 m off-screen enemy entry, approach to the road, and four distinct `patrol-{32..35}.png` captures.
- **`coop.py`** launches four host + guest pairs, three at a time, and runs [DuckCoopTest.cpp](../../Source/Duck/Private/Tests/DuckCoopTest.cpp). *Lobby and run* covers ready and start rules, host-only actions, all classes, chest scaling, shared gold, timed effects, spectating, revive, restart and the host leaving. *Late join* covers choosing a champion mid-run, catch-up relics and level. *Menus and discovery* renders offscreen, types an address, fails a join, finds the host on the LAN and saves screenshots. *Duck Haven* joins during a visit, uses the fountain, a shop and the race board, leaves once both are ready, returns through the rift countdown and saves screenshots. These two need a rendering GPU, and the menus also a network adapter; the other two use `-nullrhi`. It never saves the test names.
- **`package.py`** runs `RunUAT BuildCookRun` (host Development, `-build -cook -stage -pak -package`) into `Saved/DuckQA/package-<id>/`, then launches the staged `Duck` binary offscreen at 1280×720 (`-NoSound`) for 1,250 frames. It verifies cook coverage, `MainMenu -> Exploring -> Exploring`, live `UDuckContentRegistry` discovery of all `/Game/Duck/Data` assets, packaged `AssetRegistry` coverage (Audio, VFX, Icons, UI, Fonts, landmark Meshes/Materials), HUD font/atlas bindings, `menu.png`/`gameplay.png` captures, and a 600-frame CSV profile (frames 500–1099). Pass `--smoke-only Saved/DuckQA/package-<id>` to re-run only the packaged smoke check against an existing staged folder.

## Inspect evidence

Each command prints a unique ignored `Saved/DuckQA/<id>/` directory. Read `summary.json`, `game.log` (or `{host,client}.log`), and `report/index.json` where present. Inspect `opening.png`, `belfry.png`, `patrol-{32..35}.png`, and packaged `menu.png`/`gameplay.png` for silhouette, materials, fonts, prompts, HUD overlap, and sightlines. Record a separate review with the run ID. Technical passes leave visual approval pending. Compare only matched camera, resolution, theme, and HUD conditions. Starter relics can vary.

These scripted checks do not rate balance, verify audio mixing, or cover co-op shrines, boss fights, or play between two real computers. Follow [HANDOFF.md](../../HANDOFF.md) for those checks.

## Diagnose failures

Start with the first failed step in `build.log`, `blender.log`, `uat.log`, `console.log`, `game.log`, or `{host,client}.log`. A missing test warrants checking the editor target and engine version. For asset drift inspect the generator and `Tools/unreal/finish_highlands.py` before considering a targeted reimport. Keep failed runs and retest after a bounded fix. Timeouts are 20 minutes for `Build.sh`, 90 minutes for `RunUAT`, 90 seconds for Blender, 5 minutes for Unreal automation, 4 minutes for packaged smoke, and 145 seconds for co-op peers.

Scan an existing log or test the verifier with temporary copies of a successful run. Substitute the actual directory in the second command.

```bash
python3 -B Tools/qa/highlands.py --scan-log Saved/Logs/Duck.log
python3 -B Tools/qa/test_highlands.py "Saved/DuckQA/<id>"
```

The log scan covers the entire file. Exit 1 means it found issues. Use line numbers to identify the play interval. An empty issue list alone cannot establish that a test ran.
