# Duck — Complete Project State, Technical Architecture & Next-Iteration Handoff

> **Last Updated**: 2026-12-12 (Post–**Iteration 4: Elden Ring "Gilded Highlands" World Overhaul, 3 New Playable Champions (5 Total) & Single-Player Main Menu + Character Select** — see section 4)  
> **Engine**: Unreal Engine `5.9.0` (Linux Fedora 45) — `/home/gilad/UnrealEngine/5.9.0`  
> **Project**: `/home/gilad/Projects/Duck/Duck.uproject`  
> **Current Build**: `libUnrealEditor-Duck-0018.so` (**0 errors, 0 warnings**, live hot-reloaded in Unreal Editor)  
> **Latest Status**: **Compiled Cleanly, All 9 Elden Ring World/Weapon Meshes + 14 MIs + `NS_WorldGoldenMotes` + 3 Portraits + 6 Skill Icons Imported, Bound & Saved (`L_DuckArena` Golden-Hour Lighting/Fog Applied, 0 Asset Errors)**. PIE visual showcase & QA critique of the new Elden Ring world, Main Menu, Character Select, and 3 new champions is queued first thing next session (stopped cleanly at ~4% daily usage).  
> **Active Multi-Iteration Goal**: *Black Myth: Wukong*–inspired dark-mythic action-roguelike with crisp vector typography, bigger randomized world & teleporter, zero Forge Anvils, articulated walking/creature animations, and unforgettable supernatural fantasy monsters. **Iterations 1, 2, and 3A are complete**; **Iteration 3B (PIE Monster Showcase + Audio + Weather Sync) through Iteration 5** are queued below.

---

## 1. Quick-Start Onboarding for the Next AI Agent

Read these files first before making changes:
1. **`/home/gilad/Projects/Duck/GEMINI.md`** — Mandatory build commands, folder conventions, co-op replication guardrails, and Manager+Worker orchestration rules.
2. **`/home/gilad/Projects/Duck/HANDOFF.md`** *(this file)* — Full current state, Iteration 1 deliverables, exact asset/shader contracts, Multi-Critic QA scores & defects, and Iteration 2–5 roadmap.
3. **Custom Skills under `.agents/skills/`** — ALWAYS load the matching `SKILL.md` before specialized work:
   - `.agents/skills/manager-worker-orchestration/SKILL.md` — **Required** for every iteration (Manager + C++ + Blender + Unreal Tech Art + PIE QA Runner + Read-Only Visual Critics).
   - `.agents/skills/blender-to-unreal-pipeline/SKILL.md` — Blender 4.2 mesh standards & Unreal import.
   - `.agents/skills/ue-tech-art-and-vfx/SKILL.md` — Materials, Niagara VFX, PCG, Lighting, UMG via `unreal-mcp`.
   - `.agents/skills/roguelike-data-and-juice/SKILL.md` — DataAssets, combat juice, StateTree AI, co-op synergies.
   - `.agents/skills/visual-playtest-qa-loop/SKILL.md` — Closed-loop PIE input driving, screenshots, log & perf audits.

### Live Toolchain & MCP Connection Rules
* **`unreal-mcp`** (`http://127.0.0.1:8000/mcp`): Built into Unreal Editor 5.9 (`ModelContextProtocol` + `AllToolsets` plugins).
  * **CRITICAL LINUX GOTCHA**: If Unreal Editor restarts within 60 seconds of closing an active MCP session, Linux TCP `TIME-WAIT` on `127.0.0.1:8000` causes `LogHttpListener: Error: HttpListener unable to bind to 127.0.0.1:8000`. Wait until `ss -tan | grep 8000` is empty before reopening Unreal Editor.
  * `PythonScriptingTools.execute_python` expects `script` as `{"content": "...", "language": "Python"}` and returns the final expression (use `await asyncio.sleep(0)` in loops). **Batch Unreal Python work into fewer, larger scripts** to keep MCP round-trips fast and clean.
  * **UE 5.9 Interchange `.glb` Import Gotcha**: `AssetImportTask` imports `.glb` static meshes into `/Game/Duck/Meshes/<Name>/StaticMeshes/<Name>`. Flatten/move new meshes to `/Game/Duck/Meshes/<Name>`, import with `bRecomputeNormals=False` (to preserve Blender smooth/weighted normals) and `Nanite=False` on characters/props (or ensure `bUsedWithNanite=True` on materials if Nanite is enabled!), and set `CTF_USE_COMPLEX_AS_SIMPLE` on terrain meshes.
* **`blender` MCP (`127.0.0.1:9876`)**:
  * Blender 4.2.23 LTS is installed at `/home/gilad/.local/bin/blender` with `blender_mcp` addon v2.3 pre-enabled.
  * Live launch: `./Tools/blender/launch_blender_mcp.sh`
  * **PREFERRED WORKFLOW**: Execute Blender Python scripts & Cycles preview renders via live `blender` MCP (`execute_blender_code`) rather than spawning unsandboxed shell commands! Note also that system `python3` lacks `numpy`, while Blender's bundled Python has `numpy` + `PIL`.
  * Headless batch scripts:
    - `Tools/blender/build_duck_assets.py` (14 smooth high-res characters/enemies/boss/props)
    - `Tools/blender/build_open_world_assets.py` (7 open-world terrain/arch/pedestal/VFX/grass meshes)
    - `Tools/blender/build_weapons.py` (3 high-res held 3D weapons)
    - `Tools/blender/render_portraits.py` (Cycles studio-lit Aegis & Strider portraits)
    - `Tools/textures/generate_realistic_textures.py` (11 procedural UI & seamless 1024×1024 PBR maps)
* **C++ Build Command** *(requires `BypassSandbox: true` because Engine lives outside workspace; try sandboxed first per rules)*:
  ```bash
  /home/gilad/UnrealEngine/5.9.0/Engine/Build/BatchFiles/Linux/Build.sh DuckEditor Linux Development -Project=/home/gilad/Projects/Duck/Duck.uproject -WaitMutex
  ```
  Unreal Editor automatically hot-reloads new `libUnrealEditor-Duck-*.so` binaries in ~0.3–0.6s.
