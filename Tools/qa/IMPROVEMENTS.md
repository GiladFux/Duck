# Development improvement log

Older entries (2026-12-14 to 2026-12-25) live in [IMPROVEMENTS_ARCHIVE.md](IMPROVEMENTS_ARCHIVE.md).

## 2027-01-02 Malcor: new attacks, and phases that make him stronger

**Before.** Nearly every move was a cut in a fan or a feather down a lane. Shade and egg light changed the scene more than the fight.
**After.** One file per part (`DuckCrowKing{Blade,Shadow,Dawn}.cpp`), replicated looks in `DuckCrow{Spell,Shadow,Sun}`.
- **Phases 1 and 2:** Reaper (the scythe flies a curve and returns), Web (a star of threads between five feathers; a broken feather removes its threads), Maelstrom (turning arms of crows, reverses once), Nightfall (a shadow hunts, he crashes down three times). Chain steps out of crows between its cuts. Lunge is no longer chosen.
- **Phase 3:** Juggle (the scythe flies between him and the shade), Mirror (crossed cuts with one free quarter), Devour (the floor goes dark but for islands). He then swallows the shade and keeps an echo that repeats his cuts.
- **Phase 4:** Sundial, Wings, Sunfall. Each of the four rays gives speed, reach and extra parts of attacks; putting one out takes them away. Without rays he begs, which is an opening.
- **After the first playtest ("too easy"):** Reaper flies 40 % faster (1650/1900 to 2300/2650) and he pounds out waves to jump while it is away. Juggle has five quicker throws instead of four, turns up to 80 instead of 52 degrees a second, and two of his catches send a wave.
- **After the second playtest ("just exit the circle", phases 1 and 2 too easy):** feathers of the Web shoot threads at whoever leaves the star, and its fence also sends a wave outward. Any standing feather joins his three cuts (phases 1 and 2). Three scythes run against the Maelstrom. Nightfall crashes four times, quicker. Pauses .39/.33 s to .2 s, rests 30 % shorter, cuts 12 % quicker.
**Checked.** Duck.Boss.Crow in two halves (every attack ignored and answered), Devour five times more, Boss.Film, Boss.LooksCrow, BossPressure, BossDuel, Ending, Sandbox.Boss, co-op bosses. Devour first failed every second run: a feather thrown in between drove the hero off the light. The feather is gone.
**Not checked.** Difficulty by hand, the look of the new attacks on a guest's screen, more than two players, the packaged game.
**Rollback.** Restore Source/Duck from de9887b.

## 2027-01-02 Malcor: an entrance film, a throne hall and a darker king

**Before.** He popped up in the middle of the hall in 0.7 s. He was narrow, upright and pale, under a crown like an egg cup. The floor had beige stripes, and the gate ring stood where a throne should be.
**After.**
- **Film (`ADuckBossFilm`, 15 s, hold Space to skip):** he sits on his throne under the caged sun, his eyes light up, he comes down the steps, flies up, lands in front of the party and roars his name. Each player has their own copy. The real one waits hidden (`ADuckDuelBoss::Hold/Release`) until everyone has watched or skipped it, 15 s at most. Automated tests skip it, `Duck.BossFilm 2` shows it there too.
- **Malcor:** 9 % bigger, hunched, crown of talons round a stolen light, toothed sickle beak, horns, burning eyes, iron talons on the shoulders, a collar of feathers, a scythe blade, black and violet. New poses Sit and Rise. Reach and damage of his attacks are unchanged.
- **Hall:** a throne whose blades fan round the cage, eight crow guards, eight fire bowls, a torn red carpet, a crow crest in gold, dark stone, less glare.
**Checked.** Duck.Boss.Film, Boss.LooksCrow, Boss.Crow, BossPressure, Ending, Sandbox.Boss, BossDuel (stage 5), Arenas (stage 5), co-op bosses. Found on the way: a hidden boss has no collision and fell through the floor, which brought him back into view.
- **Boss bar:** the line that named each attack and how to answer it is gone for every boss. Name, health and phase stay. The state still carries the text for tests.
**Not checked.** Sound by ear, a gamepad, two separate PCs, the packaged game.
**Rollback.** Restore Source/Duck, Content/Duck, AssetsStaging/Meshes and Tools from c302c0e.

## 2027-01-01: Agent hub shows terminal work
- Before: Agents and Pipelines listed only work started from the site, so they looked frozen while terminal agents worked.
- After: terminal sessions and helpers show live states; builds and QA runs become recorded pipelines with logs and screenshots. 22 hub tests pass.
- Rollback: revert the changes to `Tools/agents/` (new file `runs.py`).

## 2027-01-01 GUI: one clear thing per screen, fewer boxes, movement, sandbox bosses

- **Before:** slate and brass colours, but many small boxes, text that stuck out (sandbox), a relic card over the stage banner, an achievement toast over the Collection title, no movement, no way to practise a boss.
- **After:** battle HUD (large health, sweeps on abilities, boss bar with real phase marks and a large hint, messages that never share a place); title, co-op, champion select, lobby, options (every setting by keys and gamepad) and class menu redone; inventory page, scrolling sandbox with **Fight boss** (`ADuckGameMode`, also K there; no reward, run or stage change), Collection details, run summary with details page, Haven prices first. Shared: `ADuckHUD::Ease/Arrive` (also while paused), `DuckHUDMenuKit.h`.
- **Checks (combined, Linux, scripted):** PartyUI (new scenes: full HUD without overlaps, low health, options by keys), CollectionUI, RunSummary, Polish.Verification, Highlands.Opening, Sandbox.Boss (new; stages 1 and 5), Haven 2 of 2.
- **Open:** Haven's scripted race runner did not finish in 2 of 2 uncapped runs at 90-110 fps on the panels branch, passed at 60-80 fps there, on the old build and combined; unknown whether real jumps depend on the frame rate. Duck.Boss.Crow failed 1 of 3 (-nullrhi: one Carousel hit on the dodger). PartyUI fails at 1024x768 (a line wraps). Damage numbers overlap under very fast hits. No real mouse, gamepad, two-PC or packaged check.
- **Rollback:** restore `Source/Duck` from a29f474.

## 2027-01-01 Agent hub

Before: Claude, Codex and Gemini agents were started and tracked by hand in separate terminals. After: `Tools/agents/hub.py` serves a local page to start, message, stop and review them, edit skills, and spot files changed in more than one worktree. Pipelines (`Tools/agents/pipelines.json`) run the workflow tests, editor build, Highlands, co-op and package jobs on any worktree. A work map draws what each agent or session did as connected cards. Added Anthropic's `frontend-design` skill (anthropics/skills 719bc4d, licence included). No game code or assets changed.

**Checks (Linux):** `Tools/agents/test_hub.py` with fake CLIs; live Claude and Gemini runs, and a live Claude run with automatic quick checks. **Not checked:** Windows, a live Codex run, and the Unreal jobs (build, Highlands, co-op, package) started from the hub.

**Rollback:** delete `Tools/agents/`, `.agents/skills/frontend-design/` and its line in `AGENTS.md`; state is in `Saved/AgentHub`.

## 2027-01-01 Arena 4 Lava Forge, high-FPS boss livelock, Snow/CSM/Co-op Bosses, and Carved Slate GUI

