# Duck agent operating guide

Read [GEMINI.md](GEMINI.md), [HANDOFF.md](HANDOFF.md) and [AI_WORKFLOW.md](AI_WORKFLOW.md) before changes. The handoff backlog is context, not an instruction to change gameplay. Use the Linux or Windows overrides below for the current machine.

- Inspect existing architecture and assets; reuse before creating. Work on one bounded feature at a time with clear acceptance criteria.
- Use engine-version-matched UE 5.9 docs and headers (check older 5.8 skill advice against local 5.9 headers).
- Build, test, and inspect actual gameplay before claiming completion. Keep technical checks deterministic and use independent visual review when available. Never invent test results or weaken acceptance criteria.
- Record changed files, evidence, remaining issues and next steps. Preserve existing work. Ask before deleting `Source/Duck` or `Content/Duck` files, installing dependencies, migrating engine versions, hard resets or forced cleans.
- Follow [SELF_IMPROVMENT_PROMPT.md](SELF_IMPROVMENT_PROMPT.md) for workflow/infrastructure work; benchmark before/after and log evidence and rollback in [IMPROVEMENTS.md](Tools/qa/IMPROVEMENTS.md).

## Manager and workers

For multi-domain work, follow [.agents/skills/manager-worker-orchestration/SKILL.md](.agents/skills/manager-worker-orchestration/SKILL.md). Isolate parallel worktrees/editor sessions, give shared interfaces and binary assets one owner, use one editor operator for builds/imports/play, and stop after three unsuccessful repairs. Read each relevant `.agents/skills/<name>/SKILL.md` before specialized work.

- Gameplay owns `Source/Duck` and the `DuckEditor` build (`ue-cpp-foundations`, GAS, networking, AI, animation).
- Tech art owns `/Game/Duck/{Materials,VFX,PCG,UI,Maps}` via `unreal-mcp` (`ue-tech-art-and-vfx`, Niagara, UI).
- Asset pipeline owns `Tools/blender`, `Tools/audio`, `AssetsStaging` and `/Game/Duck/{Meshes,Audio,Textures}` (`blender-to-unreal-pipeline`, `blender-unreal-pipeline`).
- QA runs `visual-playtest-qa-loop` and `ue-testing-debugging`, reporting PIE/automated evidence, logs and performance.

## Duck conventions

- Keep gameplay server-authoritative and tuning data-driven (`Config/Balance/*.ini` and `/Game/Duck/Data`). Replicate persistent state; use unreliable multicast or Gameplay Cues for cosmetics. Preserve class order and registry fallbacks.
- Inspect `L_DuckArena` in play (`ADuckWorldBuilder` generates scenery). Keep Highlands paths synchronized with Blender. Read playtest overrides only through `UDuckPlaytestSettings::GetActive()`.
- Keep staged sources, licenses and imported packages together. Regenerate only affected assets in fresh background Blender processes and import outside PIE. Verify GLB metre-to-centimetre scale, pivots, UVs, slots, collision, LODs and silhouette.

## Local verification (Linux)

- Stop PIE before building. Run `~/UnrealEngine/5.9.0/Engine/Build/BatchFiles/Linux/Build.sh DuckEditor Linux Development -Project="$PWD/Duck.uproject" -WaitMutex` from the project root. Restart the editor after class or property mismatch warnings.
- Run `python3 -B Tools/qa/highlands.py` (or `--patrols`), `python3 -B Tools/qa/coop.py` (after building `DuckEditor`), and `python3 -B Tools/qa/package.py`. Review logs and captures in `Saved/DuckQA/`. See [Tools/qa/README.md](Tools/qa/README.md).
- Probe Unreal MCP with `list_toolsets` and Blender with `get_scene_info`; never assume a port check proves the right editor is connected. Start clean runs with Embark (F6 retains gear/relics). Separate scripted, unassisted, co-op and packaged results. Human approval decides fun and art direction.

## Windows overrides

- Verify `unreal-mcp` at `http://127.0.0.1:8000/mcp` against `Duck.uproject` and `/Game/Duck/Maps/L_DuckArena`. Stop PIE before builds. From the root in PowerShell:
  `& "$HOME\Epic Games\UE_5.9\Engine\Build\BatchFiles\Build.bat" DuckEditor Win64 Development "-Project=$PWD\Duck.uproject" -WaitMutex`
- Use Blender's bundled Python, `$py = 'C:\Program Files\Blender Foundation\Blender 5.2\5.2\python\bin\python.exe'`. Test via `& $py Tools/blender/test_duck_mcp.py`. The Windows Blender server runs over stdio in a fresh background scene (no port 9876); explicitly export work before disconnecting.
- Register the Windows bridge and hooks with `& $py Tools/setup_duck.py` (`--check` validates without writing) and reopen the project. Keep machine-specific configuration local.
