# Skins, Achievements & Collection

## Players
- **Equip:** **SKINS** column (or Up/Down) on Champion Select or main menu **COLLECTION**; saved per champion, visible in co-op.
- **Unlocks:** Rare/Epic/Legendary per champion (1 achievement each; locked shows rule, hides model). Collection hides relics/equipment until first pickup (drops unchanged).
- **Rules & save:** Sandbox, Duck Playtest, and F7/F8 runs (until Embark) don't count. Saved in `Saved/SaveGames/DuckProfile.sav` (delete to reset).
- **Dev preview:** `U` or **DEV: UNLOCK ALL** in COLLECTION (session-only, never writes save, omitted in Shipping).

## Developers
| Area | Source |
|---|---|
| Skins / Achievements | `Core/DuckSkins.cpp` (names/tints); `Core/DuckAchievements.cpp`, `Config/Balance/Achievements.ini` |
| Profile / Counters | `Core/DuckProfileSubsystem.*` (in-memory in tests); `ADuckPlayerState::CountFeat / ReportFeat / CreditBoss` (per-champ/run, 1/s) |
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
