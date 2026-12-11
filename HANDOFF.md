# Duck — Complete Project State, Technical Architecture & Future Roadmap (AI Agent Handoff)

> **Last Updated**: 2026-12-12  
> **Engine**: Unreal Engine `5.9.0` (Linux Fedora 45) — `/home/gilad/UnrealEngine/5.9.0`  
> **Project**: `/home/gilad/Projects/Duck/Duck.uproject`  
> **Current Build**: `libUnrealEditor-Duck-0007.so` (**0 errors, 0 warnings**, live hot-reloaded in Unreal Editor)  
> **Latest QA Verdict**: **PASS** (PIE visually verified via `unreal-mcp` across Stage 1 Open-World, Combat VFX, `[Tab]` Graphical Inventory, `[C]` Class Picker, and `[F8]` Boss Arena Phase 1 & Phase 2 Translucent Shield — **0 runtime errors/warnings**, **GPU `4.55 ms`**, **GameThread `9.74 ms`**).

---

## 1. Quick-Start Onboarding for the Next AI Agent

Read these files first before making changes:
1. **`/home/gilad/Projects/Duck/GEMINI.md`** — Mandatory build commands, folder conventions, co-op replication guardrails, and Manager+Worker orchestration rules.
2. **`/home/gilad/Projects/Duck/HANDOFF.md`** *(this file)* — Full current state, exact asset/shader contracts, known gotchas, and future roadmap.
3. **Custom Skills under `.agents/skills/`** — ALWAYS load the matching `SKILL.md` before specialized work:
   - `.agents/skills/manager-worker-orchestration/SKILL.md` — **Required** for any multi-domain task (C++ + Tech Art + 3D/Icons + QA Critic).
   - `.agents/skills/blender-to-unreal-pipeline/SKILL.md` — Blender 4.2 mesh standards & Unreal import.
   - `.agents/skills/ue-tech-art-and-vfx/SKILL.md` — Materials, Niagara VFX, PCG, Lighting, UMG via `unreal-mcp`.
   - `.agents/skills/roguelike-data-and-juice/SKILL.md` — DataAssets, combat juice, StateTree AI, co-op synergies.
   - `.agents/skills/visual-playtest-qa-loop/SKILL.md` — Closed-loop PIE input driving, screenshots, log & perf audits.

### Live Toolchain & MCP Connection Rules
* **`unreal-mcp`** (`http://127.0.0.1:8000/mcp`): Built into Unreal Editor 5.9 (`ModelContextProtocol` + `AllToolsets` plugins).
  * **CRITICAL LINUX GOTCHA**: If Unreal Editor restarts within 60 seconds of closing an active MCP session, Linux TCP `TIME-WAIT` on `127.0.0.1:8000` causes `LogHttpListener: Error: HttpListener unable to bind to 127.0.0.1:8000`. Wait until `ss -tan | grep 8000` is empty before reopening Unreal Editor (or toggle MCP in *Editor Preferences → Plugins → Model Context Protocol*).
  * `PythonScriptingTools.execute_python` expects `script` as a `CodeBlock` object: `{"content": "...", "language": "Python"}` and returns the final expression (use `await asyncio.sleep(0)` in loops).
  * **UE 5.9 Interchange `.glb` Import Gotcha**: `AssetImportTask` imports `.glb` static meshes into nested paths `/Game/Duck/Meshes/<Name>/StaticMeshes/<Name>`. Always flatten/move them to `/Game/Duck/Meshes/<Name>` so C++ `LoadObject` paths resolve cleanly, and set `CTF_USE_COMPLEX_AS_SIMPLE` on terrain meshes!
* **`blender-mcp`** (`127.0.0.1:9876`):
  * Blender 4.2.23 LTS is installed at `/home/gilad/.local/bin/blender` with `blender_mcp` addon enabled.
  * Live interactive launch: `./Tools/blender/launch_blender_mcp.sh`
  * Headless batch scripts:
    - `/home/gilad/.local/bin/blender --background --python Tools/blender/build_duck_assets.py`
    - `/home/gilad/.local/bin/blender --background --python Tools/blender/build_open_world_assets.py`
