---
name: manager-worker-orchestration
description: >-
  Use this skill when tackling multi-domain game development tasks in Duck
  (e.g., building a new feature, biome, boss, or polish pass across C++, Blender,
  Unreal MCP visuals, and QA) using a Manager + Specialized Workers architecture.
---

# Manager + Workers Game Dev Architecture

Use this orchestration pattern to keep contexts focused, parallelize independent workstreams, and maintain high quality across code, art, audio, and playtesting.

## Roles & Ownership Boundaries

1. **Manager (Coordinator — Main Agent)**
   * Breaks user goals into a clear vertical slice or milestone plan (recommend `/plan` or `/grill-me` for major design choices).
   * Assigns **non-overlapping file/asset ownership** so workers never overwrite each other.
   * Integrates results, verifies builds, and resolves cross-discipline interfaces (e.g., C++ parameter names matching Material/Niagara parameter names).

2. **Gameplay / C++ Worker (`invoke_subagent` with `TypeName: "self"`, `Role: "Gameplay C++ Engineer"`)**
   * Owns: `Source/Duck/**` and C++ build verification.
   * Deliverables: Replicated GAS abilities, components, `UPROPERTY` hooks for meshes/VFX/SFX, clean `DuckEditor` compile.

3. **Tech Artist Worker (`invoke_subagent` with `TypeName: "self"`, `Role: "Unreal Tech Artist"`)**
   * Owns: `/Game/Duck/{Materials,VFX,PCG,UI,Maps}/` via `unreal-mcp`.
   * Deliverables: Master stylized materials, Niagara systems, PCG graphs, lighting/post-process, UMG HUD widgets.

4. **3D & Asset Pipeline Worker (`invoke_subagent` with `TypeName: "self"`, `Role: "3D & Asset Pipeline Artist"`)**
   * Owns: `Tools/blender/**`, `Tools/audio/**`, `AssetsStaging/**`, and asset imports to `/Game/Duck/{Meshes,Audio,Textures}/`.
   * Deliverables: Stylized `.glb` meshes via Blender (`blender` MCP or headless `bpy`), relic/item icons via `image-generator`, `.wav` SFX, imported Unreal assets.

5. **Playtester / QA Critic Worker (`invoke_subagent` with `TypeName: "self"`, `Role: "PIE QA & Balance Critic"`)**
   * Owns: PIE execution, `InputToolset` testing, `EditorAppToolset` screenshots, `LogSubsystem` & `PerfToolset` inspection, and CSV telemetry audits.
   * Deliverables: Concrete pass/fail report with screenshot critique, error logs, FPS/GPU bottlenecks, and fun/balance recommendations.

## Choosing the Right Execution Primitive

* **2–4 parallel domain tasks**: Launch specialized subagents via `invoke_subagent` in parallel, wait for completion, then run the QA Critic worker.
* **Repetitive N-item content scaling** (e.g., 15 Relics, 10 Enemies, 8 Shrines): Use `run_workflow` with [Tools/workflows/batch_relic_pipeline.py](../../../Tools/workflows/batch_relic_pipeline.py) as the template.
* **Long autonomous polish loop**: Recommend `/goal` or `/teamwork` to the user.

## Handoff Contract Template
When briefing a worker, ALWAYS include:
1. **Owned paths/assets** (what they may create/edit).
2. **Shared interface names** (exact C++ class names, Material scalar parameter names like `HitFlash`, `/Game/Duck/...` asset paths).
3. **Verification gate** (what proves their work is done before reporting back).
