# Development improvement log (Archive: 2026-12-14 to 2026-12-25)

Historical entries moved from [IMPROVEMENTS.md](IMPROVEMENTS.md). Exclude from routine text searches.

## 2026-12-14 · Highlands verification

**Hypothesis.** A single local command can repeat layout and visual asset checks without live editor control. Retain it if the same seeds reproduce the gameplay measurements, the staged Belfry matches Unreal, the evidence can be reviewed and known failure cases return nonzero. Preserve normal gameplay, source assets and approval settings.

**Starting point.** Commit `5004c15`, Linux DuckEditor Development, UE 5.9.0 CL 61469031, Blender 4.2.23 LTS. The initial build passed in 27.89 s. The project had 456 Duck asset packages and no project automation test registrations found in Source. Unreal MCP and AllToolsets were enabled. Neither local service was listening at preflight, Blender's add-on probe failed and this session had no direct Unreal connector. The session hook reports ports and file counts. It cannot establish tool readiness.

### Ranked audit

| Priority and finding | Response | Expected impact | Effort | Risk |
|---|---|---|---|---|
| 1. Previous layout sweeps existed as handoff notes without a runnable test | Exercise the real generator, spawn, rift, loot and Embark in isolation | High | Medium | Low |
| 2. Captures lacked matched seed and camera records. No approved reference set was identified | Capture player views with pose, class, theme, pickup and resolution | High | Medium | Low |
| 3. Five GameplayEffect replication messages recur in one archived two-player session | Keep a failing log check now. Schedule live client/server reproduction separately | High | Low for detection, high for reproduction | Low for detection |
| 4. A fallback can hide a broken mesh. The existing generic validation assumes centimetre FBX conventions | Compare the staged metre GLB with the component's actual mesh and its material bindings | High | Medium | Low |
| 5. Project advice spans several files. Two Blender guides overlap and some skills target UE 5.8 | Merge enduring guidance into AGENTS and point to project-specific recipes | Medium | Low | Low |

### Tool selection

