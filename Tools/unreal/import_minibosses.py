"""Import the meshes of build_minibosses.py and the sounds of generate_miniboss_sfx.py.

Run with the editor closed:
  UnrealEditor-Cmd Duck.uproject -run=pythonscript -script="Tools/unreal/import_minibosses.py"
"""
import json
import sys
from pathlib import Path

import unreal as ue

PROJECT = Path(ue.Paths.convert_relative_path_to_full(ue.Paths.project_dir()))
sys.path.insert(0, str(PROJECT / "Tools" / "unreal"))
from import_sanctum import import_mesh  # noqa: E402

PARTS = ("Body", "PartL1", "PartR1", "PartL2", "PartR2")
IDS = ("EmberscaleElder", "GlacierTortoise", "MoonbladeMantis", "ThunderToad")
MESHES = [f"Duck{name}_{part}" for name in IDS for part in PARTS] + ["DuckEmberscaleHusk", "DuckGlacierShell", "DuckToadTongue", "DuckToadTongueTip"]
SOUNDS = [f"{name}_{kind}" for name in IDS for kind in ("Cry", "Attack", "Special")]
INSTANCES = "/Game/Duck/Materials/Instances"
DETAIL = dict(DetailUVScale=2., DetailAlbedoStrength=.18, DetailNormalStrength=.32, DetailRoughnessStrength=.25)


def build_materials():
    library = ue.MaterialEditingLibrary
    parent = ue.load_asset("/Game/Duck/Materials/M_DuckStylized")
    colors = json.loads((PROJECT / "AssetsStaging/Meshes/miniboss_palette.json").read_text())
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


def drop_collision(name):
    mesh = ue.load_asset(f"/Game/Duck/Meshes/SM_{name}")
    body = mesh.get_editor_property("body_setup")
    if body:
        body.set_editor_property("agg_geom", ue.KAggregateGeom())
    if not ue.EditorAssetLibrary.save_loaded_asset(mesh, False):
        raise RuntimeError(f"Could not save SM_{name}")
    box = mesh.get_bounding_box()
    return f"lods {mesh.get_num_lods()} tris {mesh.get_num_triangles(0)} uvs {mesh.get_num_uv_channels(0) if hasattr(mesh, 'get_num_uv_channels') else '?'} min {box.min.to_tuple()} max {box.max.to_tuple()}"


def import_sounds():
    folder = "/Game/Duck/Audio"
    tasks = []
    for name in SOUNDS:
        wav = PROJECT / "AssetsStaging" / "Audio" / f"SFX_{name}.wav"
        if not wav.is_file():
            raise FileNotFoundError(wav)
        task = ue.AssetImportTask()
        task.filename = str(wav)
        task.destination_path = folder
        task.destination_name = f"SFX_{name}"
        task.replace_existing = True
        task.automated = True
        task.save = False
        tasks.append(task)
    ue.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
    for name in SOUNDS:
        wave = ue.load_asset(f"{folder}/SFX_{name}")
        if not isinstance(wave, ue.SoundWave):
            raise RuntimeError(f"No sound SFX_{name}")
        wave.set_editor_property("looping", False)
        if not ue.EditorAssetLibrary.save_loaded_asset(wave, False):
            raise RuntimeError(f"Could not save SFX_{name}")
    return len(SOUNDS)


ue.log(f"MINIBOSS materials {build_materials()}")
for asset in MESHES:
    import_mesh(asset)
    ue.log(f"MINIBOSS {asset} {drop_collision(asset)}")
if all((PROJECT / "AssetsStaging/Audio" / f"SFX_{name}.wav").is_file() for name in SOUNDS):
    ue.log(f"MINIBOSS sounds {import_sounds()}")
else:
    ue.log_warning("MINIBOSS sounds are not rendered yet, skipped")
