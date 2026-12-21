"""Idempotent Unreal 5.9 importer for the Duck New Heroes visual asset pack.

Run outside PIE via unreal-mcp (editor_toolset.toolsets.python_scripting.PythonScriptingTools.execute_python):
    import runpy
    runpy.run_path("/home/gilad/Projects/Duck/Tools/unreal/import_new_heroes_pack.py", run_name="duck_import")["run_all"]()

Imports and saves into /Game/Duck/:
  1. 5 Hero Bodies (SM_DuckHero_{Aegis,Strider,PyreSeer,UmbraBlade,VerdantWarden})
     via Tools/unreal/import_hero_bodies.py + hero_palette.json -> MI_Portrait_* (parent M_DuckStylized).
  2. 5 Redesigned Signature Weapons (SM_Weapon_{ThundercladBlade,StarforgedCarbine,SolarStaff,VoidfangEdge,GroveHalberd})
     via Tools/unreal/import_sanctum.py:import_glb, zero collision, non-Nanite, bound to MI_Wep*.
  3. 5x5 Ability Emblem Atlas (T_AbilityEmblems, 1280x1280) + 20 new Skill Icons (T_Icon_Skill_*, 256x256)
     via Tools/unreal/import_duck_icons.py:import_sources.
  4. 5 Studio Hero Portraits (T_UI_Portrait_{Hero}, 512x512) -> /Game/Duck/Textures/UI/.
"""
import json
from pathlib import Path
import runpy
import struct

import unreal as ue


HEROES = ("Aegis", "Strider", "PyreSeer", "UmbraBlade", "VerdantWarden")
WEAPONS = ("ThundercladBlade", "StarforgedCarbine", "SolarStaff", "VoidfangEdge", "GroveHalberd")
NEW_SKILL_ICONS = (
    "T_Icon_Skill_CausticMortar",
    "T_Icon_Skill_DeadeyeMark",
    "T_Icon_Skill_EpidemicBloom",
    "T_Icon_Skill_EviscerateOmnislash",
    "T_Icon_Skill_FeralSporeLeap",
    "T_Icon_Skill_IonAscent",
    "T_Icon_Skill_OverdrivePilebunker",
    "T_Icon_Skill_PhantomChainDash",
    "T_Icon_Skill_ReapersReave",
    "T_Icon_Skill_RicochetGlaive",
    "T_Icon_Skill_RocketKnuckle",
    "T_Icon_Skill_Scatterburst",
    "T_Icon_Skill_SingularityWell",
    "T_Icon_Skill_SmokebombVanish",
    "T_Icon_Skill_StarfallCataclysm",
    "T_Icon_Skill_TetherHook",
    "T_Icon_Skill_ThunderPylon",
    "T_Icon_Skill_TriStarSalvo",
    "T_Icon_Skill_VenomSporeVolley",
    "T_Icon_Skill_WhirlingScythe",
)

MASTER_MATERIAL_PATH = "/Game/Duck/Materials/M_DuckStylized"
MI_FOLDER = "/Game/Duck/Materials/Instances"
MESH_FOLDER = "/Game/Duck/Meshes"
ICON_FOLDER = "/Game/Duck/Textures/Icons"
UI_FOLDER = "/Game/Duck/Textures/UI"

UI_TEXTURE_SETTINGS = {
    "compression_settings": ue.TextureCompressionSettings.TC_EDITOR_ICON,
    "lod_group": ue.TextureGroup.TEXTUREGROUP_UI,
    "mip_gen_settings": ue.TextureMipGenSettings.TMGS_NO_MIPMAPS,
    "compression_no_alpha": False,
    "srgb": True,
}


def project_root() -> Path:
    return Path(ue.Paths.convert_relative_path_to_full(ue.Paths.project_dir()))


def assert_outside_pie() -> None:
    if ue.get_editor_subsystem(ue.LevelEditorSubsystem).is_in_play_in_editor():
        raise RuntimeError("Stop PIE before running import_new_heroes_pack.py")


def save_asset(asset) -> None:
    if not ue.EditorAssetLibrary.save_loaded_asset(asset, False):
        raise RuntimeError(f"Could not save {asset.get_path_name()}")


