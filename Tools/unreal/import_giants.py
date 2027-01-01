"""Import the Glacier Rook (build_rook.py) and the Caldera King (build_caldera.py), whichever is built.

Run with the editor closed:
  [GIANTS=caldera] UnrealEditor-Cmd Duck.uproject -run=pythonscript -script="Tools/unreal/import_giants.py"
"""
import json
import os
import sys
from pathlib import Path

import unreal as ue

PROJECT = Path(ue.Paths.convert_relative_path_to_full(ue.Paths.project_dir()))
sys.path.insert(0, str(PROJECT / "Tools" / "unreal"))
from import_sanctum import import_mesh  # noqa: E402

STAGING = PROJECT / "AssetsStaging/Meshes"
INSTANCES = "/Game/Duck/Materials/Instances"
DETAIL = dict(DetailUVScale=2., DetailAlbedoStrength=.12, DetailNormalStrength=.25, DetailRoughnessStrength=.2)
LIBRARY = ue.MaterialEditingLibrary


def material(name, look):
    path = f"{INSTANCES}/MI_{name}"
    mi = ue.load_asset(path) if ue.EditorAssetLibrary.does_asset_exist(path) else ue.AssetToolsHelpers.get_asset_tools().create_asset(
        "MI_" + name, INSTANCES, ue.MaterialInstanceConstant, ue.MaterialInstanceConstantFactoryNew())
    LIBRARY.set_material_instance_parent(mi, ue.load_asset("/Game/Duck/Materials/M_DuckStylized"))
    for key, value in dict(DETAIL, **look).items():
        if isinstance(value, list):
            LIBRARY.set_material_instance_vector_parameter_value(mi, key, ue.LinearColor(*value, 1))
        else:
            LIBRARY.set_material_instance_scalar_parameter_value(mi, key, value)
    LIBRARY.update_material_instance(mi)
    if not ue.EditorAssetLibrary.save_loaded_asset(mi, False):
        raise RuntimeError(f"Could not save MI_{name}")


def mesh(name):
    import_mesh(name)
    out = ue.load_asset(f"/Game/Duck/Meshes/SM_{name}")
    body = out.get_editor_property("body_setup")
    if body:
        body.set_editor_property("agg_geom", ue.KAggregateGeom())
    if not ue.EditorAssetLibrary.save_loaded_asset(out, False):
        raise RuntimeError(f"Could not save SM_{name}")
    box = out.get_bounding_box()
    ue.log(f"GIANTS {name} tris {out.get_num_triangles(0)} min {box.min.to_tuple()} max {box.max.to_tuple()}")


for boss, prefix in (("rook", "Rook2"), ("caldera", "CalderaKing")):
    colors = STAGING / f"{boss}_palette.json"
    if not colors.is_file() or os.environ.get("GIANTS", boss) != boss:
        continue
    for key, values in json.loads(colors.read_text()).items():
        material(key, values)
    for glb in sorted(STAGING.glob(f"SM_{prefix}_*.glb")):
        mesh(glb.stem.removeprefix("SM_"))
ue.log("GIANTS done")
