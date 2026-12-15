# Duck • Shattered Realms

**Checkpoint 2026-12-14** · UE 5.9.0 · Linux · Five champions, nine enemy types, three rotating bosses.

Start with [GEMINI.md](GEMINI.md) for project conventions. This file describes the playable build. The latest Linux Development editor and packaged builds passed automated checks (`highlands.py`, `highlands.py --patrols`, `coop.py`, and `package.py`). **Next priorities are extended co-op gameplay verification (relics, shrines, revives, bosses) and an unassisted balance + audio mix run.**

## Open and run

From the project root on Gilad’s machine, build with the first command. Use the second only when the editor is closed.

```bash
/home/gilad/UnrealEngine/5.9.0/Engine/Build/BatchFiles/Linux/Build.sh DuckEditor Linux Development -Project="$PWD/Duck.uproject" -WaitMutex
/home/gilad/UnrealEngine/5.9.0/Engine/Binaries/Linux/UnrealEditor "$PWD/Duck.uproject"
```

Both startup maps point to `/Game/Duck/Maps/L_DuckArena`. The menu, Gilded Highlands and Sunken Sanctum share that level. `ADuckWorldBuilder` creates most scenery at runtime. Check it in PIE before editing the map. Stop PIE before rebuilding. If the log says “Property size mismatch” or “Will not update class”, close the editor, build again and reopen before trusting the test.

| Action | Controls |
|---|---|
| Start a clean run | Enter for Play, 1–5 or A/D to preview, Enter to Embark. Mouse selection also works. |
| Move | WASD, mouse look, Space to jump, Left Ctrl to toggle sprint, Left Shift to dash |
| Fight and collect | LMB / RMB primary and secondary, R special, Q active item, E interact |
| Inspect | Hold Tab for relics and ability hover descriptions. C opens the class picker. P opens Options. PIE can intercept Esc. |
| Playtest panel | Toolbar button **Duck Playtest** (or Tools menu, or console `Duck.Playtest`). Pick enemy types, spawn rate, enemy cap, elite chance, class, stage, fixed difficulty and invincibility, then **Play With These Settings**. Enemy and run values also apply live. Code: `Source/DuckEditor` and `Core/DuckPlaytestSettings`. Game code must read it only through `UDuckPlaytestSettings::GetActive()`, which is null in normal Play and packaged builds. |
| Development shortcuts | F6 restart, F7 loot, F8 boss portal. PIE may take F8 for eject. Use the rift or call `activate_boss_portal()` on the PIE game mode. |

**Embark resets run stats, inventory and relics.** F6 restarts the stage sequence and resets the active cooldown but retains equipment and relics. Use Embark for baseline tests. Options are controller-local and saved under `[Duck.Options]` in `GameUserSettings.ini`. Motion blur is off by default. Graphics quality is saved by the standalone game only, because inside the editor it changes the editor's own quality. Opening the overlay does not pause combat.

## Where to make changes

Paths below are relative to [Source/Duck](Source/Duck). Keep gameplay authority on the server. Replicate persistent state and use cosmetic events for feedback.

