# Duck Agent Guide

UE 5.9.0 co-op roguelike (GAS, Enhanced Input, AIModule, UMG, `unreal-mcp`, `blender` MCP).

## Guardrails
- Reuse before creating; one bounded feature with fixed criteria. Match **UE 5.9** local headers.
- Build, test, and inspect gameplay before claiming done; never invent results or weaken criteria.
- Ask before deleting `Source/Duck` or `Content/Duck`, installs, migrations, hard resets, or forced cleans.
- Workflow edits: follow `SELF_IMPROVMENT_PROMPT.md`; log before/after & rollback in `Tools/qa/IMPROVEMENTS.md`.

## Context & Token Efficiency
- **Read on demand:** load `HANDOFF.md`, `Docs/ARCHITECTURE_NOTES.md`, `AI_WORKFLOW.md` only when needed.
- **Bounded reads & batching:** never read `70–120 KB` `Tools/blender/*.py` whole (`grep -n "def "` + range). Filter logs (`tail -n 40` / `grep -iE "error|warning"`); batch Blender/Unreal scripts.
- **Skip in search:** `AssetsStaging/`, `Content/`, `Saved/`, `Intermediate/`, `DerivedDataCache/`, `Binaries/`, `Build/`, `Tools/archive/`, `Tools/qa/IMPROVEMENTS_ARCHIVE.md`.

## Layout & Rules
- **Paths:** `Source/Duck/`; `/Game/Duck/` (`Maps/L_DuckArena`, `Data/` scanned by `UDuckContentRegistry`); staging `AssetsStaging/`.
- **Net & data:** server-authoritative (`HasAuthority()`); replicate persistent state; unreliable multicast/Cues for cosmetics. Prefer `Config/Balance/*.ini` & `/Game/Duck/Data/`; keep class index order & fallbacks.
- **World & assets:** inspect `L_DuckArena` in PIE (`ADuckWorldBuilder`); sync Highlands paths with Blender; overrides only via `UDuckPlaytestSettings::GetActive()`. Keep staged sources/licenses/packages together; regen affected assets in fresh background Blender; import outside PIE; verify m-to-cm GLB scale, pivots, UVs, slots, collision, LODs, silhouette.

## Workers & Commands (Linux)
- **Workers:** `.agents/skills/manager-worker-orchestration/SKILL.md` — isolate worktrees/editors, one owner per shared interface/binary, one editor operator for builds/imports/PIE, stop after 3 failed repairs.
- **Build (stop PIE):** `~/UnrealEngine/5.9.0/Engine/Build/BatchFiles/Linux/Build.sh DuckEditor Linux Development -Project="$PWD/Duck.uproject" -WaitMutex` (restart editor on size mismatch).
- **Blender MCP (`127.0.0.1:9876`):** `./Tools/blender/launch_blender_mcp.sh` (`/home/gilad/.local/bin/blender`).
- **QA (`Saved/DuckQA/`):** `python3 -B Tools/qa/{test_workflow,highlands,coop,package}.py` (`--patrols`). Windows/setup: `Tools/qa/README.md`, `Tools/setup_duck.py --check`.
- **Probes:** `unreal-mcp` (`list_toolsets`), Blender (`get_scene_info`)—open port != right editor. Embark for clean runs (F6 keeps gear/relics); separate scripted/unassisted/co-op/packaged results.
