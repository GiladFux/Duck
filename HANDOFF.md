# Duck • Shattered Realms — Handoff

**Checkpoint 2026-12-20** · UE 5.9.0 · Linux · Five champions and five campaign stages. Changes are in the shared working tree, including untracked source and test files. Preserve them.

Canonical project rules live in [AGENTS.md](AGENTS.md). Detailed subsystem, map, boss, enemy, and asset-rebuild docs live in [Docs/ARCHITECTURE_NOTES.md](Docs/ARCHITECTURE_NOTES.md) (read only the sections needed for your task). Full automated verification history lives in [Tools/qa/IMPROVEMENTS.md](Tools/qa/IMPROVEMENTS.md).

## Gemini continuation — campaign and boss pressure

Read [lore.md](lore.md) and inspect the [latest gameplay captures](Saved/DuckQA/de5926a6fd004b17b9c856698b8caf4a/campaign.jpg) if available locally. Each row shows a stage entrance and its boss arena. The player wants distinct geography, high-quality environments and bosses that punish standing at their feet. Keep reads focused and updates short.

| Stage | Traversal | Commander |
|---|---|---|
| Gilded Highlands | Autumn mountains and valleys around a great tree | Sorrel, the Nine-Tailed Fox |
| Frostbound Mire | Forked frozen river and wooded banks | Glacier Rook |
| Moonlit Cliffs | Ascending switchbacks and hanging bridges | Veil of the Eclipse |
| Ashen Caldera | Split paths around a lava crater | Caldera King |
| Malcor’s Obsidian Spire | Raised fortress courts and parallel galleries | Malcor, the Crow King |

All run in `L_DuckArena`. Under `Source/Duck`, start with `Stage/DuckRegion.cpp` for terrain and caves, `DuckRegionDressing.cpp` for scenery, `DuckPathfinder.cpp` for enemy routes (see Campaign Maps in the architecture notes), `DuckCampaignCourts.cpp` for boss cover, `DuckCampaignMaps.cpp` for the cage and skyline, and `DuckWorldBuilder.cpp` for replication and lifecycle. Use `GenerateCampaignLayout` for campaign play. Direct `GenerateStageLayout` replays Highlands routes for existing QA. Keep `DuckLandscapeMesh.h` and the ProceduralMeshComponent dependency. UE 5.9 reused Mire collision in later stages until the physics cache ID included actual vertices and indices.

`Core/DuckCampaign.h` wraps chapter selection every five stages. Threat and rewards continue scaling. After Malcor, Home returns to the menu and the Rift continues into stage six with the build intact. Rosters live in `Config/Balance/Stages.ini`, boss stats in `Config/Balance/Enemies.ini` and attacks in `Boss/DuckBossCharacter.cpp`. A 395 cm proximity trigger starts a jumpable 435 cm sweep. Follow-ups include rays, blink, quake and rush impacts.

### Next work in priority order

1. Capture overhead and mid-route views for stages 2–5 and walk both branches. Check cliffs, camera clearance, AI at edges, rewards, and whether solid-looking scenery actually blocks movement. Improve terrain transitions, distinctive silhouettes and architectural detail. Several props still look primitive, and Rook and Malcor reuse Tengu parts. Keep the routes and improve their art.
2. Play all five fights with melee and ranged heroes. Test staying close, repeated dodges, jumping and retreating. Tune readable follow-ups and recovery windows. Verify actual kills, Egg release, Home and looping. Extend the Warden test to other commanders.
3. Run two-player transitions and late joins, checking terrain collision, enemy variants, boss tells and the loop. Repeat packaged QA. The older results below predate this campaign.

### Latest verification

DuckEditor built. `Duck.Campaign` passed all five stages and stage six, sampling crossing centerlines every 125 cm and checking spawns, ambushes, commander forms and exits. It simulates boss deaths. `Duck.BossPressure` passed the Warden escape, close-hit and follow-up checks using scripted repositioning. Full combat balance, current co-op and packaged builds remain unverified.

Run each test separately from the project root after building. Local logs are in `Saved/DuckQA/resume/{campaign,pressuretest}.log`.

```bash
for test in Duck.Campaign Duck.BossPressure; do
  id=$(python3 -c 'import uuid; print(uuid.uuid4().hex)')
  ~/UnrealEngine/5.9.0/Engine/Binaries/Linux/UnrealEditor "$PWD/Duck.uproject" /Game/Duck/Maps/L_DuckArena \
    -game -RenderOffscreen -unattended -NoSound -NoSplash -NoPause -windowed -ResX=1280 -ResY=720 \
    -ini:EditorPerProjectUserSettings:[/Script/ModelContextProtocol.ModelContextProtocolSettings]:bAutoStartServer=False \
    "-ExecCmds=Automation RunTests $test;Quit" -DuckQA="$id" -Abslog="$PWD/Saved/Logs/$test.log" \
    -ReportExportPath="$PWD/Saved/DuckQA/$id/report" 2>&1 | grep -E 'Error:|Test Completed' | tail -12
done
```

## Historical status from 2026-12-14
The latest Linux Development editor and packaged builds passed automated QA (`Tools/qa/highlands.py`, `highlands.py --patrols`, `coop.py`, `package.py`) with zero runtime errors:
- **Co-op:** Host/join menus, LAN discovery, lobby, late join, party scaling, spectating and disconnect handling ([Docs/MULTIPLAYER.md](Docs/MULTIPLAYER.md)). `coop.py` passes with two processes on one computer. Not yet tried: two real computers, 3-4 players, the internet, a packaged co-op build, or balance.
- **Skins, achievements and collection:** 15 skins, 21 achievements and the COLLECTION screen ([Docs/SKINS.md](Docs/SKINS.md)).
- **Run summary, random events, pings and emotes:** see [Docs/RUN_FEATURES.md](Docs/RUN_FEATURES.md).
- **Highlands & patrols:** 20/20 layouts, exact Belfry GLB/UE bounds + 8 slots (`test_highlands.py` 8/8), and `W` arch traversal + off-screen patrol arrivals on seeds 32–35.
- **Packaged Linux:** 456/456 cooked assets (`DirectoriesToAlwaysCook` configured), 36/36 live `Data` catalog entries, clean menu/gameplay captures, 11.6–12.8 ms median frame time at 1280×720 Vulkan SM6 offscreen.

## Earlier priorities from 2026-12-14
1. **Extended co-op:** Play all boss fights, shrines and rifts with 2-4 people on separate computers, and tune `[Party]` in `Config/Balance/Progression.ini`.
2. **Unassisted balance & audio mix:** Play from Embark through all three bosses with sound enabled (automated checks use `-NoSound`) to evaluate melee/ranged balance, patrol pressure, quake escapes, the Masquerades, and rapid-cast volume buildup.
3. **Interactive packaged & visual sign-off:** Human sign-off on reference captures (`opening.png`, `belfry.png`, packaged `menu.png`/`gameplay.png`) and interactive packaged play.

## Quick Runtime Reminders
- Both startup maps use `/Game/Duck/Maps/L_DuckArena`; `ADuckWorldBuilder` spawns scenery in PIE.
- Stop PIE before building; restart the editor on `Property size mismatch` or `Will not update class`.
- Use **Embark** for clean baseline runs (`F6` keeps equipment/relics). Playtest overrides must only be read through `UDuckPlaytestSettings::GetActive()`.