* **C++ Build Command** *(requires `BypassSandbox: true` because Engine lives outside workspace; try sandboxed first per rules)*:
  ```bash
  /home/gilad/UnrealEngine/5.9.0/Engine/Build/BatchFiles/Linux/Build.sh DuckEditor Linux Development -Project=/home/gilad/Projects/Duck/Duck.uproject -WaitMutex
  ```
  Unreal Editor automatically hot-reloads new `libUnrealEditor-Duck-*.so` binaries in ~0.6s.
* **Lifecycle Hooks** (`.agents/hooks.json`):
  * `SessionStart` (`./.agents/scripts/session_context.py`): Auto-reports live `unreal-mcp` / `blender-mcp` ports and staged asset counts.
  * `PreToolUse` (`./.agents/scripts/safety_guard.py`): Guardrail against destructive commands targeting `Source/Duck` or `Content/Duck`.

---

## 2. Game Vision & Core Design Pillars

* **Concept**: A *"Muck-like, but better"* **1–8 player Online Co-op Action-Roguelike** with third-person *Risk of Rain 2* / *Valheim* feel and vibrant faceted low-poly stylized visuals.
* **Zero Tedious Gathering**: Players earn **Gold**, **Rift Shards**, and **Loot Drops** from combat, chests, and challenge shrines, then upgrade/craft gear at stage crafting stations.
* **Dual Item System**:
  1. **Equipment & Backpack (`UDuckInventoryComponent`)**: Weapons (upgradeable `+N` at Forge), Armor, Consumables (`[1]`/`[2]` quick-use), Materials.
  2. **Roguelike Relics (`UDuckRelicComponent`)**: Stackable passive stat items (`Linear` / `Hyperbolic` / `Logarithmic` scaling) with event-driven GAS combat procs (`OnHit`, `OnCrit`, `OnKill`, `OnDodge`, `OnAbilityUsed`, `OnDamaged`).
* **Smart Difficulty Scaling**: Credit-based Threat Director (`UDuckThreatDirectorComponent`) + dynamic **Stage Themes** (*Meteor Storm*, *Blood Moon*, *Arcane Tempest*) + mechanical **Elite Affixes** (*Blazing*, *Voltaic*, *Glacial*, *Vampiric*) — scaling via mechanics, not just HP bloat.
* **Dedicated Isolated Boss Arenas**: Activating the Stage **Boss Portal** teleports the entire co-op party to an isolated volcanic obsidian Boss Island (`X = 16000`), where each boss features a unique mechanical gimmick (Stage 1 Boss: **THE PRISM WARDEN** raises a translucent holographic forcefield at 65% & 30% HP tethered to destructible Resonance Pylons; shattering all pylons triggers a 6.5s `+50%` damage `State.BossShattered` window!).
* **Architecture Mandate**: Keep every system **generic, modular, data-driven (`UPrimaryDataAsset`), server-authoritative (`HasAuthority()`), and easy to extend** without hardcoding content in C++.

---

## 3. Complete Inventory of What Has Been Built (Verified on Disk & In-Engine)

### A. C++ Core Architecture (`Source/Duck/`)
Dependencies in `Duck.Build.cs`: `Core`, `CoreUObject`, `Engine`, `InputCore`, `EnhancedInput`, `GameplayAbilities`, `GameplayTags`, `GameplayTasks`, `AIModule`, `NavigationSystem`, `NetCore`, `UMG`, `Slate`, `SlateCore`, `Niagara`, `OnlineSubsystem`, `OnlineSubsystemUtils`.