* **Read-Only Multi-Critic QA Pattern (Zero Extra MCP Calls)**:
  * Run ONE tight `PIE QA Capture Runner` worker to capture 5–6 `1280px` PIE screenshots + `GetFrameTimings` + `GetLogEntries` and call `StopPIE`.
  * Then run **2–3 parallel `research` subagents** (**UI/UX Art Director Critic**, **3D/Environment/Shader Art Director Critic**, and optionally **Combat/Gameplay Critic**) that ONLY call `read_file` on the captured PNGs to score and generate concrete pixel-level fixes for the next iteration!

---

## 2. Game Vision & Core Design Pillars

* **Concept**: A *"Muck-like, but better"* **1–8 player Online Co-op Action-Roguelike** with third-person *Risk of Rain 2* / *Valheim* feel and **high-resolution, semi-realistic stylized craft** (cohesive PBR tactile surfaces, dramatic Lumen lighting, dark-fantasy obsidian/gold RPG UI — NOT flat greyboxes or blocky low-poly cones).
* **Zero Tedious Gathering**: Players earn **Gold**, **Rift Shards**, and **Loot Drops** from combat, chests, and challenge shrines, then upgrade/craft gear at stage crafting stations.
* **Dual Item System**:
  1. **Equipment & Backpack (`UDuckInventoryComponent`)**: Weapons (upgradeable `+N` at Forge), Armor, Consumables (`[1]`/`[2]` quick-use), Materials. ***(Replaced in Iteration 3A.5: no backpack or armor. The weapon belongs to the class, and the player carries ONE active item on `[Q]` with a cooldown.)***
  2. **Roguelike Relics (`UDuckRelicComponent`)**: Stackable passive stat items (`Linear` / `Hyperbolic` / `Logarithmic` scaling) with event-driven GAS combat procs (`OnHit`, `OnCrit`, `OnKill`, `OnDodge`, `OnAbilityUsed`, `OnDamaged`).
* **Smart Difficulty Scaling**: Credit-based Threat Director (`UDuckThreatDirectorComponent`) + dynamic **Stage Themes** (*Meteor Storm*, *Blood Moon*, *Arcane Tempest*) + mechanical **Elite Affixes** (*Blazing*, *Voltaic*, *Glacial*, *Vampiric*).
* **Dedicated Isolated Boss Arenas**: Activating the Stage **Boss Portal** (or debug `[F8]`) teleports the co-op party to an isolated volcanic obsidian Boss Island (`X = 16000`), where Stage 1 Boss **THE PRISM WARDEN** raises a translucent holographic forcefield at 65% & 30% HP tethered to destructible Resonance Pylons (`State.BossShattered` `+50%` damage window).
* **Architecture Mandate**: Keep every system **generic, modular, data-driven (`UPrimaryDataAsset`), server-authoritative (`HasAuthority()`), and easy to extend**.

---

## 3. Complete Inventory of What Has Been Built (Verified Post–Iteration 1)

### A. C++ Core Architecture (`Source/Duck/`)
Dependencies in `Duck.Build.cs`: `Core`, `CoreUObject`, `Engine`, `InputCore`, `EnhancedInput`, `GameplayAbilities`, `GameplayTags`, `GameplayTasks`, `AIModule`, `NavigationSystem`, `NetCore`, `UMG`, `Slate`, `SlateCore`, `Niagara`, `OnlineSubsystem`, `OnlineSubsystemUtils`.

| Directory | Files | Key Implemented Features |
| :--- | :--- | :--- |
| **Root** | `Duck.h/.cpp`, `Duck.Build.cs`, `DuckTypes.h` | Shared enums, `FDuckStatBonus`, `FDuckDamageFeedback`, `DuckColors`. |
| **`Core/`** | `DuckContentRegistry`, `DuckGameMode`, `DuckGameState`, `DuckPlayerState`, `DuckPlayerController`, `DuckTelemetrySubsystem` | Auto-scans `/Game/Duck/Data/`; Listen Server stage/boss/wipe/restart; `PlayerState`-owned ASC + Inventory + Relics; Enhanced Input (`WASD`, `Mouse`, `Space`, `LMB`, `RMB`, `Shift`, `R` Special, `Q` Active Item, `E`, hold `Tab`, `C` (then `1`/`2` to pick a class), debug: `F6` Restart, `F7` Grant Loot/Relic, `F8` Boss Arena); CSV combat telemetry (`Saved/Telemetry/DuckCombatTelemetry.csv`). |
| **`GAS/`** | `DuckGameplayTags`, `DuckAttributeSet`, `DuckDamageExecCalculation`, `DuckAbilitySystemComponent`, `DuckGameplayAbility`, `DuckAbilities` | 17 replicated attributes; damage execution (`State.Invulnerable`, `+50%` `State.BossShattered`, armor mitigation, lifesteal, player-only crits); 7 generic abilities wired to Niagara VFX & `SlashArc`. |
| **`Character/`** | `DuckCharacterBase`, `DuckPlayerCharacter`, `DuckCharacterClassData` | `TryApplyCustomMesh(...)` preserving per-slot `CustomMeshMIDs`, `HitFlash` (`1.0 -> 0.0` over `0.12s`), multicast Niagara/SlashArc/DamageNumber RPCs, `UDuckCombatJuiceComponent`, multi-jump, Downed → `ADuckReviveTotem` → Revive. *(NOTE: `WeaponMesh` is still a placeholder bar — attach `SM_Weapon_*` in Iteration 2!)* |
| **`Combat/`** | `DuckCombatJuiceComponent`, `DuckProjectile`, `DuckHazardZone`, `DuckTurretActor`, `DuckVfxBurst` | Squash-and-stretch, co-op-safe actor-local hitstop on crits, pitch-randomized SFX, piercing/homing/explosive projectiles, `ADuckHazardZone` (`M_DuckTelegraphRing` + `NS_MeteorImpact`), crystal turret, `ADuckVfxBurst` (`SlashArc`, `ShockwaveRing`, `SpawnNiagaraEffect`). |
| **`Items/`** | `DuckItemData`, `DuckRelicData`, `DuckInventoryComponent`, `DuckRelicComponent` | Replicated weapon + single active item (`ActiveItem`, `ActiveItemReadyTime`) & `FFastArraySerializer` Stackable Relics; event-driven proc listener. |
| **`Enemies/`** | `DuckEnemyData`, `DuckEnemyCharacter`, `DuckEnemyAIController` | 4 archetypes (*Rift Swarmer*, *Prism Spitter*, *Obsidian Charger*, *Hex Weaver*) using high-res `SM_Enemy*` meshes + 4 Elite Affixes. |
| **`Boss/`** | `DuckBossCharacter`, `DuckBossPylon`, `DuckBossPortal` | **THE PRISM WARDEN** (`SM_BossDuck`, 8k tris) with translucent Phase-2 Barrier (`M_DuckEnergyShield`), destructible `SM_BossPylon`s with tethers, and sculpted `SM_BossPortalArch` + `M_DuckPortalVortex`. |
| **`Stage/`** | `DuckWorldBuilder`, `DuckThreatDirectorComponent`, `DuckStageThemeComponent`, `DuckStageThemeData` | Open-world sculpted terrain (`SM_StageTerrain`, `SM_BossTerrain`, `SM_DistantIslands`, `M_DuckStylizedWater`) with `SampleGroundZ` terrain-snapped spawning; Stage-1 14s Meteor Storm grace + 3.5s spawn grace. |
| **`World/`** | `DuckInteractableInterface`, `DuckLootChest`, `DuckLootPickup`, `DuckCraftingStation`, `DuckRiskShrine`, `DuckReviveTotem` | Wired to high-res Blender meshes (`SM_LootChest`, `SM_LootPedestal`, `SM_CraftingStation`, `SM_RiskShrine`, `SM_ReviveTotem`). |
| **`UI/`** | `DuckHUD` *(Iteration 1 Overhaul)* | sRGB-corrected (`FromSRGBColor`) dark brushed-obsidian + brushed-gold + forged-iron RPG Canvas HUD; loads `T_UI_ObsidianPanelBg`, `T_UI_SlotSocket`, `T_UI_Portrait_{Aegis,Strider}`, and all 21 `T_Icon_*` logos; hold-`[Tab]` compact panel (relic logos with hover descriptions + plain-number stats; NO health/shield, bars, gun or abilities), `[C]` Class Picker, Main HUD & Boss bar. |

