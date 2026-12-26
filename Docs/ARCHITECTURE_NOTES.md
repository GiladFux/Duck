# Duck • Architecture & Asset Reference Notes

On-demand reference extracted from `HANDOFF.md` so sessions only load the sections they need. See [AGENTS.md](../AGENTS.md) for operating rules and [HANDOFF.md](../HANDOFF.md) for current status and open priorities.

## Controls & Playtest Panel

| Action | Controls |
|---|---|
| Start a clean run | Enter for Play, 1–5 or A/D to preview, Enter to Embark. Mouse selection also works. |
| Move | WASD, mouse look, Space to jump, Left Ctrl to toggle sprint, Left Shift to dash |
| Fight and collect | LMB / RMB primary and secondary, R special, Q active item, E interact |
| Inspect | Hold Tab for relics and ability hover descriptions. C opens the class picker. P opens Options. PIE can intercept Esc. |
| Playtest panel | Toolbar button **Duck Playtest** (or Tools menu, or console `Duck.Playtest`). Pick enemy types, spawn rate, enemy cap, elite chance, class, stage, fixed difficulty and invincibility, then **Play With These Settings**. Enemy and run values also apply live. Code: `Source/DuckEditor` and `Core/DuckPlaytestSettings`. Game code must read it only through `UDuckPlaytestSettings::GetActive()`, which is null in normal Play and packaged builds. |
| Development shortcuts | F6 restart, F7 loot, F8 boss portal. PIE may take F8 for eject. Use the rift or call `activate_boss_portal()` on the PIE game mode. |

**Embark resets run stats, inventory and relics.** F6 restarts the stage sequence and resets the active cooldown but retains equipment and relics. Use Embark for baseline tests. Options are controller-local and saved under `[Duck.Options]` in `GameUserSettings.ini`. Motion blur is off by default. Graphics quality is saved by the standalone game only, because inside the editor it changes the editor's own quality. Opening the overlay does not pause combat.

## Where to Make Changes

Paths below are relative to [Source/Duck](../Source/Duck). Keep gameplay authority on the server. Replicate persistent state and use cosmetic events for feedback.

| Area | Files and behavior to preserve |
|---|---|
| Run flow | `Core/DuckGameMode.cpp` owns start, stage travel, boss activation, victory, wipe and restart. `DuckGameState` replicates phase, threat, theme and boss HUD data. `DuckPlayerState` owns the player ability system, inventory and relics. |
| Content | `Core/DuckContentRegistry.cpp` scans `/Game/Duck/Data` recursively, then fills missing class, enemy, item and relic IDs in C++. Theme fallbacks require an empty theme list. Aegis and Strider have class DataAssets. The other three classes and enemies `EmberJackal` and `MoonMoth` use C++ defaults. Preserve class index order across clients. |
| Proc coefficients | `GAS/DuckProc.h`. `ApplyDamageToTarget` carries a coefficient and the relics already in the chain; `UDuckRelicComponent::HandleCombatEvent` multiplies every on-hit and on-crit chance by it. Values and rules: `Docs/RelicSynergies.md`. |
| Gear and abilities | The weapon belongs to the class. One Q item shares a slot cooldown across swaps. Chests and shrines give loot, including stackable passive relics. See `Items/`, `GAS/DuckAbilities`, `DuckAttributeSet` and `DuckDamageExecCalculation`. Keep Tab compact with relic icons and counts. |
| Menu and options | `UI/DuckHUD.cpp` draws Canvas UI with Slate fonts. Keep the live arch and golden tree, dark panels, gold selection marks and measured serif text. `Core/DuckPlayerController.cpp` hides loot beams only in menu views. The continuous vignette avoids seams from overlapping translucent strips. Retain `RenderCore` in `Duck.Build.cs`. |
| Champion select | `UpdateMenuCamera` frames the whole hero using aspect ratio, class scale, focus and a local fill light. `Character/DuckCharacterBase.cpp` animates 1.05 s entrances in order — Aegis guard, Strider hop, Pyre Seer rise, Umbra Blade spin, Verdant Warden bow. Keep the dossier clear of the hero and match the 4×4 `T_AbilityEmblems` atlas to the HUD lookup. |
| Movement | `UGA_DuckDash` calls `ADuckPlayerCharacter::BeginPhaseDash`. Horizontal root motion lasts 0.18 s at the greater of 2,650 cm/s and 2.5× max walk speed. Two charges, 2 s base recharge per charge, 0.35 s invulnerability. Preserve jump height, buffered jumps and the brief FOV kick. |
| Combat feedback | `Combat/DuckProjectile.cpp` layers spinning spell visuals and trails. `DuckVfxBurst` grounds rings against static scenery. Jump and dash use softer dust. The HUD combines HP and shield without a player name, separates stage and threat, and hides enemy bars behind cover. |
| World and weather | `Stage/DuckWorldBuilder.cpp` uses a replicated layout seed, eight clearings and a 175 m playable stage radius. Sample ground before placing props, reject foliage overlaps and keep tree collision on trunks. Screen-space sun shafts are disabled. `DuckStageThemeComponent` and `DuckGameState` coordinate sun and fog for Meteor Storm, Arcane Tempest and Blood Moon. |

