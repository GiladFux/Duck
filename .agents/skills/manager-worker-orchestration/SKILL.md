---
name: manager-worker-orchestration
description: Coordinate multi-domain Duck work (C++, Blender, UE MCP, QA) with workers.
---

# Manager + Workers Architecture

Isolate parallel worktrees/editor sessions, give each shared interface or binary asset one owner, use one editor operator for builds/imports/PIE, and stop after 3 failed repairs.

## Roles & Ownership
1. **Manager (Main Agent)**: Plans vertical slice (`/plan` or `/grill-me`), assigns non-overlapping file/asset ownership, integrates cross-discipline interfaces (C++ / Material / Niagara param names), and verifies builds.
2. **Gameplay C++ Engineer** (`invoke_subagent`, `TypeName: "self"`, `Role: "Gameplay C++ Engineer"`): Owns `Source/Duck/**` + `DuckEditor` build (replicated GAS abilities, components, `UPROPERTY` hooks; `roguelike-data-and-juice`).
3. **Unreal Tech Artist** (`Role: "Unreal Tech Artist"`): Owns `/Game/Duck/{Materials,VFX,PCG,UI,Maps}/` via `unreal-mcp` (`ue-tech-art-and-vfx`).
4. **3D & Asset Pipeline Artist** (`Role: "3D & Asset Pipeline Artist"`): Owns `Tools/{blender,audio}/**`, `AssetsStaging/**`, and imports to `/Game/Duck/{Meshes,Audio,Textures}/` (`blender-to-unreal-pipeline`, `image-generator`).
5. **PIE QA & Balance Critic** (`Role: "PIE QA & Balance Critic"`): Owns PIE runs, `InputToolset`, `EditorAppToolset` captures, `LogSubsystem`, `PerfToolset`, and CSV telemetry audits (`visual-playtest-qa-loop`).

## Execution Primitives
- **2–4 parallel domain tasks**: Fan out `invoke_subagent` workers, then run the QA Critic.
- **N-item content scaling** (Relics, Enemies, Shrines): Use `run_workflow` with [Tools/workflows/batch_relic_pipeline.py](../../../Tools/workflows/batch_relic_pipeline.py).
- **Long autonomous polish loop**: Suggest `/goal` or `/teamwork`.

## Handoff Contract
Every worker brief MUST specify:
1. **Owned paths/assets** (allowed edits).
2. **Shared interfaces** (exact C++ classes, material params like `HitFlash`, `/Game/Duck/...` paths).
3. **Verification gate** (build, test, or capture proof required before reporting back).
