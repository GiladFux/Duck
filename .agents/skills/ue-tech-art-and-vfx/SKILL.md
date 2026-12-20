---
name: ue-tech-art-and-vfx
description: Build Duck stylized materials, Niagara VFX, PCG, lighting, and UMG via UE MCP.
---

# Unreal 5.9 Tech Art, VFX & PCG (`unreal-mcp`)

## 1. Toolset Map
Inspect schemas with `describe_toolsets` / `describe_tools` before `call_tool`:
- **Materials**: `EditorToolset.MaterialToolset`, `EditorToolset.MaterialInstanceToolset`
- **Niagara**: `NiagaraToolsets.NiagaraToolset_System`, `NiagaraToolsets.NiagaraToolset_Component`
- **PCG**: `PCGEditor.PCGEditorSubsystem`
- **Level/Lighting**: `EditorToolset.LevelToolset`, `EditorToolset.ActorToolset`, `EditorToolset.ObjectToolset`
- **UI/HUD**: `UMGEditor.WidgetBlueprintEditorSubsystem`, `MVVMToolset.MVVMToolset`, `WidgetStaticAnalysisToolset.WidgetStaticAnalysisToolset`
- **Batch Python**: `editor_toolset.toolsets.python_scripting.PythonScriptingTools` (pass `script` as `{"language":"Python","content":"..."}` and return result as last expression)

## 2. Duck Visual Standards
- **Master Material (`/Game/Duck/Materials/M_DuckStylized`)** — preserve parameters driven by `ADuckCharacterBase` / `UDuckCombatJuiceComponent`:
  `BaseColor` (Vec4), `AccentColor` (Vec4), `EmissiveColor` (Vec4), `EmissiveIntensity` (Scalar), `HitFlash` (`0..1`, white/red hit lerp), `DissolveAmount` (`0..1`, masked death dissolve).
- **Niagara VFX (`/Game/Duck/VFX/`)**:
  `NS_HitImpact`, `NS_CritExplosion`, `NS_DashTrail`, `NS_BossTelegraph`, `NS_PortalSwirl`, `NS_RelicPickup`.
- **PCG (`/Game/Duck/PCG/`)**:
  Scatter `SM_IslandRock`, `SM_RuinPillar`, `SM_StylizedTree` along island perimeter via `PCGEditorSubsystem`, keeping clear navmesh around `StageSpawnCenter` and `BossArenaCenter`.

## 3. Verification
1. Compile and save modified assets.
2. Check `Engine.LogSubsystem` for material/shader/Niagara warnings or errors.
3. Capture a preview/viewport screenshot via `EditorToolset.EditorAppToolset` to verify framing, readability, and contrast.