## Highlands Routes and Sanctum Vistas

The current level has one exploration island and one boss arena. [DuckHighlandPaths.h](../Source/Duck/Stage/DuckHighlandPaths.h) holds the eight plazas, 11 dirt roads and 16 start/rift pairs. Stage one draws from the first four pairs. The replicated seed selects the pair on every machine. The GLB import maps Blender Y to negative Unreal Y. Keep the roads and 24 samples per bend in sync with `_build_stage_path_polylines` in `Tools/blender/build_wukong_world_assets.py`.

- Follow the paired lamps out of a junction, then single lamps on the verge toward the suspended rune wheel. Unlit roads lead to optional courts. [DuckHighlandRewards.cpp](../Source/Duck/Stage/DuckHighlandRewards.cpp) favors detours for the four large chests and checks for room around shrine guardians.
- [DuckSanctum.cpp](../Source/Duck/Stage/DuckSanctum.cpp) places the distant cathedral and containment walls. Keep the east opening aligned with the exit. The floor, climbable cloisters, combat cover and pylons remain in `DuckWorldBuilder.cpp`.
- For another terrain, supply its own clearings and connected roads. Check every journey in both directions for a clear arch opening, space on bends and a visible destination. Compare spawn and rift Z with the exported plaza elevations.

## Boss Encounters and Terrain

Enter the Boss Rift, defeat the boss, collect loot and take the next rift. The cycle repeats from stage four with increased difficulty. Start in [DuckBossCharacter.cpp](../Source/Duck/Boss/DuckBossCharacter.cpp) at `FormForStage`, `StartMove` and `SyncBossStateToGameState`. Keep the encounter title, portal hint and HUD cue in sync.

| Stage | Boss | Counterplay |
|---|---|---|
| 1 | Prism Warden | Move off the locked rays or break sight behind a pillar. Jump radial bolts. Break two pylons at 65% and three at 30% to expose a 6.5 s window with 50% bonus damage. A lethal hit during the first window can end the fight early. |
| 2 | Veil of the Eclipse | Follow the off-screen cue after the flank teleport. Leave the staggered violet seals. Starfall channels through the last detonation before showing recovery. Watch for rays and volleys. |
| 3 | Caldera King | Move away from the marked landing, then jump or climb before the fist slam. Ground quakes reach 15.5 m and miss feet more than 68 cm above the impact. Avoid lingering fire. |

The boss floor grew from 44 m to 114 m across. Center is `(78000, 0, 140)` cm, with floor at Z 0. Keep the entrance and exit lane clear. Two broken cloisters rise in 95 cm steps to 3.8 m. Low stones evade quakes, pillars stop rays, and the eastern apse frames the exit beyond the dueling circle. If changing the radius, review perimeter collision, fall rescue, blink and leap limits, pylons and exit placement together.

## Chests, Shops and Duck Haven

