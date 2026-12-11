---
name: ue-tech-art-and-vfx
description: >-
  Use this skill when building or upgrading graphics, stylized materials,
  Niagara VFX, PCG procedural levels, lighting/post-process, or UMG HUD widgets
  in Unreal Engine 5.9 via unreal-mcp.
---

# Unreal 5.9 Tech Art, VFX & PCG Workflow (`unreal-mcp`)

## 1. Toolset Quick Map
Always discover exact tool schemas first with `describe_toolsets` / `describe_tools` before calling `call_tool`:
* **Materials**: `EditorToolset.MaterialToolset`, `EditorToolset.MaterialInstanceToolset`
* **Niagara VFX**: `NiagaraToolsets.NiagaraToolset_System`, `NiagaraToolsets.NiagaraToolset_Component`
* **Procedural World (PCG)**: `PCGEditor.PCGEditorSubsystem`
* **Level & Lighting**: `EditorToolset.LevelToolset`, `EditorToolset.ActorToolset`, `EditorToolset.ObjectToolset`
* **UI / HUD**: `UMGEditor.WidgetBlueprintEditorSubsystem`, `MVVMToolset.MVVMToolset`, `WidgetStaticAnalysisToolset.WidgetStaticAnalysisToolset`
* **Batch Editor Python**: `editor_toolset.toolsets.python_scripting.PythonScriptingTools`

## 2. Stylized Visual Direction for *Duck*
* **Master Stylized Material (`/Game/Duck/Materials/M_DuckStylized`)**:
  Expose consistent parameters so C++ (`ADuckCharacterBase`, `UDuckCombatJuiceComponent`) can drive effects dynamically:
  * `BaseColor` (Vector4) — primary albedo tint
  * `AccentColor` (Vector4) — rim / highlight tint
  * `EmissiveColor` (Vector4) & `EmissiveIntensity` (Scalar) — glowing cores, telegraphs
  * `HitFlash` (Scalar, `0..1`) — lerps emissive to bright white/red on damage hit!
  * `DissolveAmount` (Scalar, `0..1`) — masked death dissolve with glowing edge
* **Niagara VFX (`/Game/Duck/VFX/`)**:
  Replace primitive sphere bursts with dedicated Niagara systems:
  * `NS_HitImpact` (directional spark burst + shock ring)
  * `NS_CritExplosion` (gold star flare + radial burst)
  * `NS_DashTrail` (stylized feather/wind ribbon)
  * `NS_BossTelegraph` (pulsing danger ring with fill-up timer)
  * `NS_PortalSwirl` (vertical arcane vortex)
  * `NS_RelicPickup` (ascending rarity beam + sparkles)
* **PCG Procedural Islands (`/Game/Duck/PCG/`)**:
  * Use `PCGEditorSubsystem` to scatter `SM_IslandRock`, `SM_RuinPillar`, and `SM_StylizedTree` around the island perimeter while keeping a clear playable navmesh radius around `StageSpawnCenter` and `BossArenaCenter`.

## 3. Verification
After editing any Material, Niagara System, PCG Graph, or Level:
1. Compile/save the asset.
2. Check `Engine.LogSubsystem` for shader/material/Niagara warnings or errors.
3. Capture a preview or viewport screenshot via `EditorToolset.EditorAppToolset` and visually verify framing, readability, and contrast.
