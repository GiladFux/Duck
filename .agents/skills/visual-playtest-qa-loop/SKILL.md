---
name: visual-playtest-qa-loop
description: Run PIE playtests via UE MCP: drive input, capture screenshots, check logs/perf.
---

# Closed-Loop Visual Playtest & QA (`unreal-mcp`)

## 1. Pre-Flight
1. Check/clear `Engine.LogSubsystem` for a clean baseline.
2. Confirm `/Game/Duck/Maps/L_DuckArena` is loaded (`EditorToolset.LevelToolset`) with zero broken refs or uncompiled blueprints.

## 2. Drive PIE & Capture
1. Start PIE (`EditorToolset.EditorAppToolset` or `PythonScriptingTools`).
2. Drive actions via `InputToolset.InputToolset`: WASD (2 s), Jump, Dash, Primary, Secondary, Interact near Chest/Shrine.
3. Capture viewport screenshots via `EditorToolset.EditorAppToolset` (or `SlateInspectorToolset`) and inspect visually:
   - Player duck silhouette readable against terrain?
   - Enemy silhouettes distinct (Swarmer, Spitter, Charger, Weaver)?
   - Attack telegraphs and damage numbers crisp and uncluttered?
   - Lighting vibrant with clear contrast (no blown-out bloom or crushed shadows)?
   - HUD legible with zero widget overlap (`UMGEditor.UMGDebuggerSubsystem`)?

## 3. Logs, Perf & Telemetry
1. Check `Engine.LogSubsystem` for `Error`, `Warning`, `Ensure`, or replication warnings.
2. Profile with `PerfToolset.StatsToolset` and `PerfToolset.GpuProfilerToolset` (target `< 16.6 ms` / `60+ FPS` in editor).
3. If `Saved/Telemetry/DuckCombatTelemetry.csv` exists, inspect average TTK per enemy, crit/DPS scaling per relic stack, and damage/death causes.

## 4. Report
Return: **Status** (`PASS` / `NEEDS_POLISH` / `FAIL`), **Visual Findings**, **Log & Perf Findings**, and **Top 3 Fixes** (mapped to C++, Tech Art, or Asset Pipeline worker).