Every number below comes from `[Rewards]` in [Stages.ini](../Config/Balance/Stages.ini) or from [Haven.ini](../Config/Balance/Haven.ini).

| Chest | Price | Holds |
|---|---|---|
| Relic | Normal | One relic |
| Twin | 170% | Two relics |
| Cursed | Free, takes 40% of max HP | One relic |
| Gambler's | 60% | Nothing (40%), one relic (40%) or two (20%) |

- `World/DuckShop` puts up to three relics of one rarity on a counter. Two merchant carts stand in every stage. Their rarity is rolled like a chest's, they charge gold and close after one sale. Duck Haven has a stall for each rarity that charges Duck Power and sells each relic once to every player. The cloth shows the rarity.
- After a boss, `DuckGameMode::AdvanceToNextStage` moves the party to Duck Haven and only the Haven rift starts the next stage, once everyone is ready. A party gets a shared 8 s countdown first. Friends still picking a champion are not waited for, and joining during a visit leads to the garden. The island sits at `ADuckHaven::Center` for the whole session and is only shown during a visit.
- `Haven/DuckHavenComponent` on the PlayerState owns one player's Duck Power, bought stats, altar uses and race. Bought stats go into the base attributes, so relic percentages multiply them. A price of one chest becomes one Duck Power, gold below that is kept, and so is unspent Duck Power.
- `Haven/DuckHaven` holds the garden, its stations and the race course. The altar opens after every second stage and the race after every third; until then bars with a sign close their pens. The race is eight parkour sections over the lagoon. Falling, or leaving the course for a shortcut, leads back to the last gate while the clock runs. Racers return to the garden 5 s after a result. `UI/DuckHavenHud.cpp` draws the fountain, the altar and the race clock.
- Plain jumps at base sprint clear every section. `Duck.Haven` runs the whole course that way in about 50 s, so the reward times in Haven.ini ask for speed, dashes or abilities. The move speed cap is 3,600.
- `UDuckStageThemeComponent::HavenSky` is the light of the island.

To test it, open the Duck Playtest panel, tick **Start In Duck Haven** and set **Starting Duck Power**. Starting stage 6 opens every station. Automated: `Duck.Haven` and the Duck Haven pair in `Tools/qa/coop.py`.

## Ending and Loops

- Beating Malcor on stage 5 sets `ADuckGameState::EndingServerTime`. Every player's own `Core/DuckEnding` actor then plays the same 12 s film from that time: his fall, the breaking cage and the morning. Holding Space skips it. `UI/DuckEndingHud.cpp` draws the captions and the win screen.
- "Keep going" leaves the loot and the rift to Duck Haven, and stage 6 starts the next loop. "End the run here" returns to the title.
- A second rift next to the boss rift on stage 5 (10, 15 ...) skips Malcor and his rewards and leads straight to Duck Haven and the next loop. Automated: `Duck.Ending`.

## Hero Movement and Kits

- `Character/DuckPlayerMovement` replaces the engine's character movement. In the air the duck keeps speed above running speed and loses it slowly, so hooks and dashes carry over. Landing fast slides for a moment.
- It also runs Ironbeak's special moves (`EDuckMove`: hook, air dash, dive, punch) inside the normal character move on the owner and on the server. The held buttons travel in the move flags (`EDuckHeld`). The server takes the owner's position while a special move runs. Other clients see `ReplicatedMove`.
- Comet Punch reads its hidden score once, when it starts: 0 when the player looks along the flight, 1 from 120 degrees away. The score sets speed, time and damage. The owner's reading wins (`ServerConfirmPunch`).
- `Character/DuckHeroEffects` draws the cable, the punch glow, the hover flames and the golden bubble around an invulnerable duck.
- Automated: `Duck.HeroKits` plays every reworked ability once and measures damage, speed and time. It and `Duck.Enemies` set the console variable `Duck.LayoutSeed`, which fixes the map layout (0 = random), so no tree or chest gets in the way.

## Enemies and Encounter Pacing

