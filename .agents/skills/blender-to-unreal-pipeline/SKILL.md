---
name: blender-to-unreal-pipeline
description: Author/export stylized GLB meshes in Blender (MCP/bpy) and import to UE 5.9.
---

# Blender-to-Unreal Stylized Asset Pipeline

## 1. Live vs. Headless Modes
- **Live (`blender` MCP, `127.0.0.1:9876`)**: Launch `./Tools/blender/launch_blender_mcp.sh`; inspect/sculpt/verify silhouette and export `.glb`.
- **Headless (`bpy`)**: Edit a targeted script (e.g. [Tools/blender/build_synergy_vfx_meshes.py](../../../Tools/blender/build_synergy_vfx_meshes.py) or `Tools/blender/build_*.py`; legacy `build_duck_assets.py` is archived in `Tools/archive/blender/`) and run in a fresh process:
  `/home/gilad/.local/bin/blender --background --factory-startup --python Tools/blender/<script>.py`

## 2. Export Standards (`AssetsStaging/Meshes/`)
1. **Scale**: Author in **meters** (Hero ~1.4 m, Boss ~3.5 m); glTF `.glb` imports as `1 m = 100 UU`.
2. **Orientation**: **+X forward**, **Z-up**. glTF maps Blender **+Y** to Unreal **-Y** — verify asymmetric parts and Highlands paths.
3. **Pivot**: Apply transforms (`location=True, rotation=True, scale=True`); place lowest vertex at **`Z = 0`**, centered at `X = 0, Y = 0`.
4. **Silhouette**: Flat-shaded faceted low-poly with `Bevel` (`segments=1`) on hard edges. Budgets: props `< 500` tris, characters `< 1,500` tris.
5. **UVs & Slots**: Run `bpy.ops.uv.smart_project(...)` and assign semantic material slots (`M_FeatherYellow`, `M_BeakOrange`, `M_BossCore`, etc.).
6. **Naming**: `SM_<AssetName>.glb` (static), `SKM_<AssetName>.glb` (skeletal).

## 3. Unreal Import (`unreal-mcp`, outside PIE)
1. Confirm Unreal Editor is live (`http://127.0.0.1:8000/mcp`).
2. Import single meshes via `EditorToolset.StaticMeshToolset` / `SkeletalMeshToolset`, or batch-import `AssetsStaging/` via `editor_toolset.toolsets.python_scripting.PythonScriptingTools` running [Tools/unreal/import_staging_assets.py](../../../Tools/unreal/import_staging_assets.py).
3. Verify assets in `/Game/Duck/Meshes/`, check bounds/orientation with `EditorToolset.EditorAppToolset`, and save packages.
