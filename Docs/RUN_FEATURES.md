# Run Summary, Random Events, Pings & Emotes

## Players
- **Difficulty:** Easy, Normal or Hard on the champion screen (`G` / pad Y). The host picks for a party. Fixed for the whole run, remembered for the next; sandbox is always Normal.
- **Run summary:** shown on wipe or Egg victory (skipped on quit); best relic = damage-dealing relics only.
- **Random events** (1/stage, sometimes 2 from stg 3):
  - *Cursed Trove:* 1 free relic/player (chest odds) + named party curse (75s).
  - *Rival Duck:* arrives at 50s, steals <=3 chests then leaves; defeat for loot + prize.
  - *Trial Bell:* ring, clear ring foes or catch feathers in time -> 1 relic/player (chest odds); fail free.
- **Comms:** Ping = MMB/R3 (help call when downed). Emotes = hold `T`/D-pad down (wheel), tap repeats. Rebindable in Options.

## Developers
| Area | Source |
|---|---|
| Difficulty | `[Difficulty.*]` in `Config/Balance/Progression.ini`, `DuckScaling::DifficultyRules`, `ADuckGameState::Difficulty`, `ADuckPlayerController::ChooseDifficulty` |
| Summary | `Core/DuckRunSummary.*`, server `ADuckPlayerState::RunStats` & `RelicDamage`, `UI/DuckHUDSummary.cpp` |
| Events | `Stage/DuckStageEvents.*` (GameMode), `ADuckGameState::Event` (card), `World/DuckEventSites.*`, `Enemies/DuckRivalDuck.*`, `Config/Balance/Events.ini` |
| Comms | `Core/DuckCommsComponent.*` (PlayerState), `UI/DuckHUDComms.cpp` |
| Art | `Tools/blender/build_run_events.py`, `build_run_event_icons.py` -> `Tools/unreal/import_run_events.py` |

- **Hooks:** credit relic damage via `FDuckProcInfo::Next(RelicId)` or `SourceRelic` on `ApplyDamageToTarget`; ping names via `GetPingName()`.
- **Tests:** `Duck.Difficulty`, `Duck.RunSummary`, `Duck.StageEvents`, `Duck.Comms`, `Tools/qa/coop.py`.
