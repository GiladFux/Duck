"""Import the Cursed Trove, trial and rival models and the ping, emote and event icons. Safe to re-run.

    UnrealEditor-Cmd <Duck.uproject> -ExecutePythonScript=<this file> -unattended -nullrhi -nosplash \
        "-ini:EditorPerProjectUserSettings:[/Script/ModelContextProtocol.ModelContextProtocolSettings]:bAutoStartServer=False"

Sources come from Tools/blender/build_run_events.py and build_run_event_icons.py.
"""
from pathlib import Path
import runpy

import unreal as ue

ROOT = Path(ue.Paths.convert_relative_path_to_full(ue.Paths.project_dir()))
UI = ROOT / "AssetsStaging/Textures/UI"
MATERIALS = "/Game/Duck/Materials/Instances"
assets = ue.EditorAssetLibrary
mel = ue.MaterialEditingLibrary
import_glb = runpy.run_path(str(ROOT / "Tools/unreal/import_sanctum.py"))["import_glb"]
pack = runpy.run_path(str(ROOT / "Tools/unreal/import_new_heroes_pack.py"))

# color, metallic, roughness, emissive
FINISHES = {
    "TroveIron": ("34313F", .55, .46, 0.),
    "TroveGlow": ("7A1CFF", 0., .35, 2.),
    "TrialBronze": ("B9722E", .6, .36, 0.),
    "TrialGlow": ("FF9A0C", 0., .4, 1.9),
    "TotemGlow": ("22D9A0", 0., .4, 1.9),
}
# Collision boxes: center and size in cm. A hero slides past the horns, claws and coins.
MESHES = {
    "DuckCursedTrove": [((0, 0, 56), (148, 236, 112))],
    "DuckCursedTroveLid": [],
    "DuckTrialBell": [((0, 0, 7), (92, 200, 14)), ((0, -76, 95), (26, 26, 190)), ((0, 76, 95), (26, 26, 190)), ((0, 0, 112), (70, 70, 92))],
    "DuckTrialFeather": [],
    "DuckRivalSack": [],
    "DuckTotemPole": [((0, 0, 17), (148, 148, 34)), ((0, 0, 165), (92, 92, 270))],
}
ICONS = ([f"Ping_{k}" for k in ("Go", "Danger", "Loot", "Interact", "Help")]
         + [f"Emote_{k}" for k in ("Quack", "Wave", "Dance", "Laugh", "Cry", "Angry", "ThumbsUp", "Heart")]
         + [f"Event_{k}" for k in ("CursedTrove", "RivalDuck", "Trial")])


def finish(name, spec):
    color, metallic, roughness, emissive = spec
    path = f"{MATERIALS}/MI_{name}"
    mi = (assets.load_asset(path) if assets.does_asset_exist(path) else ue.AssetToolsHelpers.get_asset_tools().create_asset(
        f"MI_{name}", MATERIALS, ue.MaterialInstanceConstant, ue.MaterialInstanceConstantFactoryNew()))
    mel.set_material_instance_parent(mi, assets.load_asset(pack["MASTER_MATERIAL_PATH"]))
    tint = ue.LinearColor(*[(v / 255) ** 2.2 for v in bytes.fromhex(color)], 1)
    for param in ("BaseColor", "AccentColor", "EmissiveColor"):
        if not mel.set_material_instance_vector_parameter_value(mi, param, tint):
            raise RuntimeError(f"{path} missing {param}")
    for param, value in {"Metallic": metallic, "Roughness": roughness, "EmissiveIntensity": emissive, "DetailAlbedoStrength": 0.,
                         "DetailNormalStrength": 0., "DetailRoughnessStrength": 0.}.items():
        if not mel.set_material_instance_scalar_parameter_value(mi, param, value):
            raise RuntimeError(f"{path} missing {param}")
    mel.update_material_instance(mi)
    pack["save_asset"](mi)
    return mi


def import_model(name, boxes, finishes):
    path = f"/Game/Duck/Meshes/SM_{name}"
    # A reimport mixes up the slots when the materials changed, so the generated mesh is made anew.
    if assets.does_asset_exist(path) and not assets.delete_asset(path):
        raise RuntimeError(f"Could not replace {path}")
    glb = pack["read_glb_info_cm"](ROOT / f"AssetsStaging/Meshes/SM_{name}.glb")
    mesh = import_glb(name)
    slots = [str(slot.get_editor_property("imported_material_slot_name")) for slot in mesh.static_materials]
    if sorted(slots) != sorted(glb["materials"]):
        raise RuntimeError(f"{name} slots {slots}, GLB has {glb['materials']}")
    for index, slot in enumerate(slots):
        mesh.set_material(index, finishes[slot.removeprefix("M_")])
    editor = ue.get_editor_subsystem(ue.StaticMeshEditorSubsystem)
    editor.remove_collisions(mesh)
    if boxes:
        shape = ue.KAggregateGeom()
        shape.import_text("(BoxElems=(" + ",".join(
            f"(Center=(X={c[0]},Y={c[1]},Z={c[2]}),X={s[0]},Y={s[1]},Z={s[2]})" for c, s in boxes) + "))")
        mesh.get_editor_property("body_setup").set_editor_property("agg_geom", shape)
    if editor.get_simple_collision_count(mesh) != len(boxes):
        raise RuntimeError(f"{name} has {editor.get_simple_collision_count(mesh)} collision shapes, expected {len(boxes)}")
    box = mesh.get_bounding_box()
    size = box.max - box.min
    got = (size.x, size.y, size.z, box.min.z)
    if any(abs(a - e) > .25 for a, e in zip(got, (*glb["size_cm"], glb["z_min_cm"]))):
        raise RuntimeError(f"{name} bounds {got}, GLB has {glb}")
    pack["save_asset"](mesh)
    ue.log(f"DUCK_EVENT_ASSET SM_{name} ok, {mesh.get_num_triangles(0)} tris, slots {slots}, collision {len(boxes)}, "
           f"min {[round(v) for v in box.min.to_tuple()]}, max {[round(v) for v in box.max.to_tuple()]}")


def import_icons():
    names = [f"T_UI_{name}" for name in ICONS]
    pack["import_textures"]([UI / f"{name}.png" for name in names], pack["UI_FOLDER"])
    for name in names:
        texture = assets.load_asset(f"{pack['UI_FOLDER']}/{name}")
        # Drawn from 28 px up, so unlike the full-size portraits these need mips.
        texture.set_editor_property("mip_gen_settings", ue.TextureMipGenSettings.TMGS_SIMPLE_AVERAGE)
        texture.set_editor_property("never_stream", True)
        size = texture.blueprint_get_size_x(), texture.blueprint_get_size_y()
        if size != (256, 256):
            raise RuntimeError(f"{name} is {size}")
        pack["save_asset"](texture)
        ue.log(f"DUCK_EVENT_ASSET {name} ok, {size}")


if __name__ == "__main__":
    ready = {name: finish(name, spec) for name, spec in FINISHES.items()}
    ready["HavenPaint"] = assets.load_asset("/Game/Duck/Materials/Haven/MI_HavenPaint")
    for name, boxes in MESHES.items():
        import_model(name, boxes, ready)
    import_icons()
    ue.log(f"DUCK_EVENT_ASSETS_DONE {len(MESHES)} meshes, {len(ICONS)} icons")