| Directory | Files | Responsibilities & Key Implemented Features |
| :--- | :--- | :--- |
| **Root** | `Duck.h/.cpp`, `Duck.Build.cs`, `DuckTypes.h` | Shared enums (`EDuckRarity`, `EDuckItemCategory`, `EDuckRelicStackingMode`, `EDuckRelicProcType`, `EDuckEnemyBehavior`, `EDuckEliteAffix`, `EDuckStageThemeMechanic`, `EDuckStagePhase`, `EDuckVfxShape` including `SlashArc`), `FDuckStatBonus`, `FDuckDamageFeedback`, `DuckColors`. |
| **`Core/`** | `DuckContentRegistry`, `DuckGameMode`, `DuckGameState`, `DuckPlayerState`, `DuckPlayerController`, `DuckTelemetrySubsystem` | Auto-scans `/Game/Duck/Data/` with built-in fallbacks; Listen Server stage/boss/wipe/restart orchestration; replicated stage/threat/boss state; `PlayerState`-owned ASC + Inventory + Relics (persists across revives & teleports); Enhanced Input with auto-created bindings (`WASD`, `Mouse`, `SpaceBar`, `LMB`, `RMB`, `LeftShift`, `R`/`Q`, `E`, `1`/`2`, `Tab`, `C`, debug keys: **`F6` Restart**, **`F7` Grant Loot/Relic**, **`F8` Warp to Boss Arena** — rebound from `F5` to avoid UE Shader Complexity shortcut!); dead-state `[C]` class swap guard; CSV combat telemetry writer (`Saved/Telemetry/DuckCombatTelemetry.csv`). |
| **`GAS/`** | `DuckGameplayTags`, `DuckAttributeSet`, `DuckDamageExecCalculation`, `DuckAbilitySystemComponent`, `DuckGameplayAbility`, `DuckAbilities` | Native tags (`State.*`, `Ability.*`, `Cooldown.*`, `Damage.*`, `Event.Combat.*`, `Data.*`, `Elite.*`); 17 replicated attributes + meta `IncomingDamage`/`IncomingHeal` (Shield absorbs first); damage execution checking `State.Invulnerable`, `+50%` on `State.BossShattered`, armor mitigation `100/(100+EffArmor)`, lifesteal, and **player-only crits** (enemies cannot randomly crit players); 7 generic abilities (`UGA_DuckProjectileAttack`, `UGA_DuckChronoRail`, `UGA_DuckMeleeCombo`, `UGA_DuckDash`, `UGA_DuckAoEBlast`, `UGA_DuckLeapSlam`, `UGA_DuckDeployTurret`) wired to Niagara VFX & sweeping `SlashArc`. |
| **`Character/`** | `DuckCharacterBase`, `DuckPlayerCharacter`, `DuckCharacterClassData` | Modular rig with `TryApplyCustomMesh(...)` (auto-swaps to Blender meshes while preserving per-slot `CustomMeshMIDs`), `HitFlash` (`1.0 -> 0.0` over `0.12s`) driven across all custom mesh MIDs, walk bob, multicast Niagara/SlashArc/DamageNumber RPCs (`NS_CritExplosion` / `NS_HitImpact`), `UDuckCombatJuiceComponent`, 3rd-person camera + dash FOV punch, multi-jump (`BonusJumps`), interactable focus, Downed → `ADuckReviveTotem` → Revive flow. |
| **`Combat/`** | `DuckCombatJuiceComponent`, `DuckProjectile`, `DuckHazardZone`, `DuckTurretActor`, `DuckVfxBurst` | Springy squash-and-stretch, co-op-safe actor-local hitstop on crits, cached pitch-randomized SFX (`/Game/Duck/Audio/SFX_*`); piercing/homing/explosive projectiles with Niagara hit bursts; `ADuckHazardZone` using translucent ground ring (`M_DuckTelegraphRing` driving `FillProgress 0..1` + `NS_MeteorImpact` on detonation); autonomous targeting crystal turret; `ADuckVfxBurst` with `SlashArc` (`SM_VfxSlashArc` + `M_DuckSlashArc` + `NS_SlashSparks`), `ShockwaveRing` (`NS_ShockwaveBurst` + translucent ring), and null-safe `SpawnNiagaraEffect`. |
| **`Items/`** | `DuckItemData`, `DuckRelicData`, `DuckInventoryComponent`, `DuckRelicComponent` | `FFastArraySerializer`-replicated Equipment/Backpack & Stackable Relics; auto-applied GAS stat effects; event-driven proc listener (`ChainLightning`, `ExplosiveNova`, `VampiricHeal`, `TempFrenzyBuff`, `HomingMissiles`, `FrostZone`, `GrantBarrier`, `CustomAbility`). |
| **`Enemies/`** | `DuckEnemyData`, `DuckEnemyCharacter`, `DuckEnemyAIController` | 4 archetypes (*Rift Swarmer*, *Prism Spitter*, *Obsidian Charger* with charge telegraph, *Hex Weaver* with ground eruptions) auto-swapping to `SM_Enemy*` meshes + 4 Elite Affixes (*Blazing*, *Voltaic*, *Glacial*, *Vampiric*). |
| **`Boss/`** | `DuckBossCharacter`, `DuckBossPylon`, `DuckBossPortal` | **THE PRISM WARDEN** (`SM_BossDuck`) with translucent holographic Phase-2 Barrier (`M_DuckEnergyShield`), destructible `SM_BossPylon` Resonance Pylons with energy tethers, and sculpted `SM_BossPortalArch` + swirling `M_DuckPortalVortex` portal. |
| **`Stage/`** | `DuckWorldBuilder`, `DuckThreatDirectorComponent`, `DuckStageThemeComponent`, `DuckStageThemeData` | Open-world sculpted terrain (`SM_StageTerrain`, `SM_BossTerrain`, `SM_DistantIslands`, `M_DuckStylizedWater` ocean plane) with `SampleGroundZ` downward line-trace snapping for 27 trees, 18 boulders, 9 ruin pillars, 42 grass tufts, chests, shrines, crafting stations, portals, pylons, and terrain-snapped enemy spawns; Stage-1 14s Meteor Storm grace period + 3.5s spawn grace + `>= 1050 UU` min spawn radius. |
| **`World/`** | `DuckInteractableInterface`, `DuckLootChest`, `DuckLootPickup`, `DuckCraftingStation`, `DuckRiskShrine`, `DuckReviveTotem` | All interactables wired to real Blender meshes (`SM_LootChest`, `SM_LootPedestal`, `SM_CraftingStation`, `SM_RiskShrine`, `SM_ReviveTotem`) preserving multi-slot stylized materials + glowing beacons/auras. |
| **`UI/`** | `DuckHUD` | Clean, graphical, icon-first Canvas HUD mapping all **21 painted `T_Icon_*` logos**: 76×76 skill logo hotbar with cooldown sweeps, painted weapon thumbnail + safe-margined top-right stage card, bottom-right painted relic strip, 3-column graphical `[Tab]` Inventory/Loadout/Stats/Relic dashboard (minimal text, zero clipping), and graphical `[C]` Class Picker modal. |

