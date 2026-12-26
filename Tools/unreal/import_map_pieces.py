"""Import the meshes of build_map_pieces.py.

  UnrealEditor-Cmd Duck.uproject -run=pythonscript -script="Tools/unreal/import_map_pieces.py"
"""
import sys
from pathlib import Path

import unreal as ue

PROJECT = Path(ue.Paths.convert_relative_path_to_full(ue.Paths.project_dir()))
sys.path.insert(0, str(PROJECT / "Tools" / "unreal"))
from import_campaign_assets import bind_materials, import_glb  # noqa: E402

for name, solid in (("JumpPad", False), ("ChainLink", True), ("GreatRing", True)):
    mesh = import_glb(name)
    slots = bind_materials(mesh, name)
    body = mesh.get_editor_property("body_setup")
    if solid:
        body.set_editor_property("collision_trace_flag", ue.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE)
    else:
        body.set_editor_property("agg_geom", ue.KAggregateGeom())
    if not ue.EditorAssetLibrary.save_loaded_asset(mesh, False):
        raise RuntimeError(f"Could not save SM_{name}")
    ue.log(f"MAP PIECE {name} {slots} {mesh.get_bounding_box()}")