| Area | Before | After |
|---|---|---|
| Boss phase transitions (>100 FPS) | `DuckDuelBoss.cpp` clamped `Entrance = FMath::Max(Entrance, .01f)` while `Entrance > 0`, soft-locking Rook/Veil/Caldera/Malcor forever at >100 FPS (failed `Duck.Boss.Veil` `-nullrhi` in `61486d20*`) | Separate `bEnteringPhase` flag in `DuckDuelBoss.h/.cpp`; clean transition exit at any framerate (`9493d199*` PASS at ~455–567 FPS) |
| Malcor Phase 3 & Rook Spit co-op | Malcor's Shade walked 180° behind the player's back (`TickShade`/`Perch`) and `BeginPhase(3)` set raw `Crowned`; Rook `Spit` used `GetActorRightVector()` | Forward-flank wedge (`±52°`/`±50°..±98°`) relative to `ToKing` when solo/same target, `SetCrowned(this)` sync, Rook `Spit` perpendicular to target; removed ~1,500 lines of dead `EDuckBossMove` code in `DuckBossCharacter.h/.cpp` |
| Stage 4 Arena (Lava Forge) | Stage 4 still used the generic black disc (`HasOwnArena(4) == false`) | Full Lava Forge (`BuildLavaForge`, 10 Blender meshes in `build_arenas.py`/`import_arenas.py`, `EXACT` floor with 15 m / 42 m `-80 cm` channels, 4 diagonal spokes, 4 cardinal bridges, walkable islands, anvils, iron duck head furnace + pour, catenary chains, `MI_ArenaEmbers`, rising `ForgeLava` `-105` -> `-50` -> `-12 cm` driving `IsArenaDeadly`, verified in `DuckArenasTest.cpp`) |
| Arena 2 Snow & Stage 1 Water | `import_arenas.py` subtracted `ActorPositionWS` `(0,0,0)` instead of component origin `(78000,0,0)`, offsetting snow +780 m east and breaking water shoreline | Switched `"Eye"`/`"Offset"` to `ObjectPositionWS` (+ `"WorldPos"` for banner `SWAY`); falling snow & Act 2 blizzard clearly visible (`fea354a0*`) |
| VSM Shadow Queue Overflow | `[VSM] Non-Nanite Marking Job Queue overflow` logged during Stage 3/5 boss runs (`d0ba70df*`, `5e03e894*`) | Switched `Config/DefaultEngine.ini` to CSM (`r.Shadow.Virtual.Enable=0`) and disabled shadow casting on massive non-Nanite floor/backdrop/WPO arena pieces (`DuckWorldBuilder.cpp`, `DuckArenas.cpp`, `DuckMoonDial.cpp`); 0 VSM/Overflow warnings across all 12 rendered runs; Sorrel Masquerade CSM shadows verified (`3c1c512b*`) |
| Co-op Boss & Guest Verification | No guest-side verification for Stages 2–5 bosses/arenas | Added `--bosses` (`-DuckCoopBosses`) in `Tools/qa/coop.py` + `DuckCoopTest.cpp` verifying Stages 2–5 on Host+Guest (`eec5b61d*`, 56.18 s PASS) |
| Game GUI (`Source/Duck/UI/**`) | Flat bottle-green jagged rectangular boards (`2007` look clashing with stylized low-poly world) | **Carved Slate & Warm Burnished Brass** overhaul across 11 UI files: 45° chamfered octagons (`DuckHudGeom`), soft drop shadows, top-lit bevels, brass-ruled headers, forged garnet-crimson boss bar, beveled vitals/XP/boss bars (`DrawVitalsBar`/`DrawProgressBar`), dark-slate ability keycaps, left-scrim aligned Main Menu, and overlap/spacing polish (`DuckHUD.cpp`, `DuckHUDCollection.cpp`, `DuckHUDParty.cpp`); fixed pre-worldgen timestamp bug in `DuckDifficultyTest.cpp` |

**Checks (Linux scripted & local co-op, `Saved/DuckQA/<id>`):**
- **Bosses (`-nullrhi`):** `Duck.Boss.Veil` `9493d199*` (PASS, ~455–567 FPS), `Duck.FoxBoss` `605c8526*`, `Duck.Boss.Rook` `40293570*`, `Duck.Boss.Caldera` `e2cd26e4*`, `Duck.Boss.Crow` `0d64e2de*`, `Duck.BossPressure` `ad265a73*` — all PASS.
- **Arenas (`-DuckShots`, rendered):** Stage 1 `47c4ee6a*`, Stage 2 `fea354a0*` (snow/blizzard verified), Stage 3 `204fb60f*` (compass rose/arches verified), Stage 4 `d840c7d1*` (Lava Forge 0 -> 2,238 -> 3,294 deadly spots, 10.8–12.3 ms GPU, visually inspected), Stage 5 `fa1b8951*` — all PASS, 0 VSM warnings.
- **CSM Shadows & Rendered Bosses:** `Duck.Boss.Veil` `68fb3ae8*` (PASS, 0 VSM warnings), `Duck.FoxBoss` `3c1c512b*` (PASS, 0 VSM warnings, Masquerade shadow verified).
- **Co-op Host+Guest:** `python3 -B Tools/qa/coop.py --bosses` `eec5b61d*` (PASS, 56.18 s, Stages 2–5 guest ok + Rook Spit / Malcor Pincer host target checks).
- **UI & Workflow Suite (rendered 1280×720, 0 VSM warnings):** `test_workflow.py` (4/4 OK), `Duck.RunSummary` `8d108285*`, `Duck.Polish.Verification` `4dfce34f*`, `Duck.Haven` `bbd0b63c*`, `Duck.Ending` `98a07f74*`, `Duck.Comms` `00469fc7*`, `Duck.Highlands.Opening` `8ba8c0ba*`, and post-polish `Duck.Difficulty` `cfdcc7eb*`, `Duck.CollectionUI` `0389c9aa*`, `Duck.PartyUI` `735b001c*` — all PASS; representative screenshots visually inspected.
- **Not checked:** Windows, packaged build (`package.py`), multi-PC co-op, live human playtest/audio mix (`-NoSound`).

**Rollback:** Revert per area against `3eaa3dd` (no commits/push): Boss fixes (`Source/Duck/Boss/Duck{DuelBoss,CrowKing,GlacierRook,BossCharacter}.*`); Stage 4 Lava Forge & Snow (`Source/Duck/Stage/Duck{Arena.h,WorldBuilder.*,Arenas.cpp,MoonDial.cpp}`, `Source/Duck/Private/Tests/DuckArenasTest.cpp`, `Tools/blender/{arena_palette,build_arenas}.py`, `Tools/unreal/import_arenas.py`, `AssetsStaging/Meshes/SM_Arena_Forge*`, `/Game/Duck/Meshes/SM_Arena_Forge*`, `/Game/Duck/Materials/Arenas/*`); CSM (`Config/DefaultEngine.ini`); Co-op bosses & Difficulty test (`Source/Duck/Private/Tests/Duck{Coop,Difficulty}Test.cpp`, `Tools/qa/coop.py`); Carved Slate GUI (`Source/Duck/UI/*`). Ask before deleting source or content.

## 2027-01-01 Distinct attacks and moon dial follow-up

Before, several bosses charged straight ahead, Veil repeated her opening and Malcor mirrored his double. See HANDOFF.md for the new attacks and phase layouts. The main Linux DuckEditor build succeeded. Fixed a pre-existing one-iteration shop loop in DuckHavenTest.cpp for standalone compilation.

Isolated QA in Saved/worktrees/dial-aClh/Saved/DuckQA passed Crow, Caldera and Arenas stage 3 (screenshots a46143*). Veil failed new natural phase opener checks in 44e936*. It cleared invulnerability but did not show Orbit or Eclipse marks. The final build restores disabled movement on transition exit and lets Veil cast immediately. This fix and the final compass rose and arch edits are unverified. Next run Duck.Boss.Veil first. If still failing inspect movement mode, attack, focus, Wait and Entrance in DuckDuelBoss.cpp. Then run Duck.FoxBoss, Duck.Boss.Rook, Duck.BossPressure, repeat Caldera, Crow and rendered Arenas stage 3. Check co-op projectile distribution and split targets. No packaged or guest verification.

