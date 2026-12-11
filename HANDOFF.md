# Duck — Game Design, Architecture & Session Handoff

> **Status**: Full C++ core module (`Duck`) is written and compiled cleanly (`libUnrealEditor-Duck.so`, 0 errors) on Unreal Engine 5.9 (Linux). Stylized materials and default map (`/Game/Duck/Maps/L_DuckArena`) are created and saved.
> **Immediate blocker cleared by restart**: Unreal Editor was open before the C++ module existed, so the user is restarting Unreal Editor (and reloading Antigravity). Once back, verify `/Script/Duck.DuckGameMode` is loaded via `unreal-mcp`, generate editable `UPrimaryDataAsset` assets in `/Game/Duck/Data/`, and run/iterate in PIE!

---

## 1. User's Game Vision & Requirements
- **Concept**: A "Muck-like, but better" online co-op action-roguelike.
- **Camera & Art Style**: Third-person (Risk of Rain 2 / Valheim feel), stylized low-poly look.
- **Codebase**: C++ core systems + Blueprints/DataAssets for content, UI, and tuning; must be **generic, modular, and easy to fix, modify, and extend**.
- **GAS**: Uses Unreal's **Gameplay Ability System (GAS)** for classes, abilities, attributes, buffs, and combat event procs.
- **Multiplayer**: 1–8 player **Co-op Listen Server** (host plays too) with **Revive Totems** when teammates go down.
- **Gameplay Loop (Action-Roguelike Focus)**:
  - Minimal/no tedious resource gathering; earn **Gold, Rift Shards & Loot drops** from enemies, chests, and challenge shrines; **craft or upgrade gear at stage stations**.
  - **Pickable Classes/Characters** (RoR2 style) with unique abilities, plus shared weapons & roguelike items.
  - **Dual Item System**:
    1. **Normal Items (Inventory)**: Weapons (with `+N` upgrade levels), Armor, Consumables, Materials.
    2. **Roguelike Buff Items (Relics)**: Dedicated passive stackable bar with stat stacking & event-driven combat procs (`OnHit`, `OnCrit`, `OnKill`, `OnDodge`, `OnAbilityUsed`, `OnDamaged`).
  - **Smart Difficulty Scaling**: Scales over time (`ThreatLevel` + credit-based Threat Director) via harder/varied enemy archetypes, mechanical Elite Affixes, and intensifying **Stage Themes** (e.g., *Meteor Storm*, *Blood Moon*, *Arcane Tempest*) — not just HP bloat.
  - **Stage Progression & Dedicated Boss Arenas**: Each stage has a **Boss Portal** that teleports the entire party into a **dedicated isolated Boss Arena**, where each boss has its own unique mechanical gimmick (instead of a teleporter holdout in the open map). Defeating the boss spawns a loot fountain and opens the Next Stage Rift.
- **User's Creative Directive**: *"be creative make something cool, iterate until u think its polished enough, make it generic so we will be able to fix, modify and add more stuff in the future."*

---

## 2. Environment & Build Info
- **Engine**: Unreal Engine `5.9.0` at `/home/gilad/UnrealEngine/5.9.0` (Linux Fedora 45)
- **Project**: `/home/gilad/Projects/Duck/Duck.uproject`
- **C++ Build Command** (needs `BypassSandbox: true` because Engine is outside workspace):
  ```bash
  /home/gilad/UnrealEngine/5.9.0/Engine/Build/BatchFiles/Linux/Build.sh DuckEditor Linux Development -Project="/home/gilad/Projects/Duck/Duck.uproject" -WaitMutex -FromMsBuild
  ```
- **Live Coding**: Once Editor restarts with `libUnrealEditor-Duck.so` loaded, `LiveCodingToolset.LiveCodingToolset` is available via `unreal-mcp` for fast C++ iteration!
- **Enabled Plugins** (in `Duck.uproject`): `GameplayAbilities`, `EnhancedInput`, `ModelContextProtocol`, `AllToolsets`, `ModelingToolsEditorMode` (plus engine-enabled `Niagara`, `Metasound`, `CommonUI`, `OnlineSubsystemNull`, `PCG`, etc.).
- **Default Config** (`Config/DefaultEngine.ini`):
  - `GameDefaultMap=/Game/Duck/Maps/L_DuckArena`
  - `EditorStartupMap=/Game/Duck/Maps/L_DuckArena`
  - `GlobalDefaultGameMode=/Script/Duck.DuckGameMode`