### B. Unreal Content Assets (`/Game/Duck/`) & Staged Assets (`AssetsStaging/`)

#### 1. Master Materials (8) & Instances (71) — Shared Shader Contract
All C++ systems expect these **exact asset paths and parameter names**:
* `/Game/Duck/Materials/M_DuckStylized` (`DefaultLit`, Opaque, 283 PS instr, 0 errors):
  * Core C++ params: `BaseColor`, `AccentColor`, `EmissiveColor`, `EmissiveIntensity` (`1.0`), `HitFlash` (`0..1`), `Roughness` (`0.52`), `Metallic` (`0.05`).
  * **NEW Iteration 1 PBR Detail params**: `DetailAlbedoTexture`, `DetailNormalTexture`, `DetailRoughnessTexture` (default `T_PBR_Stone_*`), `DetailUVScale` (`1.0`), `DetailAlbedoStrength` (`0.28`), `DetailNormalStrength` (`0.65`), `DetailRoughnessStrength` (`0.35`).
* `/Game/Duck/Materials/M_DuckStylizedGround` (`DefaultLit`, Opaque, 371 PS instr, 0 errors):
  * Core params: `BaseColor`, `SecondaryColor`, `NoiseScale` (`0.0025`), `Roughness` (`0.78`).
  * **NEW Iteration 1 World-Space PBR params**: `WorldPosition.XY * DetailUVScale` (`0.0022`) sampling `DetailAlbedoTexture`, `DetailNormalTexture`, `DetailRoughnessTexture` (default `T_PBR_Grass_*`; overridden to `T_PBR_Stone_*` on plaza stone, dirt path, and volcanic boss floor).
* `/Game/Duck/Materials/M_DuckEmissive` (`Unlit`, Opaque): `EmissiveColor`, `PulseSpeed`.
* `/Game/Duck/Materials/M_DuckEnergyShield` (`Translucent`, `Unlit`, `TwoSided`): `ShieldColor`, `PulseSpeed`, `RimPower`, `OpacityScale`.
* `/Game/Duck/Materials/M_DuckTelegraphRing` (`Translucent`, `Unlit`, `TwoSided`): `RingColor`, `FillProgress`, `PulseSpeed`.
* `/Game/Duck/Materials/M_DuckSlashArc` (`Translucent`, `Unlit`, `TwoSided`): `SlashColor`, `FadeAlpha`.
* `/Game/Duck/Materials/M_DuckPortalVortex` (`Translucent`, `Unlit`, `TwoSided`): `PortalColor`, `SpinSpeed`.
* `/Game/Duck/Materials/M_DuckStylizedWater` (`DefaultLit`, Opaque): `DeepColor`, `ShallowColor`, `WaveSpeed`.
* `/Game/Duck/Materials/Instances/MI_*`: **71 instances** (all material slots assigned across all imported meshes).

#### 2. Stylized 3D Static Meshes — 21 Imported + 3 Staged Weapons (24 total `.glb`)
* **Re-Imported Smooth High-Res Characters, Boss & Props (14 — Iteration 1 Upgraded, `Nanite=False`, `bRecomputeNormals=False`)**:
  * `SM_DuckHero` (**7,272 tris**, 10 slots), `SM_BossDuck` (**8,000 tris**, 4 slots), `SM_BossPylon` (2,184 tris)
  * `SM_EnemySwarmer` (3,292 tris), `SM_EnemySpitter` (4,208 tris), `SM_EnemyCharger` (4,244 tris), `SM_EnemyWeaver` (2,540 tris)
  * `SM_LootChest` (2,322 tris), `SM_RiskShrine` (2,220 tris), `SM_ReviveTotem` (2,696 tris), `SM_CraftingStation` (2,016 tris)
  * `SM_IslandRock` (1,728 tris), `SM_RuinPillar` (2,500 tris), `SM_StylizedTree` (3,768 tris)
