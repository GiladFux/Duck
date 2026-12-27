"""Import the meshes of build_place_props.py: materials, collision, simpler versions for far away.

  UnrealEditor-Cmd <full path>/Duck.uproject -ExecutePythonScript="<full path>/Tools/unreal/import_place_props.py [stage number or name without SM_ ...]" -unattended -RenderOffscreen
(-run=pythonscript has no editor subsystems, and the collision of single slots and the simpler versions need one.)
"""
import sys
from pathlib import Path

import unreal as ue

PROJECT = Path(ue.Paths.convert_relative_path_to_full(ue.Paths.project_dir()))
sys.path.insert(0, str(PROJECT / "Tools" / "unreal"))
sys.dont_write_bytecode = True
from import_campaign_assets import _make_capsule, import_glb  # noqa: E402

ASSETS, MEL = ue.EditorAssetLibrary, ue.MaterialEditingLibrary
MATERIALS = "/Game/Duck/Materials"
OWN = f"{MATERIALS}/Places"
WEATHERED, WIND = f"{MATERIALS}/Highlands/M_Weathered", f"{MATERIALS}/M_FieldWind"
LEAVES = {"Fern", "Amber", "Russet", "Honey", "Pine", "Sage", "Ivy", "IvyLight", "FrostPine", "LilyLeaf", "Blossom", "BlossomLight", "Hedge", "HedgeLight"}

# Only what the maps did not have yet. (texture scan, tile size, tint, relief, gloss, metal), or a leaf's (shade, sun, height, travel)
SURFACES = {
    "CutWood": ("japanese_cedar_bark", 150, (5.2, 4.1, 2.6), .35, .05, 0.),
    "Canvas": ("rock_face_03", 90, (2.5, 2.1, 1.45), .22, .2, 0.),
    "CanvasDark": ("rock_face_03", 90, (1.5, .42, .3), .22, .2, 0.),
    "ToadCap": ("rock_face_03", 60, (2.6, .34, .14), .15, -.3, 0.),
    "ToadStem": ("rock_face_03", 60, (3.2, 3.1, 2.7), .2, 0., 0.),
    "Berry": ("rock_face_03", 60, (2.1, .12, .16), .1, -.4, 0.),
    "PaleBark": ("japanese_cedar_bark", 210, (3.9, 4.3, 5.6), .7, 0., 0.),
    "Bone": ("rock_face_03", 160, (3.1, 2.7, 2.05), .45, 0., 0.),
    "BoneDark": ("rock_face_03", 160, (1.9, 1.5, 1.05), .55, .05, 0.),
    "OldWood": ("japanese_cedar_bark", 170, (1.7, 1.35, 1.15), .5, .05, 0.),
    "Iron": ("rock_face_03", 110, (.3, .35, .48), .35, -.2, .7),
    "SpireStone": ("rock_face_03", 210, (.52, .48, .76), .7, -.15, 0.),
    "BlackWater": ("rock_face_03", 400, (.05, .06, .13), .05, -.6, 0.),
    "Char": ("japanese_cedar_bark", 120, (.4, .4, .42), .9, .1, 0.),
}
FOLIAGE = {
    "Fern": ((.016, .05, .01), (.15, .27, .05), 190, 9),
    # Taller than 2 m the leaf material cuts gaps into a crown. These crowns are drawn leaf by leaf, so they stay below
    "LilyLeaf": ((.008, .035, .04), (.07, .19, .19), 190, 6),
    "Blossom": ((.09, .035, .2), (.5, .25, .82), 195, 6),
    "Hedge": ((.008, .022, .018), (.05, .1, .055), 190, 3),
    "HedgeLight": ((.03, .02, .045), (.1, .065, .15), 190, 3),
    "BlossomLight": ((.3, .15, .5), (.85, .62, 1.), 195, 6),
}
GEMS = {
    "MoonGem": dict(DeepColor=(.13, .045, .4), RimColor=(.7, .5, 1.), CrackColor=(.82, .66, 1.), RoughnessMin=.14, TileCM=170, EmissiveStrength=.5),
}