---

## 3. Existing Unreal Content Assets
- `/Game/Duck/Materials/M_DuckStylized` — Stylized PBR material with `BaseColor`, `EmissiveColor`, Fresnel rim glow, roughness `0.45`.
- `/Game/Duck/Materials/M_DuckEmissive` — Unlit emissive material with `EmissiveColor` for beams, projectiles, crystals, portals, shockwaves, rarity beams.
- `/Game/Duck/Maps/L_DuckArena` — Lit atmospheric arena level (`DirectionalLight`, `SkyAtmosphere`, `SkyLight`, `ExponentialHeightFog`, `PostProcessVolume`, `PlayerStart`). `ADuckWorldBuilder` spawns the stylized low-poly floating stage island, landmarks, stations, chests, shrines, portals, and isolated Boss Arena at `X=16000` at runtime (and can be replaced/enhanced with persistent level geometry!).

---

## 4. Complete C++ Architecture (`Source/Duck/`)

### Core & Types
- `DuckTypes.h` — Shared enums (`EDuckRarity`, `EDuckItemCategory`, `EDuckRelicStackingMode`, `EDuckRelicProcType`, `EDuckEnemyBehavior`, `EDuckEliteAffix`, `EDuckStageThemeMechanic`, `EDuckStagePhase`), `FDuckStatBonus`, `FDuckDamageFeedback`, and color helpers (`DuckColors`).
- `Core/DuckContentRegistry.h/.cpp` — `UGameInstanceSubsystem` that auto-scans `/Game/Duck/Data/` for `UPrimaryDataAsset`s and falls back to built-in definitions if none exist yet on disk (2 Classes, 6 Normal Items, 8 Relics, 4 Enemies, 3 Stage Themes).
- `Core/DuckGameMode.h/.cpp` — Listen Server orchestrator: `StartStage`, `ActivateBossPortal` (2s countdown -> `TeleportPartyToBossArena` -> spawns `ADuckBossCharacter`), `OnBossDefeated` (Loot Fountain + enables Next Stage Portal), `AdvanceToNextStage`, `CheckTeamWipe`, `RestartRun`, `SpawnShrineAmbush`.
- `Core/DuckGameState.h/.cpp` — Replicated `RunElapsedSeconds`, `StageIndex`, `ThreatLevel`, `StagePhase`, active Stage Theme name/desc/color, Boss HUD state, announcement banner.
- `Core/DuckPlayerState.h/.cpp` — Owns `UDuckAbilitySystemComponent`, `UDuckAttributeSet`, `UDuckInventoryComponent`, `UDuckRelicComponent`, `SelectedClass`, `Kills`, `bIsDowned` (persists cleanly across revives and boss arena teleports!).
- `Core/DuckPlayerController.h/.cpp` — Enhanced Input (auto-creates default `IMC_DuckDefault` & InputActions if none set):
  - `WASD` Move, `Mouse` Look, `Space` Jump (+ air jumps from relics)
  - `LMB` Primary, `RMB` Secondary, `Shift` Utility/Dash, `R`/`Q` Special
  - `E` Interact, `1`/`2` Use Bag Slot (or pick class when Class Menu open)
  - `Tab` Toggle Inventory/Relic Stats overlay, `C` Toggle Class Picker overlay
  - Debug test keys: `F5` Warp to Boss Arena, `F6` Restart Run, `F7` Grant Test Gold/Shards/Relic.

