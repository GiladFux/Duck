# Skins, Achievements & Collection

## Players
- **Equip:** **SKINS** column (or Up/Down) on Champion Select or main menu **COLLECTION**; saved per champion, visible in co-op.
- **Unlocks:** Rare/Epic/Legendary per champion (1 achievement each; locked shows rule, hides model). Collection hides relics/equipment until first pickup (drops unchanged).
- **Achievements:** none fits in one normal run. Most add up over all runs, the others count the runs that reached an amount; COLLECTION says which. F6 and Embark both start a new run.
- **Rules & save:** Sandbox, Duck Playtest, and F7/F8 runs (until Embark) don't count. Saved in `Saved/SaveGames/DuckProfile.sav` (delete to reset).
- **Dev preview:** `U` or **DEV: UNLOCK ALL** in COLLECTION (session-only, never writes save, omitted in Shipping).

## Developers
| Area | Source |
|---|---|
| Skins / Achievements | `Core/DuckSkins.cpp` (names/tints); `Core/DuckAchievements.cpp`, `Config/Balance/Achievements.ini` |
| Profile / Counters | `Core/DuckProfileSubsystem.*` (in-memory in tests); `ADuckPlayerState::CountFeat / ReportFeat / CreditBoss / CountHavenVisit` (per champion and run, sent 1/s, on F6/Embark and when quitting) |
| UI | `UI/DuckHUDCollection.cpp`, `UI/DuckCollectionCatalog.*` |

**Add a skin:**
1. Add builder in `Tools/blender/skins/<champion>.py` (`skinlib.py`: colors, dropped/added parts).
2. Render & check `Saved/Skins/<SkinId>.png`:
   `blender --background --factory-startup --python-exit-code 1 --python Tools/blender/skins/<champion>.py -- <SkinId> --final`
3. Import (editor closed):
   `DUCK_SKINS="<SkinId>" UnrealEditor-Cmd "$PWD/Duck.uproject" -ExecutePythonScript="$PWD/Tools/unreal/import_skins.py" -unattended -nullrhi -nosplash`
4. Register in `Core/DuckSkins.cpp` & `Core/DuckAchievements.cpp` (`Achievements.ini`).

**Slots:** keep `M_<ClassId>Plate`, `Trim`, `Down`, `M_PortraitBill`, `M_PortraitLeather` (shared feet/wings); `MI_Skin_<SkinId>_Wep*` repaints held weapons.
**Tests:** `Duck.Profile`, `Duck.CollectionUI`, `Duck.SkinShowcase`, `Tools/qa/coop.py`.

## Achievement targets
A **good run** is one that beats Malcor: about 28 min, 5 stages. The **normal maximum** is 5 stages of 6 min each, killing and opening everything at once (`DuckAchievements::GetNormalRunMax`). `Duck.Profile` fails if an achievement fits inside it.

| One player, one run | Good run | Normal maximum | Where from |
|---|---|---|---|
| Kills / elites | 450 / 110 | 1,350 / 440 | Simulated patrol director (income, pack size, pace, elite chance) plus shrine guards |
| Gold earned | 30,000 | 130,000 | Same simulation: enemy gold x threat, elites x3, half of it since `GoldGain=0.5` (Progression.ini). The code still checks against 260,000 |
| Chests | 75 | 130 | 22-26 per stage |
| Minibosses | 10 | 25 | One every 75-110 s, first after 60 s |
| Commanders / Malcor / Haven visits | 5 / 1 / 4 | 5 / 1 / 5 | Campaign |
| Critical hits, relic kinds, multikills, stages reached | - | no limit assumed | Always "in N different runs" |

Runs needed are estimates from this table, not measured play.

| Id | Champion | Needs | Good runs |
|---|---|---|---|
| Aegis_Rook | Ironbeak, Rare | Glacier Rook x3 | 3 |
| Aegis_Chests | Ironbeak, Epic | 500 chests | 7 |
| Aegis_Crown | Ironbeak, Legendary | Malcor on Hard x5 | 5 wins on Hard, 10+ tries |
| Strider_Crits | Ricochet, Rare | 600 crits in a run, 3 runs | 3 |
| Strider_Gold | Ricochet, Epic | 400,000 gold | 14 |
| Strider_Crown | Ricochet, Legendary | 25 commanders on Hard | 5 full Hard runs, 8-12 likely |
| PyreSeer_Veil | Solaris, Rare | Veil of the Eclipse x3 | 3 |
| PyreSeer_Multi | Solaris, Epic | 10 kills in 4 s, 6 runs | 6-8 |
| PyreSeer_Crown | Solaris, Legendary | Malcor at stage 10+ x3 | 3 double-length runs, 10+ tries |
| UmbraBlade_Elites | Vex, Rare | 30 minibosses | 3 |
| UmbraBlade_Flawless | Vex, Epic | 10 commanders without losing health | 5-8 |
| UmbraBlade_Crown | Vex, Legendary | Malcor x10 | 10 wins |
| VerdantWarden_Relics | Bramble, Rare | 20 relic kinds in a run, 3 runs | 3 |
| VerdantWarden_Kills | Bramble, Epic | 3,000 kills | 7 |
| VerdantWarden_Crown | Bramble, Legendary | 50 commanders | 10 |
| FirstCommander | any | Sorrel x10 | 10 |
| Haven | any | 25 visits | 6 |
| Party | any | 20 commanders with 2+ players | 4-5 |
| Loop | any | Stage 11 in a run, 3 runs | 3 runs of two full loops |
| Curious | any | 1,000 chests | 13 |
| Curator | any | 25 relic kinds in a run, 10 runs | 10 |

**Counting:** the server sends each counter's value so far with the run's id (`ADuckGameMode::GetRunId`) and the player's session. The profile keeps what it already counted for the last 16 runs and adds only the difference, so repeats, rejoining and loading never count twice. A guest whose connection drops can lose the last second.
**Old saves** (`Version` 0) keep unlocks and skins; their best-of-one-run values are dropped. The furthest stage stays on record but counts for no achievement.