- [DuckThreatDirectorComponent.cpp](../Source/Duck/Stage/DuckThreatDirectorComponent.cpp) spends credits on mixed patrols during exploration. Standard entries check every living player’s view, distance, slope, foliage and capsule clearance. Members arrive 0.42–1.05 s apart. Roles favor a vanguard, support and flankers. Only the patrol leader rolls for elite status.
- Stage one waits 7 s and skips scouts within 6.5 m of spawn for the first 25 s. Later stages wait 4.5 s. A quiet start is expected. Threat and party size scale pressure up to 24 roaming slots, reserving four of 28 for shrine guards. Distant unseen patrols can retire. Shrine guards stay tied to their encounter.
- `Enemies/DuckEnemyAIController.cpp` handles sight and steering. `DuckEnemyCharacter.cpp` handles poses, windups, attacks and recovery. Replicate `EnemyId` and resolve through `OnRep_EnemyConfig` so runtime defaults work on clients. Preserve separate limb pivots on articulated static meshes.
- Ember Jackal pounces or sweeps a breath of embers. Obsidian Charger rushes or hurls a boulder ahead of a walking player. It throws from three times its rush range (`GetAttackReach`). Rift Borer burrows and throws out a ring of eight stones as it surfaces, or spits magma. `SecondAttackChance` in `DuckEnemyTuning` sets how often each uses its second attack, and `PerformPrimaryEnemyAction(Target, 0 or 1)` forces one.
- Hex Weaver marks the player and two random places nearby. Moonsilk Moth sends out three homing mothlings (`EDuckProjectileStyle::Mothling`). Each volley has a slow, a normal and a fast one. Stone Sentinel leaps from up to 33 m to where the player is heading (`AimSentinelLeap`), and Storm Tengu follows its dive with a second dash up to 20 degrees off the player. A normal jump clears the sentinel's wave and the borer's ring. Automated: `Duck.Enemies`, with pictures.
- Mirrorback Beetle carries a mirror that only turns 74 degrees per second. `ReflectShot` returns player shots that reach the front, and `GetDamageTakenScale` weakens everything else from there. The mirror is down while it fires its fan of splinters. Bell Keeper protects up to three allies (`Wards`, drawn on every client), and killing or stunning it breaks the chains. Cinder Puffer lights a fuse next to a player. When a player kills it first, `Detonate` burns its own pack instead.
- Each enemy throws its own kind of thing: `Obsidian`, `Rubble`, `Magma`, `PrismDart`, `Wisp` and `Ember` in `EDuckProjectileStyle` are meshes from `Tools/blender/build_critters.py`, set up in the `Thrown` table of `DuckProjectile.cpp`.
- Enemy tuning values sit in the `DuckEnemyTuning` namespace at the top of `DuckEnemyCharacter.cpp`. Spitter and Tengu fly (`IsFlyer`, `TickHover`): `MOVE_Flying` at a fixed height above the ground. Charger and Tengu dive share `BeginRush`/`TickRush`/`EndRush`, which hits each player touched once along the whole run.
- Enemy bolts and the Tengu dive test against the visible duck through `ADuckPlayerCharacter::IsBodyTouchedBy`, not the movement capsule, which is 42 cm taller than the duck. Aim enemy shots at `DuckChest`, from the muzzle. Player bolts keep the 18 cm sphere.
- Warnings and hits must look different. Use `EDuckVfxShape::GroundWarning` (fixed circle that fills, silent, follows the slope) before an attack and `ImpactWave` (rolling dome with debris) for the hit. Play positional enemy sounds with `MulticastWorldSfx`, or `BlastSound` on a hazard zone.

## Autumn Environment Art & Rebuilding Assets

Nine environment meshes come from the Blender generators in `Tools/blender`. Run each with `~/.local/bin/blender -b --factory-startup -P Tools/blender/build_NAME.py` in a fresh process. Some generators clear the active scene. Use `autumn` for the maple, pine and Heartwood, `abbey` for the entrance arch, `belfry` for the tower, `lantern` for the votive lamps, `ridges` for the mountain range, `sedge` for meadow tufts and `leaves` for drifting leaves.