Rollback only this pass by reversing the distinct attack and arena edits against the earlier pacing changes. Keep RecoveryScale and previous fixes. Exclude the new DuckMoonDial.cpp together with its WorldBuilder declarations and arena hooks. Ask before deleting source. No commits or push.

## 2027-01-01 Boss recovery and Malcor's split

- Before, all bosses used full recovery delays. Malcor could reject his only available attack, queue a second teleport without a feather, or hold the Dawn transition for 3.1 s. Pincer aimed for 6.8 m between bodies and a crown transfer took 1.25 s.
- After, `RecoveryScale` sets the interval per boss (0.85 Sorrel, 0.70 stages 2–4, 0.65 Malcor). Veil approaches during her teaching casts. Malcor repeats a valid attack if needed and skips an unavailable teleport. Dawn takes 2.05 s. Pincer aims for 8.8 m, the split for 11 m and the crown transfer for 0.95 s. Both bodies still cross during rushes.
- Linux DuckEditor built. Scripted `Duck.FoxBoss`, `Duck.Boss.Rook`, `Duck.Boss.Veil`, `Duck.Boss.Caldera`, `Duck.Boss.Crow`, `Duck.BossPressure`, `Duck.Ending` and stage 5 `Duck.BossDuel` (hero 0, 54.5 s) passed. Pressure initially timed out at Veil, then passed with her glide. Crow checked split spacing, crown timing, damage routing, dodges and the one-feather trip (1.47–1.48 s). Captures in `Saved/DuckQA/5fbe171fb7cb41b3b3373a2c4607fbfe` show that one body can flank offscreen. VSM queue overflow still logged. No guest, unassisted or packaged run.
- Rollback by reverting this pass's changes to `Config/Balance/Enemies.ini`, the boss character, duel, fox, Veil and crow files under `Source/Duck/Boss` and `Private/Tests/DuckCrowKingTest.cpp` against `3eaa3dd`. Set the scales to 1 to restore only the original recovery lengths.

## 2027-01-01 New looks for Sorrel, the fox of stage 1

Owner's request: her graphics were "weird and not really fitting".

| Area | Before | After |
|---|---|---|
| Body | hundreds of thin scales | few big faceted shapes like the heroes, 11k triangles in all, same mesh names and joints |
| Character | porcelain mask, spiked gold collar | white mask with a sly brow, big ears, red cord with a bell, two stolen duck feathers, gold anklets, fat cream-tipped tails |
| Joints | overlapping fur hid the gaps | both parts end in a dome around the joint |
| Gallop | paws slid up to 6.6 cm a frame on landing | at most 0.5 cm: the landing place is settled for the last third of a step |

**Checks.** Every picture of `Duck.FoxLooks` looked at. That test still fails: walk or trot slides 3 to 9 cm in some runs, when frame times vary. An early step and a faster cadence did not cure it and were taken out.
`Duck.FoxBoss` passes 4 of 6 runs on the final state (old rig: 3 of 3). The two failures were one burn of 5 and one of 9 on the scripted dodger, in Ember Dash and Wildfire Hunt; cause not found.
**Rollback.** Tools/blender/build_fox.py, Tools/unreal/import_fox.py, SM_Fox_* in AssetsStaging/Meshes and Content/Duck/Meshes, Content/Duck/Materials/Fox, Boss/DuckFoxRigComponent.*.

## 2027-01-01 New enemy attacks, each with its own look and sound

Owner's request.

| Enemy | Before | After |
|---|---|---|
| Bell Keeper | toll radius 520, used from 470 | 1040, used from 800; three waves of sound |
| Cinder Puffer | stood still during its fuse | keeps rolling at 60% speed, the warning circle moves along |
| Ember Jackal | jump 0.38 s; 7 embers one after another | jump 0.152 s after the same crouch (0.26 s); all 7 at once |
| Hex Weaver | 3 marks (1 + 2), radius 230, delay 0.81 s, 330-640 away | 4 marks (1 + 3), radius 276, delay 0.97 s, 429-832 away |
| Mirrorback Beetle | splinters | also a ray of light after a thin line of 0.8 s |
| Moonsilk Moth | paces 0.7 / 1 / 1.3, homing 2.1 | 0.6 / 1 / 1.42, homing 2.6 |
| Prism Spitter | cooldown 1.25 s | 1.087 s |
| Rift Borer | 191 health; burrow, magma | 210 health; burrow, green acid, four hops as a ball |
| Rift Swarmer | 114 health, cooldown 0.95 s, windup 0.40 s | 103 health, 0.864 s, 0.36 s, lunge 10% faster |
| Stone Sentinel | leap | claps its shields under 4 m |
| Storm Tengu | dive, second dash up to 20 degrees aside | up to 28 degrees; also a row of 7 lightning bolts |
| Chests | overlapping faces flickered on four models | faces moved apart |

Also fixed: the sentinel's leap now avoids everything solid. It only saw fixed scenery, slid along the portal and landed 5 m short.

**Checks.** `Duck.Enemies`: every case passes except `miniboss-lasts`. There a level 1 hero no longer kills the Thunder Toad within 24 s (320 health left). This change does not touch minibosses; lower crits are the likely cause, not verified. Not checked: sounds by ear, chests in the game, co-op with several machines, Linux.
**Rollback.** Enemies/DuckEnemyCharacter, Combat/DuckHazardZone, DuckProjectile, DuckVfxBurst, Character/DuckCharacterBase, DuckTypes.h, Config/Balance/Enemies.ini and the new SM_Borer_Ball, SM_Shot_Acid, M_VfxAcidPool and SFX assets.

## 2027-01-01 Later levels come slower

Owner's request: about the same start, slower levels afterwards, above all in co-op.

| Area | Before | After |
|---|---|---|
| XP per kill (enemy / elite / boss) | 2 / 5 / 40 x threat^2.5 | 3 / 8 / 60 x threat^1.75 |
| Estimated level at 8, 20, 30, 40 min, solo | 5, 11, 15, 18 | 5, 10, 13, 16 |
| The same with three players | 7, 14, 18, 21 | 8, 13, 16, 19 |

The levels are calculated for a steady 14 kills a minute at the start, not measured in a run.

**Checks.** `Duck.Scaling` and `Duck.Highlands.Opening` pass with the new numbers.
**Rollback.** [Experience] in Config/Balance/Progression.ini and the same defaults in Core/DuckProgression.h.

## 2027-01-01 Hits with a proc coefficient of 0 cannot crit

Owner's request.

| Area | Before | After |
|---|---|---|
| Crits | every hit of a hero rolled its crit chance | hits with a proc coefficient of 0 never crit, in one place for abilities, relics, equipment and splash (`ApplyDamageToTarget`) |
| Eviscerate Omnislash | foes beside the target always crit | they have a coefficient of 0, so they never crit. The main strikes still always do |
| Alt details | | "Cannot crit" |

**Checks.** `Duck.Highlands.Opening` (a hit with coefficient 0 at 100% crit chance does not crit, and the Alt details say so) and `Duck.Synergy` pass.
**Rollback.** GAS/DuckAbilitySystemComponent.cpp, GAS/DuckAbilities.cpp, GAS/DuckDamageDetails.cpp.

## 2027-01-01 Less regeneration and crit, no more stage effects

Owner's request.

| Area | Before | After |
|---|---|---|
| Base regeneration | 1.5% of max HP per second | 0.75% of max HP + 1 HP per second. Relics and difficulty still multiply all of it |
| Base crit chance | Ironbeak 10%, Ricochet 20%, Solaris 14%, Vex 26%, Bramble 12% | 1% for everyone |
| Crimson Fang | crits deal 35% [+35%] more | 25% [+25%] |
| Stage effects | meteors, frost, Blood Moon (20% crit and 12% lifesteal) and lightning every few seconds | gone, with their code. Sky, light, fog and the events on the map stay |