* **Open-World & VFX Meshes (7 — Imported)**:
  * `SM_StageTerrain` (`CTF_USE_COMPLEX_AS_SIMPLE`), `SM_BossTerrain` (`CTF_USE_COMPLEX_AS_SIMPLE`), `SM_DistantIslands` *(needs replacement in Iteration 2 — faceted cones!)*, `SM_BossPortalArch`, `SM_LootPedestal`, `SM_VfxSlashArc`, `SM_GrassClump`.
* **NEW Staged Held 3D Weapons (3 — Ready in `AssetsStaging/Meshes/`, NOT YET IMPORTED into Unreal!)**:
  * `SM_Weapon_ThundercladBlade.glb` (2,396 tris, 4 slots: `M_WepSteel`, `M_WepGold`, `M_WepLeather`, `M_WepGlowCyan`)
  * `SM_Weapon_StarforgedCarbine.glb` (2,364 tris, 4 slots: `M_WepGunmetal`, `M_WepGold`, `M_WepGrip`, `M_WepGlowArcane`)
  * `SM_Weapon_VoidfangEdge.glb` (2,066 tris, 4 slots: `M_WepObsidian`, `M_WepSilver`, `M_WepGrip`, `M_WepGlowVoid`)
  * *Contract*: Grip pivot at `(0,0,0)`, blade/muzzle pointing along `+X`, spine/scope `+Z`.

#### 3. Textures (34 total imported)
* **4 High-Res UI & Hero Portrait Textures (`/Game/Duck/Textures/UI/`, `TEXTUREGROUP_UI`, `TMGS_NoMipmaps`, `TC_EditorIcon`)**:
  * `T_UI_ObsidianPanelBg` (1024×1024), `T_UI_SlotSocket` (512×512), `T_UI_Portrait_Aegis` (512×512), `T_UI_Portrait_Strider` (512×512).
* **9 Seamless 1024×1024 PBR Maps (`/Game/Duck/Textures/PBR/`, `TA_Wrap`)**:
  * `T_PBR_{Stone,Grass,Metal}_Albedo` (`sRGB=True`, `TC_Default`)
  * `T_PBR_{Stone,Grass,Metal}_Normal` (`sRGB=False`, `TC_Normalmap`)
  * `T_PBR_{Stone,Grass,Metal}_Roughness` (`sRGB=False`, `TC_Grayscale`)
* **21 Painted 512×512 Game Icons (`/Game/Duck/Textures/Icons/T_Icon_*`)**: 6 items, 8 relics, 7 skills.

#### 4. Niagara VFX (7), Audio SFX (12), Editable DataAssets (23) & Level (`L_DuckArena`)
* **Niagara (`/Game/Duck/VFX/`)**: `NS_HitImpact`, `NS_CritExplosion`, `NS_ArcaneBoltBurst`, `NS_SlashSparks`, `NS_ShockwaveBurst`, `NS_DashBurst`, `NS_MeteorImpact`.
* **Audio (`/Game/Duck/Audio/`)**: 12 stylized `.wav` SFX (`SFX_DuckQuack`, `SFX_AttackSwing`, `SFX_HitImpact`, `SFX_CritImpact`, `SFX_DashWhoosh`, `SFX_JumpPop`, `SFX_RelicPickup`, `SFX_ChestOpen`, `SFX_ShrineActivate`, `SFX_ReviveChime`, `SFX_BossTelegraph`, `SFX_PylonShatter`).
* **DataAssets (`/Game/Duck/Data/`)**: 2 Classes, 6 Items, 8 Relics, 4 Enemies, 3 Themes.
* **Level (`/Game/Duck/Maps/L_DuckArena`)**: Clean 6 actors (`Duck_SunLight`, `Duck_SkyAtmosphere`, `Duck_SkyLight`, `Duck_AtmosphereFog`, `Duck_PostProcess`, `Duck_PlayerStart`), tuned to golden-hour Lumen lighting.

---

## 4. Iteration 2 Completed Overhaul & Next-Pass Findings (Target: Iterations 3–5)

### Completed in Iteration 2 (Verified Compiled & PIE-Tested — 0 Errors, 0 Warnings!)
1. **Vector FreeType Typography & Minimalist Dark-Mythic UI (`Source/Duck/UI/DuckHUD.*`, `Core/DuckPlayerController.*`, `/Game/Duck/UI/Fonts/`)**:
   - Imported inline `UFontFace`s and built runtime composite vector `UFont`s **`/Game/Duck/UI/Fonts/F_DuckSerif`** (`STIXTwoText`) and **`/Game/Duck/UI/Fonts/F_DuckSans`** (`OpenSans`).
   - Replaced 100% of blurry scaled `AHUD::DrawText` bitmap calls with **`Canvas->DrawItem(FCanvasTextItem)`** + `FSlateFontInfo` + native `FFontOutlineSettings` + `FontMeasureService` (`13pt` floor to `34pt` banners).
   - Suppressed all combat HUD rendering behind `[Tab]`/`[C]` modals (zero ghosting!), cut ~45% verbose UI text, added flanking `[1]`/`[2]` consumable quick-slots, fixed Class Picker 3-column non-overlapping stat rows, added distant **`BOSS RIFT · Xm`** compass indicator, and added the **4-Phase Animated Calligraphic Loot Reveal Banner** (`FDuckLootRevealBanner` + `ClientNotifyRelicAcquired` / `ClientNotifyItemAcquired`).
2. **Removed Forge Anvils Cleanly**:
   - Disabled all 3 `ADuckCraftingStation` spawns in `DuckWorldBuilder.cpp` (source files preserved on disk), destroyed any level-placed anvils on authority, removed `"LOOT CHESTS & FORGE"` & upgrade text from UI/registry, and compensated with **10–12 Loot Chests (3 Rare Rift Vaults)**, **3–4 Risk Shrines**, and **1 Starter Free Relic** near the randomized spawn.
