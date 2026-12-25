# Run summary, random events, pings and emotes

## For players
- **Run summary:** shown after a wipe, and after bringing the Egg home. Quitting a run skips it. Only relics that deal damage themselves can be the best relic.
- **Random events:** usually one per stage, sometimes two from stage 3.
  - *Cursed Trove:* one free relic per player with normal chest odds, but the named curse stays on the whole party for 75 seconds.
  - *Rival Duck:* arrives after 50 seconds and empties chests. Beat it to get everything back plus a prize. After three chests it leaves.
  - *Trial Bell:* ring it, then defeat foes inside the ring or catch the feathers in time. Winning drops one relic per player with normal chest odds. Losing costs nothing.
- **Ping:** middle mouse, or R3 on a gamepad. While downed it calls for help.
- **Emotes:** hold T (D-pad down) for the wheel, tap to repeat the last one. Both keys can be changed in Options.

## For developers
| Part | Where |
|---|---|
| Counting, snapshot, when the screen opens | `Core/DuckRunSummary.*`; numbers live in `ADuckPlayerState::RunStats` and `RelicDamage` on the server |
| Summary screen | `UI/DuckHUDSummary.cpp` |
| Event director | `Stage/DuckStageEvents.*` on the game mode; `ADuckGameState::Event` is the card everyone sees |
| Event actors | `World/DuckEventSites.*`, `Enemies/DuckRivalDuck.*` |
| Event tuning | `Config/Balance/Events.ini` |
| Pings and emotes | `Core/DuckCommsComponent.*` on the player state, `UI/DuckHUDComms.cpp` |
| Art | `Tools/blender/build_run_events.py`, `build_run_event_icons.py`, then `Tools/unreal/import_run_events.py` |

Damage from a new relic effect is credited to it when the hit goes through `FDuckProcInfo::Next(RelicId)` or passes `SourceRelic` to `ApplyDamageToTarget`.
A new interactable gets a ping name from `GetPingName()`.

**Tests:** `Duck.RunSummary`, `Duck.StageEvents`, `Duck.Comms`, and `Tools/qa/coop.py` for what the other player sees.