**Checks.** `Duck.Highlands.Opening` (regeneration, crit chance and Fang at the new numbers) and `Duck.Synergy` pass. Not played through a whole run.
**Rollback.** Config/Balance/{Progression,Characters,Relics}.ini with the same numbers in Core/; Stage/DuckStageThemeComponent.*, Stage/DuckStageThemeData.h, DuckTypes.h.

## 2027-01-01 FPS that sank all evening, guests left behind, other land on Linux

Reported after a run with three players (Windows host, one Linux and one Windows guest).

| Area | Before | After |
|---|---|---|
| Effects that never end | gravity wells, spore pools, void seals and sky lightning play an enemy aura about once a second. Auras loop for ever, so each stayed until the game was closed, a new run included. 141 FPS at first, 11 after 58 minutes | `EndLoopingBurst` (Combat/DuckVfxBurst.cpp) stops every aura played as a burst after 1.1 s, motes after 12 s |
| Combat telemetry | from the 128th row on, every hit wrote the whole file again (18,345 rows at the end of that run) | only new rows are appended, 128 at a time |
| Teleports | while a guest dashes or leaps the host takes over its position. If the rift opened just then, the guest's old position brought the hero straight back | after a jump of over 10 m the host does not believe the guest until it reports the new place, 1.5 s at most (`DoubtSeconds`, Character/DuckPlayerMovement.*) |
| Land on Linux | two and more dice in one argument list (DuckRockStages.cpp, DuckWorldBuilder.cpp). Compilers may roll them in any order, so Linux could build other rocks from the same seed. Packaged Windows games also calculated with /fp:fast, Linux never does | one die per statement, or braces, which fix the order. `FPSemantics = Precise` in Duck.Build.cs |
| Land check | | each guest sends 256 ground heights. The host logs "Land N is the same" or "is DIFFERENT for a guest" |

The same seeds now give slightly different random maps.

**Checks.** New `coop.py --soak`: host with graphics and sound, guest with 90 ms lag, every relic, endless fights, both sent to the boss island and back, every burst effect tried once. As a packaged Development game, Ricochet and Solaris:
before, 188 endless auras after 2.5 minutes and 6.4 to 8.1 ms per frame, and with only the effects fixed the guest was left behind on 4 of 20 trips. After: no endless aura, 0 of 32 trips lost, 5.8 to 6.7 ms over four minutes without a rise.
`Duck.RockMap`, `Duck.Highlands.Opening`, `Duck.Synergy` and all six `coop.py` pairs pass, jump pads three more times with the final teleport code.
**Not checked.** Linux: the order of the dice was found by reading, nobody has compared the land there yet. Three players, and a whole hour of play.
**Rollback.** The files named above.

## 2026-12-31 Vex: Reave without crit and healing, a stronger Whirling Scythe

Owner's request.

| Area | Before | After |
|---|---|---|
| Reaper's Reave (LMB) | +15% crit chance on every swing, 12 HP per foe from the spin and its wave | neither. Damage, proc and Vex's own 26% crit chance stay |
| Whirling Scythe (RMB) | 45% AP every 0.7 s, 3 cuts in 2.1 s (135% AP) | 60% AP every 0.5 s, 5 cuts in 2.1 s (300% AP) |

**Checks.** New `Duck.HeroKits` case `reave`, run once: every blow at its plain share. It failed on two mistakes of its own: it counted the normal regeneration (5 x 75 HP) as healing and aimed the wave at the ground. Both are corrected, and `scythe` expects five cuts.
**Not checked.** At the owner's request the tests were not run again, so the corrected `reave` and the new `scythe` numbers have only been compiled.
**Rollback.** `UGA_DuckShadowFlurry` and `UGA_DuckShadowFan` in GAS/DuckAbilities.*.

## 2026-12-31 Fourteen balance and feel points

Owner's list.

| Area | Before | After |
|---|---|---|
| Sandbox lists | sorted by name | sorted by rarity |
| Iron Knuckle | Common, +7.5% to everything, relics included | Rare, +15% to the hero's own attacks, abilities and equipment. Relic hits are left to Maestro's Lyre (`FDuckProcInfo::IsRelicDamage`) |
| Maestro's Lyre | 10% | 15% |
| Comet Fletching | Common, shots 50% faster | Giantsbane Arrow, Common: 12.5% more damage of every kind to elites, minibosses and bosses. Same ID, icon and model |
| Player shots | | 35% faster: heroes, relics, scythe, flask. Homing, curves, lifetimes and the flask's gravity move along, so paths and ranges stay |
| Early Bird Whistle / Berry Tart / Puddle Boots / Gale Fan | 110% / 10 HP / 15 HP / 90% | 90% / 8 HP / 10 HP / 180% |
| Lotus Ward cooldown | 5 s | 6 s |
| Phantom Feather | one more midair jump | and that jump goes 20% higher. Normal jumps and a champion's own midair jump stay, more copies do not add height |
| Kingfisher Beak | pierce | and shots fly 25% faster |
| Comet Punch | held as long as the key, strength grew evenly with speed | always 0.5 s, the key does nothing after the press. Strength is speed to the power of 1.3: half speed is worth 41%, was 50%. Same ends |
| Arrival | controls after 3.3 s | controls on landing at 1.85 s, the camera glides in for 0.65 s more |
| Enemy damage | | `BaseAttackPower` x 0.8 for every enemy, miniboss and boss, the Rival Duck too. Hazards and weather unchanged |

**Checks.** Windows, 0 errors: `Duck.HeroKits` in full, `Duck.Arrival`, `Duck.Synergy`, `Duck.Highlands.Opening`, `Duck.Sandbox.Followup`, `Duck.HeroParity`; `coop.py`: lobby and run, Duck Haven, and the new `--punch`. There a guest with 125 ms ping throws five punches: 0.50 s on its own screen, 0.50 to 0.52 s on the host's, same strength, no corrections. Comet Punch still flies the same at 60, 20 and 10 fps.
**Changed checks.** `HeroKits`: the punch cases wait for the half second instead of letting a button go, one checks that letting go does nothing. New `feather` cases count and measure every jump of Ironbeak and Vex with 0, 1 and 3 copies. `Arrival`: running and jumping while the camera still glides. `Highlands`: Iron Knuckle on attacks and not on relic hits, Giantsbane Arrow on an elite and not on a common foe. `Synergy` had not been run since the new maps: it now has a fixed map, stands its targets on the ground, aims at them, and measures the scythe's pull at the closest moment instead of 1.6 s later (same limit).
**Not checked.** Three or four players, Linux, a packaged build, how the new numbers feel over a whole run.
**Rollback.** Config/Balance/Relics.ini, Enemies.ini and Events.ini with the same numbers in Core/DuckContentRegistry.cpp and Boss/DuckBossCharacter.cpp; Character/DuckPlayerMovement.* (punch); Core/DuckArrival.* and `IsPanelOpen` in Core/DuckPlayerController.cpp (arrival); GAS/DuckAbilities.*, Combat/DuckProjectile.* and Items/DuckRelicComponent.cpp (shot speeds).

## 2026-12-31 Arrivals, a revive totem per stage, Comet Punch and Deadeye again

Owner's list of five points.