3. **2.25× Bigger World + Replicated Randomized Spawns & Teleporter (`Tools/blender/build_wukong_world_assets.py`, `DuckWorldBuilder.*`, `DuckGameMode.cpp`, `DuckThreatDirectorComponent.cpp`)**:
   - Rebuilt **`SM_StageTerrain`** (`R_coast=122m`, 16k tris, smooth meadows + sharp >34° basalt cliffs, 8 flat `<2.7°` landmark clearings, 5 material slots incl. `MI_TerrainMossStone`), **`SM_DistantIslands`** (18 sculpted Zhangjiajie karst monoliths, `189.7m` clearance from Boss Arena), **`SM_BossTerrain`** (sunken obsidian temple), **`SM_StylizedTree`** (gnarled mythic pine), and **`SM_IslandRock`** (mossy basalt crag).
   - Relocated `BossArenaCenter` to `(42000, 0, 140)`, expanded Ocean Plane (`scale 2600`), raised `MaxStageSpawnRadius = 9400`, and added replicated `StageLayoutSeed` (`FRandomStream`) randomizing **Player Spawn** across the 8 landmarks, placing **Boss Portal** `>= 9500 uu` away with twin guardian monoliths, and scattering 4 `UInstancedStaticMeshComponent`s (**85–110 trees, 55–70 boulders, 18–24 pillars, 340–400 grass clumps**).
4. **Monumental Teleporter, Articulated Chest, Held 3D Weapons & Procedural Animations**:
   - Imported & wired all 3 held 3D weapons (`SM_Weapon_StarforgedCarbine`, `SM_Weapon_ThundercladBlade`, `SM_Weapon_VoidfangEdge`) via `WeaponPivot` (`SetCustomWeaponMesh`) and fixed the stray white-bar / Boss chest cross artifact!
   - Rebuilt **`SM_BossPortalArch`** (7.6m ancient basalt & bronze gateway) + **`SM_PortalRuneRing`** (counter-rotating animated ring + `NS_PortalAmbient` + activation surge), split **`SM_LootChest_Base` + `SM_LootChest_Lid`** (elastic hinge-open animation `Pitch 0° -> +108°` + parabolic loot launch), and built **`SM_VfxProjectileBolt`** + `NS_ProjectileTrail`.
   - Implemented **`EDuckAnimAction`** procedural animation engine on `ADuckCharacterBase` (3-hit melee combo swings, ranged kickback, run lean/bank/bob/idle breathe/jump/land dip, 360° mist-step dash, ability cast/leap slam, **3D Item-Receive triumph flourish + spiraling spirit-orb absorption**, enemy telegraph/stagger/tumbling death collapse, and boss levitation/shatter slump).
5. **Black Myth: Wukong Shaders, Lighting & Combat VFX (`/Game/Duck/Materials/`, `/Game/Duck/VFX/`, `L_DuckArena`)**:
   - Upgraded `M_DuckStylizedGround` (multi-scale world-aligned PBR + `VertexNormalWS.Z` slope cliff-vs-moss blending), `M_DuckSlashArc` (sumi-e ink outer wash + molten gold razor edge), `M_DuckPortalVortex`, unified brushed bronze-gold (`MI_BossGold`, `MI_ChestGold`, `MI_PortalGold`), glossy `Roughness 0.12` crystals, and fixed **ALL Nanite + InstancedStaticMesh usage flags (`0` warnings!)**.
   - Added **`Duck_VolumetricCloud`**, golden-hour low sun (`Pitch -24°`), misty mountain aerial perspective fog, and ACES filmic post-process in `L_DuckArena`.
   - Rebuilt all 9 Niagara VFX systems (`NS_HitImpact`, `NS_CritExplosion`, `NS_SlashSparks`, `NS_DashBurst` Cloud-Step Mist, `NS_ProjectileTrail`, `NS_ItemReceive`, `NS_PortalAmbient`, `NS_ShockwaveBurst`, `NS_MeteorImpact`) with velocity-stretched molten-gold sparks + dark sumi-e ink smoke, paired with C++ asymmetric hitstop (`0.024s`/`0.052s`) & damped spring directional camera punch/shake/FOV punch!

### Completed in Iteration 3A (Articulated Walking Animations & 4 Dark-Mythic Fantasy Monsters — Compiled & Imported!)
1. **17 Articulated Blender Assets Built & Imported (`Tools/blender/build_wukong_creatures.py` → `/Game/Duck/Meshes/`, 100% material slots bound, Nanite=False)**:
   - **Articulated Hero Duck**: `SM_DuckHero` (6,240 tris torso/head/armor without static feet/wings) + `SM_DuckHero_FootL/R` (1,212 tris each, hip-pivoted at `(-2, ∓15, 26)`) + `SM_DuckHero_WingL/R` (788 tris each, shoulder-pivoted at `(-4, ∓32, 56)`).
   - **Rift Stalker** *(was Rift Swarmer)*: `SM_EnemySwarmer` (5,472 tris hunched obsidian-chitin & bleached-bone oni-mantis with magma spine ridges) + articulated curved scythe-claws `SM_Swarmer_ClawL/R` (568 tris each, `(34, ∓30, 102.9)`).
   - **Jade Seraph** *(was Prism Spitter)*: `SM_EnemySpitter` (5,076 tris coiled jade dragon-serpent with split 3-jawed porcelain lotus mask & luminous emerald venom-sac) + articulated spirit-silk wing crescents `SM_Spitter_WingL/R` (864 tris each, `(-14, ∓16, 145)`).
   - **Obsidian Behemoth** *(was Obsidian Charger)*: `SM_EnemyCharger` (6,400 tris towering basalt & hammered war-bronze bull-demon with colossal curved horns & blazing chest furnace) + grinding broken bronze wheel-halo `SM_Charger_Halo` (2,256 tris, `(-58, 0, 188)`).
   - **Void Oracle** *(was Hex Weaver)*: `SM_EnemyWeaver` (5,864 tris legless levitating bell-wraith with blindfolded gilded third-eye mask & tattered midnight robes) + dual counter-rotating gyroscopic eclipse rings `SM_Weaver_RingOuter/Inner` (2,144 + 1,848 tris, `(-10, 0, 148)`).
   - **Sculpted Elite Halo Crown**: `SM_EliteHaloCrown` (1,520 tris ornate rotating mythic crown replacing the basic cone on Elites, mounted at `Z=255`).
