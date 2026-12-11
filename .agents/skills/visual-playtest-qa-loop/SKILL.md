---
name: visual-playtest-qa-loop
description: >-
  Use this skill to run closed-loop automated playtesting in Unreal Engine PIE:
  driving inputs, capturing viewport screenshots for visual critique, checking
  output logs, and profiling CPU/GPU performance via unreal-mcp.
---

# Closed-Loop Visual Playtest & QA Workflow

Never ship visual, combat, or UI changes blind. Run this loop via `unreal-mcp`:

## Step 1: Pre-Flight & Log Baseline
1. Clear or read tail of `Engine.LogSubsystem` to establish a clean baseline.
2. Ensure `/Game/Duck/Maps/L_DuckArena` is loaded (`EditorToolset.LevelToolset`).
3. Verify zero broken references or uncompiled blueprints.

## Step 2: Drive PIE + Capture Visuals
1. Start PIE (or use `EditorToolset.EditorAppToolset` / `PythonScriptingTools`).
2. Use `InputToolset.InputToolset` to exercise core actions:
   * Move (WASD) for 2s, Jump, Dash, Primary Attack, Secondary Ability, Interact near a Chest/Shrine.
3. Capture viewport screenshots via `EditorToolset.EditorAppToolset` (or `SlateInspectorToolset`) and inspect them with vision!
4. Evaluate against the **Visual & Feel Checklist**:
   * Is the player duck silhouette instantly readable against the terrain?
   * Are enemy silhouettes distinct (Swarmer vs Spitter vs Charger vs Weaver)?
   * Are attack telegraphs and damage numbers crisp and uncluttered?
   * Is the lighting vibrant with clear contrast (no washed-out bloom or crushed shadows)?
   * Is HUD legible with zero overlapping widgets (`UMGEditor.UMGDebuggerSubsystem`)?

## Step 3: Telemetry, Logs & Performance Audit
1. Query `Engine.LogSubsystem` for any `Error`, `Warning`, `Ensure`, or replication warnings.
2. Capture a quick performance check via `PerfToolset.StatsToolset` and `PerfToolset.GpuProfilerToolset` (target: `< 16.6ms` frame time / `60+ FPS` in editor).
3. If `Saved/Telemetry/DuckCombatTelemetry.csv` was generated during PIE, analyze:
   * Average time-to-kill (TTK) per enemy type
   * Crit rate & DPS scaling per relic stack
   * Damage taken & death causes

## Step 4: Report & Iterate
Return a structured report with:
* **Status**: PASS / NEEDS_POLISH / FAIL
* **Visual Findings** (from screenshots)
* **Log & Perf Findings**
* **Top 3 Concrete Fixes** (assigned to C++, Tech Art, or Asset Pipeline worker).