EXACT, NONE = "exact", "none"
# Exact: what is seen is what one bumps into, leaves excepted. None: walk through it. A list: capsules (centre, radius, length).
PROPS = {
    1: {
        "FallenLog": EXACT, "TreeStump": EXACT, "FernClump": NONE, "ToadstoolRing": NONE, "RuinWall": EXACT,
        "BerryBush": [((0, 0, 45), 62, 20), ((48, 15, 35), 38, 10), ((-50, -10, 38), 38, 10)],
        "RuinColumnBroken": EXACT, "RuinColumnFallen": EXACT, "StandingStone": EXACT, "CampTent": EXACT, "CampFire": EXACT,
    },
    2: {
        "IceShards": EXACT, "SnowLog": EXACT, "StoneCairn": EXACT, "FrozenBoat": EXACT, "FrostWall": EXACT,
        "SnowBush": [((0, 0, 30), 46, 15), ((35, 14, 25), 30, 5), ((-34, -16, 25), 30, 5)],
    },
    3: {
        "MoonCrystals": EXACT, "MoonWall": EXACT, "MoonColumnBroken": EXACT, "MoonLily": NONE,
        "PaleTree": [((4, 2, 70), 36, 150), ((-8, -6, 240), 27, 220)],
    },
    4: {
        "ObsidianShards": EXACT, "EmberVine": NONE, "ForgeWall": EXACT, "BeastRibs": EXACT, "ForgeAnvil": EXACT,
        "CharredTree": [((12, 2, 80), 44, 150), ((10, -8, 250), 31, 220)],
    },
    5: {
        "SpireHedge": EXACT, "SpireStatue": EXACT, "SpireRubble": EXACT, "SpireWallBroken": EXACT, "SpireFountain": EXACT, "SpireCrates": EXACT,
    },
}
library = ue.get_editor_subsystem(ue.StaticMeshEditorSubsystem)


def save(asset):
    if not ASSETS.save_loaded_asset(asset, False):
        raise RuntimeError(f"Could not save {asset.get_path_name()}")


def instance(name, parent, **values):
    path = f"{OWN}/MI_{name}"
    mi = ue.load_asset(path) if ASSETS.does_asset_exist(path) else ue.AssetToolsHelpers.get_asset_tools().create_asset(
        f"MI_{name}", OWN, ue.MaterialInstanceConstant, ue.MaterialInstanceConstantFactoryNew())
    MEL.set_material_instance_parent(mi, ue.load_asset(parent))
    for key, value in values.items():
        if isinstance(value, tuple):
            ok = MEL.set_material_instance_vector_parameter_value(mi, key, ue.LinearColor(*value, 1))
        elif isinstance(value, str):
            ok = MEL.set_material_instance_texture_parameter_value(mi, key, ue.load_asset(value))
        else:
            ok = MEL.set_material_instance_scalar_parameter_value(mi, key, float(value))
        if not ok:
            raise ValueError((name, key, value))
    MEL.update_material_instance(mi)
    save(mi)
    return mi


def material(slot):
    # The body inside a hedge looks like its leaves, but one bumps into it
    slot = slot.removesuffix("Core")
    if slot in SURFACES:
        scan, tile, tint, relief, gloss, metal = SURFACES[slot]
        maps = {f"{k}Map": f"/Game/Duck/Textures/Highlands/T_{scan}_{k}" for k in ("Color", "Normal", "Rough")}
        return instance(slot, WEATHERED, TileCM=tile, Tint=tint, Strength=relief, FinishBias=gloss, Metal=metal, **maps)
    if slot in FOLIAGE:
        shade, sun, height, travel = FOLIAGE[slot]
        return instance(slot, WIND, BaseColor=shade, AccentColor=sun, TipHeight=height, TravelCM=travel)
    if slot in GEMS:
        return instance(slot, f"{MATERIALS}/Campaign/M_GlacierIce", **GEMS[slot])
    for folder in ("Highlands", "Campaign", "Instances"):
        path = f"{MATERIALS}/{folder}/MI_{slot}"
        if ASSETS.does_asset_exist(path):
            return ue.load_asset(path)
    raise RuntimeError(f"No material for slot {slot}")