[finish_highlands.py](../Tools/unreal/finish_highlands.py) rebuilds the Unreal environment outside PIE. Run it after the Sanctum import when regenerating everything. For one mesh call its `geometry('Belfry')` helper with the name following `SM_`. Keep the original tree meshes for reference dimensions and trunk collision. The material palette binds [CC0 scans](../AssetsStaging/Textures/Highlands/SOURCES.md) in world space. The Sanctum inlay uses undeformed local coordinates so its pattern stays centered at different floor scales.

Imported assets are already saved in [Content/Duck](../Content/Duck). Regenerate only the assets being changed. Keep sources in [AssetsStaging](../AssetsStaging) alongside the imported packages in Git.

| Source | Procedure |
|---|---|
| Sanctum meshes | Run `~/.local/bin/blender --background --factory-startup --python Tools/blender/build_sanctum.py` in a fresh process. The script clears its scene and uses `build_new_enemies.py`. Run [import_sanctum.py](../Tools/unreal/import_sanctum.py) as a Python script inside Unreal, outside PIE. It replaces ten GLBs at flat `/Game/Duck/Meshes/SM_*` paths, preserves normals, binds existing material instances and configures pier collision. |
| Duck Haven, shops, special chests, ending props | Run [build_haven.py](../Tools/blender/build_haven.py) in a fresh background Blender, then [import_haven.py](../Tools/unreal/import_haven.py) in Unreal, outside PIE. The layout is written in Unreal coordinates and exported mirrored; `ADuckHaven` repeats the station places, the gate heights and `GROW`, which enlarges the garden but not the course. A change to a section also needs new footholds in `DuckHavenTest.cpp`. All plain colors share `M_HavenPaint`, whose palette is the order of `haven_palette.json` and `loot_palette.json`, so import again after changing either file. |
| Materials and Niagara | [build_field_materials.py](../Tools/unreal/build_field_materials.py) rebuilds the graphs of `M_FieldWind`, `M_CloudStep` and `M_GildedMote` in Unreal. It also tunes foliage and terrain instances. Preserve `HitFlash` on character material slots. Check `NS_DashBurst`, `NS_FootstepDust` and `NS_ArcaneBoltBurst` after edits. |
| Sound | Run `python3 Tools/audio/generate_spell_sfx.py` and reimport the five WAVs into `/Game/Duck/Audio`. The cues are RuneCast, EmberCast, GaleCast, ShadowCast and RuneBreak with the `SFX_` prefix. `generate_enemy_sfx.py` does the same for HexBlast, MoonBlast and StoneSlam. Hero attacks, enemy attacks and chests come from [generate_combat_sfx.py](../Tools/audio/generate_combat_sfx.py), which needs numpy (Blender's Python has it). |
| Newer enemies, thrown things and combat sounds | Run [build_critters.py](../Tools/blender/build_critters.py) in a fresh background Blender and `generate_combat_sfx.py`, then [import_critters.py](../Tools/unreal/import_critters.py) in Unreal, outside PIE. |
| UI | The atlas source is `AssetsStaging/Textures/Icons/T_AbilityEmblems.png`. Keep the cell order and verify the select screen and combat dock. Fonts live under `/Game/Duck/UI/Fonts`. |

## Co-op
- `UDuckSessionSubsystem` owns hosting (`?listen`), joining, notices and LAN discovery (UDP 47777 query/answer). Names travel hex-encoded in `?DuckName=`.
- `ADuckPlayerController::IsInParty()` checks for a live net driver. Do not use `GetNetMode()` for this: it already reads as client while a join is pending.
- The lobby is `EDuckStagePhase::MainMenu` with a net driver. `MayCommandRun()` guards host-only server RPCs.
- `ADuckGameState::PartySize` drives all scaling through `DuckParty` and the Risk of Rain 2 threat formula in `DuckScaling` (documented in `Config/Balance/Progression.ini`). Late joiners have no pawn and do not count until they confirm a champion.