def package_uasset_path(game_path: str) -> Path:
    rel = game_path.removeprefix("/Game/")
    return project_root() / "Content" / f"{rel}.uasset"


def read_glb_info_cm(glb_path: Path) -> dict:
    """Parse GLB JSON chunk for material names and expected UE cm bounds (100x Blender meters)."""
    with glb_path.open("rb") as f:
        magic, _version, _length = struct.unpack("<4sII", f.read(12))
        if magic != b"glTF":
            raise RuntimeError(f"Invalid GLB header: {glb_path}")
        chunk_len, chunk_type = struct.unpack("<I4s", f.read(8))
        if chunk_type != b"JSON":
            raise RuntimeError(f"Missing JSON chunk in GLB: {glb_path}")
        gltf = json.loads(f.read(chunk_len).decode("utf-8"))

    mats = [m.get("name", "") for m in gltf.get("materials", [])]
    pos_accessors = set()
    for mesh in gltf.get("meshes", []):
        for prim in mesh.get("primitives", []):
            attrs = prim.get("attributes", {})
            if "POSITION" in attrs:
                pos_accessors.add(attrs["POSITION"])

    mins = [float("inf")] * 3
    maxs = [float("-inf")] * 3
    for idx in pos_accessors:
        acc = gltf["accessors"][idx]
        for i in range(3):
            mins[i] = min(mins[i], acc["min"][i])
            maxs[i] = max(maxs[i], acc["max"][i])

    # Blender (X, Y, Z) -> glTF (X, Z, -Y) -> UE cm (X*100, Y*100, Z*100).
    # glTF axis 0 = UE X, glTF axis 1 = UE Z, glTF axis 2 = UE +/-Y (extent matches size_y).
    return {
        "materials": mats,
        "size_cm": [
            round((maxs[0] - mins[0]) * 100.0, 2),
            round((maxs[2] - mins[2]) * 100.0, 2),
            round((maxs[1] - mins[1]) * 100.0, 2),
        ],
        "z_min_cm": round(mins[1] * 100.0, 2),
        "z_max_cm": round(maxs[1] * 100.0, 2),
    }


def ensure_weapon_mi(slot_name: str, palette: dict, parent):
    """Return existing MI_Wep* asset, or create it from weapon_palette.json parented to M_DuckStylized."""
    mi_name = "MI_" + slot_name.removeprefix("M_")
    mi_path = f"{MI_FOLDER}/{mi_name}"
    eal = ue.EditorAssetLibrary
    if eal.does_asset_exist(mi_path):
        mi = eal.load_asset(mi_path)
        if not mi:
            raise RuntimeError(f"Failed to load existing material instance {mi_path}")
        return mi, False

    if slot_name not in palette:
        raise KeyError(f"Weapon material slot {slot_name} missing from {mi_path} and weapon_palette.json")

    spec = palette[slot_name]
    mi = ue.AssetToolsHelpers.get_asset_tools().create_asset(
        mi_name, MI_FOLDER, ue.MaterialInstanceConstant, ue.MaterialInstanceConstantFactoryNew()
    )
    mel = ue.MaterialEditingLibrary
    mel.set_material_instance_parent(mi, parent)
    color = ue.LinearColor(*spec["color"], 1.0)
    for param in ("BaseColor", "AccentColor", "EmissiveColor"):
        if not mel.set_material_instance_vector_parameter_value(mi, param, color):
            raise RuntimeError(f"{mi_path} missing {param}")
    scalars = {
        "Metallic": spec["metallic"],
        "Roughness": spec["roughness"],
        "EmissiveIntensity": spec["emissive"],
        "DetailAlbedoStrength": 0.0,
        "DetailNormalStrength": 0.0,
        "DetailRoughnessStrength": 0.0,
    }
    for param, value in scalars.items():
        if not mel.set_material_instance_scalar_parameter_value(mi, param, value):
            raise RuntimeError(f"{mi_path} missing {param}")
    mel.update_material_instance(mi)
    save_asset(mi)
    return mi, True