| Area | Files and behavior to preserve |
|---|---|
| Run flow | `Core/DuckGameMode.cpp` owns start, stage travel, boss activation, victory, wipe and restart. `DuckGameState` replicates phase, threat, theme and boss HUD data. `DuckPlayerState` owns the player ability system, inventory and relics. |
| Content | `Core/DuckContentRegistry.cpp` scans `/Game/Duck/Data` recursively, then fills missing class, enemy, item and relic IDs in C++. Theme fallbacks require an empty theme list. Aegis and Strider have class DataAssets. The other three classes and enemies `EmberJackal` and `MoonMoth` use C++ defaults. Preserve class index order across clients. |
| Gear and abilities | The weapon belongs to the class. One Q item shares a slot cooldown across swaps. Chests and shrines give loot, including stackable passive relics. See `Items/`, `GAS/DuckAbilities`, `DuckAttributeSet` and `DuckDamageExecCalculation`. Keep Tab compact with relic icons and counts. |
| Menu and options | `UI/DuckHUD.cpp` draws Canvas UI with Slate fonts. Keep the live arch and golden tree, dark panels, gold selection marks and measured serif text. `Core/DuckPlayerController.cpp` hides loot beams only in menu views. The continuous vignette avoids seams from overlapping translucent strips. Retain `RenderCore` in `Duck.Build.cs`. |
| Champion select | `UpdateMenuCamera` frames the whole hero using aspect ratio, class scale, focus and a local fill light. `Character/DuckCharacterBase.cpp` animates 1.05 s entrances in order — Aegis guard, Strider hop, Pyre Seer rise, Umbra Blade spin, Verdant Warden bow. Keep the dossier clear of the hero and match the 4×4 `T_AbilityEmblems` atlas to the HUD lookup. |
| Movement | `UGA_DuckDash` calls `ADuckPlayerCharacter::BeginPhaseDash`. Horizontal root motion lasts 0.18 s at the greater of 2,650 cm/s and 2.5× max walk speed. Two charges, 2 s base recharge per charge, 0.35 s invulnerability. Preserve jump height, buffered jumps and the brief FOV kick. |
| Combat feedback | `Combat/DuckProjectile.cpp` layers spinning spell visuals and trails. `DuckVfxBurst` grounds rings against static scenery. Jump and dash use softer dust. The HUD combines HP and shield without a player name, separates stage and threat, and hides enemy bars behind cover. |
| World and weather | `Stage/DuckWorldBuilder.cpp` uses a replicated layout seed, eight clearings and a 175 m playable stage radius. Sample ground before placing props, reject foliage overlaps and keep tree collision on trunks. Screen-space sun shafts are disabled. `DuckStageThemeComponent` and `DuckGameState` coordinate sun and fog for Meteor Storm, Arcane Tempest and Blood Moon. |

## Highlands routes and Sanctum vistas

The current level has one exploration island and one boss arena. [DuckHighlandPaths.h](Source/Duck/Stage/DuckHighlandPaths.h) holds the eight plazas, 11 dirt roads and 16 start/rift pairs. Stage one draws from the first four pairs. The replicated seed selects the pair on every machine. The GLB import maps Blender Y to negative Unreal Y. Keep the roads and 24 samples per bend in sync with `_build_stage_path_polylines` in `Tools/blender/build_wukong_world_assets.py`.

- Follow the paired lamps out of a junction, then single lamps on the verge toward the suspended rune wheel. Unlit roads lead to optional courts. [DuckHighlandRewards.cpp](Source/Duck/Stage/DuckHighlandRewards.cpp) favors detours for the four vaults and checks for room around shrine guardians.
- [DuckSanctum.cpp](Source/Duck/Stage/DuckSanctum.cpp) places the distant cathedral and containment walls. Keep the east opening aligned with the exit. The floor, climbable cloisters, combat cover and pylons remain in `DuckWorldBuilder.cpp`.
- For another terrain, supply its own clearings and connected roads. Check every journey in both directions for a clear arch opening, space on bends and a visible destination. Compare spawn and rift Z with the exported plaza elevations.

## Boss encounters and terrain

Enter the Boss Rift, defeat the boss, collect loot and take the next rift. The cycle repeats from stage four with increased difficulty. Start in [DuckBossCharacter.cpp](Source/Duck/Boss/DuckBossCharacter.cpp) at `FormForStage`, `StartMove` and `SyncBossStateToGameState`. Keep the encounter title, portal hint and HUD cue in sync.

| Stage | Boss | Counterplay |
|---|---|---|
| 1 | Prism Warden | Move off the locked rays or break sight behind a pillar. Jump radial bolts. Break two pylons at 65% and three at 30% to expose a 6.5 s window with 50% bonus damage. A lethal hit during the first window can end the fight early. |
| 2 | Veil of the Eclipse | Follow the off-screen cue after the flank teleport. Leave the staggered violet seals. Starfall channels through the last detonation before showing recovery. Watch for rays and volleys. |
| 3 | Caldera King | Move away from the marked landing, then jump or climb before the fist slam. Ground quakes reach 15.5 m and miss feet more than 68 cm above the impact. Avoid lingering fire. |

