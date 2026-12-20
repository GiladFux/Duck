---
name: roguelike-data-and-juice
description: Balance roguelike combat feel, co-op synergies, StateTree AI, and DataAssets.
---

# Roguelike Data-Driven Design & Combat Juice

## 1. Data-Driven Content (`/Game/Duck/Data/`)
`UDuckContentRegistry` auto-scans `/Game/Duck/Data/` at startup and merges editor `DataAssets` with C++ fallbacks.
- Tune via `unreal-mcp`:
  - `EditorToolset.DataAssetToolset`: `UDuckRelicData`, `UDuckItemData`, `UDuckEnemyData`, `UDuckCharacterClassData`, `UDuckStageThemeData`
  - `EditorToolset.DataTableToolset` & `EditorToolset.CurveTableToolset`: Threat Director curves, HP/damage scaling, loot weights
- For 5+ Relics/Items, run [Tools/workflows/batch_relic_pipeline.py](../../../Tools/workflows/batch_relic_pipeline.py) via `run_workflow`.

## 2. Combat Juice (`UDuckCombatJuiceComponent`)
1. **Hitstop**: `25–45 ms` (`0.08` dilation) on crits, heavy slams, and boss phase breaks — never on light DoT ticks.
2. **Squash & Stretch**: Scale punch (`1.18, 1.18, 0.84` jump/land/attack; `0.85, 1.22, 0.90` recoil) springing to `(1, 1, 1)`.
3. **Hit-Flash**: Drive `HitFlash` (`1.0 -> 0.0` over `0.12 s`) on `M_DuckStylized` MIDs.
4. **Camera**: Dash FOV kick (`+6 deg`), micro trauma shake on crits/explosions/boss slams.
5. **Audio**: Randomize combat SFX `PitchMultiplier` in `[0.92, 1.08]` (rising pitch on combo streaks).
6. **Telegraphs**: Distinct wind-up (`0.4–0.9 s`), emissive glow, audio cue, and ground ring before impact.

## 3. StateTree Enemy & Boss AI
Upgrade complex AI to **StateTree** (`state_tree_toolset.state_tree.StateTreeToolset`) with explicit states:
`Approach -> TelegraphWindup -> ExecuteAttack -> RecoveryWindow` for fair dodge windows and readable co-op aggro swaps.

## 4. Co-op Synergy Rules
- **Primer + Detonator**: One player's Frost/Voltaic relic primes; any teammate's crit detonates.
- **Shared Risk/Reward**: `ADuckRiskShrine` and `ADuckReviveTotem` reward coordination (e.g. revive shockwave + brief invulnerability).
- **Expressive Charm**: Quick Duck Quack / Emote audio + squash adds co-op personality.