def import_heroes() -> None:
    """Import all 5 hero bodies via the canonical Tools/unreal/import_hero_bodies.py script."""
    script = project_root() / "Tools/unreal/import_hero_bodies.py"
    runpy.run_path(str(script), run_name="duck_import_hero_bodies")


def import_weapons() -> dict:
    """Import all 5 redesigned signature weapons outside PIE."""
    root = project_root()
    src = root / "AssetsStaging/Meshes"
    palette = json.loads((src / "weapon_palette.json").read_text())
    import_glb = runpy.run_path(str(root / "Tools/unreal/import_sanctum.py"))["import_glb"]
    parent = ue.EditorAssetLibrary.load_asset(MASTER_MATERIAL_PATH)
    if not parent:
        raise RuntimeError(f"Missing master material {MASTER_MATERIAL_PATH}")
    sm_editor = ue.get_editor_subsystem(ue.StaticMeshEditorSubsystem)

    created_mis = []
    imported = {}
    for weapon in WEAPONS:
        asset_suffix = f"Weapon_{weapon}"
        glb = src / f"SM_{asset_suffix}.glb"
        if not glb.is_file():
            raise FileNotFoundError(glb)
        mesh = import_glb(asset_suffix)

        if sm_editor.get_simple_collision_count(mesh):
            sm_editor.remove_collisions(mesh)

        nanite = mesh.get_editor_property("nanite_settings")
        if nanite.get_editor_property("enabled"):
            nanite.set_editor_property("enabled", False)
            mesh.set_editor_property("nanite_settings", nanite)

        slots = []
        for idx, slot in enumerate(mesh.static_materials):
            key = str(slot.get_editor_property("imported_material_slot_name"))
            mi, created = ensure_weapon_mi(key, palette, parent)
            if created:
                created_mis.append(mi.get_path_name())
            mesh.set_material(idx, mi)
            if mesh.get_material(idx) != mi:
                raise RuntimeError(f"SM_{asset_suffix} failed to assign {key} -> {mi.get_path_name()}")
            slots.append(key)

        save_asset(mesh)
        imported[weapon] = slots

    return {"weapons": imported, "created_mis": created_mis}


def import_textures(sources: list[Path], destination: str) -> list[str]:
    """Import PNG textures into destination with exact Duck UI texture settings."""
    tasks = []
    for source in sources:
        if not source.is_file():
            raise FileNotFoundError(source)
        task = ue.AssetImportTask()
        task.filename = str(source)
        task.destination_path = destination
        task.destination_name = source.stem
        task.automated = True
        task.replace_existing = True
        task.save = False
        tasks.append(task)

    ue.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
    saved = []
    for source, task in zip(sources, tasks):
        expected = f"{destination}/{source.stem}.{source.stem}"
        objects = task.get_objects()
        if (
            len(objects) != 1
            or not isinstance(objects[0], ue.Texture2D)
            or objects[0].get_path_name() != expected
        ):
            raise RuntimeError(f"Expected a single Texture2D at {expected}, got {objects}")
        texture = objects[0]
        for key, value in UI_TEXTURE_SETTINGS.items():
            texture.set_editor_property(key, value)
        save_asset(texture)
        saved.append(expected)
    return saved


def import_ability_icons() -> int:
    """Import the 5x5 T_AbilityEmblems atlas and 20 new T_Icon_Skill_* icons via import_duck_icons.py."""
    root = project_root()
    icon_dir = root / "AssetsStaging/Textures/Icons"
    sources = [icon_dir / "T_AbilityEmblems.png"] + [icon_dir / f"{name}.png" for name in NEW_SKILL_ICONS]
    for src in sources:
        if not src.is_file():
            raise FileNotFoundError(src)
    import_sources = runpy.run_path(str(root / "Tools/unreal/import_duck_icons.py"))["import_sources"]
    return int(import_sources(sources))


def import_portraits() -> list[str]:
    """Reimport all 5 studio hero portraits at /Game/Duck/Textures/UI/T_UI_Portrait_*."""
    ui_dir = project_root() / "AssetsStaging/Textures/UI"
    sources = [ui_dir / f"T_UI_Portrait_{hero}.png" for hero in HEROES]
    return import_textures(sources, UI_FOLDER)