Used [Epic's UE 5.9 Automation Framework](https://dev.epicgames.com/documentation/en-us/unreal-engine/run-automation-tests-in-unreal-engine) and the installed headers. [Unreal MCP](https://dev.epicgames.com/documentation/en-us/unreal-engine/unreal-mcp-in-unreal-editor) remains useful for interactive checks. The command-line test avoids the editor connection and plugin schema changes. [Gauntlet](https://dev.epicgames.com/documentation/en-us/unreal-engine/gauntlet-automation-framework-in-unreal-engine) is a candidate for coordinating a host and clients.

Kept the existing Duck QA and asset skills and linked their repeatable step through the [runbook](README.md). The [Agent Skills specification](https://agentskills.io/specification) supports separate scripts and references. [cc-blender-skill](https://github.com/RobLe3/cc-blender-skill) targets Blender 5.x and [Superpowers](https://github.com/obra/superpowers) overlaps existing planning and review guidance. Neither was installed or benchmarked. No external model, asset service, paid workflow, dependency installation or permissions change was needed.

### Changes and results

- Merged relevant rules into `AGENTS.md`. Added `Source/Duck/Private/Tests/DuckHighlandsTest.cpp` behind editor and development automation guards. Added `Tools/qa/{highlands.py,belfry.py,test_highlands.py,README.md,IMPROVEMENTS.md}`. No existing runtime logic, assets or config changed.
- Baseline on L_DuckArena at 1280×720 offscreen found 5,046 available tests and zero matching `Duck.Highlands`. The process exited 255. There is no baseline pass rate or comparable speedup. Blender imported SM_Belfry in a 0.68 s standalone check. It measured 665 × 665 × 1,350 cm, eight slots, 44,432 triangles and one UV layer. No automated comparison with the game was present.
- The first frame at two seconds showed a banner over the arch and no clear Belfry. A separate same-model reviewer flagged both gaps. Waiting for banner expiry and adding a player-camera view of the tower resolved both in run `23fc975f416043dcafdc46950e16f7db` (34.50 s). The character partly covers the tower base and the pickup prompt overlaps the lower silhouette. The historic Autumn opening depicts a menu. Visual approval and an alternate-model comparison remain unavailable.
- Final runs used the same engine, map, rendering mode, resolution and staged GLB. Both passed 20/20 layouts, with identical route and reward records and matching camera poses at the logged precision. Class zero, exploration and the active rift passed. Bounds matched exactly, all eight ordered slots and material bindings matched and complex collision was configured. Starter relics differed. Do not use a whole-frame pixel equality check.
- Both final tests reported zero errors and zero warnings. There were 27 startup warnings in each process, the same category counts as baseline. The log scanner exited 1 on the archived co-op session, identifying two unsupported effects, two missing additions, one missing removal and a separate MCP error. Both fresh logs passed. The verifier replay passed 8/8 checks, including deliberately incomplete and inconsistent evidence in temporary copies.
- Each final run required one invocation and no gameplay input. Shell approvals were handled separately. Human correction counts for earlier manual testing and model costs were unavailable. These measurements establish verification coverage only. Balance, actual road traversal, sound, multiplayer behavior and packaged performance remain untested here.

Local evidence is under ignored `Saved/DuckQA/`. See `before/game.log`, `before/findings.json` and each run's `summary.json`, `report/index.json`, `opening.png` and `belfry.png`.

| Final run directory | End to end | UE test | Starter relic |
|---|---:|---:|---|
| `85a5e342f6b54c859fc4b894f8f14ccc` | 37.25 s | 8.33 s | Volt Coil |
| `f09434a6a3754b5fad40a544ca216f4b` | 31.11 s | 8.24 s | Glacial Heart |

**Decision and rollback.** Keep the check. To roll back, remove only this change's additions and rebuild DuckEditor. The original untracked guide was copied to `Saved/DuckQA/before/AGENTS.original`. Compare against later edits before restoring any text. The other input documents remain untouched.

**Next actions**

1. Reproduce the archived GAS errors in a two-player listen-server check covering launch, class selection and restart. Collect separate host and client evidence.
2. Obtain human-approved opening and Belfry frames and define tolerances for dynamic HUD and lighting. Then add an input-driven gate traversal check.
3. Run a packaged smoke test for registry discovery, fonts, materials, meshes, audio and VFX, with a clean build and explicit performance baseline.

## 2026-12-14 · Co-op replication, patrol traversal and packaged smoke

**Hypothesis.** Replacing transient `UGameplayEffect` and local fallback `UObject*` pointer replication with stable effect classes (`SetByCaller`) and replicated IDs will eliminate the archived co-op GAS/NetPackageMap errors; adding `DirectoriesToAlwaysCook` entries and a reproducible packaged smoke script will verify cooked runtime discovery and establish a packaged frame-time baseline; and an input-driven patrol check will verify gate traversal and off-screen patrol arrivals across all four stage-one openings.

**Changes.**
- **Co-op replication & GAS:** Added stable `UDuckStatBonusEffect`, `UDuckTimedStatBonusEffect`, and `UDuckTimedSpeedEffect` in `Source/Duck/GAS/DuckAbilitySystemComponent.{h,cpp}` using `SetByCaller` modifier magnitudes instead of `NewObject<UGameplayEffect>(GetTransientPackage())`. Replicated `SelectedClassId` (`DuckPlayerState.{h,cpp}`) and `EquippedWeaponId` (`DuckInventoryComponent.{h,cpp}`) to resolve local C++ fallback loadouts cleanly on clients, and updated class replacement to use `SetNumericAttributeBase` so GAS aggregators do not retain stale base stats. Added `ScanPathsSynchronous` (`WITH_EDITOR`) and deterministic theme sorting in `DuckContentRegistry.cpp`.
- **Co-op automation:** Added `Source/Duck/Private/Tests/DuckCoopTest.cpp` (`Duck.CoopQA`) and `Tools/qa/coop.py` launching a two-process listen-server + client `-game -nullrhi` session with `-ini:...bAutoStartServer=False` to avoid MCP port 8000 collisions.
- **Gate traversal & patrols:** Added `Source/Duck/Private/Tests/DuckPatrolTest.cpp` (`Duck.Highlands.Patrol`) and `--patrols` mode in `Tools/qa/highlands.py`, driving `W` input past the spawn arch across seeds 32–35 and verifying 7 s grace, >=18 m off-screen spawn distance, approach, and distinct captures.
- **Packaged cook & smoke:** Added `/Game/Duck/{Data,UI/Fonts,Textures/Icons,Textures/UI,Materials}` to `DirectoriesToAlwaysCook` in `Config/DefaultGame.ini`. Added `Tools/qa/package.py` (`RunUAT BuildCookRun` with `-CookOutputDir=.../cook/Linux`, runtime `GETALL`/`AssetRegistry` verification, `menu.png`/`gameplay.png` captures, and 600-frame CSV profiling with `csv.field_size_limit` raised for UE 5.9 CSV fields > 128 KiB).

**Before / after evidence.**

| Check | Before | After | Evidence (`Saved/DuckQA/`) |
|---|---|---|---|
| Co-op listen-server + client | Failed (`2847115e703e4bc4af13428624d35622`, 115.80 s): transient `GameplayEffect` `NOT Supported`, client `PostReplicatedAdd` missing def, MCP port 8000 error, timeout at step 0/1 | Passed in 21.21 s (`478cbfcd892b449f9c231a0d18332ff8`) and 21.53 s (`4c81defcaf6f45f09815ed3149f4b38e`): 0 issues, identical host/client stats across `joined`, `PyreSeer`, `UmbraBlade`, `VerdantWarden`, `Strider`, `buff` (+22 armor, 0.75× speed), `expired`, `restarted`, and menu return | `4c81defcaf6f45f09815ed3149f4b38e/summary.json`, `{host,client}.log` |
| Highlands opening + Belfry + verifier | Passed prior to GAS/inventory refactor (`f09434a6a3754b5fad40a544ca216f4b`, 31.11 s) | Re-verified post-refactor: passed in 32.71 s (UE test 8.37 s), 20/20 layouts, exact `665 × 665 × 1350 cm` Belfry and 8/8 ordered slots, 0 issues; `test_highlands.py` 8/8 OK (0.056 s) | `6734b634714745ecab8be976c0252857/summary.json`, `{opening,belfry}.png` |
| Gate traversal & patrols | No automated input traversal or patrol arrival test | Passed in 79.18 s (UE test 56.23 s): `W` crossed spawn arch on seeds 32–35 (~1715–1720 cm travel), all entries >= 7.01 s, >= 2501 cm, `visible 0`, all 4 patrols approached, 4 distinct PNGs, 0 issues | `0913ccfaa7f5406aa4cf6505e5c735c4/summary.json`, `patrol-{32..35}.png` |
| Packaged Linux cook & smoke | Failed at stage (`package-1797280022`, 1m 46s): missing `cook/Linux` IoStore manifest; first full run (`smoke-d521f081bdaa422a80f85d7d88274e34`, 135.52 s) cooked 456/456 assets with 0 runtime issues and 11.64 ms median / 16.56 ms p95 / 33.44 ms max over 600 frames, failing only on Python's 128 KiB CSV field limit | Passed `--smoke-only` (`smoke-73a1f08018bf4deb8b3ade1c5e5f043a`, 54.63 s): 456/456 cooked assets (0 unreferenced), 36/36 live `Data` catalog entries, 94/94 asset registry entries, `MainMenu -> Exploring -> Exploring`, 0 issues; 600-frame baseline 12.84 ms median, 18.67 ms p95, 33.51 ms max (sandboxed read-only `~/.config/Epic` added 8 `LogUnixPlatformFile` warnings vs 0 in unsandboxed `smoke-d521f081...`) | `package-9f65f154e3cb46d6a1ba7093f19ec3c1/smoke-73a1f08018bf4deb8b3ade1c5e5f043a/summary.json`, `{menu,gameplay}.png` |

**Independent visual review (Gemini 4 Neon).**
- `6734b634714745ecab8be976c0252857/{opening,belfry}.png`: Archway, paired lanterns, golden Heartwood, `BOSS RIFT · 282m` sightline, HUD serif fonts, and ability icons render cleanly without banner overlap; `[E] Soul Chalice` prompt still sits tightly between the hero back and ability dock. Belfry displays all 8 material slots distinctly with no missing textures or pickup overlap (only natural third-person hero occlusion at doorway center).
- `0913ccfaa7f5406aa4cf6505e5c735c4/patrol-{32..35}.png`: All four openings show the hero past the arch on the dirt road with crisp paired lamps, Heartwood, and rift sightline (`patrol-35.png` also frames the Belfry cleanly). Enemies appear in frame with health bars on seeds 32 and 34; on seeds 33 and 35 patrols entered from behind (`forward -0.10` to `-0.35`) so none are ahead of the forward camera at 12 s.
- `package-9f65f154e3cb46d6a1ba7093f19ec3c1/smoke-73a1f08018bf4deb8b3ade1c5e5f043a/{menu,gameplay}.png`: Packaged menu shows crisp `DUCK / SHATTERED REALMS` serif typography, gold `PLAY` marker, left vignette, archway, Heartwood, boulders, rune ring, lamps, and chest. Packaged gameplay shows crisp Aegis hero, `F_DuckSerif` HUD, `T_AbilityEmblems` icons, weapon/elixir icons, and violet `Aether Prism` beam with zero missing materials or fallback textures.

**Remaining limitations.**
- `coop.py` covers join, all five classes, embark, timed stat bonus, slow, expiry, restart, and menu return, but does not yet test relics, shrines, revives, or the three boss encounters in live multiplayer.
- All automated runs execute with `-NoSound` and without full human-paced combat; unassisted balance from Embark through stage four and audio mixing remain unverified.
- Human approval of visual reference frames (`opening.png`, `belfry.png`, packaged `menu.png`/`gameplay.png`) is still pending.

**Decision and rollback.** Keep all changes. To roll back, revert the modified tracked files (`Config/DefaultGame.ini`, `DuckContentRegistry.cpp`, `DuckPlayerState.{h,cpp}`, `DuckAbilitySystemComponent.{h,cpp}`, `DuckInventoryComponent.{h,cpp}`), remove `DuckCoopTest.cpp`, `DuckPatrolTest.cpp`, `Tools/qa/{coop.py,package.py}` (and `--patrols` in `highlands.py`), and rebuild `DuckEditor`.

**Next actions**

1. Extend co-op verification to cover relic pickups, shrines, revive totems, and at least one live boss fight across listen-server + client.
2. Perform an unassisted playtest from Embark through all three bosses with sound enabled to evaluate melee/ranged balance, patrol pressure, quake escapes, and spell audio mix.
3. Obtain human sign-off on visual reference captures and decide whether to promote a clean packaged Linux build + tolerance checks into a repeatable release gate.

## 2026-12-15 - Session guidance and Windows QA

**Hypothesis.** Loading the project workflow at session start and resolving tools by host should let the same Highlands criteria run on Windows. Keep the Linux command paths, UE 5.9 check, asset comparison, layout tests and capture gates intact.

**Ranked bottlenecks** (impact, effort, risk)

1. Linux-only QA commands prevented Windows builds (high, low, low).
2. Windows build cache permissions and temporary paths stalled UBT (high, medium, low).
3. Editor startup and external telemetry approval blocked gameplay evidence (high, medium, medium).
4. Session instructions omitted the workflow and its review loop (medium, low, low).
5. No live Unreal MCP or second-model visual reviewer in this session (medium, medium, medium).

**Changes.** Updated Tools/duck_hooks.py and Tools/qa/README.md. Shared host defaults in duck_platform.py across highlands.py, coop.py and package.py. Kept UE_ROOT and BLENDER_BIN overrides. Added test_workflow.py. Independent worker review flagged missing cook coverage, now required for fresh packages. Smoke-only runs can use a staged folder without cook metadata. Highlands writes an incomplete checkpoint before launching the editor.

**Evidence.** Run directories below are relative to Saved/DuckQA and ignored by Git.

- Before, 40a3311e6442461883d74a933864b37d/summary.json failed on the Linux Build.version path. No Blender or gameplay evidence.
- After, 5ad5f3842d3b4b63a54c333b6992e95d/build.log recorded nine actions and both DLLs linked successfully. UBT took about 33 seconds and reported cache storage warnings. blender.log recorded SM_Belfry at 665 x 665 x 1350 cm with eight slots, one UV layer and 44,432 triangles. Stopped the stalled editor SDK probe and extended the build temp environment to editor children.
- 7fd2be37d88841d4b41b2f5a5f5b0688 built again and passed Blender inspection. game.log ended waiting for Zen. Automatic approval review blocked the run over possible external Sentry telemetry. Neither attempt produced a completed gameplay report or screenshots. No visual, patrol, packaged or co-op pass claimed.
- The installed SessionStart command returned the workflow guidance within its five-second timeout. Four local workflow checks passed. Blender MCP returned the default scene. Same-model independent code review only. No new dependencies or changes to approval rules.

**Rollback.** Revert only this entry and the corresponding hook, README and three runner changes together, then remove the two new Python modules if unused. Preserve evidence. No gameplay or asset changes in this workflow patch.

**Next actions**

1. Resolve telemetry authorization and Zen startup before repeating Highlands and replaying its evidence.
2. Validate patrol, co-op and packaged runs on Windows and recheck Linux on a Linux host.
3. Review screenshots independently and obtain human gameplay and art feedback.

## 2026-12-17 · Context & token efficiency optimization

**Hypothesis.** Consolidating duplicated always-on rules (`AGENTS.md` + `GEMINI.md`), removing unconditional upfront reads of `HANDOFF.md`/`AI_WORKFLOW.md`, removing the redundant FBX/UE 5.8 `blender-unreal-pipeline` skill, and converting the eight 27–35 KB `ue-*` `SKILL.md` files into progressive-disclosure indexes backed by `references/full-guide.md` will sharply reduce per-turn and per-task token usage without removing any gameplay code, assets, or technical reference content.

**Changes.**
- **Always-on rules & hooks:** Consolidated canonical project rules and added a `Context & Token Efficiency` section in `AGENTS.md` (read-on-demand docs, bounded line-range reads for 70–120 KB `Tools/blender/*.py` scripts, filtered build/test logs, exclude binary/generated dirs, progressive skill loading). Slimmed `GEMINI.md` from `5,037 B` to a `600 B` pointer to `AGENTS.md`. Updated `Tools/duck_hooks.py` to stop forcing unconditional reads of `GEMINI.md` and `HANDOFF.md`.
- **Handoff split:** Moved static subsystem, controls, Highland/Sanctum, boss, enemy, and asset-rebuild tables verbatim into `Docs/ARCHITECTURE_NOTES.md` (`12,693 B`) and reduced `HANDOFF.md` to a `2,218 B` live checkpoint + open priorities.
- **Skills cleanup:** Removed `.agents/skills/blender-unreal-pipeline/` (18 tracked files, ~204 KB; generic FBX/cm/UE 5.8 pack contradicting Duck's metre GLB pipeline) and folded the GLB Y-axis note into `.agents/skills/blender-to-unreal-pipeline/SKILL.md`. Refactored all eight `ue-*` skills (`ue-ai-navigation`, `ue-animation-system`, `ue-cpp-foundations`, `ue-gameplay-abilities`, `ue-networking-replication`, `ue-niagara-effects`, `ue-testing-debugging`, `ue-ui-umg-slate`) by moving each full body into `references/full-guide.md`, trimming frontmatter descriptions, and replacing `SKILL.md` with a `1.3–1.7 KB` index listing exact line ranges.

**Before / after evidence.**

| Metric | Before | After | Savings |
|---|---|---|---|
| Always-on every-turn prompt (`AGENTS.md` + `GEMINI.md` + skill frontmatter) | `17,743 B` (~4,436 tok/turn) | `8,693 B` (~2,173 tok/turn) | `-9,050 B` (**-51.0%**) |
| Skill frontmatter catalog (injected every turn) | `8,259 B` (14 skills) | `2,710 B` (13 skills) | `-5,549 B` (**-67.2%**) |
| Mandatory Turn-1 doc reads (`AGENTS.md` directive) | `30,155 B` (`GEMINI`+`HANDOFF`+`AI_WORKFLOW`) | `0 B` (on-demand; `HANDOFF.md` now `2,218 B`) | `-30,155 B` (**-100% forced**, `-89.0%` when `HANDOFF.md` is read) |
| Total `SKILL.md` payload (all skills) | `264,226 B` (~66,057 tok) | `25,477 B` (~6,369 tok) | `-238,749 B` (**-90.4%**) |
| Average `ue-*` `SKILL.md` size (8 skills) | `29,320 B` (~7,330 tok) | `1,491 B` (~373 tok) | `-27,829 B` (**-94.9%**) |

Verification: `0` broken local markdown links across `AGENTS.md`, `GEMINI.md`, `HANDOFF.md`, and `Docs/ARCHITECTURE_NOTES.md`; `.agents/scripts/session_context.py` and `Tools/duck_hooks.py` executed and validated cleanly; no files under `Source/Duck` or `Content/Duck` were modified.

**Decision and rollback.** Keep all changes. Everything is tracked in Git—to roll back, run `git checkout -- AGENTS.md GEMINI.md HANDOFF.md Tools/duck_hooks.py .agents/skills` and remove `Docs/ARCHITECTURE_NOTES.md` plus the new `.agents/skills/ue-*/references/full-guide.md` files.

**Next actions.**
1. Use `/compact` after heavy screenshot/build loops and pair `Orchestrator` (or `Hydrogen` for routine edits) with fresh per-task sessions.
2. When modifying monolithic `Tools/blender/*.py` generators (`70–120 KB`), split frequently edited builders into per-asset modules over time if they keep triggering large diffs.
3. Monitor actual per-session usage via `/context` and `/usage` during the next co-op or art pass.

## 2026-12-17 - Windows adoption of aa3a0a0

Expected less startup text with the same QA safeguards. Retained local Windows QA notes and updated Tools/qa/test_workflow.py to check the short hook and canonical rules. Compared stash a1d5712 with HEAD using identical SessionStart input (789 to 154 context characters), git blob bytes for HANDOFF.md (20,202 to 2,218) and all SKILL.md files (265,669 to 25,533). Four tests passed before and after. setup_duck.py --check passed. No gameplay changes, editor run, independent review or live token measurement. Next compare fresh-session usage on equivalent tasks. For rollback use f0df8bc in a separate worktree with the original hook from a1d5712 and restore the prior session assertions.

## 2026-12-17 - Gameplay stat coverage

The co-op test used a removed armor attribute. Switched the same timed +22 modifier to maximum health and retained the slow, expiry, restart and replication checks. Five definitions exceeded two bonus stats across equipment, upgrades or procs. Highlands now checks the resolved registry after Embark to catch inherited asset bonuses.

DuckEditor built. Highlands passed with 12 items and 14 relics (20f8d3b339fb4c7b90737f0c4b3ffa4f). Co-op passed on both peers with maximum health 167 during the buff and 145 after expiry (ce7c3c22eecc46b7aa65bfed2dc50607). Evidence is under Saved/DuckQA. Next check combat pacing in an unassisted run. To roll back alongside the gameplay changes, restore the armor probe in DuckCoopTest.cpp, coop.py and README.md together and remove the stat-count assertions in DuckHighlandsTest.cpp.

2026-12-17 stage coverage. The previous patrol checks covered entry timing and distance only. Added roster checks for patrols and high-threat shrine encounters. Highlands passed across stages 1 through 4 with 16 guardians (2d80fe51736e49e3b09a3d9b62de2d22). Patrol passed with 11 entries across four layouts (46c81c25e2964006845e8ca2adcc63cd). To roll back with the roster feature, remove the guardian command and patrol roster assertion with their includes.

2026-12-17 equipment coverage. Previous checks allowed a passive bonus plus a proc and did not activate equipment. Highlands now verifies mutually exclusive relic roles, checks the Coil and Lantern hit sequences, and exercises six active abilities, damage and cooldown refusal. DuckEditor built and Highlands passed (51b9601b1a73484a809fbd3fc55b0cf3). Co-op regression passed (30753dbe1e8d4d7c91e4b7cc2b513c63). Next check multi-player splash healing and counter timing manually. To roll back with the equipment changes, remove CheckDuckEquipment and the exclusive-role assertion while retaining the two-stat checks.

2026-12-17 barrier coverage. The previous opening check did not measure passive loss. Highlands now samples current Barrier over one second of game time. At 220 max HP, 28.100 fell to 17.064 in 1.003s, with 0 Barrier and full HP in opening.png (66c3159d23214a5aa5eefdfd58084012). Co-op regression passed (b99d33b6822c4d6cb1c79de4ae924b49). Remove the Vitals sample if reverting decay. Future coverage can compare both peers during a grant.

2026-12-19 Linux hooks. Both configured events launched missing powershell.exe (exit 127). Switched the project commands to local Python and made setup update the Duck entries in place per platform. Both configured events exited 0 from /tmp, git status passed and a simulated hard reset returned deny. Checked setup twice on a temporary copy. Reopen Duck to load the changed hooks and review them. Rollback restores the previous commands in .codex/hooks.json and the prior Tools/setup_duck.py together.

2026-12-19 connected Highlands QA. Run 86c54625251e4b3988b10d37efdc88e5 logged an MCP listener failure on port 8000. Applied the co-op runner's process-local MCP auto-start override to Highlands so the interactive editor keeps the port. Opening passed all 20 layouts in 83ff4d8320dd4afe9839d3f33638e9fe with zero runtime issues and 8/8 evidence tests. The editor answered a project and map query during the run. Remove the override and adjacent comment from highlands.py to roll back.

2026-12-19 Borer trail. The prior test only checked burrow state and captures during travel. A pickup prompt can obscure the stones. Duck.Borer now verifies a populated mesh, stable instance count, vertical movement over 20 cm and cleanup on emergence. The rebuilt standalone test passed with zero errors and warnings in Saved/DuckQA/resume/Borer-report. Remove the StoneHeights field, instance sampling block, cleanup assertion and two associated includes in DuckBorerTest.cpp to roll back. Next verify the trail from a remote client.

2026-12-23 single-model loot builds. `build_loot_models.py` could only render a whole module, so changing two items meant re-exporting nine. Added `--only=Name,Name`. A run for KingfisherBeak and CometFletching wrote only those two GLBs and icons (256 and 248 triangles, limit 500). Rollback: remove the `--only=` loop.

2026-12-25 co-op QA. `coop.py` ran one host + client pair that skipped the lobby, menus and late join. It now runs three pairs in parallel, stops a pair as soon as one side fails and passed all three in 68 s (run 2aa773e6911047648d5e15d09842abe7 covers menus). Rendering the menu pair exposed a lobby that opened before the connection was live. Two harness faults were fixed on the way: an idle host died before a slow guest arrived, and pairs could discover each other's host. Rollback: `git checkout ae0427c -- Tools/qa/coop.py Source/Duck/Private/Tests/DuckCoopTest.cpp` together with the co-op feature.
2026-12-25 co-op Haven visit. `coop.py` never left stage one, so nothing checked shops, Duck Power or stage travel between two machines. A fourth pair now joins in Duck Haven, uses every station through its own RPCs, leaves with the host and returns through the rift countdown. Both peers must report the same bought attack. At most three pairs run at once. Rollback: remove `FHavenScenario` and `-DuckCoopHaven` in DuckCoopTest.cpp and "haven" in coop.py.

## 2026-12-20 · Wave 2 context & token reduction

**Hypothesis.** Removing the 8 generic UE 5.8 boilerplate skills (explicitly superseded by local UE 5.9 headers), compressing always-on rules (`AGENTS.md`, `GEMINI.md`, skill frontmatter), trimming mechanical/obsolete docs (`Docs/RelicSynergies.md` 465-pair table, `AI_WORKFLOW.md`, `SELF_IMPROVMENT_PROMPT.md`, duplicate MCP block in `Docs/ARCHITECTURE_NOTES.md`), archiving pre-2026-12-19 `IMPROVEMENTS.md` entries, and deleting `.codex/config.toml.before-duck` will cut per-turn and on-demand token overhead without losing Duck project knowledge or weakening `test_workflow.py` guardrails.

**Changes.**
- **Skills (`.agents/skills/`):** Deleted 8 generic UE 5.8 boilerplate skill dirs (`ue-ai-navigation`, `ue-animation-system`, `ue-cpp-foundations`, `ue-gameplay-abilities`, `ue-networking-replication`, `ue-niagara-effects`, `ue-testing-debugging`, `ue-ui-umg-slate`). Tightened frontmatter (`~74–80` chars) and bodies of all 5 Duck UE 5.9 skills (`blender-to-unreal-pipeline`, `manager-worker-orchestration`, `roguelike-data-and-juice`, `ue-tech-art-and-vfx`, `visual-playtest-qa-loop`), updating `build_duck_assets.py` reference to `Tools/blender/build_synergy_vfx_meshes.py` / `Tools/archive/blender/`.
- **Always-on rules:** Compressed `AGENTS.md` (added `Build/`, `Tools/archive/`, `Tools/qa/IMPROVEMENTS_ARCHIVE.md` to search exclusions; delegated Windows overrides to `Tools/qa/README.md` & `Tools/setup_duck.py`) and slimmed `GEMINI.md` to a concise pointer.
- **Docs & archive:** Dropped the 465-pair table from `Docs/RelicSynergies.md` (pointing to `Config/Balance/Relics.ini` and `Source/Duck/UI/DuckSandboxCatalog.cpp`), distilled `AI_WORKFLOW.md` and `SELF_IMPROVMENT_PROMPT.md`, removed duplicate MCP section from `Docs/ARCHITECTURE_NOTES.md` (preserving Python `script` dict syntax in `ue-tech-art-and-vfx/SKILL.md`), archived pre-2026-12-19 log entries to `Tools/qa/IMPROVEMENTS_ARCHIVE.md`, moved 5 unreferenced Dec-12 monolithic scripts (`335,813 B`: `build_duck_assets.py`, `build_elden_world_assets.py`, `build_open_world_assets.py`, `render_portraits.py`, `generate_realistic_textures.py`) to `Tools/archive/`, and deleted `.codex/config.toml.before-duck`.

**Before / after evidence (~4 bytes/token estimate).**

| Target | Before | After | Delta | Est. tokens saved |
|---|---:|---:|---:|---:|
| Always-on prompt (`AGENTS.md` + `GEMINI.md` + skill frontmatter) | `8,810 B` | `3,490 B` | `-5,320 B` (**-60.4%**) | ~1,330 tok/turn |
| `AGENTS.md` | `5,383 B` | `2,712 B` | `-2,671 B` (-49.6%) | ~668 tok/turn |
| `GEMINI.md` | `600 B` | `128 B` | `-472 B` (-78.7%) | ~118 tok/turn |
| Skill frontmatter (13 -> 5 skills) | `2,827 B` | `650 B` | `-2,177 B` (-77.0%) | ~544 tok/turn |
| `.agents/skills/**` total (`SKILL.md` + `references/`) | `569,359 B` | `9,793 B` | `-559,566 B` (**-98.3%**) | ~139,892 tok |
| `Docs/RelicSynergies.md` | `52,272 B` | `9,738 B` | `-42,534 B` (-81.4%) | ~10,634 tok |
| `AI_WORKFLOW.md` | `4,916 B` | `485 B` | `-4,431 B` (-90.1%) | ~1,108 tok |
| `SELF_IMPROVMENT_PROMPT.md` | `2,653 B` | `690 B` | `-1,963 B` (-74.0%) | ~491 tok |
| `Docs/ARCHITECTURE_NOTES.md` | `12,693 B` | `12,150 B` | `-543 B` (-4.3%) | ~136 tok |
| `Tools/qa/IMPROVEMENTS.md` (active log; history archived) | `25,532 B` | `5,615 B` | `-19,917 B` (-78.0%) | ~4,979 tok/read |
| 5 legacy scripts archived to `Tools/archive/` | `335,813 B` active | `0 B` active | `-335,813 B` (-100% active) | ~83,953 tok |
| `.codex/config.toml.before-duck` | `527 B` | deleted | `-527 B` (-100%) | ~132 tok |

**Verification.** `python3 -B Tools/qa/test_workflow.py` passed `4/4` (`OK`); `Tools/duck_hooks.py` SessionStart returned `154` chars (`< 250` limit); 55 remaining active `.py` files under `Tools/` parsed with 0 syntax errors and 0 references to archived scripts; zero files under `Source/Duck/`, `Content/Duck/`, or `Config/` were modified by this token pass.

**Decision and rollback.** Keep all changes. To roll back tracked files: `git checkout -- AGENTS.md GEMINI.md AI_WORKFLOW.md SELF_IMPROVMENT_PROMPT.md Docs/ARCHITECTURE_NOTES.md Tools/qa/IMPROVEMENTS.md .agents/skills .codex/config.toml.before-duck Tools/blender Tools/textures` and remove `Tools/qa/IMPROVEMENTS_ARCHIVE.md` and `Tools/archive/` (note: `Docs/RelicSynergies.md` was untracked prior to this pass; regenerate its pair table from `Config/Balance/Relics.ini` if ever needed).
