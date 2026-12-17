---
name: blender-to-unreal-pipeline
description: >-
  Use this skill when creating, modifying, or exporting 3D stylized meshes in
  Blender (live via blender-mcp or headlessly via bpy) and importing them into
  Unreal Engine 5.9 via unreal-mcp.
---

# Blender-to-Unreal Stylized Asset Pipeline

## 1. Live vs. Headless Modes
* **Interactive (`blender` MCP on `127.0.0.1:9876`)**:
  * Launch Blender with MCP auto-started: `./Tools/blender/launch_blender_mcp.sh`
  * Use `blender` MCP tools to inspect the scene, execute Blender Python, sculpt/refine silhouettes, check viewport renders, and export `.glb`.
* **Headless Batch (`bpy` script)**:
  * Edit or extend [Tools/blender/build_duck_assets.py](../../../Tools/blender/build_duck_assets.py)
  * Run: `/home/gilad/.local/bin/blender --background --python Tools/blender/build_duck_assets.py`

## 2. Mandatory Unreal Export Standards
Every mesh exported to `AssetsStaging/Meshes/` MUST obey:
1. **Scale**: Author in **meters** (e.g., Hero Duck ~1.4m tall, Boss ~3.5m tall). glTF `.glb` converts cleanly to Unreal centimeters (`1m = 100 UU`).
2. **Orientation**: **+X forward**, **Z-up** (matching Unreal `ACharacter` / `StaticMesh` forward direction). Note: glTF/GLB import maps Blender **+Y** to Unreal **-Y**—verify asymmetric sides and Highlands path alignment accordingly.
3. **Pivot**: Apply all transforms (`location=True, rotation=True, scale=True`) and shift vertices so the mesh's lowest point sits at **`Z = 0`**, centered at `X = 0, Y = 0`.
4. **Stylized Silhouette**: Flat-shaded faceted low-poly with `Bevel` modifiers (`segments=1`) on hard edges so silhouettes catch rim light cleanly. Keep props under 500 tris, characters under 1,500 tris.
5. **UVs & Materials**: Always run `bpy.ops.uv.smart_project(...)` so lightmaps and stylized shaders work cleanly, and assign semantic material slots (`M_FeatherYellow`, `M_BeakOrange`, `M_BossCore`, etc.).
6. **Naming**: `SM_<AssetName>.glb` for static meshes, `SKM_<AssetName>.glb` for rigged skeletal meshes.

## 3. Importing Into Unreal Engine (`unreal-mcp`)
1. Ensure Unreal Editor is running (`http://127.0.0.1:8000/mcp`).
2. Either import individual meshes with `EditorToolset.StaticMeshToolset` (or `SkeletalMeshToolset`), OR batch-import everything in `AssetsStaging/` via `editor_toolset.toolsets.python_scripting.PythonScriptingTools` by running [Tools/unreal/import_staging_assets.py](../../../Tools/unreal/import_staging_assets.py).
3. Verify the imported assets exist in `/Game/Duck/Meshes/`, check bounds/orientation with `EditorToolset.EditorAppToolset` asset imaging, and save packages.