### B. Unreal Content Assets (`/Game/Duck/`)

#### 1. Stylized Master Materials (8) & Instances (50) — Shared Shader Contract
All C++ systems expect these **exact asset paths and parameter names**:
* `/Game/Duck/Materials/M_DuckStylized` (`DefaultLit`, Opaque, Single-Sided):
  * Params: `BaseColor` (Vec4), `AccentColor` (Vec4, Fresnel rim), `EmissiveColor` (Vec4), `EmissiveIntensity` (Scalar, `1.0`), `HitFlash` (Scalar, `0..1`), `Roughness` (Scalar, `0.52`), `Metallic` (Scalar, `0.05`).
  * Features upward-facing `VertexNormalWS.Z` facet tinting + crisp Fresnel rim + white/red `HitFlash` blend.
* `/Game/Duck/Materials/M_DuckStylizedGround` (`DefaultLit`, Opaque):
  * Params: `BaseColor`, `SecondaryColor`, `NoiseScale` (`0.0025`), `Roughness` (`0.78`).
  * Features 4-angle rotated prime-frequency non-repeating organic blending (zero polka-dots/grid tiling) + subtle slope/elevation shading.
* `/Game/Duck/Materials/M_DuckEmissive` (`Unlit`, Opaque):
  * Params: `EmissiveColor`, `PulseSpeed` (`2.5`). Smooth pulsing Fresnel energy.
* `/Game/Duck/Materials/M_DuckEnergyShield` (`Translucent`, `Unlit`, `TwoSided`):
  * Params: `ShieldColor`, `PulseSpeed` (`2.5`), `RimPower` (`2.6`), `OpacityScale` (`0.85`).
  * Crystal-clear translucent center (`~0.06..0.10` opacity) + vivid glowing Fresnel rim & horizontal scanlines — used on Boss Phase-2 Barrier so `SM_BossDuck` reads clearly inside!