### GAS (`Source/Duck/GAS/`)
- `DuckGameplayTags.h/.cpp` — Native gameplay tags (`State.*`, `Ability.*`, `Cooldown.*`, `Damage.*`, `Event.Combat.*`, `Data.*`, `Elite.*`).
- `DuckAttributeSet.h/.cpp` — Replicated attributes: `Health`, `MaxHealth`, `Shield`, `MaxShield`, `Stamina`, `MaxStamina`, `AttackPower`, `AttackSpeed`, `CritChance`, `CritMultiplier`, `ArmorPenetration`, `CooldownReduction`, `Armor`, `MoveSpeed`, `LifeSteal`, `GoldMultiplier`, `BonusJumps`, plus meta `IncomingDamage`/`IncomingHeal`. Shield absorbs first; broadcasts `Event.Combat.OnHit`, `OnCrit`, `OnDamaged`, `OnKill`.
- `DuckDamageExecCalculation.h/.cpp` — Generic damage execution: checks `State.Invulnerable`, applies `+50%` on `State.BossShattered`, rolls crit, applies `100/(100 + EffectiveArmor)` mitigation (bypassed by `Damage.True`), applies Lifesteal.
- `DuckAbilitySystemComponent.h/.cpp` — InputTag activation, `ApplyDamageToTarget` (C++ + `K2_ApplyDamageToTarget`), `ApplyHealToSelf`, `GrantTemporaryShield`, `ApplyStatBonusesEffect`, `ApplyTimedTagEffect`, `GetCooldownRemainingForTag`.
- `DuckGameplayAbility.h/.cpp` — Generic base ability with cooldown (AttackSpeed or CDR scaling), stamina cost, crosshair aim trace, `Event.Combat.OnAbilityUsed`.
- `DuckAbilities.h/.cpp` — 6 reusable generic abilities:
  - `UGA_DuckProjectileAttack` (configurable count, spread, speed, pierce, explosion, element)
  - `UGA_DuckChronoRail` (3-bolt piercing lightning rail)
  - `UGA_DuckMeleeCombo` (3-hit cleave combo with lunge & knockback finisher)
  - `UGA_DuckDash` (directional dash with i-frames + fires `Event.Combat.OnDodge`)
  - `UGA_DuckAoEBlast` (shockwave + knockback + stun + barrier)
  - `UGA_DuckLeapSlam` (high-arc leap + crater slam)
  - `UGA_DuckDeployTurret` (spawns autonomous `ADuckTurretActor`)

### Combat & VFX (`Source/Duck/Combat/`)
- `DuckProjectile.h/.cpp` — Replicated glowing projectile with pierce, homing, explosive AoE, team filtering.
- `DuckTurretActor.h/.cpp` — Autonomous hovering crystal sentinel targeting nearest enemy or active Boss Pylon.
- `DuckHazardZone.h/.cpp` — Telegraphed ground ring + filling inner indicator + impact/DoT damage + optional chill slow.
- `DuckVfxBurst.h/.cpp` — Stylized procedural bursts (`SphereBurst`, `ShockwaveRing`, `BeamArc`, `PillarBeam`).

### Dual Item System (`Source/Duck/Items/`)
- `DuckItemData.h/.cpp` — `UPrimaryDataAsset` for Weapons (with `PerUpgradeLevelBonus` + optional ability override), Armor, Consumables, Materials.
- `DuckRelicData.h/.cpp` — `UPrimaryDataAsset` for Stackable Roguelike Relics (`Linear`/`Hyperbolic`/`Logarithmic` stat scaling + `TArray<FDuckRelicProcDefinition>`).
- `DuckInventoryComponent.h/.cpp` — `FFastArraySerializer` replicated bag, equipped weapon (+ upgrade level), equipped armor, Gold, Rift Shards; auto-manages GAS equipment stat effects.
- `DuckRelicComponent.h/.cpp` — `FFastArraySerializer` replicated stackable relics; updates passive GAS effects on stack changes; listens to ASC combat events to trigger `ChainLightning`, `ExplosiveNova`, `VampiricHeal`, `TempFrenzyBuff`, `HomingMissiles`, `FrostZone`, `GrantBarrier`, or `CustomAbility`.

