"""Import the meshes of build_veil.py.

Run with the editor closed:
  UnrealEditor-Cmd Duck.uproject -run=pythonscript -script="Tools/unreal/import_veil.py"
"""
import json
import sys
from pathlib import Path

import unreal as ue

PROJECT = Path(ue.Paths.convert_relative_path_to_full(ue.Paths.project_dir()))
sys.path.insert(0, str(PROJECT / "Tools" / "unreal"))
from import_sanctum import import_mesh  # noqa: E402

PARTS = ("Waist", "Chest", "NeckLow", "NeckMid", "NeckTop", "Head", "Jaw", "Hand", "Foot", "Dial", "Sun", "Moon", "SignSun", "SignMoon",
         *(part + side for side in ("Day", "Night") for part in ("GownUp", "GownLow", "Plume", "Ribbon", "RibbonEnd", "ArmUpper", "ArmLower")))
INSTANCES = "/Game/Duck/Materials/Instances"
DETAIL = dict(DetailUVScale=2., DetailAlbedoStrength=.10, DetailNormalStrength=.15, DetailRoughnessStrength=.2)


def build_materials():
    library = ue.MaterialEditingLibrary
    parent = ue.load_asset("/Game/Duck/Materials/M_DuckStylized")
    colors = json.loads((PROJECT / "AssetsStaging/Meshes/veil_palette.json").read_text())
    for name, look in colors.items():
        path = f"{INSTANCES}/MI_{name}"
        mi = ue.load_asset(path) if ue.EditorAssetLibrary.does_asset_exist(path) else ue.AssetToolsHelpers.get_asset_tools().create_asset(
            "MI_" + name, INSTANCES, ue.MaterialInstanceConstant, ue.MaterialInstanceConstantFactoryNew())
        library.set_material_instance_parent(mi, parent)
        for key, value in dict(DETAIL, **look).items():
            if isinstance(value, list):
                library.set_material_instance_vector_parameter_value(mi, key, ue.LinearColor(*value, 1))
            else:
                library.set_material_instance_scalar_parameter_value(mi, key, value)
        library.update_material_instance(mi)
        if not ue.EditorAssetLibrary.save_loaded_asset(mi, False):
            raise RuntimeError(f"Could not save MI_{name}")
    return len(colors)


ue.log(f"VEIL materials {build_materials()}")
for part in PARTS:
    import_mesh("Veil_" + part)
    mesh = ue.load_asset(f"/Game/Duck/Meshes/SM_Veil_{part}")
    body = mesh.get_editor_property("body_setup")
    if body:
        body.set_editor_property("agg_geom", ue.KAggregateGeom())
    if not ue.EditorAssetLibrary.save_loaded_asset(mesh, False):
        raise RuntimeError(f"Could not save SM_Veil_{part}")
    box = mesh.get_bounding_box()
    ue.log(f"VEIL {part} tris {mesh.get_num_triangles(0)} min {box.min.to_tuple()} max {box.max.to_tuple()}")