* `/Game/Duck/Materials/M_DuckTelegraphRing` (`Translucent`, `Unlit`, `TwoSided`):
  * Params: `RingColor`, `FillProgress` (`0..1`), `PulseSpeed` (`4.0`).
  * Crisp circular alpha mask on a square `Plane`, glowing outer warning rim, tactical ticks, expanding progress wave, and subtle translucent fill so terrain shows through.
* `/Game/Duck/Materials/M_DuckSlashArc` (`Translucent`, `Unlit`, `TwoSided`):
  * Params: `SlashColor`, `FadeAlpha` (`0..1`). Sweeping tapered crescent blade arc.
* `/Game/Duck/Materials/M_DuckPortalVortex` (`Translucent`, `Unlit`, `TwoSided`):
  * Params: `PortalColor`, `SpinSpeed` (`1.8`). Swirling multi-arm arcane portal.
* `/Game/Duck/Materials/M_DuckStylizedWater` (`DefaultLit`, Opaque):
  * Params: `DeepColor`, `ShallowColor`, `WaveSpeed` (`0.8`). Animated non-repeating turquoise ocean swells + glossy sky reflections.
* `/Game/Duck/Materials/Instances/MI_*` (**50 instances**): Every material slot across all 21 imported Blender meshes uses a lightweight `MI_*` parented to `M_DuckStylized` or `M_DuckStylizedGround`.

#### 2. Stylized 3D Static Meshes (21) — `/Game/Duck/Meshes/SM_*`
* **Characters & Boss (6)**: `SM_DuckHero`, `SM_BossDuck`, `SM_EnemySwarmer`, `SM_EnemySpitter`, `SM_EnemyCharger`, `SM_EnemyWeaver`
* **Open-World Terrain & Biome (6)**: `SM_StageTerrain` (`CTF_USE_COMPLEX_AS_SIMPLE`), `SM_BossTerrain` (`CTF_USE_COMPLEX_AS_SIMPLE`), `SM_DistantIslands`, `SM_StylizedTree`, `SM_IslandRock`, `SM_RuinPillar`, `SM_GrassClump` *(7 meshes total)*
* **Interactables & Boss Props (6)**: `SM_LootChest`, `SM_LootPedestal`, `SM_RiskShrine`, `SM_ReviveTotem`, `SM_CraftingStation`, `SM_BossPylon`, `SM_BossPortalArch` *(7 meshes total)*
* **VFX Mesh (1)**: `SM_VfxSlashArc`
* Source generators: `Tools/blender/build_duck_assets.py` (14 meshes) & `Tools/blender/build_open_world_assets.py` (7 open-world/VFX meshes) → staged in `AssetsStaging/Meshes/`.

#### 3. Painted `512×512` UI Logos (21) — `/Game/Duck/Textures/Icons/T_Icon_*`
All configured `TEXTUREGROUP_UI`, `TMGS_NoMipmaps`, `sRGB = True`, staged in `AssetsStaging/Textures/Icons/`:
* **Items (6)**: `T_Icon_StarforgedCarbine`, `T_Icon_ThundercladBlade`, `T_Icon_VoidfangEdge`, `T_Icon_AegisPlate`, `T_Icon_ElixirMending`, `T_Icon_BerserkTonic`
* **Relics (8)**: `T_Icon_ChainFeather`, `T_Icon_NovaEgg`, `T_Icon_FrostQuill`, `T_Icon_VampiricFang`, `T_Icon_AetherPrism`, `T_Icon_BastionSigil`, `T_Icon_GoldenIdol`, `T_Icon_PhantomFeather`
* **Skills (7)**: `T_Icon_Skill_ArcaneBolt`, `T_Icon_Skill_ChronoRail`, `T_Icon_Skill_StormCleave`, `T_Icon_Skill_Shockwave`, `T_Icon_Skill_PhaseDash`, `T_Icon_Skill_RiftSentinel`, `T_Icon_Skill_Skybreaker`

