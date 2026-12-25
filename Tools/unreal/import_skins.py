"""Import the champion skins built by Tools/blender/skins. Safe to re-run; DUCK_SKINS="Id Id" limits it to those skins.

    UnrealEditor-Cmd <Duck.uproject> -ExecutePythonScript=<this file> -unattended -nullrhi -nosplash

-run=pythonscript does not work: StaticMeshEditorSubsystem does not exist in a commandlet.
"""
import json
import os
from pathlib import Path
import runpy

import unreal as ue

ROOT = Path(ue.Paths.convert_relative_path_to_full(ue.Paths.project_dir()))
SRC = ROOT / "AssetsStaging/Meshes"
UI = ROOT / "AssetsStaging/Textures/UI"
MATERIALS = "/Game/Duck/Materials/Skins"
assets = ue.EditorAssetLibrary
mel = ue.MaterialEditingLibrary
import_glb = runpy.run_path(str(ROOT / "Tools/unreal/import_sanctum.py"))["import_glb"]
pack = runpy.run_path(str(ROOT / "Tools/unreal/import_new_heroes_pack.py"))


def weapon_parents():
    """Weapon repaints inherit from the instance the weapons already wear."""
    parents = {}
    for weapon in pack["WEAPONS"]:
        mesh = assets.load_asset(f"/Game/Duck/Meshes/SM_Weapon_{weapon}")
        for i, slot in enumerate(mesh.static_materials):
            parents.setdefault(str(slot.get_editor_property("imported_material_slot_name")), mesh.get_material(i))
    return parents


def make_finish(skin_id, slot, spec, parent):
    name = f"MI_Skin_{skin_id}_{slot.removeprefix('M_')}"
    path = f"{MATERIALS}/{name}"
    if assets.does_asset_exist(path):
        mi = assets.load_asset(path)
    else:
        mi = ue.AssetToolsHelpers.get_asset_tools().create_asset(
            name, MATERIALS, ue.MaterialInstanceConstant, ue.MaterialInstanceConstantFactoryNew())
    mel.set_material_instance_parent(mi, parent)
    color = ue.LinearColor(*spec["color"], 1.0)
    for param in ("BaseColor", "AccentColor", "EmissiveColor"):
        if not mel.set_material_instance_vector_parameter_value(mi, param, color):
            raise RuntimeError(f"{path} missing {param}")
    for param, value in {
            "Metallic": spec["metallic"], "Roughness": spec["roughness"], "EmissiveIntensity": spec["emissive"],
            "DetailAlbedoStrength": 0., "DetailNormalStrength": 0., "DetailRoughnessStrength": 0.}.items():
        if not mel.set_material_instance_scalar_parameter_value(mi, param, value):
            raise RuntimeError(f"{path} missing {param}")
    if "HitFlash" not in map(str, mel.get_scalar_parameter_names(mi)):
        raise RuntimeError(f"{path} has no HitFlash")
    mel.update_material_instance(mi)
    pack["save_asset"](mi)
    return mi


def import_skin(skin_id, body_parent, weapon_parent):
    palette = json.loads((SRC / f"Skins/{skin_id}.json").read_text())
    name = f"DuckSkin_{skin_id}"
    glb = pack["read_glb_info_cm"](SRC / f"SM_{name}.glb")
    finishes = {slot: make_finish(skin_id, slot, spec, weapon_parent[slot] if slot.startswith("M_Wep") else body_parent)
                for slot, spec in palette.items()}
    # A repaint that was dropped from the skin must not stay behind: the game finds these by name.
    prefix = f"MI_Skin_{skin_id}_"
    keep = {mi.get_name() for mi in finishes.values()}

    mesh = import_glb(name)
    editor = ue.get_editor_subsystem(ue.StaticMeshEditorSubsystem)
    if editor.get_simple_collision_count(mesh):
        editor.remove_collisions(mesh)
    slots = []
    for i, slot in enumerate(mesh.static_materials):
        key = str(slot.get_editor_property("imported_material_slot_name"))
        mesh.set_material(i, finishes[key])
        if mesh.get_material(i) != finishes[key]:
            raise RuntimeError(f"{name} failed to assign {key}")
        slots.append(key)
    if sorted(slots) != sorted(glb["materials"]):
        raise RuntimeError(f"{name} slots {slots}, GLB has {glb['materials']}")
    box = mesh.get_bounding_box()
    size = box.max - box.min
    got = (size.x, size.y, size.z, box.min.z)
    if any(abs(a - e) > .25 for a, e in zip(got, (*glb["size_cm"], glb["z_min_cm"]))):
        raise RuntimeError(f"{name} bounds {got}, GLB has {glb}")
    if editor.get_simple_collision_count(mesh) or not editor.get_num_uv_channels(mesh, 0):
        raise RuntimeError(f"{name} has collision or no UVs")
    pack["save_asset"](mesh)
    for path in assets.list_assets(MATERIALS, recursive=False):
        asset = path.rsplit(".", 1)[-1]
        if asset.startswith(prefix) and asset not in keep and not assets.delete_asset(path):
            raise RuntimeError(f"Could not delete stale {path}")
    portrait = UI / f"T_UI_Skin_{skin_id}.png"
    if portrait.is_file():
        pack["import_textures"]([portrait], pack["UI_FOLDER"])
        pack["verify_texture"](f"{pack['UI_FOLDER']}/{portrait.stem}", 512, 512)
    else:
        ue.log_warning(f"DUCK_SKIN {skin_id} has no portrait yet")
    ue.log(f"DUCK_SKIN {skin_id} ok, {[round(v, 1) for v in got]} cm, slots {slots}, "
           f"repaints {sorted(set(palette) - set(slots))}, portrait {portrait.is_file()}")


def main():
    wanted = os.environ.get("DUCK_SKINS", "").replace(",", " ").split()
    ids = wanted or sorted(p.stem for p in (SRC / "Skins").glob("*.json"))
    body_parent = assets.load_asset(pack["MASTER_MATERIAL_PATH"])
    weapon_parent = weapon_parents()
    failed = []
    for skin_id in ids:
        try:
            import_skin(skin_id, body_parent, weapon_parent)
        except Exception as error:
            failed.append(skin_id)
            ue.log_error(f"DUCK_SKIN {skin_id} FAILED: {error!r}")
    ue.log(f"DUCK_SKINS_DONE {len(ids) - len(failed)}/{len(ids)}")
    if failed:
        raise RuntimeError(f"Skins failed: {failed}")


main()