2. **True Articulated Walking & 5 Unique Creature Gaits (`DuckCharacterBase.*`, `DuckPlayerCharacter.cpp`, `DuckEnemyCharacter.*`, `DuckContentRegistry.cpp`)**:
   - Added `AnimPartL1/R1/L2/R2` + `EDuckLocomotionGait` (`HeroBiped`, `PredatorStalk`, `SeraphHover`, `BehemothStomp`, `OracleLevitate`) with synced multi-part `HitFlash`.
   - **`HeroBiped`**: Authentic 2-foot stride (swing arc + planted stance), half-cycle `NS_FootstepDust` puffs, counter-phase wing pump, airborne wing flare/flutter, dynamic melee/dash wing sweeps, double-frequency torso cadence & hip weight-shift roll.
   - **Monster Gaits & Supernatural Powers**: Rift Stalker low hunched gallop + counter-slashing scythe-claws + crimson-amber lunge `SlashArc`; Jade Seraph serpentine hover + spirit-wing beats + jade-emerald twin-burst bolts; Obsidian Behemoth heavy stomping trudge + `NS_FootstepDust` + grinding wheel-halo (`260°/s` surge) + molten cinder charge wake; Void Oracle eerie silent levitation + dual tilted gyroscopic rings (`4.5×` cast surge) + vertical violet-gold sky-pillar ritual beam!
   - Added **25s / 650 uu Stage-1 Safe Spawn Grace** in `DuckStageThemeComponent.cpp` & `DuckThreatDirectorComponent.cpp` so players never die AFK at spawn while checking UI.
3. **15 Dark-Mythic Creature Material Instances + 5 Supernatural Niagara VFX (`/Game/Duck/Materials/Instances/`, `/Game/Duck/VFX/`)**:
   - All 15 creature PBR MIs (`MI_Swarmer*`, `MI_Spitter*`, `MI_Charger*`, `MI_Weaver*`, `MI_EliteHalo`) + 5 lightweight Niagara systems (`NS_EnemyAura_Cinder`, `NS_EnemyAura_Jade`, `NS_EnemyAura_Magma`, `NS_EnemyAura_Void`, `NS_FootstepDust`) compiled (`UpToDate`, 0 errors, 0 warnings) and saved.