#### 4. Stylized Niagara VFX (7) — `/Game/Duck/VFX/NS_*`
All compiled `UpToDate`, `Loop Behavior = Once`, 0 errors/warnings:
* `NS_HitImpact`, `NS_CritExplosion`, `NS_ArcaneBoltBurst`, `NS_SlashSparks`, `NS_ShockwaveBurst`, `NS_DashBurst`, `NS_MeteorImpact`

#### 5. Audio SFX (12) — `/Game/Duck/Audio/SFX_*`
Procedural 48kHz `.wav` generated via `Tools/audio/generate_duck_sfx.py`:
* `SFX_DuckQuack`, `SFX_AttackSwing`, `SFX_HitImpact`, `SFX_CritImpact`, `SFX_DashWhoosh`, `SFX_JumpPop`, `SFX_RelicPickup`, `SFX_ChestOpen`, `SFX_ShrineActivate`, `SFX_ReviveChime`, `SFX_BossTelegraph`, `SFX_PylonShatter`

#### 6. Editable DataAssets (23) — `/Game/Duck/Data/`
Auto-discovered by `UDuckContentRegistry::ScanAssetDirectory()`:
* **Classes (2)**: `Classes/DA_Class_{Strider,Aegis}`
* **Items (6)**: `Items/DA_Item_{StarforgedCarbine,ThundercladBlade,VoidfangEdge,AegisPlate,ElixirMending,BerserkTonic}`
* **Relics (8)**: `Relics/DA_Relic_{VoltCoil,EmberCore,CrimsonFang,PhantomFeather,AetherPrism,GlacialHeart,BastionSigil,GoldenIdol}`
* **Enemies (4)**: `Enemies/DA_Enemy_{RiftSwarmer,PrismSpitter,ObsidianCharger,HexWeaver}`
* **Themes (3)**: `Themes/DA_Theme_{MeteorStorm,BloodMoon,ArcaneTempest}`

#### 7. Level & Config
* `/Game/Duck/Maps/L_DuckArena`: Lit stylized open-world daylight atmosphere (`Duck_SunLight`, `Duck_SkyAtmosphere`, real-time `Duck_SkyLight`, coastal-blue `Duck_AtmosphereFog`, vibrant `Duck_PostProcess`).
* `Config/DefaultEngine.ini`: Default map `L_DuckArena`, default GameMode `/Script/Duck.DuckGameMode`.
* `Config/DefaultGame.ini`: `[/Script/GameplayAbilities.AbilitySystemGlobals]` with `+GameplayCueNotifyPaths=/Game/Duck/VFX`.

---

## 4. Known Minor Polish Items & Open Bugs (Immediate Quick Wins)

Before starting a major new milestone, consider knocking out these 4 small items surfaced by QA:
1. **Held 3D Weapon Meshes on Characters**: On Aegis/Strider, `WeaponMesh` is still a basic primitive bar protruding from the wing. Create `SM_Weapon_ThundercladBlade`, `SM_Weapon_StarforgedCarbine`, and `SM_Weapon_VoidfangEdge` in Blender and auto-swap `WeaponMesh` based on equipped `UDuckItemData` (with an optional `TSoftObjectPtr<UStaticMesh> WeaponMeshAsset` property on `UDuckItemData`).
2. **Spawn Plaza Safe Zone / Initial Aggro Delay**: Swarmers currently reach the central spawn plaza by `t ~ 8.2s`, interrupting players browsing `[C]` Class Picker or `[Tab]` Inventory right on spawn. Add either a `12s` aggro/spawn calm buffer when `StageIndex == 1` or a glowing Spawn Sanctuary Ring where enemies don't aggro until the player steps outside or attacks.
3. **Downed Camera Offset**: When a player is downed (`HP == 0`), pull the third-person camera slightly up/back (`TargetArmLength + 120`, gentle orbit around the `ADuckReviveTotem`) so the downed duck mesh never clips near the bottom edge of the viewport.
4. **Update `Tools/unreal/import_staging_assets.py`**: Extend the standalone importer script to automatically flatten UE 5.9 Interchange's `<Name>/StaticMeshes/<Name>` subfolders, set `CTF_USE_COMPLEX_AS_SIMPLE` on terrain meshes, and apply `TEXTUREGROUP_UI` + `TMGS_NoMipmaps` to icons.

