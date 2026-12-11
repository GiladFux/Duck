---
name: roguelike-data-and-juice
description: >-
  Use this skill when designing, balancing, or polishing roguelike combat feel
  ("juice"), co-op synergies, StateTree enemy AI, or data-driven Items/Relics
  in Duck.
---

# Roguelike Data-Driven Design & Combat Juice Playbook

## 1. Data-Driven Architecture (Zero-Compile Balancing)
`UDuckContentRegistry` automatically scans `/Game/Duck/Data/` at startup and merges editor `DataAssets` with built-in fallbacks.
* Author/tune new content directly in Unreal via `unreal-mcp`:
  * `EditorToolset.DataAssetToolset` — `UDuckRelicData`, `UDuckItemData`, `UDuckEnemyData`, `UDuckCharacterClassData`, `UDuckStageThemeData`
  * `EditorToolset.DataTableToolset` & `EditorToolset.CurveTableToolset` — Threat Director difficulty curves, enemy HP/damage scaling, loot rarity weights.
* For batch-creating 5+ Relics/Items, run [Tools/workflows/batch_relic_pipeline.py](../../../Tools/workflows/batch_relic_pipeline.py) via `run_workflow`.

## 2. The Combat Juice Checklist (80/20 of "Fun")
Every player attack, enemy hit, and boss slam should trigger layered feedback via `UDuckCombatJuiceComponent`:
1. **Hitstop (Impact Freeze)**: `25–45ms` dilation (`0.08` time dilation) on crits, heavy slams, and boss phase breaks. Never apply hitstop on light tick/DoT damage.
2. **Squash & Stretch**: Brief scale punch (`1.18, 1.18, 0.84` on jump/land/attack; `0.85, 1.22, 0.90` on recoil) springing smoothly back to `(1, 1, 1)`.
3. **Hit-Flash**: Drive `HitFlash` scalar parameter (`1.0 -> 0.0` over `0.12s`) on `M_DuckStylized` MIDs.
4. **Camera Feedback**: Subtle FOV kick on dash (`+6 deg`), micro trauma shake on crits/explosions/boss slams.
5. **Audio Pitch Randomization**: Every combat SFX plays with `PitchMultiplier` randomized in `[0.92, 1.08]` (and rising pitch on consecutive rapid hits/combos!).
6. **Readable Telegraphs**: Every dangerous enemy/boss move has a distinct wind-up (`0.4s–0.9s`), emissive glow, audio cue, and ground ring before damage lands.

## 3. StateTree Enemy & Boss AI
Prefer upgrading complex enemy behaviors to **StateTree** (`state_tree_toolset.state_tree.StateTreeToolset`) with explicit states:
`Approach -> TelegraphWindup -> ExecuteAttack -> RecoveryWindow`
This guarantees fair dodge windows and readable co-op aggro swaps.

## 4. Co-op Synergy Design Rules
When adding Relics, Abilities, or World Interactables, ask: *"Does this create a fun moment with a teammate?"*
* **Primer + Detonator**: One player's Frost/Voltaic relic primes enemies; any teammate's crit detonates it.
* **Shared Risk / Reward**: `ADuckRiskShrine` and `ADuckReviveTotem` reward team coordination (e.g., revive shockwave + temporary invulnerability).
* **Expressive Charm**: Quick Duck Quack / Emote audio+squash animation boosts co-op personality effortlessly.
