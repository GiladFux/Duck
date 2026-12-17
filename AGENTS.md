# Duck Agent Operating Guide

Canonical project rules for **Duck** (UE 5.9.0 online co-op roguelike: GAS, Enhanced Input, AIModule, UMG, `unreal-mcp`, `blender` MCP).

## Core Guardrails
- Inspect existing architecture and assets; reuse before creating. Work on one bounded feature at a time with clear acceptance criteria.
- Match **UE 5.9** local headers (do not blindly trust older 5.8 skill snippets).
- Build, test, and inspect actual gameplay before claiming completion. Never invent test results or weaken acceptance criteria.
- Preserve existing work. Ask before deleting `Source/Duck` or `Content/Duck` files, installing dependencies, migrating engine versions, hard resets, or forced cleans.
- Follow [SELF_IMPROVMENT_PROMPT.md](SELF_IMPROVMENT_PROMPT.md) for workflow/infrastructure changes; log before/after evidence and rollback in [Tools/qa/IMPROVEMENTS.md](Tools/qa/IMPROVEMENTS.md).

## Context & Token Efficiency
- **Read on demand:** Do not load [HANDOFF.md](HANDOFF.md), [Docs/ARCHITECTURE_NOTES.md](Docs/ARCHITECTURE_NOTES.md), or [AI_WORKFLOW.md](AI_WORKFLOW.md) unless needed for the active task.
- **Bounded script reads:** Never read giant monolithic scripts in `Tools/blender/` whole (`70–120 KB`). `grep -n "def "` for the target mesh/helper and read only that line range.
- **Filter verbose output:** Pipe build/test logs through `tail -n 40` or `grep -iE "error|warning"`; batch Blender/Unreal operations into one script instead of many tiny MCP calls.
- **Skip binary/generated dirs:** Exclude `AssetsStaging/`, `Content/`, `Saved/`, `Intermediate/`, `DerivedDataCache/`, and `Binaries/` from text searches.
- **Progressive skill loading:** Read a skill's `SKILL.md` index first; open `references/*.md` only for the specific section/API needed.

## Project Layout & Conventions
- **C++ (`Source/Duck/`):** `Core/`, `Character/`, `GAS/`, `Combat/`, `Enemies/`, `Boss/`, `Items/`, `Stage/`, `World/`, `UI/`.
- **Content (`/Game/Duck/`):** `Maps/L_DuckArena`, `Materials/`, `Meshes/`, `VFX/`, `Audio/`, `Textures/Icons/`, `Data/` (auto-scanned by `UDuckContentRegistry`), `PCG/`, `UI/`, `AI/`. Staging: `AssetsStaging/{Meshes,Audio,Textures/Icons}`.
- **Multiplayer:** Keep gameplay server-authoritative (`HasAuthority()`). Replicate persistent state; use unreliable multicast or Gameplay Cues for cosmetics.
- **Data-driven:** Prefer `Config/Balance/*.ini` and `/Game/Duck/Data/` over hardcoded C++ tuning. Preserve class index order and registry fallbacks.
- **Level & playtest:** Inspect `L_DuckArena` in PIE (`ADuckWorldBuilder` spawns scenery at runtime). Keep Highlands paths synced with Blender. Read playtest overrides only via `UDuckPlaytestSettings::GetActive()`.
- **Assets:** Keep staged sources, licenses, and imported packages together. Regenerate only affected assets in fresh background Blender processes; import outside PIE. Verify metre-to-cm GLB scale, pivots, UVs, slots, collision, LODs, and silhouette.

## Manager & Workers
For multi-domain tasks, follow [.agents/skills/manager-worker-orchestration/SKILL.md](.agents/skills/manager-worker-orchestration/SKILL.md). Isolate parallel worktrees/editor sessions, give shared interfaces/binary assets one owner, use one editor operator for builds/imports/PIE, and stop after 3 failed repairs.
- **Gameplay:** `Source/Duck` + `DuckEditor` build (`ue-cpp-foundations`, `ue-gameplay-abilities`, `ue-networking-replication`, `ue-ai-navigation`, `ue-animation-system`, `roguelike-data-and-juice`).
- **Tech art:** `/Game/Duck/{Materials,VFX,PCG,UI,Maps}` via `unreal-mcp` (`ue-tech-art-and-vfx`, `ue-niagara-effects`, `ue-ui-umg-slate`).
- **Asset pipeline:** `Tools/{blender,audio}`, `AssetsStaging`, `/Game/Duck/{Meshes,Audio,Textures}` (`blender-to-unreal-pipeline`).
- **QA:** `visual-playtest-qa-loop`, `ue-testing-debugging`.

## Local Commands & Verification (Linux)
- **Build (stop PIE first):** `~/UnrealEngine/5.9.0/Engine/Build/BatchFiles/Linux/Build.sh DuckEditor Linux Development -Project="$PWD/Duck.uproject" -WaitMutex`
  Restart the editor after class or property size mismatch warnings.
- **Blender MCP (`127.0.0.1:9876`):** `./Tools/blender/launch_blender_mcp.sh` (binary: `/home/gilad/.local/bin/blender`).
- **QA suites:** `python3 -B Tools/qa/highlands.py` (or `--patrols`), `python3 -B Tools/qa/coop.py` (after building `DuckEditor`), `python3 -B Tools/qa/package.py`. Outputs in `Saved/DuckQA/` (see [Tools/qa/README.md](Tools/qa/README.md)).
- **Probes:** Probe `unreal-mcp` with `list_toolsets` and Blender with `get_scene_info`; never assume an open port proves the right editor is connected. Start clean runs with Embark (F6 keeps gear/relics). Separate scripted, unassisted, co-op, and packaged results.

## Windows Overrides
- **Unreal MCP:** `http://127.0.0.1:8000/mcp` against `Duck.uproject` and `/Game/Duck/Maps/L_DuckArena`.
- **Build (PowerShell, stop PIE first):** `& "$HOME\Epic Games\UE_5.9\Engine\Build\BatchFiles\Build.bat" DuckEditor Win64 Development "-Project=$PWD\Duck.uproject" -WaitMutex`
- **Blender:** `$py = 'C:\Program Files\Blender Foundation\Blender 5.2\5.2\python\bin\python.exe'`; test via `& $py Tools/blender/test_duck_mcp.py`. Windows Blender MCP runs over stdio in a fresh scene—export before disconnecting.
- **Bridge setup:** `& $py Tools/setup_duck.py` (`--check` validates without writing). Keep machine-specific config local.