The boss floor grew from 44 m to 114 m across. Center is `(78000, 0, 140)` cm, with floor at Z 0. Keep the entrance and exit lane clear. Two broken cloisters rise in 95 cm steps to 3.8 m. Low stones evade quakes, pillars stop rays, and the eastern apse frames the exit beyond the dueling circle. If changing the radius, review perimeter collision, fall rescue, blink and leap limits, pylons and exit placement together.

## Enemies and encounter pacing

- [DuckThreatDirectorComponent.cpp](Source/Duck/Stage/DuckThreatDirectorComponent.cpp) spends credits on mixed patrols during exploration. Standard entries check every living player’s view, distance, slope, foliage and capsule clearance. Members arrive 0.42–1.05 s apart. Roles favor a vanguard, support and flankers. Only the patrol leader rolls for elite status.
- Stage one waits 7 s and skips scouts within 6.5 m of spawn for the first 25 s. Later stages wait 4.5 s. A quiet start is expected. Threat and party size scale pressure up to 24 roaming slots, reserving four of 28 for shrine guards. Distant unseen patrols can retire. Shrine guards stay tied to their encounter.
- `Enemies/DuckEnemyAIController.cpp` handles sight and steering. `DuckEnemyCharacter.cpp` handles poses, windups, attacks and recovery. Replicate `EnemyId` and resolve through `OnRep_EnemyConfig` so runtime defaults work on clients. Preserve separate limb pivots on articulated static meshes.
- Ember Jackal flanks and pounces. Moonsilk Moth casts a crescent of delayed blooms. They join the Swarmer, Spitter, Charger, Weaver, Wraith, Sentinel and Tengu. The existing seven retain their meshes with revised motion and combat feedback.
- Enemy tuning values sit in the `DuckEnemyTuning` namespace at the top of `DuckEnemyCharacter.cpp`. Spitter and Tengu fly (`IsFlyer`, `TickHover`): `MOVE_Flying` at a fixed height above the ground. Charger and Tengu dive share `BeginRush`/`TickRush`/`EndRush`, which hits each player touched once along the whole run.
- Enemy bolts and the Tengu dive test against the visible duck through `ADuckPlayerCharacter::IsBodyTouchedBy`, not the movement capsule, which is 42 cm taller than the duck. Aim enemy shots at `DuckChest`, from the muzzle. Player bolts keep the 18 cm sphere.
- Warnings and hits must look different. Use `EDuckVfxShape::GroundWarning` (fixed circle that fills, silent, follows the slope) before an attack and `ImpactWave` (rolling dome with debris) for the hit. Play positional enemy sounds with `MulticastWorldSfx`, or `BlastSound` on a hazard zone.

## Autumn environment art

Nine environment meshes come from the Blender generators in `Tools/blender`. Run each with `~/.local/bin/blender -b --factory-startup -P Tools/blender/build_NAME.py` in a fresh process. Some generators clear the active scene. Use `autumn` for the maple, pine and Heartwood, `abbey` for the entrance arch, `belfry` for the tower, `lantern` for the votive lamps, `ridges` for the mountain range, `sedge` for meadow tufts and `leaves` for drifting leaves.

[finish_highlands.py](Tools/unreal/finish_highlands.py) rebuilds the Unreal environment outside PIE. Run it after the Sanctum import when regenerating everything. For one mesh call its `geometry('Belfry')` helper with the name following `SM_`. Keep the original tree meshes for reference dimensions and trunk collision. The material palette binds [CC0 scans](AssetsStaging/Textures/Highlands/SOURCES.md) in world space. The Sanctum inlay uses undeformed local coordinates so its pattern stays centered at different floor scales.

## Rebuilding assets

Imported assets are already saved in [Content/Duck](Content/Duck). Regenerate only the assets being changed. Keep sources in [AssetsStaging](AssetsStaging) alongside the imported packages in Git.

