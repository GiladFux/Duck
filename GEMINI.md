---
summary: Project architecture, conventions, MCP workflows, and Manager+Worker rules for Duck (UE 5.9 Online Co-op Roguelike).
---

# Duck — Project Rules & AI Architecture (`GEMINI.md`)

**Duck** is an **Unreal Engine 5.9** **Online Co-op Roguelike Action Game** using **Gameplay Ability System (GAS)**, **Enhanced Input**, **UMG**, **AIModule**, and **UE 5.9 MCP (`unreal-mcp`) + Blender MCP (`blender`)**.

## 1. Environment & Build Commands
* **Engine Root**: `/home/gilad/UnrealEngine/5.9.0`
* **Project File**: `/home/gilad/Projects/Duck/Duck.uproject`
* **Compile Editor Target (Linux)**:
  ```bash
  /home/gilad/UnrealEngine/5.9.0/Engine/Build/BatchFiles/Linux/Build.sh DuckEditor Linux Development -Project=/home/gilad/Projects/Duck/Duck.uproject -WaitMutex
  ```
* **Blender Binary**: `/home/gilad/.local/bin/blender` (Blender 4.2 LTS with `blender_mcp` addon pre-enabled).
* **Start Blender with MCP Server (`127.0.0.1:9876`)**:
  ```bash
  ./Tools/blender/launch_blender_mcp.sh
  ```
* **Regenerate Stylized Meshes Headlessly**:
  ```bash
  /home/gilad/.local/bin/blender --background --python Tools/blender/build_duck_assets.py
  ```
* **Regenerate Stylized Audio SFX**:
  ```bash
  python3 Tools/audio/generate_duck_sfx.py
  ```

## 2. Folder & Naming Conventions
* **C++ Source (`Source/Duck/`)**:
  * `Core/` — `ADuckGameMode`, `ADuckGameState`, `ADuckPlayerController`, `ADuckPlayerState`, `UDuckContentRegistry`
  * `Character/` — `ADuckCharacterBase`, `ADuckPlayerCharacter`, `UDuckCharacterClassData`
  * `GAS/` — `UDuckAbilitySystemComponent`, `UDuckAttributeSet`, `UDuckGameplayAbility`, `UDuckDamageExecCalculation`, `DuckGameplayTags`
  * `Combat/` — `ADuckProjectile`, `ADuckHazardZone`, `ADuckTurretActor`, `ADuckVfxBurst`, `UDuckCombatJuiceComponent`
  * `Enemies/` — `ADuckEnemyCharacter`, `ADuckEnemyAIController`, `UDuckEnemyData`
  * `Boss/` — `ADuckBossCharacter`, `ADuckBossPylon`, `ADuckBossPortal`
  * `Items/` — `UDuckItemData`, `UDuckRelicData`, `UDuckInventoryComponent`, `UDuckRelicComponent`
  * `Stage/` — `ADuckWorldBuilder`, `UDuckThreatDirectorComponent`, `UDuckStageThemeComponent`, `UDuckStageThemeData`
  * `World/` — `ADuckLootChest`, `ADuckLootPickup`, `ADuckRiskShrine`, `ADuckReviveTotem`, `ADuckCraftingStation`
  * `UI/` — `ADuckHUD`
* **Unreal Content (`/Game/Duck/`)**:
  * `/Game/Duck/Maps/` — `L_DuckArena` (default map)
  * `/Game/Duck/Materials/` — `M_DuckStylized`, `M_DuckEmissive`, `MI_*`
  * `/Game/Duck/Meshes/` — `SM_*`, `SKM_*` (imported from `AssetsStaging/Meshes/`)
  * `/Game/Duck/VFX/` — `NS_*` (Niagara systems)
  * `/Game/Duck/Audio/` — `SFX_*` (imported from `AssetsStaging/Audio/`)
  * `/Game/Duck/Textures/Icons/` — `T_Icon_*` (imported from `AssetsStaging/Textures/Icons/`)
  * `/Game/Duck/Data/` — `DA_*`, `DT_*`, `CT_*` (auto-discovered by `UDuckContentRegistry`!)
  * `/Game/Duck/PCG/` — `PCG_*` procedural island graphs
  * `/Game/Duck/UI/` — `WBP_*` UMG/MVVM widgets
  * `/Game/Duck/AI/` — `ST_*` StateTree assets
* **Staging Directory**: `AssetsStaging/{Meshes,Audio,Textures/Icons}` — source `.glb`/`.wav`/`.png` files before Unreal import.

## 3. Core Engineering Guardrails
1. **Multiplayer Co-op First**: All gameplay state changes (damage, relics, shrines, revives, boss phases) MUST be server-authoritative (`HasAuthority()`). Visual/audio feedback (hitstop, hit-flash, camera shake, VFX, SFX) triggers via `NetMulticast` Unreliable RPCs or GAS `GameplayCues` so clients never desync.
2. **Data-Driven Over Hardcoded**: Prefer creating/editing `DataAssets` under `/Game/Duck/Data/` (`UDuckContentRegistry` scans `/Game/Duck/Data/` automatically) and `DataTable`/`CurveTable` assets over hardcoding tuning numbers in C++.
3. **Cohesive Stylized Visuals**: Do not leave greybox primitives when a real mesh, Niagara system, or stylized material instance can be authored via `blender` + `unreal-mcp`.
4. **Never Fly Blind**: After visual, UI, or gameplay changes, run the closed-loop verification workflow (`visual-playtest-qa-loop` skill) using `unreal-mcp` screenshots, output logs, and perf stats.
5. **Preserve Existing Work**: Do not delete `Content/Duck/` or `Source/Duck/` files without explicit user approval.

## 4. Manager + Workers Architecture
For multi-domain tasks, act as the **Coordinator (Manager)** and delegate specialized work to focused subagents (or `/teamwork` / `run_workflow`):
* **Gameplay/C++ Worker**: `Source/Duck/` systems, GAS, replication, combat juice, C++ compilation.
* **Tech Artist Worker (`unreal-mcp`)**: Materials, Niagara VFX, PCG islands, Lighting/Post-Process, UMG widgets.
* **3D & Asset Pipeline Worker (`blender` + `image-generator`)**: Stylized 3D meshes, textures, relic icons, procedural audio, UE import.
* **Playtester / QA Critic Worker (`unreal-mcp`)**: PIE input automation, viewport screenshots, log scanning, GPU/CPU profiling, balance telemetry critique.

Always load the matching skill from `.agents/skills/` before running a specialized workflow.