def verify_static_mesh(asset_name: str, expected_mi_prefix: str) -> dict:
    """Verify bounds (100x GLB meters), slots, parent M_DuckStylized + HitFlash, collision, Nanite, and .uasset."""
    game_path = f"{MESH_FOLDER}/{asset_name}"
    eal = ue.EditorAssetLibrary
    mel = ue.MaterialEditingLibrary
    sm_editor = ue.get_editor_subsystem(ue.StaticMeshEditorSubsystem)

    mesh = eal.load_asset(game_path)
    if not isinstance(mesh, ue.StaticMesh):
        raise RuntimeError(f"Missing StaticMesh: {game_path}")

    glb_info = read_glb_info_cm(project_root() / "AssetsStaging/Meshes" / f"{asset_name}.glb")
    box = mesh.get_bounding_box()
    size = box.max - box.min
    ue_size = [round(float(size.x), 2), round(float(size.y), 2), round(float(size.z), 2)]
    ue_min = [round(float(box.min.x), 2), round(float(box.min.y), 2), round(float(box.min.z), 2)]
    ue_max = [round(float(box.max.x), 2), round(float(box.max.y), 2), round(float(box.max.z), 2)]

    # Verify 100x GLB scale match on all 3 axes (within 0.25 cm for float32/quantization).
    for axis, (got, exp) in enumerate(zip(ue_size, glb_info["size_cm"])):
        if abs(got - exp) > 0.25:
            raise RuntimeError(f"{asset_name} axis {axis} size mismatch: UE={ue_size} vs GLB*100={glb_info['size_cm']}")
    if abs(ue_min[2] - glb_info["z_min_cm"]) > 0.25 or abs(ue_max[2] - glb_info["z_max_cm"]) > 0.25:
        raise RuntimeError(
            f"{asset_name} Z bounds mismatch: UE=[{ue_min[2]}, {ue_max[2]}] vs GLB*100=[{glb_info['z_min_cm']}, {glb_info['z_max_cm']}]"
        )

    collision = int(sm_editor.get_simple_collision_count(mesh))
    nanite_enabled = bool(mesh.get_editor_property("nanite_settings").get_editor_property("enabled"))
    lods = int(sm_editor.get_lod_count(mesh))
    uv_channels = int(sm_editor.get_num_uv_channels(mesh, 0))
    if collision != 0 or nanite_enabled or lods < 1 or uv_channels < 1:
        raise RuntimeError(
            f"{asset_name} invalid settings: collision={collision} nanite={nanite_enabled} lods={lods} uv={uv_channels}"
        )

    master = eal.load_asset(MASTER_MATERIAL_PATH)
    master_scalars = {str(n) for n in mel.get_scalar_parameter_names(master)}
    if "HitFlash" not in master_scalars:
        raise RuntimeError(f"{MASTER_MATERIAL_PATH} missing HitFlash scalar parameter")

    slots_report = []
    if len(mesh.static_materials) != len(glb_info["materials"]):
        raise RuntimeError(
            f"{asset_name} slot count mismatch: UE={len(mesh.static_materials)} vs GLB={len(glb_info['materials'])}"
        )
    for idx, slot in enumerate(mesh.static_materials):
        slot_name = str(slot.get_editor_property("imported_material_slot_name"))
        mat = mesh.get_material(idx)
        if mat is None:
            raise RuntimeError(f"{asset_name} slot {idx} ({slot_name}) has None material")
        mat_path = mat.get_path_name()
        if "WorldGridMaterial" in mat_path or not mat_path.startswith(f"{MI_FOLDER}/{expected_mi_prefix}"):
            raise RuntimeError(f"{asset_name} slot {idx} ({slot_name}) unexpected material: {mat_path}")
        parent = mat.get_editor_property("parent")
        if parent is None or parent.get_path_name() != f"{MASTER_MATERIAL_PATH}.M_DuckStylized":
            raise RuntimeError(f"{asset_name} slot {idx} ({slot_name}) parent mismatch: {parent}")
        mi_uasset = package_uasset_path(mat_path.split(".")[0])
        if not mi_uasset.is_file():
            raise RuntimeError(f"Missing saved MI on disk: {mi_uasset}")
        slots_report.append({"slot": slot_name, "mi": mat_path.split(".")[-1]})

    uasset = package_uasset_path(game_path)
    if not uasset.is_file():
        raise RuntimeError(f"Missing saved StaticMesh on disk: {uasset}")

    return {
        "asset": game_path,
        "min_cm": ue_min,
        "max_cm": ue_max,
        "size_cm": ue_size,
        "glb_size_cm": glb_info["size_cm"],
        "collision": collision,
        "nanite": nanite_enabled,
        "lods": lods,
        "uv": uv_channels,
        "slot_count": len(slots_report),
        "slots": slots_report,
        "hit_flash_ok": True,
        "uasset_bytes": uasset.stat().st_size,
    }