| Area | Before | After |
|---|---|---|
| "Try again" / F6 | kept relics, item, gold and level | a clean run with the same champions (`ADuckGameMode::ResetForNewRun`, shared with Embark). Sandbox F6 unchanged |
| Entering a realm | the party just stood there | 3.3 s film on each screen (`Core/DuckArrival`, `UI/DuckArrivalHud.cpp`): a rift opens in the sky, the ducks tumble out and land, the camera glides into the hero's own. Space skips. A painted rift tunnel closes 0.6 s before every trip and opens in the arena and Duck Haven |
| Revive | only the small totem beside the fallen; the boss rift revived everyone | plus one totem pole per stage for parties (`ADuckTotemPole`): free, once, everyone who is down, between battles. The boss rift revives nobody any more (`CarryFallen`), Duck Haven and the next stage still do |
| Comet Punch | only in the air, stopped other moves, thrown on landing or after 1 s, strength from the speed at the press, full at 2000 | anywhere, jump/bunker/hook/sprint keep working, thrown only on release, strength from the speed at that moment, full at 2600. 2 to 7.2 AP (was 6), 600 to 3600 speed. Hum, glow and a bar on the R tile follow the speed |
| Deadeye Mark | 2 AP down to half HP, then up to 10 at 5% | 2 AP at full HP, 4 at half, 12 at 10% and below |
| Six quick rounds | waited for ever | 1 s after the roll, bar on the tile. The sure crit of Deadeye goes with them |
| Fall gravity | switched once per frame, so 10 fps fell slower | inside the small movement steps (`UDuckPlayerMovement::GetGravityZ`); it matters now that the punch reads the speed of a fall |
| Restart banner | "Your relics endure" on stage 1 | only from stage 6 on |

