# Skins, achievements and the collection

## For players
- **Pick a skin:** on the champion screen, use the SKINS column or Up/Down. COLLECTION in the main menu does the same. The choice is remembered for each champion, and friends see it in co-op.
- **Earn skins:** every champion has a Rare, an Epic and a Legendary, each behind one achievement. Locked skins show how to earn them but not what they look like.
- **Collection:** relics and equipment stay hidden until the first time you pick one up. They still drop as before.
- **What does not count:** Sandbox, the Duck Playtest panel, and any run where F7 or F8 was used (until the next Embark).
- **See everything now:** in COLLECTION, press U or click **DEV: UNLOCK ALL**. It lasts until you switch it off or close the game, never touches your saved progress, and is left out of Shipping builds.
- Progress is stored on each computer in `Saved/SaveGames/DuckProfile.sav`. Delete that file to start again.

## For developers
| Part | Where |
|---|---|
| Skin list, names, tints | `Core/DuckSkins.cpp` |
| Achievement list and rewards | `Core/DuckAchievements.cpp`; counts in `Config/Balance/Achievements.ini` |
| Saved progress | `Core/DuckProfileSubsystem.*`. Automated runs keep it in memory |
| Server counters | `ADuckPlayerState::CountFeat / ReportFeat / CreditBoss`, kept per champion for one run and sent once a second |
| Screens | `UI/DuckHUDCollection.cpp`, `UI/DuckCollectionCatalog.*` |

**Add a skin**
1. Add a builder to `Tools/blender/skins/<champion>.py`. It reruns the champion's own builder with new colours, dropped parts and new parts (see `skinlib.py`).
2. Run `blender --background --factory-startup --python-exit-code 1 --python Tools/blender/skins/<champion>.py -- <SkinId> --final` and look at `Saved/Skins/<SkinId>.png`.
3. Import with the editor closed:
   ```
   DUCK_SKINS="<SkinId>" UnrealEditor-Cmd "$PWD/Duck.uproject" -ExecutePythonScript="$PWD/Tools/unreal/import_skins.py" -unattended -nullrhi -nosplash
   ```
4. Add the skin and its achievement to the two lists above.

Keep the material slots `M_<ClassId>Plate`, `Trim`, `Down`, `M_PortraitBill` and `M_PortraitLeather`: the shared feet and wings copy them. `MI_Skin_<SkinId>_Wep*` materials repaint any weapon the champion holds.

**Tests:** `Duck.Profile` (rules and saving), `Duck.CollectionUI` (screens), `Duck.SkinShowcase` (photographs every skin on the select screen and in a run) and `Tools/qa/coop.py` (skins seen by the other player).
