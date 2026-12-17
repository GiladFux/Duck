# Duck automated verification runbook

Run from the Duck project root with PIE stopped and no other builds or imports in progress.

```bash
python3 -B Tools/qa/highlands.py
python3 -B Tools/qa/highlands.py --patrols
python3 -B Tools/qa/coop.py
python3 -B Tools/qa/package.py
```

Use Python 3.10+, Linux UE 5.9 and a rendering GPU (except `coop.py`, which runs `-nullrhi`). Defaults are `~/UnrealEngine/5.9.0` and `~/.local/bin/blender` (tested with Blender 4.2.23 LTS). Override with `UE_ROOT` and `BLENDER_BIN`. Both MCP services can stay closed. All runs write unique ignored evidence under `Saved/DuckQA/`.

## What each check covers

- **`highlands.py`** builds `DuckEditor` Development, inspects staged `SM_Belfry` in a fresh background Blender process, and runs [DuckHighlandsTest.cpp](../../Source/Duck/Private/Tests/DuckHighlandsTest.cpp) (`Duck.Highlands.Opening`) in offscreen game mode at 1280×720 (`-NoSound`). It verifies 20 layouts (stage two seeds 16–31 and stage one seeds 47–44), road continuity, spawn/rift terrain offsets within 1 cm, 16–20 chests (four vaults), 5–6 shrines, Embark with class zero on seed 32, Belfry bounds/slots/complex collision against the GLB, and captures `opening.png` and `belfry.png`.
- **`highlands.py --patrols`** builds `DuckEditor` and runs [DuckPatrolTest.cpp](../../Source/Duck/Private/Tests/DuckPatrolTest.cpp) (`Duck.Highlands.Patrol`), driving `W` movement past the spawn arch across all four stage-one openings (seeds 32–35) and checking the 7 s grace period, >= 18 m off-screen enemy entry, approach to the road, and four distinct `patrol-{32..35}.png` captures.
- **`coop.py`** launches two local `UnrealEditor -game -nullrhi` processes (listen server + client, MCP auto-start disabled) running [DuckCoopTest.cpp](../../Source/Duck/Private/Tests/DuckCoopTest.cpp) (`Duck.CoopQA`). It verifies client join, switching through all five classes (including C++ fallback loadouts), Embark, timed stat bonus (+22 max health) and timed speed slow (0.75×) replication and expiry, run restart, return to main menu, identical host/client stat milestones, and zero `LogNetPackageMap`/`LogGameplayEffects` errors. Build `DuckEditor` first (e.g. via `highlands.py` or `Build.sh`).
- **`package.py`** runs `RunUAT.sh BuildCookRun` (Linux Development, `-build -cook -stage -pak -package`) into `Saved/DuckQA/package-<id>/`, then launches the staged `Duck` binary offscreen at 1280×720 (`-NoSound`) for 1,250 frames. It verifies cook coverage, `MainMenu -> Exploring -> Exploring`, live `UDuckContentRegistry` discovery of all `/Game/Duck/Data` assets, packaged `AssetRegistry` coverage (Audio, VFX, Icons, UI, Fonts, landmark Meshes/Materials), HUD font/atlas bindings, `menu.png`/`gameplay.png` captures, and a 600-frame CSV profile (frames 500–1099). Pass `--smoke-only Saved/DuckQA/package-<id>` to re-run only the packaged smoke check against an existing staged folder.

## Inspect evidence

Each command prints a unique ignored `Saved/DuckQA/<id>/` directory. Read `summary.json`, `game.log` (or `{host,client}.log`), and `report/index.json` where present. Inspect `opening.png`, `belfry.png`, `patrol-{32..35}.png`, and packaged `menu.png`/`gameplay.png` for silhouette, materials, fonts, prompts, HUD overlap, and sightlines. Record a separate review with the run ID. Technical passes leave visual approval pending. Compare only matched camera, resolution, theme, and HUD conditions. Starter relics can vary.

These scripted checks do not rate balance, verify audio mixing, or cover co-op relics, shrines, revives, or boss fights. Follow [HANDOFF.md](../../HANDOFF.md) for those checks.

## Diagnose failures

Start with the first failed step in `build.log`, `blender.log`, `uat.log`, `console.log`, `game.log`, or `{host,client}.log`. A missing test warrants checking the editor target and engine version. For asset drift inspect the generator and `Tools/unreal/finish_highlands.py` before considering a targeted reimport. Keep failed runs and retest after a bounded fix. Timeouts are 20 minutes for `Build.sh`, 90 minutes for `RunUAT`, 90 seconds for Blender, 5 minutes for Unreal automation, 4 minutes for packaged smoke, and 125 seconds for co-op peers.

Scan an existing log or test the verifier with temporary copies of a successful run. Substitute the actual directory in the second command.

```bash
python3 -B Tools/qa/highlands.py --scan-log Saved/Logs/Duck.log
python3 -B Tools/qa/test_highlands.py "Saved/DuckQA/<id>"
```

The log scan covers the entire file. Exit 1 means it found issues. Use line numbers to identify the play interval. An empty issue list alone cannot establish that a test ran.