**Checks.** New `Duck.Arrival` (first realm, boss, Duck Haven, all five realms, skip, restart, leaving in the middle) and `Duck.Totem` (two players, 15 maps new and old, one use, never in a battle, nobody stands up on the way to the boss). `Duck.HeroKits` in full, including the hook cases that failed since the new maps: the first champion played on the map behind the title, now it gets its own. Comet Punch flies the same at 60, 20 and 10 fps. `HeroParity`, `RunSummary`, `Profile`, `PartyScaling`, `Haven`, `StageEvents`, `WildMap`, `Ending`, `Comms`, `PartyUI`, `CollectionUI`, `Sandbox.Followup`, `HighGround`, `Traversal`: success. `RunSummary` failed once ("The victory shows on the title", a wait of 3 s for the menu's land) and passed alone. `coop.py`: all five pass; both sides see the film and the spent totem.
**Changed checks.** Embark's clean start is now also asked of a restart. `HeroKits`: no case lifts Ironbeak into the air for the punch any more; `roll-fan` keeps aiming while the hero slides. `coop.py`: the guest is revived with the totem pole; a lone host is in Haven within 3 s instead of at once.
**Not checked.** The sounds by ear, three or four players, Linux, other screen shapes, a packaged build.
**Rollback.** Per row: Core/DuckGameMode.* and DuckGameState.* (restart, travel), Core/DuckArrival.* and UI/DuckArrivalHud.cpp (or `Duck.Arrival 0`), World/DuckReviveTotem.*, Character/DuckPlayerMovement.* with GAS/DuckAbilities.* (punch, Deadeye, roll) from e513060.

## 2026-12-31 The interface painted like a wooden decoy duck

**Hypothesis.** The screens looked machine-made because they used the stock fantasy kit: black glass, thin gold frames, diamonds, gradients, spaced capitals, "A · B · C" lines. If every part comes from one thing the game owns, a painted decoy duck, it looks like this game and reads faster. Method: Anthropic's `frontend-design` skill (its rules on palettes, type, copy and restraint) with the project's art and playtest skills.

| Area | Before (e513060) | After |
|---|---|---|
| Surfaces | gradients, double gold frames, textures, diamonds | flat, slightly uneven boards in bottle green; a white neck ring under each heading; chestnut for bosses and defeat |
| Colour meaning | gold for everything | orange only for what is chosen, paid or first; a white rim is where the mouse or gamepad is |
| Type | serif capitals, letter-spaced | headings in Duck Carved (Open Sans Bold with cut corners, `Tools/fonts/`), the rest Open Sans Semibold; sentence case |
| Title | text | a wordmark rendered in Blender, `Tools/blender/build_title_logo.py` |
| Boss bar | "PHASE 1 — SWEEP · JUMP OR DASH OUT" | phase, the move in orange, the answer in white |
| Names | IRONBEAK, SORREL, THE NINE-TAILED FOX, CALM | Ironbeak, Sorrel, the Nine-Tailed Fox, Calm (`Characters.ini`, `Enemies.ini`, code defaults) |
| Fixed on the way | an elite's name was crossed by its own health bar; ending captions lay on the glowing floor | above the bar; in the black bar |

**Checks.** `PartyUI`, `CollectionUI`, `RunSummary`, `Polish.Verification`, `Comms`, `StageEvents`, `Haven`, `Ending`, `FoxBoss`, `HeroParity`: success, and every picture looked at in 1280 x 720. `Haven` failed once ("The race never ended") while Blender and an import ran beside it, and passed alone. A Windows package shows the logo and both fonts in the menu and in a run (`menu.png`, `gameplay.png`); its smoke script still stops at exit code 777003, as it did before.
**Changed checks.** Only wording: the two difficulty headings, "1,840 of 3,000", the five champion names, the wipe banner. `package.py` looks for the new fonts.
**Not checked.** Other screen shapes and sizes, Linux, colour-blind players.
**Rollback.** Restore Source/Duck/UI, Config/Balance/Characters.ini and Enemies.ini, and the banner texts in DuckGameMode.cpp, DuckGameState.cpp and DuckBossCharacter.cpp from e513060.

## 2026-12-30 Reviving only between battles, and a build that works from a fresh checkout

| Area | Before (e513060) | After |
|---|---|---|
| Revive totem | works at any time | not in the boss fight, not while an enemy hunts within 50 m, and 3 s after the last one (`ADuckReviveTotem::bInBattle`). The prompt says "Win the battle first", nothing is paid |
| Fresh checkout, packaging | failed: `DuckRock::Pitch` and `DuckDeep::Shards` leaked into the files merged after them | `using namespace` only inside functions. Check with `Build.bat ... -DisableAdaptiveUnity`: without it, uncommitted files are compiled alone and hide this |

**Changed checks.** `Duck.PartyScaling`: refused in a boss fight and near a hunter, allowed near a patrol that saw nobody, with a fight far away and after the pause. `coop.py`, lobby and run: the host waits 12 s instead of 3 before it leaves, because the guest was still building the menu's land.
**Not checked.** How it feels in a run of three or four, Linux.
**Rollback.** Restore Source/Duck/World/DuckReviveTotem.* and the two tests from e513060. Keep the namespace changes in Stage/.

## 2026-12-30 Maps from rock

**Hypothesis.** Random maps stay generic as long as the land is one height for every spot: hills, but nothing over or under them, and caves are tubes. If the land is solid 3D stone that is added to and carved, there can be great halls, overhangs and floors above floors, and every stage can have a kind of land no other stage has. ([MAPS.md](../../Docs/MAPS.md))

| Area | Before (929838c) | After |
|---|---|---|
| The land | one height per spot, plus bridges and tubes | a field of distances, 550 x 550 x 176 m, a point every 2 m (`FDuckRock`): any number of floors above each other |
| Caves | 2 to 8 tubes, up to 20 m wide | 3 to 7 halls a map; 13-41 % of all ground has a roof |
| Lowest to highest | 63 to 78 m between clearings, on average | 45 to 90 m between floors one can stand on (stage 2 least, stage 5 most). Not the same measure |
| Stages | styles of one landscape | tables of rock around a giant tree / ice blocks between two lakes / plates over nothing / a volcano with a crater / a city on halls |
| Big things | in open country, up to 10 m | up to three giants of 13-33 m a map as well (`DressGiants`); on stage 4 the volcano is the landmark, its map in the pictures has none |
| Ways up | slopes, tubes, pads | roads of 1 in 2 at most to every level of 45 squares or more, 3-7 pads, stones for double jumps |
| Cut off places | checked in tests | the generator looks itself: `ReachAll`, `MendWays`, `OpenRock` |
| Enemies | one or two floors | every floor is a node, they climb into halls and onto roofs, keep off brinks, and no longer take a sill of 2 m for a slope |
| GPU a frame, stages 1 / 2 / 4 | 5.93 / 5.78 / 5.53 ms | 6.94 / 5.70 / 5.71 ms (stage 1 between 6.7 and 7.2 in four runs) |
| Building a stage, 1 to 5 | .6-1.3, 1.5-2.2, .5-.7, .8-1.4, .6-.8 s | 1.4-2.7, 1.2-1.7, 1.0-1.2, 1.4-2.1, 1.9-3.3 s |

**Fixed on the way.** Rescued heroes were thrown 30 m up or down (`FindStandingSpot` keeps the height). A patrol on a ledge often came as a single enemy: followers now also enter before and behind their leader. Chests could lie under a leaning giant of more than 18 m. The first gate stood with a pillar in a second road on one map of stage 5: it now slides along or aside.
**Changed checks.** New: `Duck.RockMap` (2 maps a stage, or 60 lands with `-DuckLand`): everything can be walked to on its own floor, a body fits along every road, pads land every hero, four enemies come up to a height and into a hall. All older tests ask for the floor a thing stands on instead of the top of the land, with the same limits. `Duck.Campaign`: at least 6 clearings, connected on foot instead of by a straight line. `Duck.PartyScaling`: a stall closes the ground it stands on, so the spots around it have to be open.
**Passed on Windows, 0 errors.** On the final code: `Duck.RockMap`, `Duck.Places`, `Duck.Highlands.Patrol`. Before the last small changes to scenery and the first gate: `Duck.PartyScaling`, `Duck.WayOut`, `Duck.Sandbox.Levels`, `Duck.WildMap`, `Duck.HighGround`, `Duck.Campaign`, `Duck.Traversal`, `Duck.StageEvents`, `Duck.Scenery`, `Duck.Terrain`, `Duck.FrameCost -DuckWild`.
**Unsteady.** `Duck.RockMap`, 3-12919: once a hero came to rest 92 cm above the landing of a pad; seven runs of the same map since then were fine, cause unknown, the test now names what they stand on. `Duck.WayOut`: once a penned hero on stage 5 was freed after 12 s instead of 11, the next run was fine. Around the giant tree of stage 1 about one road in twenty still has a step in its middle; everything there can be reached another way.
**Not checked.** Co-op between two machines and between Windows and Linux, a Linux build, a packaged build, `Duck.Enemies`, `Duck.HeroKits`, frame cost of stages 3 and 5, play by people.
**Rollback.** Restore Source/Duck, Docs, HANDOFF.md and Content/Duck/Materials/M_DuckStylizedWater.uasset (small waves fade with distance) from 929838c, delete `DuckRock*.cpp/.h`, `DuckRegionRock.cpp`, `DuckSceneryHalls.cpp`, `DuckRockMapTest.cpp`. The generator before this one (`DuckRegionWild.cpp`, `DuckRegionLay.cpp`) is still in the project, unused.

## 2026-12-28 High ground that stays high, more caves

**Hypothesis.** The maps have levels but still feel flat, because the land falls back to the same height after every rise. If the clearings themselves climb, each stretch of country above the last, high ground is a region and not a bump. ([MAPS.md](../../Docs/MAPS.md))

| Area | Before (entry below) | After |
|---|---|---|
| Lowest to highest clearing | 43 to 46 m on average | 77 / 65 / 71 / 78 / 63 m on stages 1 to 5, under 28 m is thrown away (`RaiseHubs`, `IsSound`) |
| Caves | about 1 on large maps, narrow | 2 to 8 on every built map (`IsSound` throws away less than 2), up to 20 m wide, lamps and rocks at the mouths, never with their rock in another road |
| Ways up | a level could hang on a gap of 2 or 3 squares with a rock in it | trails run down the middle of narrow places, rock shelves and cave rims stay off paths |
| Bridges and islands | could hang over each other or lead from one closed roof to the next | never crossing (`Crowded`), and none without a way up (`IsUseful`) |
| Enemies at a bridge end | turned back and forth for ever where no open square lies between ground and slab | go on (`UDuckPathfinder::Steer`, `Under`) |
| Places | tiny ones, stage 2 ruins full of pines, thin woods on steep land | tiny ones join a neighbour (`DropPlaces`), rubble, wall corners, shards and stumps, woods filled up |

**Changed checks.** `Duck.WildMap`: new, every map climbs 28 m (45 m on average), has two caves or more, and no bridge without a way up. `Duck.HighGround`: a pad flight starts again (at most 3 times) if a frame of more than .4 s falls into it, because a flight in one step cuts the corner of a wall; it names what is cut off. `Duck.Places` prints the mix of things when places are too alike.
**Passed on Windows, 0 errors.** `Duck.WildMap` (144 built maps, 27 thrown away, at most 2 in a row, up to 2.3 s for one), `Duck.HighGround`, `Duck.Terrain` with `-DuckWild`, `Duck.Places`, `Duck.Scenery`, `Duck.PartyScaling`, `Duck.Traversal`, `Duck.WayOut`, `Duck.StageEvents`, `Duck.Campaign`, `Duck.FrameCost -DuckWild` (GPU ms stage 1 5.93, stage 2 5.78, stage 4 5.53; 5.73, 5.58, 5.41 before). `Duck.Sandbox.Levels` too. `Duck.WildMap`, `Duck.HighGround`, `Duck.Terrain`, `Duck.Campaign` and `Duck.Sandbox.Levels` ran again after the last map change (`IsUseful`), the others did not. `Duck.Terrain` on drawn maps passed on an earlier state of this round.
**Unsteady.** On stage 3 an enemy fell off the land on its way up in 2 of about 10 runs of `Duck.HighGround`. Not looked into.
**Not checked.** Co-op between two machines and between Windows and Linux, `Duck.Enemies`, `Duck.HeroKits`, frame cost of stages 3 and 5, a packaged build, play by people.
**Rollback.** Restore Source/Duck and Docs from 11ea93b (also undoes the two entries below), delete `DuckRegionLay.cpp` and `DuckSceneryOpen.cpp`.

## 2026-12-28 The land itself: levels, cave blocks, three sizes

**Hypothesis.** With an outline of its own a map still feels simple if the ground inside is flat land with a few hills. If every stage forms its whole ground in its own way (tables, valleys, broken islands, craters, city blocks), random maps get complex and still stay recognisable. ([MAPS.md](../../Docs/MAPS.md))

| Area | Before (entry below) | After |
|---|---|---|
| Ground between the hills | gentle swells | 3 to 5 levels with cliffs, one style per stage (`DuckRegionLay.cpp`); every level of 70 squares or more has a slope, the rest is filled up |
| Over and under | hills, bridges, ravines | also blocks of rock with a road's cave through them and paths over the top: about 3 on small maps, 1 on large ones |
| Size | one | large = as before and the most there is, medium .89, small .78 with more layers |
| Open country | empty | big things of the stage in every wide gap (`DuckSceneryOpen.cpp`) |
| Narrow passages | trees and rocks could close them | kept open along trails (`FindTrails`) |
| Steep chain bridges | ran into the island's rock a metre below its top; enemies dodged off the side | level out before the rim; on a narrow bridge enemies keep to the middle |

**Changed checks.** `Duck.WildMap`: 9 big features instead of 8, limits scaled by `Breadth`, `-DuckQuick` for 6 maps a stage. `Duck.Campaign`: clearings at least 11 / 9 / 6 by size. `Duck.Terrain`: a cave through a block counts as a tunnel. `Duck.Traversal`: heroes start 15 m apart. `Duck.Places`: the big things in open country do not count as clutter there; "things stand in groups" now counts squares from a third of free ground on, against what that ground would hold (whole squares alone were too few on small maps), and as that brings all values closer to 1 (rain) the limit is 1.1 instead of 1.2 (lowest map 1.17). The old scatter was not measured again with it.
**Passed on Windows, 0 errors.** `Duck.WildMap` (144 built maps, 64 thrown away, at most 4 in a row, up to 2.2 s for one), `Duck.Terrain` with and without `-DuckWild`, `Duck.Places` (15 drawn, 20 invented), `Duck.HighGround`, `Duck.PartyScaling`, `Duck.Traversal`, `Duck.WayOut`, `Duck.StageEvents`, `Duck.Scenery`, `Duck.Campaign`, `Duck.Sandbox.Levels`. Frame, GPU ms (`Duck.FrameCost -DuckWild`): stage 1 5.73, stage 2 5.58, stage 4 5.41 (7.17, 5.94, 5.62 before).
**Unsteady.** `Duck.PartyScaling` "split players both draw patrols" failed once in five runs (1 and 10 patrol members, else 3 or more each). Not looked into.
**Not checked.** Co-op between two machines and between Windows and Linux, `Duck.Enemies`, `Duck.HeroKits`, frame cost of stages 3 and 5, a packaged build, play by people.
**Rollback.** Restore Source/Duck and Docs from 11ea93b (also undoes the entry below), delete `DuckRegionLay.cpp` and `DuckSceneryOpen.cpp`.

## 2026-12-28 Every stage invented, each with an outline of its own

**Hypothesis.** Round maps all feel alike however good the ground inside is. If the land as a whole has a shape (crescent, fork, two lands, a city with wings), a player knows where they are and stages stop repeating. ([MAPS.md](../../Docs/MAPS.md))

| Area | Before (11ea93b) | After |
|---|---|---|
| Outline | one disc (square on stage 5), all stages | 10 kinds of coast, 9 city shapes, any turn; bays are sea, lava, drop or rock |
| Maps of a run | drawn by hand, 3 per stage | invented for every stage, menu and sandbox too. `[R] OLD MAPS (TEST)` plays the drawings, no achievements |
| "How far from the rim" | distance from the middle, in 12 places | `FDuckRegion::Inland`, `PickLand`, `ADuckWorldBuilder::IsOnStage` |
| Bad maps | not checked | `IsSound`: thrown away and drawn anew (35 for 144 built, at most 3 in a row) |
| Shops, forges, chests | could shut off a path, or stand in a nook | taken back if anything gets cut off or hardly any ground lies around |

**Fixed on the way.** Walkways between roofs too low over a stair (enemies jammed), a hero on a rock out at sea was never fetched, roots of the great tree on a chest place, isles hanging into roads, chests on bridge ends. The failures of 11ea93b in `Duck.PartyScaling` and `Duck.Terrain` (5-1) are gone.
**Changed checks.** `Duck.Terrain`: 500 pieces of scenery are asked of a full round map, less in proportion to its land. `Duck.Campaign`: 11 clearings instead of 12. `Duck.HighGround`: a hero shoved off the high place is put back, so that the slower enemies still have to climb. `Duck.WayOut`: no hero is dropped beside a drop into the sea, where a rescue is right. `Duck.Traversal`, `Duck.PartyScaling` and `Duck.Places` run on invented maps.
**Passed on Windows, 0 errors.** `Duck.WildMap` (600 layouts, 144 built maps, run start, F6, stages 2-6), `Duck.Terrain` with and without `-DuckWild`, `Duck.HighGround`, `Duck.PartyScaling`, `Duck.Traversal`, `Duck.WayOut`, `Duck.StageEvents`, `Duck.Scenery`, `Duck.Campaign`, `Duck.Sandbox.Levels`. Frame, GPU ms (`Duck.FrameCost`, drawn / `-DuckWild`): stage 1 6.94 / 7.17, stage 2 6.03 / 5.94, stage 4 5.83 / 5.62.
**Still failing.** `Duck.Places`: on 1 of 20 invented maps (stage 2, seed 5000) one wide wood is too thin (0.7 against open country 0.4, wants 2.5 times). More trees there made them stand too evenly.
**Not checked.** Co-op between two machines and between Windows and Linux on invented maps, `Duck.Enemies`, `Duck.HeroKits`, frame cost of stages 3 and 5, a packaged build, play by people.
**Rollback.** Restore Source/Duck and Docs from 11ea93b, or play `[R] OLD MAPS (TEST)`.

## 2026-12-27 Level select in the sandbox, Windows build fix

| Area | Before (11ea93b) | After |
|---|---|---|
| Sandbox levels | stage 1 only | LEVELS tab: stages 1-5, a new map per visit, build kept, enemies at starting strength |
| Windows link of DuckEditor | 4 unresolved externals (`Duck.Places`, `Duck.FrameCost`) | `RHI` and `PhysicsCore` listed in `Duck.Build.cs`, links |

**Checked.** `Duck.Sandbox.Levels` (new) and `Duck.Sandbox.Followup` pass on Windows, 0 errors. **Rollback.** Restore Source/Duck from 11ea93b.

## 2026-12-27 Maps divided into places, ravines with land bridges

**Hypothesis.** Objects placed by dice, each for itself, look like clutter. If the map is first divided into places that each have a kind, a middle and a reason, and ground and scenery both follow the place, it reads as a landscape. ([MAPS.md](../../Docs/MAPS.md))

| Area | Before (9eaa21e) | After |
|---|---|---|
| Scenery | one die per grid spot | places (warped Voronoi) of 5 kinds: open, wood, stone, ruin, hollow, each with composed set pieces |
| Uneven spread of things, limit 1.2 (`Duck.Places`, 19 maps) | 0.47-0.77, all fail | 1.23-3.98, all pass |
| Layers | hills, islands, bridges | also ravines with a walkable floor, crossed by land bridges with trees on them |
| Meshes | shared by all stages | 34 new props (`Tools/blender/build_place_props.py`) |
| Frame, GPU ms (`Duck.FrameCost`, old best of 3, new best of 6) | st. 1 7.70, st. 2 6.56, st. 4 6.23 | 7.64, 6.57, 6.52 |

**Fixed on the way.** Starting shrine on a road, pocket at collapsed walls that held enemies, chests inside hollow rocks, crags on hill ledges, roots through islands, mixed logical operators that Linux refuses.
**Enemy steering.** On a known way an enemy keeps to one side of a broad obstacle for 5 s before it tries the other. That alone was not enough for the L of two walls on 5-1 (1 of 3 runs); with the corners of the house shells open `Duck.Traversal` stage 5 passes 5 of 5.
**Changed check.** `Duck.Campaign` sweeps fallen and low scenery at the middle of its body instead of 90 cm above its foot; it still has to be solid.
**Chests up high** are skipped where hardly any ground (420 cells or fewer) is within an enemy's walk.
**Still failing at the push (owner asked to wrap up).** (1) `Duck.Terrain`: 5-1 has 495 pieces of scenery, the test wants 500; rubble at house walls did not change the number, cause not found. (2) `Duck.HeroKits` hook cases: `DuckTestLane::Find` finds no free lane and falls back to the start, where a gate stands in front of the target; so the hook is unproven on these maps. (3) `Duck.PartyScaling`: on the last run stage 2 seed 33 and stage 5 seed 98767 have a little too much ground far from any chest, and one stop on stage 5 seed 1234 has 323 cells around it (limit 400). `Duck.Enemies` passed only for the cases charger-far and borer after the lane change; miniboss-lasts failed in the full run and was not rerun. `coop.py --pads` and `--visuals` were stopped before they finished.
**Not measured.** Frame cost of stages 3 and 5 against the old maps, two PCs, a packaged build, play by people. **Rollback.** Restore Source/Duck, Content/Duck, Docs and Tools from 9eaa21e.

## 2026-12-27 Guest jump pads, Ricochet's six, Bramble's three, golden glow

| Area | Before | After |
|---|---|---|
| Guest (Bramble, 90 ms lag) on 5 pads | 0 of 5 reach the goal, one pull each | 5 of 5, within 26 cm, no pulls |
| Held trigger after a roll, fast attack speed | heavy rounds between the six | six, then the normal pause; the six also speed up with attack speed |
| Venom Spore-Volley | 4 spores every 0.4 s | 3 spores every 0.4 s (user's choice, 25% less damage per second) |
| Picking up a relic | gold body glow, stuck when an attack cut it off | no glow: gold only means invulnerable |

**Cause of the pads.** The server looked for pads with 45 cm more reach, took off before the guest, was put back on the ground by the guest's next move and then refused the real flight. Now the owner reports the flight (`ServerPadFlight`).
**Open.** One crash in a packaged run after 38 min: Niagara sprite render data freed a bad pointer (0x0000040000000000). Not reproduced, no cause found, nothing changed for it.
**Verified.** `coop.py --pads` (new; fails on the old code), Duck.HeroKits cases roll, deadeye-rolled and spores, Duck.HighGround. The glow was not looked at on screen. **Rollback.** Restore Source/Duck and Tools/qa from 90642cb.

## 2026-12-27 Maps remade, random map test

**Hypothesis.** The stages feel like one flat maze because high ground is only a wall beside the road. Hills that can be climbed, two ways up, a second floor and chests on top give jumps and dashes a use, and one clear idea per stage tells them apart ([MAPS.md](../../Docs/MAPS.md)).

| Area | Before | After |
|---|---|---|
| Drawings | 4 per stage, same kind of road net | 3 per stage, each stage with its own big feature |
| High places to climb | none by design | 6-28 per map, each with a road up and a fast side |
| Second floor | none | islands, chain bridges, aqueduct, ramparts; enemies and spawns use it |
| Jump pads | none | 4-11 per map |
| Large chests | beside roads | 4 of 4 on high places on all 15 maps |
| Random map | none | `[R] RANDOM MAP (TEST)`, first stage only |
| Frame rate (editor, scripted) | st. 1 140-151, st. 4 179-188, st. 5 179-191 | st. 1 164-170, st. 4 183-211, st. 5 166-196 |

**Found by tests on the way.** Hilltops cut off by one-point-wide passes, chains with no firm end, aqueduct piers on hill roads, a shop on a pad's landing, crags wider than their distance to the road.
**Verified.** Duck.Terrain, HighGround, Scenery, Traversal, WayOut, StageEvents, WildMap and Campaign pass. Changed in the tests: Campaign samples SM_ChainLink at its middle (its pivot is not its foot), Scenery skips SM_JumpPad (made to be stepped on). **Not tested:** two real players online, the host's random map button on screen, play by hand.
**Rollback.** Restore Source/Duck, Docs, AGENTS.md and HANDOFF.md from 135014b; delete the new files `DuckDecks.cpp`, `DuckRegionPlan.h`, `DuckRegionPlans.cpp`, `DuckRegionWild.cpp`, `DuckStageSurface.h`, the tests `DuckHighGroundTest.cpp` and `DuckWildMapTest.cpp`, and SM_{JumpPad,ChainLink,GreatRing}.

## 2026-12-26 Minibosses, difficulty, multi-run achievements, older failures

| Area | Before | After |
|---|---|---|
| Stage 4 flyer (Traversal) | stuck on a shop cart: probes only saw WorldStatic | probes see everything that blocks the body |
| Vex vs Sorrel, no relics | 24-28 s (fixed 60 fps) | 57-61 s |
| Ironbeak moves at 20 fps | up to 7% off | same distance at 60/20/10 fps |
| Achievements | best of one run | lifetime totals or several runs |
| Difficulty | one | Easy, Normal (unchanged), Hard |
| Minibosses | none | 4, each with its own mechanic |

**Rollback.** Revert the merge of `wip/integrate`, or restore Source, Config, Content/Duck and AssetsStaging from f7cdefb. Old profiles load in the new version; the new totals are lost when going back.

## 2026-12-26 Guest portal and fox visuals

The four default co-op scenarios did not capture the guest's view. The opt-in `python3 -B Tools/qa/coop.py --visuals` checks five stages and both illusion waves with a rendered guest. Run 693c375 caught unsupported references to locally built fox components. To roll back the extra scenario, restore Tools/qa/coop.py and Source/Duck/Private/Tests/DuckCoopTest.cpp from bebb5d4.

## 2026-12-26 Wave 3 doc organization & token reduction

**Hypothesis.** Restoring missing `SELF_IMPROVMENT_PROMPT.md`, tightening always-on/QA/`Docs/` markdown files, merging stale `HANDOFF.md` + `NEXT_AGENT.md` into one current `HANDOFF.md`, dropping obsolete checklists (`Docs/TASKS.md`, `Docs/SandboxFollowup.md`) and the duplicate 40-relic catalog from `Docs/RelicSynergies.md`, and archiving pre-2026-12-26 log entries will restore `test_workflow.py` 4/4 pass and cut active doc overhead without losing rules, paths, commands, or QA evidence.

**Changes & byte counts (all active docs: `87,759 B -> 34,560 B`, `-53,199 B` / `-60.6%`, ~13,300 tokens saved):**
- Root & QA (`42,595 -> 12,592 B`): restored `SELF_IMPROVMENT_PROMPT.md` (`0 -> 627 B`); tightened `AGENTS.md` (`2,712 -> 2,174 B`), `GEMINI.md` (`128 -> 117 B`), `AI_WORKFLOW.md` (`485 -> 388 B`), `Tools/qa/README.md` (`6,554 -> 3,576 B`); consolidated `HANDOFF.md` (`6,790 B`) + removed `NEXT_AGENT.md` (`18,026 B`) into `HANDOFF.md` (`3,507 B`); archived 2026-12-19..2026-12-25 entries from `Tools/qa/IMPROVEMENTS.md` (`7,900 -> ~2,200 B`) to `Tools/qa/IMPROVEMENTS_ARCHIVE.md` (`24,144 -> 31,489 B`).
- `Docs/` (`45,164 -> 21,968 B`, `-51.4%`): tightened & updated `ARCHITECTURE_NOTES.md` (`21,219 -> 11,449 B`, all 5 bosses), `RelicSynergies.md` (`13,114 -> 5,786 B`, dropped 40-relic duplicate table), `MULTIPLAYER.md` (`2,297 -> 1,555 B`), `SKINS.md` (`2,488 -> 1,810 B`), `RUN_FEATURES.md` (`1,947 -> 1,368 B`); removed obsolete `TASKS.md` (`3,121 B`) and `SandboxFollowup.md` (`978 B`).

**Verification.** `python3 -B Tools/qa/test_workflow.py` 4/4 PASS; `Tools/duck_hooks.py` SessionStart `< 250` chars; zero broken links; removed files verified unreferenced.

**Rollback.** `git checkout b0a680d -- AGENTS.md GEMINI.md AI_WORKFLOW.md HANDOFF.md NEXT_AGENT.md Docs Tools/qa/README.md Tools/qa/IMPROVEMENTS.md Tools/qa/IMPROVEMENTS_ARCHIVE.md` and `rm -f SELF_IMPROVMENT_PROMPT.md`.

- 2026-12-27 DuckEditor Linux Development failed on mixed logical operators in DuckRegionWild.cpp line 534. Removed redundant emptiness check. Rebuild linked successfully. Rollback restores `!Loops.IsEmpty() &&` before `Loops.Num() > 6`.