def prop(name, solid, made):
    # An import over an old mesh keeps slots that are gone
    if ASSETS.does_asset_exist(f"/Game/Duck/Meshes/SM_{name}"):
        ASSETS.delete_asset(f"/Game/Duck/Meshes/SM_{name}")
    mesh = import_glb(name)
    slots = [str(s.get_editor_property("imported_material_slot_name")).removeprefix("M_") for s in mesh.static_materials]
    for i, slot in enumerate(slots):
        made[slot] = made.get(slot) or material(slot)
        mesh.set_material(i, made[slot])
    triangles = mesh.get_num_triangles(0)
    if triangles > 1500:
        steps = ((1., 1.), (.5, .28), (.2, .11))
        options = ue.StaticMeshReductionOptions(auto_compute_lod_screen_size=False,
            reduction_settings=[ue.StaticMeshReductionSettings(share, size) for share, size in steps])
        if library.set_lods(mesh, options) != len(steps):
            raise RuntimeError(f"No simpler versions of {name}")
    body = mesh.get_editor_property("body_setup")
    shapes = ue.KAggregateGeom()
    if isinstance(solid, list):
        shapes.set_editor_property("sphyl_elems", [_make_capsule(*c) for c in solid])
    body.set_editor_property("agg_geom", shapes)
    library.set_collision_complexity(mesh, ue.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE if solid == EXACT else ue.CollisionTraceFlag.CTF_USE_DEFAULT)
    for section, slot in enumerate(slots):
        library.enable_section_collision(mesh, solid == EXACT and slot not in LEAVES, 0, section)
    save(mesh)
    return triangles


def check(name, solid):
    """Read back what was saved."""
    mesh = ue.load_asset(f"/Game/Duck/Meshes/SM_{name}")
    box = mesh.get_bounding_box()
    low, high = ([round(getattr(v, k)) for k in "xyz"] for v in (box.min, box.max))
    bound = [s.material_interface.get_name() if s.material_interface else "NONE" for s in mesh.static_materials]
    if not -40 <= low[2] <= -5 or not all(b.startswith("MI_") for b in bound):
        raise RuntimeError(f"{name}: foot {low[2]}, materials {bound}")
    flag = mesh.get_editor_property("body_setup").get_editor_property("collision_trace_flag")
    solid_slots = [str(s.get_editor_property("imported_material_slot_name"))[2:] for i, s in enumerate(mesh.static_materials) if library.is_section_collision_enabled(mesh, 0, i)]
    simple = library.get_simple_collision_count(mesh)
    if solid == EXACT and (flag != ue.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE or not solid_slots) or isinstance(solid, list) and simple != len(solid) or solid == NONE and (simple or solid_slots):
        raise RuntimeError(f"{name}: collision {flag} {simple} {solid_slots}")
    ue.log(f"PLACE PROP {name} {low} {high} tris {[mesh.get_num_triangles(i) for i in range(mesh.get_num_lods())]} {bound} "
           f"{'exact ' + str(solid_slots) if solid == EXACT else f'{simple} shapes'}")


def main():
    wanted, made = sys.argv[1:], {}
    chosen = {n: s for stage, names in PROPS.items() for n, s in names.items() if not wanted or str(stage) in wanted or n in wanted}
    for name, solid in chosen.items():
        prop(name, solid, made)
    for name, solid in chosen.items():
        check(name, solid)
    ue.log(f"PLACE PROPS DONE {len(chosen)}")


main()
