AI development workflow — Unreal 3D roguelike
Priorities
1. Establish a playable vertical slice and approved visual references.
2. Give agents Unreal editor access, build logs, gameplay screenshots and automated tests.
3. Add independent critique and bounded repair loops.
4. Improve asset generation and reusable content pipelines.
5. Benchmark changes rather than assuming more agents or tools are better.
Tooling candidates
- Unreal MCP: https://dev.epicgames.com/documentation/unreal-engine/unreal-mcp-in-unreal-editor — verify compatibility with installed engine; otherwise use editor Python/C++ automation.
- Blender MCP: https://github.com/ahujasid/blender-mcp — keep Blender for cleanup, UVs, rigging, procedural meshes and export. Prefer batch Python scripts over many tiny tool calls.
- Meshy (https://www.meshy.ai/) / Tripo (https://www.tripo3d.ai/): evaluate image-to-3D for organic assets. Local alternative: https://github.com/microsoft/TRELLIS.2. Check licenses, costs, GPU requirements and topology before adoption.
- Fab: https://www.fab.com/ — reuse licensed professional assets and animations when appropriate. Houdini or Blender Geometry Nodes for procedural asset families; Unreal PCG for placement.
- Skills candidates: https://agentskills.io/ ; https://github.com/obra/superpowers ; https://github.com/RobLe3/cc-blender-skill . Audit code, permissions, compatibility and actual usefulness before installing.
- Unreal Automation Framework and Gauntlet: https://dev.epicgames.com/documentation/unreal-engine/gauntlet-automation-framework-in-unreal-engine .
Agent loop
Plan one task -> define immutable acceptance criteria -> implement -> build -> test -> capture evidence -> independent review -> bounded repair -> retest -> checkpoint. After three unsuccessful repair attempts, report the blocker instead of looping indefinitely. Use separate worktrees/editor sessions for parallel changes; avoid concurrent edits to the same binary assets.
Asset pipeline
Approved concept/reference -> image-to-3D or existing asset or procedural mesh -> Blender cleanup -> Unreal import -> gameplay-camera review. Validate scale, pivot, UVs, materials, collision, LODs, topology and animation compatibility. Set budgets based on target hardware and camera, not arbitrary triangle counts. For characters, prefer shared skeletons and retargeted animation libraries. Maintain a style bible with palette, silhouettes, lighting, camera, material and VFX rules.
Project context and skills
Keep AGENTS.md short. Maintain architecture, game design, art direction, asset standards and known issues in separate docs. Export searchable asset metadata and Blueprint graphs only where useful; regenerate from authoritative editor data. Create focused SKILL.md files for recurring workflows, with examples, scripts, validation and failure recovery. Load only relevant skills.
Unreal architecture
Evaluate Gameplay Ability System, StateTree, PCG, Niagara, Enhanced Input, Control Rig, IK Retargeter, Data Assets and Unreal Insights. Prefer reusable C++ systems and data-driven content when appropriate; do not rewrite functioning systems just to follow this preference. Define upgrades, weapons, enemies and rooms through reusable schemas.
Tools to build only if missing
- capture_gameplay: screenshots or video plus camera/seed metadata.
- run_gameplay_test: deterministic scenario, assertions, logs and exit status.
- inspect_asset / inspect_blueprint: structured metadata and dependencies.
- import_game_ready_asset: validated import preset, collision and materials.
- create_enemy / generate_room: assemble approved reusable templates.
- simulate_runs / profile_encounter: seed, metrics and reproducible reports.
  Return actionable errors; batch operations; avoid unrestricted execution interfaces where narrower tools suffice.
Quality gates
Test dungeon reachability across seeds, combat timing, damage, upgrade combinations, stuck enemies, save/load and performance as applicable. Review actual gameplay footage for readability, responsiveness and visual consistency. Human review remains necessary for fun and art direction. Establish budgets from baseline measurements.
Model assignment and measurement
Start by trying GPT Astra 6.3 for implementation and Gemini Neon for independent visual critique; swap roles in a controlled benchmark. Their relative strengths are not verified. Compare identical tasks by acceptance-test pass rate, visual rubric, human corrections, time and cost. Keep only improvements that demonstrably help.
Research references
- https://www.anthropic.com/research/effective-harnesses-for-long-running-agents
- https://www.anthropic.com/research/writing-tools-for-agents
- https://openai.com/index/harness-engineering/
  These are starting points from the preceding research; verify current availability and claims before adoption. No tools have been tested against this project yet.