| Source | Procedure |
|---|---|
| Sanctum meshes | Run `~/.local/bin/blender --background --factory-startup --python Tools/blender/build_sanctum.py` in a fresh process. The script clears its scene and uses `build_new_enemies.py`. Run [import_sanctum.py](Tools/unreal/import_sanctum.py) as a Python script inside Unreal, outside PIE. It replaces ten GLBs at flat `/Game/Duck/Meshes/SM_*` paths, preserves normals, binds existing material instances and configures pier collision. |
| Materials and Niagara | [build_field_materials.py](Tools/unreal/build_field_materials.py) rebuilds the graphs of `M_FieldWind`, `M_CloudStep` and `M_GildedMote` in Unreal. It also tunes foliage and terrain instances. Preserve `HitFlash` on character material slots. Check `NS_DashBurst`, `NS_FootstepDust` and `NS_ArcaneBoltBurst` after edits. |
| Sound | Run `python3 Tools/audio/generate_spell_sfx.py` and reimport the five WAVs into `/Game/Duck/Audio`. The cues are RuneCast, EmberCast, GaleCast, ShadowCast and RuneBreak with the `SFX_` prefix. `generate_enemy_sfx.py` does the same for HexBlast, MoonBlast and StoneSlam. |
| UI | The atlas source is `AssetsStaging/Textures/Icons/T_AbilityEmblems.png`. Keep the cell order and verify the select screen and combat dock. Fonts live under `/Game/Duck/UI/Fonts`. |

## Tools and manager-worker workflow

The local MCP definitions are in [.codex/config.toml](.codex/config.toml). Update the Blender executable path on a different workstation.

- **Unreal** uses `http://127.0.0.1:8000/mcp` through the ModelContextProtocol and AllToolsets plugins. Probe with `list_toolsets`. If binding fails, check port 8000 for a second editor or Project Browser. For Python, pass `script` as `{"language":"Python","content":"..."}` and return the result as the last expression.
- **Blender** uses the `blender-mcp` client and add-on at `127.0.0.1:9876`. If the add-on is offline, run `./Tools/blender/launch_blender_mcp.sh` and verify with `get_scene_info`. The authored Sanctum source is the generator and its exports. The live default scene can be empty of game assets.

For multi-system changes, the manager defines one playable goal and assigns each worker **owned paths, shared names and a test that proves completion**. For the Sanctum pass, separate workers owned boss logic, creatures and patrol spawning. The manager owned terrain, mesh generation, integration and the final build. Assign one owner to shared enums, registry entries and HUD edits before work starts.

Use one editor operator for imports, builds and PIE. Give read-only reviewers the same screenshots and log interval. Ask for a specific defect, evidence and a retest. This caught the Starfall warning ending early. Keep scripted tests separate from normal play when reporting balance.

### Skill guide

Open the relevant `SKILL.md` under [.agents/skills](.agents/skills). Some general guides target UE 5.8. Use the local 5.9 headers and build to resolve API differences.

| Work | Project skills |
|---|---|
| Coordinate and review | `manager-worker-orchestration`, `visual-playtest-qa-loop`, `ue-testing-debugging` |
| Model, export and import | `blender-to-unreal-pipeline` for Duck conventions, `blender-unreal-pipeline` for transforms, pivots and import troubleshooting |
| Gameplay and co-op | `ue-cpp-foundations`, `ue-gameplay-abilities`, `ue-networking-replication`, `roguelike-data-and-juice` |
| Creatures and movement | `ue-ai-navigation`, `ue-animation-system` |
| HUD, materials and particles | `ue-ui-umg-slate`, `ue-tech-art-and-vfx`, `ue-niagara-effects` |

## Verification and remaining work

