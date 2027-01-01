# Duck Agent Guide
UE 5.9.0 co-op roguelike (GAS, Enhanced Input, AIModule, UMG, unreal-mcp, blender MCP).

## Guardrails
- Reuse first; 1 bounded feature, fixed criteria; UE 5.9 headers. Build/test/inspect; never fake results or weaken criteria.
- Ask before deleting Source/Duck|Content/Duck, installs, migrations, hard resets, forced cleans.
- Workflow: SELF_IMPROVMENT_PROMPT.md; log before/after + rollback in Tools/qa/IMPROVEMENTS.md.

## Context
- Read on demand: HANDOFF.md, AI_WORKFLOW.md, Docs/{ARCHITECTURE_NOTES,MAPS,RelicSynergies,MULTIPLAYER,SKINS,RUN_FEATURES}.md.
- Bound reads: no whole Tools/blender/*.py (grep -n "def "+range); filter logs (tail -n 40, grep -iE "error|warning"); batch scripts.
- Skip: AssetsStaging, Content, Saved, Intermediate, DerivedDataCache, Binaries, Build, Tools/archive, Tools/qa/IMPROVEMENTS_ARCHIVE.md.

## Rules
- Paths: Source/Duck, /Game/Duck (Maps/L_DuckArena, Data/ via UDuckContentRegistry), AssetsStaging.
- Net/data: HasAuthority() server-auth; replicate state; unreliable multicast/Cues for cosmetics; Config/Balance/*.ini & Data/; keep class index order & fallbacks.
- World/assets: PIE L_DuckArena (ADuckWorldBuilder); sync Highlands+Blender; overrides via UDuckPlaytestSettings::GetActive() only; keep sources/licenses/packages together; regen headless Blender; import off-PIE; check GLB m-to-cm, pivots, UVs, slots, collision, LODs, silhouette.

## Linux
- Workers (.agents/skills/manager-worker-orchestration/SKILL.md): isolate worktrees/editors, 1 owner/interface+binary, one editor operator, stop after 3 failed repairs.
- Agent hub (run/watch Claude, Codex, Gemini): `python3 -B Tools/agents/hub.py` (Tools/agents/README.md).
- Build (no PIE): `~/UnrealEngine/5.9.0/Engine/Build/BatchFiles/Linux/Build.sh DuckEditor Linux Development -Project="$PWD/Duck.uproject" -WaitMutex` (restart on size mismatch).
- Blender (:9876): `./Tools/blender/launch_blender_mcp.sh` (~/.local/bin/blender).
- QA (Saved/DuckQA/): `python3 -B Tools/qa/{test_workflow,highlands,coop,package}.py` (--patrols/--visuals); Win/setup: Tools/qa/README.md, Tools/setup_duck.py --check.
- Probes: unreal-mcp (list_toolsets), Blender (get_scene_info) - port!=right editor. Embark and F6=clean run (sandbox F6: position/health only); split scripted/unassisted/co-op/packaged.