### Completed in Iteration 3A.5 (User-Requested Gameplay/UI Changes + Full QA Loop — Compiled, 3 PIE QA Passes, Final PASS)
Run with the Manager + Workers flow: QA capture runner, 3 read-only critics (UI 7/10, 3D 7/10, gameplay 7/10, all scored before the fixes), C++ worker, 2 more QA passes.
1. **Gun**: bolts and flash leave the barrel tip (`SetWeaponMuzzle` / `GetWeaponMuzzleLocation`). The shot origin ignores body animation, the gun pitches with aim, and the crosshair trace hits living enemies, boss and pylons but never teammates.
2. **Tab panel (user brief, keep it this way)**: hold to open; relic logos + plain numbers only. Hovering the bottom ability dock shows `AbilityDescription`; dock names come from `AbilityHudLabel`.
3. **Risk-of-Rain items**: one active item on `[Q]` (`UDuckItemData::ActiveCooldown`, default 45 s; the cooldown belongs to the slot, so swapping does not reset it). Picking up another drops the old one. Chests give relics, active items or gold. Voidfang Edge and Aegis Riftplate no longer drop (assets kept). Only Elixir of Mending and Berserk Tonic exist so far.
4. **World**: the editor waits for solid meshes before building the stage. `SampleGroundZ` counts only terrain as ground; chests/shrines need a spot clear of foliage (`IsClearOfFoliage`). Players who fall off an island return to safe ground; fallen enemies are removed.
5. **Co-op**: runtime terrain/props are net-addressable, so clients follow restarts and stage changes. Class order is sorted (Aegis = 1, Strider = 2).
6. **Boss**: pylons take damage and can be broken again in the 30% phase (tags use set counts, not stacked loose tags).
7. **Camera**: frame-rate-independent punch spring (no more NaN view at low fps); capsules, trees and pillars no longer push the camera in.
8. **Options menu**: `[P]` (plus `Esc` outside the editor, where `Esc` is the editor's Stop key). `UDuckSettings` saves to `GameUserSettings.ini`; `DrawOptionsMenu` draws it and handles the mouse. Motion blur is off by default (user request). Pauses only when one player is in the game.
9. **Collision shapes**: trees collide as a trunk capsule only, pillars and the portal arch use their visible mesh, rocks/shrines/totems use several hulls. Never put a single auto-convex hull on these, it makes invisible walls.

**Known leftovers**
- `ReplicatedGameplayEffect with no UGameplayEffect def` still logs on clients for stat-bonus effects built at runtime. Values replicate; the proper fix is one native SetByCaller effect class.
- Restart keeps relics, gold, weapon level and the active item. Switching class fully heals. Both are design decisions for the user.
- The revive totem floats about 1 m. At ~1018 px width, 3-digit gold pushes `SHARDS` slightly past the vitals box.
- The boss's 30% barrier is skipped if it dies inside the shattered window.
- Sound was never checked (QA runs muted), including the new `[Q]` sound.

**Windows notes**: engine at `C:\Users\alons\Epic Games\UE_5.9`; build with `Engine\Build\BatchFiles\Build.bat DuckEditor Win64 Development -Project=<path>\Duck.uproject -WaitMutex` with the editor closed. Only one editor can own MCP port 8000: an open Project Browser blocks it.

### Completed in Iteration 3B (Boss Crystals, 1.8× Map, Tree-on-Tree Fix, 3 New Enemies, 10 New Items/Relics, Movement Feel — Manager+Workers + Full PIE QA PASS + Visual Critic Polish!)
1. **Boss Crystals (`ADuckBossPylon`, `ADuckBossCharacter`, `DuckTurretActor`, `DuckRelicComponent`, `DuckHUD`)**:
   - Dynamic per-slot MID state clarity: **Active** (saturated cyan `EmissiveIntensity=2.2`, spinning floating crystal + cyan tether beam to Boss), **Inactive** (dim dark slate, crystal hidden & `NoCollision`), **Shattered** (dark burnt obsidian, lowered pedestal scale). Rim crystals re-tinted warm volcanic amber-ember.
   - `NetMulticast` damage numbers (`HitLoc`), hit-flash, squash shake, `NS_HitImpact`, `NS_CritExplosion`, `SFX_PylonShatter`, `SFX_BossTelegraph`; ignores `ECC_Camera`; active pylons prioritized by Strider Turrets, ChainLightning, HomingMissiles, ExplosiveNova, and HazardZones.
   - Boss HP clamps cleanly at 65% & 30% on phase transitions so neither crystal phase is skipped; `[F6]` RestartRun deactivates pylons & resets `[Q]` cooldown; HUD displays dark-backed `RESONANCE PYLON` world bars & off-screen directional waypoints.
2. **1.8× Larger Map & Zero Trees-on-Trees (`build_wukong_world_assets.py`, `DuckWorldBuilder.*`, `DuckThreatDirectorComponent.cpp`)**:
   - Rebuilt `SM_StageTerrain` (`R_playable=188m`, `R_coast=220m`, 32.4k tris, all 8 clearings verified `0.00°` flat) & `SM_DistantIslands` (`R=394..478m`, `354.6m` clearance from relocated `BossArenaCenter=(78000, 0, 140)`), tuned `Duck_AtmosphereFog`.
   - Fixed tree stacking completely via `SampleGroundZWithNormal` (ignoring foliage ISMs), clearing/slope exclusions (`Normal.Z >= 0.80`), tree-to-tree `(ScaleA+ScaleB)*320 uu` spacing, and cross-prop spacing. Verified in PIE: **207 trees, min pairwise distance `705.22 uu`, 0 pairs `< 500 uu`, 0 elevated trees**.
3. **Movement Feel Overhaul (`DuckPlayerCharacter.*`, `DuckCharacterBase.*`, `DuckAbilities.*`, `DuckPlayerController.*`)**:
   - Snappy accel/braking (`4400`/`4000`), high air control (`0.82`), coyote time (`0.13s`), jump input buffer (`0.14s`), variable jump height (`0.56x` release cut + `2.10` falling gravity), directional air-jump steering, RoR2-style Sprint Toggle (`LeftCtrl`, `+30%` speed), **2-charge momentum Dash** (`LeftShift`, `2.0s` recharge, `0.20s` low-gravity glide, HUD charge badge), landing-triggered `UGA_DuckLeapSlam`, and directional strafe foot-stride animation.
4. **3 New Articulated Dark-Mythic Enemies (`Tools/blender/build_new_enemies.py`, `DuckEnemyCharacter.*`, `/Game/Duck/Data/Enemies/`)**:
   - **Ashen Lantern Wraith** (`SM_EnemyWraith` + `SM_Wraith_LanternL/R`, 3-bolt spread fan + Misty Blink), **Jade Terracotta Sentinel** (`SM_EnemySentinel` + `SM_Sentinel_ShieldL/R`, Jade Earth-Slam + ally shield bolster), **Stormclaw Tengu** (`SM_EnemyTengu` + `SM_Tengu_WingL/R` + `NS_EnemyAura_Voltaic`, high-speed flank + Lightning Dive-Slash). 9 PBR MIs created/bound; Threat Director upgraded to `SpawnWeight` weighted selection (now **7 enemies total**).
5. **4 New Active Items `[Q]` + 6 New Passive Relics (`DuckInventoryComponent.*`, `DuckRelicComponent.*`, `DuckContentRegistry.cpp`, `/Game/Duck/Textures/Icons/`)**:
   - **Active Items (6 total)**: added **Stormcaller Bell**, **Jade Aegis Mirror**, **Galewing Talisman**, **Cinder Censer** via `EDuckActiveItemEffect`.
   - **Relics (14 total)**: added **Windrunner Bell**, **Executioner's Seal** (execute bonus `<35% HP`), **Sunfire Lantern**, **Lotus Ward**, **Tempest Quiver**, **Soul Harvest Chalice** (co-op teammate heal).
   - Generated & imported 10 painted `512×512` icons (`T_Icon_*`), created all 13 DataAssets under `/Game/Duck/Data/`, silenced `SM_VfxSlashArc` Nanite warning, and applied Multi-Critic HUD contrast/formatting polish (`28.4k` damage formatting, Top-Right spacing, dark waypoint pills, `BOSS RIFT` safe margins).

### Completed in Iteration 4 (Elden Ring World Overhaul, 3 New Champions & Single-Player Main Menu + Character Selection — Compiled & All Assets Saved!)
1. **Elden Ring "The Gilded Highlands" World Overhaul (`Tools/blender/build_elden_world_assets.py`, `DuckWorldBuilder.*`, `/Game/Duck/Meshes/`, `/Game/Duck/Maps/L_DuckArena`)**:
   - Built & imported 7 architectural/biome landmarks (`SM_EldenGreatTree` 42m golden world-tree, `SM_GoldenTree` with trunk-only capsule, `SM_EldenRuinsArch`, `SM_EldenWatchtower`, `SM_GraceBrazier`, `SM_EldenMonument` all with `CTF_USE_COMPLEX_AS_SIMPLE`, and `SM_WildflowerPatch` walkable foliage) + 11 PBR MIs + `NS_WorldGoldenMotes`.
   - Replaced uniform random scatter with composed architecture: 42m Great-Tree northern focal landmark, welcoming Spawn Sanctuary archway + Grace braziers, alternating Ruined Sanctums & Highland Watchtowers across all 8 clearings, roadside Guidance-of-Grace waystones & spanning road archways, clustered rock outcrops, mixed golden/pine groves (preserving unified zero-stack spacing), ~1,200+ clustered wildflowers, and sculpted Boss Arena ruins.
   - Upgraded `MI_Terrain*` to sunlit Limgrave/Altus golden-emerald tones and tuned `L_DuckArena` (`Duck_SunLight` low `-19°` amber light shafts, `Duck_SkyLight` `1.65` cool slate fill, `Duck_AtmosphereFog` golden-slate aerial haze).
2. **3 New Playable Champions (5 Total) + 9 New GAS Abilities (`DuckAbilities.*`, `DuckContentRegistry.cpp`, `DuckTurretActor.*`, `DuckPlayerCharacter.cpp`)**:
   - **Pyre Seer** (`SM_Weapon_SolarStaff`, `T_UI_Portrait_PyreSeer`): `UGA_DuckFirebolt`, `UGA_DuckSolarEruption`, `UGA_DuckDash`, `UGA_DuckSupernovaRing`.
   - **Umbra Blade** (`SM_Weapon_VoidfangEdge`, `T_UI_Portrait_UmbraBlade`, `+1 BaseBonusJumps`): `UGA_DuckShadowFlurry`, `UGA_DuckShadowFan`, `UGA_DuckDash`, `UGA_DuckEclipseBlink`.
   - **Verdant Warden** (`SM_Weapon_GroveHalberd`, `T_UI_Portrait_VerdantWarden`): `UGA_DuckThornLance`, `UGA_DuckGaleCyclone`, `UGA_DuckDash`, `UGA_DuckSanctuaryTotem` (healing + zapping emerald spire).
   - Rendered & imported all 3 Cycles studio hero portraits + 6 bespoke `512×512` skill icons (`T_Icon_Skill_*`).
3. **Elden Ring Main Menu + Single-Player Character Selection (`DuckGameMode.*`, `DuckPlayerController.*`, `DuckHUD.*`)**:
   - Boots directly into live sunlit `EDuckStagePhase::MainMenu` with paused enemies/weather and live cinematic camera framing the Sanctuary Archway & Golden Great-Tree.
   - **Main Menu**: Embossed **`DUCK — SHATTERED REALMS`** title + clickable/keyboard `PLAY`, `OPTIONS`, `QUIT`.
   - **Character Selection**: Smooth 3/4 Hero Showcase camera, bottom bar of 5 gilded portrait cards live-previewing the 3D hero & weapon, right-side Obsidian Hero Dossier (lore, stats, all 4 abilities with icons), **`EMBARK`** & **`BACK`**. Pause/Options menu also includes **`MAIN MENU`**.

### Concrete Polish Items Queued for Next Session (Priority #1: PIE Showcase & Visual Critic Pass of Iteration 4)
1. **Live PIE Visual Verification & Tuning of the 4 New Monsters + Articulated Walking**:
   - Spawn all 4 dark-mythic monsters (`Rift Stalker`, `Jade Seraph`, `Obsidian Behemoth`, `Void Oracle`) plus an Elite variant in PIE alongside the running Hero Duck; capture close-up showcase screenshots, verify limb/wing/halo/ring pivot alignment and walking footstep cadence visually, and run a 3-Critic review!
2. **Downed Camera Clipping & UI Micro-Polish (`DuckHUD.cpp`)**:
   - Fix downed camera near-clip inside `ADuckReviveTotem`/helmet; widen Class Picker Column 3 (`114px → 136px`) so `220 HP · 65 SHD` never truncates; *(Class Picker width and dock labels: done in 3A.5. The `[Tab]` bars no longer exist.)*
3. **Wukong Audio SFX, Karst Fog Blend & Stage Theme Weather Sync**:
   - Upgrade combat SFX (`Tools/audio/generate_duck_sfx.py`) to heavy metallic blade clangs, bassy impacts, and sharp wind-whooshes; soften `SM_DistantIslands` white snow caps into misty slate horizon haze; wire `UDuckStageThemeComponent` real-time sky/fog/sun tint sync (`Blood Moon` / `Meteor Storm` / `Arcane Tempest`).

## 5. Multi-Iteration Plan (Iterations 3B–5 Remaining)
* **Iteration 3B — PIE Monster & Walking Showcase Verification, Pivot Fine-Tuning, Wukong Audio SFX, Theme Weather Sync & UI Micro-Polish**
* **Iteration 4 — Weapon Swing Trails, Ground Scorch/Dust Decals, Boss Phase Spectacle & Co-op Party Frames Prep**
* **Iteration 5 — Final AAA Polish Pass, Full 3-Critic Sign-Off (8.5–9.5/10, 0 errors/warnings, ~120 FPS) & Packaging Prep**

### Post-Polish Game Feature Roadmap (After Iteration 5)
* **Milestone A**: Interactive UMG/CommonUI Inventory (`WBP_DuckInventory`), Co-op Party Frames, Ping System & Host/Join Lobby.
* **Milestone B**: Rigged Skeletal Meshes (`SKM_DuckHero`, `SKM_BossDuck`, `SKM_Enemy*`), keyframed animation montages, MetaSound ambient + dynamic boss music.
* **Milestone C**: Content Scaling via `run_workflow` (`batch_relic_pipeline.py`) — 3 new Classes (*Pyro*, *Phantom*, *Druid*), 20–30 Relics with Co-op Primer/Detonator synergies, Stage 2 (*Ashen Caldera*) & Stage 3 (*Astral Frost Peaks*) + Infinite Loop.
* **Milestone D**: StateTree Enemy AI (`/Game/Duck/AI/ST_*`) & Stage 2/3 Bosses (*Cinder Sovereign*, *Void Archon*).
* **Milestone E**: Multi-client Listen Server PIE hardening, Meta-Progression (`UDuckSaveGame`), and Linux/Windows Shipping packaging.

---

## 6. Recommended Next Session Prompt

> *"Read `GEMINI.md` and `HANDOFF.md`, confirm both `unreal-mcp` and `blender` MCP are connected, and execute **Iteration 3B**: run a live PIE visual showcase of our newly built 4 dark-mythic monsters (`Rift Stalker`, `Jade Seraph`, `Obsidian Behemoth`, `Void Oracle`), articulated Hero walking animation, Boss Portal, and Boss Arena; tune any limb/ring mount offsets spotted in screenshots; apply the UI micro-polish & downed camera fix; upgrade combat SFX to gritty Wukong impacts; and run our 3-Critic QA review!"*