**Co-op, patrols and packaged smoke, 2026-12-14.** Replaced transient `UGameplayEffect` instances with stable `UDuckStatBonusEffect`, `UDuckTimedStatBonusEffect`, and `UDuckTimedSpeedEffect` classes (`SetByCaller` magnitudes) and replicated `SelectedClassId`/`EquippedWeaponId` so C++ fallback classes and weapons resolve on clients. Automated runs under `Saved/DuckQA/` (see [Tools/qa/IMPROVEMENTS.md](Tools/qa/IMPROVEMENTS.md)) passed with zero errors:
- **Co-op (`Tools/qa/coop.py`):** Two-player listen-server + client test (`4c81defcaf6f45f09815ed3149f4b38e`, 21.53 s) matched host and client identically across join, all five champions, Embark, timed stat bonus (+22 armor), timed slow (0.75×), expiry, restart and return to menu with zero `LogNetPackageMap` or `LogGameplayEffects` errors.
- **Highlands & patrols (`Tools/qa/highlands.py` + `--patrols`):** `Duck.Highlands.Opening` (`6734b634714745ecab8be976c0252857`, 32.71 s) passed 20/20 layouts and exact Belfry GLB/Unreal bounds and slots (`test_highlands.py` 8/8 OK); `Duck.Highlands.Patrol` (`0913ccfaa7f5406aa4cf6505e5c735c4`, 79.18 s) verified `W` traversal past the spawn arch and off-screen patrol arrivals (>= 7 s, >= 18 m) across seeds 32–35.
- **Packaged Linux (`Tools/qa/package.py`):** Added `/Game/Duck/{Data,UI/Fonts,Textures/Icons,Textures/UI,Materials}` to `DirectoriesToAlwaysCook` in `Config/DefaultGame.ini`. Clean Linux Development cook/stage/pak (`package-9f65f154e3cb46d6a1ba7093f19ec3c1`) cooked 456/456 assets (0 unreferenced); smoke verification (`smoke-73a1f08018bf4deb8b3ade1c5e5f043a`, 54.63 s) confirmed `MainMenu -> Exploring -> Exploring`, 36/36 live `Data` catalog entries, 94/94 asset registry entries, HUD fonts/emblems, clean `menu.png`/`gameplay.png` captures, and a 600-frame baseline (11.64–12.84 ms median, 16.56–18.67 ms p95, 33.44–33.51 ms max at 1280×720 Vulkan SM6 offscreen).

**Autumn art, 2026-12-13.** The Linux Development build passed. Final standalone PIE covered all 16 journeys in 40 scripted layout generations. Tested gate traversal, movement, primary attack, dash and scripted Warden entry. No material warnings or runtime errors in this session. A 4.27 s editor movement sample had a 10.02 ms median tick and 11.4 ms 95th percentile with a 125 ms maximum. The editor throttles inactive windows. This is not a packaged benchmark. Final in-game captures are in `Saved/Screenshots/Autumn/{Opening,Arrival,Highlands,PilgrimRoad,Heartwood,Cathedral}00000.png`.

**Earlier map pass, 2026-12-13.** Linux Development DuckEditor built successfully. A scripted standalone PIE sweep of 50 layouts covered all 16 journeys. Spawn and portal heights matched plaza elevations. Each layout had six exploration landmarks, 16–20 chests including four vaults, and 5–6 shrines. Checked all four opening views, movement through the gate, chest interaction, the rift approach and scripted Warden entry. See `Saved/Screenshots/Routes/{Opening,Highlands,Rift,Sanctum}00000.png`. The subsequent art pass disabled Nanite for `SM_VfxSlashArc` to support its translucent material.

**Previously passed in standalone PIE.** Menu and options, all five previews, dash, movement dust, ranged spells, HUD, patrol arrivals and a jump between raised platforms. The same Warden ray depleted 22 shield in the open and left all 22 behind cover. Verified pylon break, blink, seal timing, vault and quake. Scripted travel and damage confirmed three victories, exit rifts and the stage-four cycle. The patrol close-up used repositioned live enemies.

**Local evidence.** See `Saved/DuckQA/`, `Saved/Screenshots/{Menu,Champions,Gameplay,Sanctum}`, `Saved/Logs/Duck.log` and, when generated, `Saved/Telemetry/DuckCombatTelemetry.csv`. Git ignores `Saved/`. Capture a foreground PIE window at normal speed with `CaptureGameViewport`. Check `GetFrameTimings` and new log entries between StartPIE and StopPIE. Accelerated testing produced movement substep warnings. The last normal-speed checks were clean.

1. **Extended co-op.** Join, class changes (including fallback loadouts), Embark, timed stat bonuses/slows, restart and menu return passed in two-player listen-server automation. Still verify relics, shrines, revives and all three boss fights in live co-op.
2. **Balance and sound.** Play from Embark through three rifts without shortcuts. Compare melee and ranged difficulty, patrol pressure, quake escapes and the 30% Warden barrier. Listen for volume buildup during rapid casts. Automated checks run with `-NoSound`, so the final mix remains unverified.
3. **Interactive packaged & visual sign-off.** Clean Linux Development packaging and offscreen smoke passed. Human visual sign-off on reference frames and interactive packaged play (input, audio, multi-stage run) remain pending.