---

## 5. Comprehensive Future Game Roadmap (Multi-Milestone Plan)

Execute each milestone using the **Manager + Specialized Workers** architecture (`.agents/skills/manager-worker-orchestration/SKILL.md`), ending EVERY milestone with a **PIE QA & Balance Critic** verification pass!

### Milestone A — Interactive UMG/CommonUI & Crafting/Shop Polish *(High Impact)*
Currently `ADuckHUD` is pure Canvas (`DrawHUD`), which looks sharp for HUD/read-only views, but mouse-interactive menus (hover tooltips, drag/click equip, interactive crafting recipes, multiplayer lobby) will feel 10× better in **UMG / CommonUI**:
* **Interactive `[Tab]` Inventory & Loadout (`WBP_DuckInventory`)**: Click to equip/swap weapons & armor, hover any Relic or Item icon to pop a clean floating tooltip showing exact scaling formula (`Linear`/`Hyperbolic`) and current stack math, click Consumables to use, and drop/ping items for co-op teammates!
* **Interactive Crafting Forge Modal (`WBP_DuckCraftingStation`)**: Pressing `[E]` at a Forge opens a sleek graphical 3-card station UI (*Upgrade Equipped Weapon `+N`*, *Brew Elixir*, *Forge Random Rare+ Relic*) with live Gold/Shard cost previews and a satisfying forge hammer animation + SFX + Niagara spark burst.
* **Co-op Party Frame & Ping System**: Top-left compact teammate HP/Shield/Class portraits, downed-teammate off-screen directional indicators (`REVIVE!`), and middle-mouse world ping (`"Loot Chest here!"`, `"Boss Portal Ready!"`).
* **Main Menu, Host/Join Co-op Lobby & Run Summary Screen**: Title screen with 3D Hero Duck turntable, *Solo / Host Listen Server / Join IP* menu, pre-run Character Select lobby with ready checks, and an End-of-Run Victory/Defeat Telemetry Breakdown (Total Damage, Crits, Relics, Stage Reached, MVP awards).

### Milestone B — Skeletal Animations, Held Weapons & Combat Feel ("Juice 2.0")
* **Rigged Skeletal Meshes (`SKM_DuckHero`, `SKM_BossDuck`, `SKM_Enemy*`)**: Upgrade hero/boss/enemies in Blender from rigid `StaticMesh` bobbing to lightweight stylized armatures with snappy procedural/keyframed animations: waddle run, wing flap double-jump, melee 3-hit swing follow-through, dash tuck, hit stagger, downed collapse, and duck quack emote (`[G]` key playing `SFX_DuckQuack` + beak animation!).
* **Equipped 3D Weapons & Visual Relic Attachments**: Swap real 3D weapon meshes onto the duck's wing socket, and optionally attach iconic miniature relics onto the duck (e.g., glowing Volt Coil aura, Frost Quill crystals, Golden Idol crown!).
* **Layered Camera & Audio Juice**: Add `UCameraShakeBase` micro-trauma on crits/slams/boss hits, rising combo pitch modulation on rapid consecutive hits, hit-confirm radial reticle bloom, and spatialized 3D audio attenuation + MetaSound ambient island wind/ocean waves + dynamic boss music layer!

### Milestone C — Content Scaling: 4+ Classes, 25+ Relics, 8+ Enemies & Multi-Stage Biomes
Use **`run_workflow`** with `Tools/workflows/batch_relic_pipeline.py` to scale content data-driven under `/Game/Duck/Data/` without bloating C++:
* **2–3 New Playable Duck Classes**:
  * **PYRO** (*Ember Alchemist*): Molten lobbed flasks, fire trail dash, magma mortar turret, explosive Phoenix Dive.
  * **PHANTOM** (*Rift Assassin*): Rapid dual void-daggers, shadow-step backstab, smoke decoy, execute blade storm.
  * **DRUID** (*Tide Warden* — Co-op Support): Piercing water bolts, healing/shielding totem zone, root-wave crowd control, team haste aura.
