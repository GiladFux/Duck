"""Import just the five portrait bodies in Unreal Editor, outside PIE."""
import json
from pathlib import Path
import runpy

import unreal as ue


def save(asset):
    if not ue.EditorAssetLibrary.save_loaded_asset(asset, False):
        raise RuntimeError(f"Could not save {asset.get_path_name()}")


def make_finish(slot, spec, parent):
    # Keep these separate from the materials on the shared limbs and fallback body.
    folder = "/Game/Duck/Materials/Instances"
    name = "MI_Portrait_" + slot.removeprefix("M_")
    path = f"{folder}/{name}"
    assets = ue.EditorAssetLibrary
    if assets.does_asset_exist(path):
        mi = assets.load_asset(path)
    else:
        mi = ue.AssetToolsHelpers.get_asset_tools().create_asset(
            name, folder, ue.MaterialInstanceConstant, ue.MaterialInstanceConstantFactoryNew())
    mel = ue.MaterialEditingLibrary
    mel.set_material_instance_parent(mi, parent)
    color = ue.LinearColor(*spec["color"], 1.0)
    for param in ("BaseColor", "AccentColor", "EmissiveColor"):
        if not mel.set_material_instance_vector_parameter_value(mi, param, color):
            raise RuntimeError(f"{path} missing {param}")
    scalars = {
        "Metallic": spec["metallic"], "Roughness": spec["roughness"],
        "EmissiveIntensity": spec["emissive"],
        "DetailAlbedoStrength": 0., "DetailNormalStrength": 0., "DetailRoughnessStrength": 0.,
    }
    for param, value in scalars.items():
        if not mel.set_material_instance_scalar_parameter_value(mi, param, value):
            raise RuntimeError(f"{path} missing {param}")
    mel.update_material_instance(mi)
    save(mi)
    return mi


def import_bodies():
    if ue.get_editor_subsystem(ue.LevelEditorSubsystem).is_in_play_in_editor():
        raise RuntimeError("Stop PIE before importing hero bodies")
    root = Path(ue.Paths.convert_relative_path_to_full(ue.Paths.project_dir()))
    src = root / "AssetsStaging/Meshes"
    palette = json.loads((src / "hero_palette.json").read_text())
    names = ["DuckHero_" + hero for hero in ("Aegis", "Strider", "PyreSeer", "UmbraBlade", "VerdantWarden")]
    for name in names:
        if not (src / f"SM_{name}.glb").is_file():
            raise FileNotFoundError(name)
    import_glb = runpy.run_path(str(root / "Tools/unreal/import_sanctum.py"))["import_glb"]
    parent = ue.EditorAssetLibrary.load_asset("/Game/Duck/Materials/M_DuckStylized")
    editor = ue.get_editor_subsystem(ue.StaticMeshEditorSubsystem)
    finishes = {}
    report = {}
    for name in names:
        mesh = import_glb(name)
        if editor.get_simple_collision_count(mesh):
            editor.remove_collisions(mesh)
        collision = editor.get_simple_collision_count(mesh)
        lods = editor.get_lod_count(mesh)
        uv = editor.get_num_uv_channels(mesh, 0)
        box = mesh.get_bounding_box()
        size = box.max - box.min
        # The body shares the foot pivot with the articulated rig and sits above its feet.
        if not (0 <= box.min.z < 40 and 120 < box.max.z < 205 and
                45 < size.x < 160 and 45 < size.y < 180 and box.min.y < 0 < box.max.y):
            raise RuntimeError(f"{name} unexpected bounds (cm) {box}")
        if collision != 0 or lods < 1 or uv < 1 or not mesh.static_materials:
            raise RuntimeError(f"{name} invalid mesh {collision=} {lods=} {uv=}")
        slots = []
        for index, slot in enumerate(mesh.static_materials):
            key = str(slot.get_editor_property("imported_material_slot_name"))
            if key not in finishes:
                finishes[key] = make_finish(key, palette[key], parent)
            mesh.set_material(index, finishes[key])
            if mesh.get_material(index) != finishes[key]:
                raise RuntimeError(f"{name} failed to assign {key}")
            slots.append(key)
        save(mesh)
        report[name] = dict(bounds=str(box), lods=lods, uv=uv, collision=collision, slots=slots)
    return report


ue.log("DUCK_HERO_IMPORT " + json.dumps(import_bodies()))
