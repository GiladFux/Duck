"""Inspect the unmodified staging GLB in a fresh Blender background process."""
import json
from pathlib import Path
import sys

import bpy


path = Path(__file__).resolve().parents[2] / "AssetsStaging/Meshes/SM_Belfry.glb"
if not bpy.app.background or "--factory-startup" not in sys.argv:
    raise RuntimeError("Use highlands.py to run this in an isolated Blender process")
if bpy.ops.import_scene.gltf(filepath=str(path)) != {"FINISHED"}:
    raise RuntimeError(f"Could not import {path}")
mesh, = [obj for obj in bpy.context.selected_objects if obj.type == "MESH"]
if mesh.name != path.stem:
    raise ValueError(f"Unexpected object {mesh.name} in {path}")
data = {
    "blender": bpy.app.version_string,
    "mesh": mesh.name,
    "size_cm": [round(axis * 100, 3) for axis in mesh.dimensions],
    "slots": [slot.name for slot in mesh.material_slots],
    "triangles": len(mesh.data.loop_triangles),
    "uv_layers": len(mesh.data.uv_layers),
}
print("DUCK_ASSET " + json.dumps(data, allow_nan=False))