* **Relic Synergy Expansion (20–30 Total Relics)**: Add Primer + Detonator co-op synergies (e.g., *Static Feather* primes Shocked → *Thunder Egg* detonates chain AoE for ANY teammate's crit; *Shared Chalice* heals nearby teammates on pickup; *Rift Mirror* duplicates projectiles).
* **True Multi-Biome Stage Progression (`Stage 1 → 2 → 3 → Loop`)**:
  * **Stage 1 — Emerald Archipelago** *(built)*: Rolling meadows, pine groves, turquoise ocean, *The Prism Warden* boss.
  * **Stage 2 — Ashen Caldera**: Sculpted volcanic basalt terrain, glowing lava rivers (`M_DuckLava`), obsidian spires, ash embers weather, *Magma Drake / Cinder Sovereign* boss (arena floor splits into rising lava tiles!).
  * **Stage 3 — Astral Frost Peaks**: Snow-covered floating glaciers, aurora sky atmosphere, freezing blizzard gusts, *Glacial Leviathan* boss (ice-wall maze + shatterable frost cores!).
  * **Infinite Loop Mode**: After Stage 3, players choose **Extract (Victory)** or **Loop (Stage 4+ Eclipse Scaling)** with double Elites and Mythic Relics!

### Milestone D — Smarter Enemy AI (StateTree) & Boss Encounter Variety
* **Upgrade `ADuckEnemyAIController` to Unreal StateTree (`/Game/Duck/AI/ST_*`)**:
  * Explicit readable states: `SpawnGrace → Patrol/Flank → TelegraphWindup (0.45–0.85s) → ExecuteAttack → RecoveryWindow`.
  * Cooperative pack tactics (Swarmers flank while Spitters hold high ground; Chargers telegraph a glowing red laser lane before bull-rushing; Weavers zone players out of cover).
* **Additional Unique Boss Gimmicks** (data-driven via `UDuckBossData` / Boss subclasses):
  * Stage 2 Boss: **Cinder Sovereign** — melts arena sectors with rotating magma beams; players jump over sweep beams and lure boss slams into Cooling Vents to expose its core.
  * Stage 3 Boss: **Void Archon** — splits into 3 shadow clones (only the true clone casts a real shadow / carries the golden aura); striking the true clone shatters the clones for massive bonus damage.

### Milestone E — Online Co-op Multiplayer Hardening, Save Progression & Packaging
* **Automated 2–4 Player Listen Server PIE Testing**: Verify `FFastArraySerializer` replication for Inventory/Relics, co-op Revive Totem channeling & revive invulnerability, shared Boss Portal voting/countdown (`2/2 Players Ready` or 10s auto-pull), enemy HP/credit scaling per player count, and zero network bandwidth spikes or `NetMulticast` warnings.
* **Meta-Progression (`UDuckSaveGame`)**: Persistent local save unlocking new classes, starting weapon variants, cosmetic duck hats/headbands, and run history/best times (without making runs pay-to-win — keep roguelike skill pure!).
* **Linux & Windows Shipping Packaging**: Configure `DefaultGame.ini` maps-to-cook list, test `Development` & `Shipping` packaged builds, verify `< 16.6ms` frame times with 40+ active enemies + Niagara VFX + 4 co-op players.

---

## 6. Recommended Next Session Prompt Template

Any future AI agent can pick up immediately from this handoff by running:
1. Verify live `unreal-mcp` (`127.0.0.1:8000`) and optionally launch `./Tools/blender/launch_blender_mcp.sh` (`127.0.0.1:9876`).
2. Confirm clean baseline (`IsPIERunning = false`, `L_DuckArena` loaded).
3. Pick the next milestone (e.g., **Quick Wins #1–#4** → **Milestone A: Interactive UMG Crafting/Inventory + Co-op Party UI** or **Milestone B: Held 3D Weapons & Skeletal Duck Animations**), split cleanly across **Manager + Specialized Workers**, compile cleanly, and verify in PIE with the **QA Critic Worker**.