def verify_texture(game_path: str, expected_w: int, expected_h: int) -> dict:
    """Verify Texture2D size, UI flags, and saved .uasset on disk."""
    tex = ue.EditorAssetLibrary.load_asset(game_path)
    if not isinstance(tex, ue.Texture2D):
        raise RuntimeError(f"Missing Texture2D: {game_path}")
    w = int(tex.blueprint_get_size_x())
    h = int(tex.blueprint_get_size_y())
    if (w, h) != (expected_w, expected_h):
        raise RuntimeError(f"{game_path} size mismatch: got {w}x{h}, expected {expected_w}x{expected_h}")
    for key, expected_val in UI_TEXTURE_SETTINGS.items():
        actual_val = tex.get_editor_property(key)
        if actual_val != expected_val:
            raise RuntimeError(f"{game_path} property {key} mismatch: got {actual_val}, expected {expected_val}")
    uasset = package_uasset_path(game_path)
    if not uasset.is_file():
        raise RuntimeError(f"Missing saved Texture2D on disk: {uasset}")
    return {
        "asset": game_path,
        "size": [w, h],
        "compression": str(tex.get_editor_property("compression_settings")).split(".")[-1].split(":")[0],
        "lod_group": str(tex.get_editor_property("lod_group")).split(".")[-1].split(":")[0],
        "mip_gen": str(tex.get_editor_property("mip_gen_settings")).split(".")[-1].split(":")[0],
        "no_alpha": bool(tex.get_editor_property("compression_no_alpha")),
        "srgb": bool(tex.get_editor_property("srgb")),
        "uasset_bytes": uasset.stat().st_size,
    }


def verify_all() -> dict:
    heroes = {h: verify_static_mesh(f"SM_DuckHero_{h}", "MI_Portrait_") for h in HEROES}
    weapons = {w: verify_static_mesh(f"SM_Weapon_{w}", "MI_Wep") for w in WEAPONS}
    atlas = verify_texture(f"{ICON_FOLDER}/T_AbilityEmblems", 1280, 1280)
    skill_icons = {name: verify_texture(f"{ICON_FOLDER}/{name}", 256, 256) for name in NEW_SKILL_ICONS}
    portraits = {h: verify_texture(f"{UI_FOLDER}/T_UI_Portrait_{h}", 512, 512) for h in HEROES}
    return {
        "in_pie": bool(ue.get_editor_subsystem(ue.LevelEditorSubsystem).is_in_play_in_editor()),
        "heroes": heroes,
        "weapons": weapons,
        "atlas": atlas,
        "skill_icons_count": len(skill_icons),
        "skill_icons": skill_icons,
        "portraits": portraits,
    }


def run_all() -> dict:
    assert_outside_pie()
    import_heroes()
    weapon_import = import_weapons()
    icons_count = import_ability_icons()
    portraits_saved = import_portraits()
    report = verify_all()
    report["summary"] = {
        "heroes_imported": len(HEROES),
        "weapons_imported": len(WEAPONS),
        "weapon_mis_created": weapon_import["created_mis"],
        "ability_icons_imported": icons_count,
        "portraits_imported": len(portraits_saved),
    }
    ue.log("DUCK_NEW_HEROES_IMPORT_OK " + json.dumps(report["summary"]))
    return report


if __name__ == "__main__":
    ue.log("DUCK_NEW_HEROES_IMPORT " + json.dumps(run_all()))