### Characters, Enemies, Boss & World
- `Character/DuckCharacterClassData.h/.cpp` — `UPrimaryDataAsset` for pickable classes (**STRIDER** Arcane Ranger, **AEGIS** Storm Vanguard).
- `Character/DuckCharacterBase.h/.cpp` — Modular stylized low-poly rig with walk bob, attack weapon recoil, hit flash, GAS `MoveSpeed` binding, multicast VFX/damage numbers.
- `Character/DuckPlayerCharacter.h/.cpp` — Third-person camera + dash FOV punch, crosshair raycast aim, multi-jump (`BonusJumps`), interactable detection, Downed -> spawns `ADuckReviveTotem` -> Revive flow.
- `Enemies/DuckEnemyData.h/.cpp`, `DuckEnemyCharacter.h/.cpp`, `DuckEnemyAIController.h/.cpp` — 4 archetypes (*Rift Swarmer*, *Prism Spitter*, *Obsidian Charger* with red laser charge telegraph, *Hex Weaver* with arcane ground eruptions) + 4 mechanical Elite Affixes (*Blazing* fire trails, *Voltaic* shock rings, *Glacial* chill + death frost bomb, *Vampiric* ally barrier pulse).
- `Boss/DuckBossPylon.h/.cpp`, `DuckBossCharacter.h/.cpp`, `DuckBossPortal.h/.cpp` — **THE PRISM WARDEN** boss in isolated Boss Arena (`X=16000`): at 65% and 30% HP raises an impervious Prism Barrier Dome (`State.Invulnerable`) tethered via beams to 2–3 destructible Resonance Pylons; shattering all tethered Pylons triggers a 6.5s `State.BossShattered` (+50% damage taken) stun window!
- `World/` — `DuckInteractableInterface.h`, `DuckLootPickup` (auto-magnetizing Gold/Shards + rarity-beamed Relics/Items), `DuckLootChest` (standard + Rare Rift Vaults), `DuckCraftingStation` (Upgrade Weapon, Brew Elixir, Forge Rare Relic), `DuckRiskShrine` (summons Elite ambush pack -> drops 2 Rare+ Relics & Shards), `DuckReviveTotem`.
- `Stage/` — `DuckStageThemeData`, `DuckStageThemeComponent` (dynamic Sun/Fog shift + *Meteor Storm*, *Blood Moon*, *Arcane Tempest*), `DuckThreatDirectorComponent` (time-based credit economy), `DuckWorldBuilder` (stylized Stage Island + Boss Arena).
- `UI/DuckHUD.h/.cpp` — Full Canvas HUD (crosshair + crit hitmarker, bottom-left Vitals/Shield/Stamina/Gold/Shards/Weapon, bottom-center 4 Ability Cooldown cards, bottom-right Relic stack bar, top-right Stage/Timer/Threat/Theme card, top-center Boss bar + Gimmick prompt + Banners, world-space Enemy/Elite/Pylon HP bars & Portal markers, floating damage numbers, `[E]` interact prompt, `[Tab]` Loadout/Relic details, `[C]` Class picker).

---

## 5. Immediate Next Steps for the Next Session
1. **Verify C++ Module Loaded**: Run a quick Python check via `unreal-mcp` (`unreal.load_class(None, '/Script/Duck.DuckGameMode')`) to confirm the restarted Unreal Editor loaded `Duck`.
2. **Create Real Editable Data Assets in `/Game/Duck/Data/`**:
   - Use `PythonScriptingTools` / `DataAssetToolset` to materialize `.uasset` files under `/Game/Duck/Data/{Classes,Items,Relics,Enemies,Themes}` so the user can edit, duplicate, and create new content directly in the Unreal Content Browser without touching C++!
3. **Playtest & Visually Inspect in PIE (`unreal-mcp`)**:
   - Start PIE (`EditorToolset.EditorAppToolset.StartPIE`), capture screenshots (`EditorToolset.EditorAppToolset.CaptureEditorImage` / `SceneCaptureToolset`), drive inputs (`InputToolset.InputToolset`) to test:
     - Both classes (`STRIDER` and `AEGIS`) & all 4 abilities + cooldowns
     - Killing enemies, collecting Gold/Shards/Relics, seeing relic procs (Chain Lightning, Explosive Nova, Homing Shards, Frost Zones)
     - Opening Loot Chests, using Crafting Stations (Weapon Upgrade `+1`, Brew Elixir, Forge Relic), triggering Challenge Shrine
     - Stage Theme atmosphere & mechanics (*Meteor Storm*, *Blood Moon*, *Arcane Tempest*)
     - Boss Portal -> Teleport to Boss Arena -> **Prism Warden** Pylon Barrier gimmick -> Shattered window -> Boss defeat -> Loot Fountain -> Next Stage Portal -> Stage 2 transition!
4. **Iterate & Polish Until It Feels Great**:
   - Upgrade visuals (richer stylized low-poly geometry/landmarks in `L_DuckArena`, Niagara VFX particles, crisp translucent Barrier Dome material, better character/enemy silhouettes, hitstop / camera shake, MetaSound procedural SFX for attacks, crits, chests, procs, and boss phases!).
   - Verify clean multiplayer replication (listen server + 2 PIE clients if desired) and zero warnings/errors in Output Log (`Engine.LogSubsystem`).
