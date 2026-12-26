# Development improvement log

Older entries (2026-12-14 to 2026-12-17) live in [IMPROVEMENTS_ARCHIVE.md](IMPROVEMENTS_ARCHIVE.md).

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

## 2026-12-26 Guest portal and fox visuals

The four default co-op scenarios did not capture the guest's view. The opt-in `python3 -B Tools/qa/coop.py --visuals` checks five stages and both illusion waves with a rendered guest. Run 693c375 caught unsupported references to locally built fox components. To roll back the extra scenario, restore Tools/qa/coop.py and Source/Duck/Private/Tests/DuckCoopTest.cpp from bebb5d4.
