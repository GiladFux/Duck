"""
Procedural Stylized Low-Poly Asset Pack Generator for Duck (UE 5.9).

Run headlessly:
    blender --background --python Tools/blender/build_duck_assets.py

Outputs Unreal-ready .glb meshes (meters -> Unreal cm, +X forward, Z-up, pivot at base)
into AssetsStaging/Meshes/.
"""
import math
import os
import bpy
import bmesh
from mathutils import Vector, Euler

PROJECT_ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
OUT_DIR = os.path.join(PROJECT_ROOT, "AssetsStaging", "Meshes")
os.makedirs(OUT_DIR, exist_ok=True)


def clear_scene():
    bpy.ops.wm.read_factory_settings(use_empty=True)


def make_mat(name, rgba, roughness=0.55, metallic=0.0, emission=None, emission_strength=0.0):
    mat = bpy.data.materials.get(name)
    if mat is None:
        mat = bpy.data.materials.new(name=name)
    mat.use_nodes = True
    bsdf = mat.node_tree.nodes.get("Principled BSDF")
    if bsdf:
        bsdf.inputs["Base Color"].default_value = rgba
        bsdf.inputs["Roughness"].default_value = roughness
        bsdf.inputs["Metallic"].default_value = metallic
        if emission is not None and "Emission Color" in bsdf.inputs:
            bsdf.inputs["Emission Color"].default_value = emission
            bsdf.inputs["Emission Strength"].default_value = emission_strength
    return mat


def add_part(kind, location=(0, 0, 0), rotation=(0, 0, 0), scale=(1, 1, 1),
             mat=None, segments=12, rings=8, radius=1.0, depth=1.0, radius2=0.0,
             bevel=0.0, name="Part"):
    if kind == "cube":
        bpy.ops.mesh.primitive_cube_add(size=1.0, location=location, rotation=rotation)
    elif kind == "sphere":
        bpy.ops.mesh.primitive_uv_sphere_add(segments=segments, ring_count=rings, radius=radius, location=location, rotation=rotation)
    elif kind == "ico":
        bpy.ops.mesh.primitive_ico_sphere_add(subdivisions=2, radius=radius, location=location, rotation=rotation)
    elif kind == "cylinder":
        bpy.ops.mesh.primitive_cylinder_add(vertices=segments, radius=radius, depth=depth, location=location, rotation=rotation)
    elif kind == "cone":
        bpy.ops.mesh.primitive_cone_add(vertices=segments, radius1=radius, radius2=radius2, depth=depth, location=location, rotation=rotation)
    elif kind == "torus":
        bpy.ops.mesh.primitive_torus_add(major_segments=segments, minor_segments=8, major_radius=radius, minor_radius=depth, location=location, rotation=rotation)
    else:
        raise ValueError(f"Unknown primitive kind: {kind}")

    obj = bpy.context.active_object
    obj.name = name
    obj.scale = scale
    bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)

    if bevel > 0.0:
        mod = obj.modifiers.new(name="Bevel", type="BEVEL")
        mod.width = bevel
        mod.segments = 1
        bpy.ops.object.modifier_apply(modifier=mod.name)

    if mat is not None:
        if obj.data.materials:
            obj.data.materials[0] = mat
        else:
            obj.data.materials.append(mat)
    return obj


def join_and_export(parts, asset_name, shade_smooth=False):
    bpy.ops.object.select_all(action="DESELECT")
    for p in parts:
        p.select_set(True)
    bpy.context.view_layer.objects.active = parts[0]
    if len(parts) > 1:
        bpy.ops.object.join()
    obj = bpy.context.active_object
    obj.name = asset_name

    # Put pivot cleanly at (0, 0, min_z) so Unreal placement sits flush on the ground.
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    min_z = min((obj.matrix_world @ Vector(corner)).z for corner in obj.bound_box)
    for v in obj.data.vertices:
        v.co.z -= min_z
    obj.data.update()

    # Smart UV unwrap so stylized textures/lightmaps work out of the box.
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.uv.smart_project(angle_limit=math.radians(66.0), island_margin=0.02)
    bpy.ops.object.mode_set(mode="OBJECT")

    if shade_smooth:
        bpy.ops.object.shade_smooth()
    else:
        bpy.ops.object.shade_flat()

    out_path = os.path.join(OUT_DIR, f"{asset_name}.glb")
    bpy.ops.export_scene.gltf(
        filepath=out_path,
        export_format="GLB",
        use_selection=True,
        export_apply=True,
        export_yup=True,
    )
    print(f"[DuckAssets] Exported {out_path} ({len(obj.data.polygons)} tris/polys)")


# ---------------------------------------------------------------------------
# Asset Builders (All +X forward, Z-up, realistic game-scale in meters)
# ---------------------------------------------------------------------------

def build_duck_hero():
    clear_scene()
    m_feather = make_mat("M_FeatherYellow", (1.0, 0.80, 0.14, 1.0), roughness=0.5)
    m_beak = make_mat("M_BeakOrange", (0.98, 0.42, 0.06, 1.0), roughness=0.35)
    m_band = make_mat("M_HeroBand", (0.12, 0.65, 1.0, 1.0), roughness=0.35, emission=(0.1, 0.6, 1.0, 1.0), emission_strength=0.6)
    m_eye = make_mat("M_EyeDark", (0.04, 0.05, 0.07, 1.0), roughness=0.15)
    m_armor = make_mat("M_HeroArmor", (0.20, 0.24, 0.32, 1.0), roughness=0.35, metallic=0.6)

    parts = [
        # Torso
        add_part("sphere", (0.0, 0.0, 0.58), scale=(0.48, 0.38, 0.36), mat=m_feather, segments=14, rings=10),
        # Tail tuft
        add_part("cone", (-0.48, 0.0, 0.68), rotation=(0, -math.radians(58), 0), radius=0.16, depth=0.32, mat=m_feather, segments=8),
        # Head
        add_part("sphere", (0.20, 0.0, 1.05), scale=(0.30, 0.28, 0.28), mat=m_feather, segments=14, rings=10),
        # Head tuft feathers
        add_part("cone", (0.14, 0.0, 1.35), rotation=(0, -math.radians(25), 0), radius=0.07, depth=0.18, mat=m_feather, segments=6),
        # Beak (upper + lower)
        add_part("cube", (0.52, 0.0, 1.01), scale=(0.30, 0.24, 0.09), bevel=0.025, mat=m_beak),
        add_part("cube", (0.48, 0.0, 0.94), scale=(0.24, 0.20, 0.06), bevel=0.02, mat=m_beak),
        # Eyes
        add_part("sphere", (0.37, 0.16, 1.13), radius=0.055, mat=m_eye, segments=8, rings=6),
        add_part("sphere", (0.37, -0.16, 1.13), radius=0.055, mat=m_eye, segments=8, rings=6),
        # Heroic glowing headband / visor
        add_part("torus", (0.20, 0.0, 1.18), radius=0.28, depth=0.045, mat=m_band, segments=16),
        # Chest armor plate
        add_part("cube", (0.28, 0.0, 0.60), rotation=(0, math.radians(15), 0), scale=(0.24, 0.44, 0.34), bevel=0.03, mat=m_armor),
        # Wings (tucked energetic pose)
        add_part("cube", (-0.02, 0.42, 0.60), rotation=(math.radians(18), -math.radians(12), -math.radians(10)), scale=(0.44, 0.10, 0.28), bevel=0.03, mat=m_feather),
        add_part("cube", (-0.02, -0.42, 0.60), rotation=(-math.radians(18), -math.radians(12), math.radians(10)), scale=(0.44, 0.10, 0.28), bevel=0.03, mat=m_feather),
        # Legs + webbed feet
        add_part("cylinder", (0.02, 0.16, 0.20), radius=0.05, depth=0.28, mat=m_beak, segments=8),
        add_part("cylinder", (0.02, -0.16, 0.20), radius=0.05, depth=0.28, mat=m_beak, segments=8),
        add_part("cube", (0.10, 0.16, 0.04), scale=(0.28, 0.18, 0.06), bevel=0.02, mat=m_beak),
        add_part("cube", (0.10, -0.16, 0.04), scale=(0.28, 0.18, 0.06), bevel=0.02, mat=m_beak),
    ]
    join_and_export(parts, "SM_DuckHero")


def build_enemy_swarmer():
    clear_scene()
    m_shell = make_mat("M_SwarmerShell", (0.85, 0.16, 0.24, 1.0), roughness=0.35)
    m_dark = make_mat("M_SwarmerDark", (0.16, 0.08, 0.14, 1.0), roughness=0.5)
    m_glow = make_mat("M_SwarmerEye", (1.0, 0.85, 0.15, 1.0), emission=(1.0, 0.8, 0.1, 1.0), emission_strength=3.0)

    parts = [
        add_part("ico", (0.0, 0.0, 0.36), scale=(0.45, 0.34, 0.24), mat=m_shell),
        add_part("cone", (-0.25, 0.0, 0.56), rotation=(0, -math.radians(35), 0), radius=0.14, depth=0.36, mat=m_dark, segments=6),
        add_part("cone", (0.05, 0.22, 0.50), rotation=(math.radians(30), 0, 0), radius=0.09, depth=0.26, mat=m_dark, segments=6),
        add_part("cone", (0.05, -0.22, 0.50), rotation=(-math.radians(30), 0, 0), radius=0.09, depth=0.26, mat=m_dark, segments=6),
        # Mandibles
        add_part("cone", (0.50, 0.14, 0.30), rotation=(0, math.radians(85), -math.radians(20)), radius=0.07, depth=0.28, mat=m_dark, segments=6),
        add_part("cone", (0.50, -0.14, 0.30), rotation=(0, math.radians(85), math.radians(20)), radius=0.07, depth=0.28, mat=m_dark, segments=6),
        # Glowing eyes
        add_part("sphere", (0.36, 0.14, 0.42), radius=0.06, mat=m_glow, segments=8, rings=6),
        add_part("sphere", (0.36, -0.14, 0.42), radius=0.06, mat=m_glow, segments=8, rings=6),
    ]
    for sx in (-0.20, 0.05, 0.24):
        for sy in (-1, 1):
            parts.append(add_part("cube", (sx, sy * 0.38, 0.16), rotation=(sy * math.radians(40), 0, 0), scale=(0.07, 0.28, 0.07), mat=m_dark))
    join_and_export(parts, "SM_EnemySwarmer")


def build_enemy_spitter():
    clear_scene()
    m_body = make_mat("M_SpitterBody", (0.18, 0.55, 0.28, 1.0), roughness=0.45)
    m_sac = make_mat("M_SpitterAcid", (0.45, 1.0, 0.15, 1.0), roughness=0.2, emission=(0.4, 1.0, 0.1, 1.0), emission_strength=2.5)

    parts = [
        add_part("cylinder", (0.0, 0.0, 0.45), radius=0.26, depth=0.75, mat=m_body, segments=10),
        add_part("ico", (-0.18, 0.0, 0.78), scale=(0.42, 0.38, 0.38), mat=m_sac),
        add_part("cone", (0.36, 0.0, 0.92), rotation=(0, math.radians(78), 0), radius=0.24, radius2=0.14, depth=0.45, mat=m_body, segments=10),
        add_part("sphere", (0.56, 0.0, 0.94), radius=0.11, mat=m_sac, segments=10, rings=8),
        add_part("cube", (0.0, 0.28, 0.12), scale=(0.35, 0.14, 0.12), bevel=0.02, mat=m_body),
        add_part("cube", (0.0, -0.28, 0.12), scale=(0.35, 0.14, 0.12), bevel=0.02, mat=m_body),
    ]
    join_and_export(parts, "SM_EnemySpitter")


def build_enemy_charger():
    clear_scene()
    m_plate = make_mat("M_ChargerArmor", (0.35, 0.22, 0.18, 1.0), roughness=0.4, metallic=0.35)
    m_horn = make_mat("M_ChargerHorn", (0.92, 0.86, 0.72, 1.0), roughness=0.35)
    m_core = make_mat("M_ChargerCore", (1.0, 0.35, 0.08, 1.0), emission=(1.0, 0.3, 0.05, 1.0), emission_strength=2.8)

    parts = [
        add_part("cube", (0.0, 0.0, 0.72), scale=(1.15, 0.78, 0.68), bevel=0.08, mat=m_plate),
        add_part("cube", (0.64, 0.0, 0.78), scale=(0.45, 0.62, 0.52), bevel=0.06, mat=m_plate),
        # Twin ram horns
        add_part("cone", (0.98, 0.28, 0.92), rotation=(0, math.radians(72), -math.radians(15)), radius=0.13, depth=0.58, mat=m_horn, segments=8),
        add_part("cone", (0.98, -0.28, 0.92), rotation=(0, math.radians(72), math.radians(15)), radius=0.13, depth=0.58, mat=m_horn, segments=8),
        # Glowing furnace slit
        add_part("cube", (0.86, 0.0, 0.78), scale=(0.06, 0.42, 0.12), mat=m_core),
        # Heavy legs
        add_part("cube", (0.35, 0.36, 0.24), scale=(0.28, 0.24, 0.48), bevel=0.03, mat=m_plate),
        add_part("cube", (0.35, -0.36, 0.24), scale=(0.28, 0.24, 0.48), bevel=0.03, mat=m_plate),
        add_part("cube", (-0.38, 0.36, 0.24), scale=(0.28, 0.24, 0.48), bevel=0.03, mat=m_plate),
        add_part("cube", (-0.38, -0.36, 0.24), scale=(0.28, 0.24, 0.48), bevel=0.03, mat=m_plate),
    ]
    join_and_export(parts, "SM_EnemyCharger")


def build_enemy_weaver():
    clear_scene()
    m_robe = make_mat("M_WeaverRobe", (0.28, 0.12, 0.46, 1.0), roughness=0.5)
    m_rune = make_mat("M_WeaverArcane", (0.72, 0.28, 1.0, 1.0), emission=(0.7, 0.2, 1.0, 1.0), emission_strength=3.2)

    parts = [
        add_part("cone", (0.0, 0.0, 0.72), radius=0.38, radius2=0.14, depth=1.25, mat=m_robe, segments=8),
        add_part("ico", (0.0, 0.0, 1.55), radius=0.22, mat=m_rune),
        add_part("torus", (0.0, 0.0, 1.55), rotation=(math.radians(65), 0, 0), radius=0.42, depth=0.035, mat=m_rune, segments=16),
    ]
    for i in range(3):
        ang = i * (2 * math.pi / 3)
        parts.append(add_part("cone", (math.cos(ang) * 0.55, math.sin(ang) * 0.55, 1.15), radius=0.09, depth=0.34, mat=m_rune, segments=5))
    join_and_export(parts, "SM_EnemyWeaver")


def build_boss_duck():
    clear_scene()
    m_dark = make_mat("M_BossObsidian", (0.12, 0.10, 0.18, 1.0), roughness=0.35, metallic=0.55)
    m_gold = make_mat("M_BossGold", (0.95, 0.72, 0.18, 1.0), roughness=0.25, metallic=0.85)
    m_core = make_mat("M_BossCore", (1.0, 0.18, 0.28, 1.0), emission=(1.0, 0.15, 0.25, 1.0), emission_strength=4.0)

    parts = [
        # Massive armored duck torso
        add_part("sphere", (0.0, 0.0, 1.35), scale=(1.15, 0.95, 0.92), mat=m_dark, segments=14, rings=10),
        # Glowing chest core
        add_part("ico", (0.95, 0.0, 1.40), radius=0.34, mat=m_core),
        # Shoulder pauldrons
        add_part("cube", (0.15, 1.08, 1.85), rotation=(math.radians(22), 0, 0), scale=(0.82, 0.48, 0.65), bevel=0.06, mat=m_gold),
        add_part("cube", (0.15, -1.08, 1.85), rotation=(-math.radians(22), 0, 0), scale=(0.82, 0.48, 0.65), bevel=0.06, mat=m_gold),
        # Boss head + armored beak
        add_part("sphere", (0.42, 0.0, 2.55), scale=(0.62, 0.58, 0.58), mat=m_dark, segments=14, rings=10),
        add_part("cube", (1.08, 0.0, 2.45), scale=(0.68, 0.48, 0.24), bevel=0.04, mat=m_gold),
        # Glowing red boss eyes
        add_part("sphere", (0.82, 0.30, 2.70), radius=0.11, mat=m_core, segments=8, rings=6),
        add_part("sphere", (0.82, -0.30, 2.70), radius=0.11, mat=m_core, segments=8, rings=6),
        # Royal spiky crown
        add_part("cylinder", (0.42, 0.0, 3.12), radius=0.42, depth=0.22, mat=m_gold, segments=10),
    ]
    for i in range(5):
        ang = i * (2 * math.pi / 5)
        parts.append(add_part("cone", (0.42 + math.cos(ang) * 0.36, math.sin(ang) * 0.36, 3.40), radius=0.10, depth=0.40, mat=m_gold, segments=5))
    # Heavy armored feet
    parts.append(add_part("cube", (0.15, 0.48, 0.28), scale=(0.85, 0.46, 0.56), bevel=0.05, mat=m_dark))
    parts.append(add_part("cube", (0.15, -0.48, 0.28), scale=(0.85, 0.46, 0.56), bevel=0.05, mat=m_dark))
    join_and_export(parts, "SM_BossDuck")


def build_boss_pylon():
    clear_scene()
    m_stone = make_mat("M_PylonStone", (0.22, 0.24, 0.30, 1.0), roughness=0.75)
    m_crystal = make_mat("M_PylonCrystal", (0.20, 0.85, 1.0, 1.0), roughness=0.15, emission=(0.15, 0.85, 1.0, 1.0), emission_strength=3.5)

    parts = [
        add_part("cylinder", (0.0, 0.0, 0.22), radius=0.85, depth=0.44, mat=m_stone, segments=6),
        add_part("cylinder", (0.0, 0.0, 0.56), radius=0.62, depth=0.28, mat=m_stone, segments=6),
        # Floating double-pointed crystal
        add_part("cone", (0.0, 0.0, 2.35), radius=0.42, depth=1.45, mat=m_crystal, segments=6),
        add_part("cone", (0.0, 0.0, 1.25), rotation=(math.pi, 0, 0), radius=0.42, depth=0.80, mat=m_crystal, segments=6),
        add_part("torus", (0.0, 0.0, 1.75), radius=0.72, depth=0.06, mat=m_stone, segments=12),
    ]
    join_and_export(parts, "SM_BossPylon")


def build_loot_chest():
    clear_scene()
    m_wood = make_mat("M_ChestWood", (0.42, 0.24, 0.10, 1.0), roughness=0.65)
    m_gold = make_mat("M_ChestGold", (0.96, 0.76, 0.20, 1.0), roughness=0.25, metallic=0.85)
    m_gem = make_mat("M_ChestGem", (0.20, 0.92, 1.0, 1.0), emission=(0.2, 0.9, 1.0, 1.0), emission_strength=2.5)

    parts = [
        add_part("cube", (0.0, 0.0, 0.32), scale=(0.75, 1.15, 0.62), bevel=0.04, mat=m_wood),
        add_part("cylinder", (0.0, 0.0, 0.63), rotation=(math.radians(90), 0, 0), radius=0.37, depth=1.14, mat=m_wood, segments=10),
        # Gold bands
        add_part("cube", (0.0, 0.42, 0.46), scale=(0.80, 0.10, 0.92), bevel=0.02, mat=m_gold),
        add_part("cube", (0.0, -0.42, 0.46), scale=(0.80, 0.10, 0.92), bevel=0.02, mat=m_gold),
        # Lock clasp + glowing gem
        add_part("cube", (0.40, 0.0, 0.56), scale=(0.08, 0.22, 0.24), bevel=0.02, mat=m_gold),
        add_part("ico", (0.44, 0.0, 0.56), radius=0.07, mat=m_gem),
    ]
    join_and_export(parts, "SM_LootChest")


def build_risk_shrine():
    clear_scene()
    m_stone = make_mat("M_ShrineStone", (0.20, 0.18, 0.24, 1.0), roughness=0.8)
    m_blood = make_mat("M_ShrineBlood", (1.0, 0.12, 0.18, 1.0), emission=(1.0, 0.1, 0.15, 1.0), emission_strength=3.8)

    parts = [
        add_part("cylinder", (0.0, 0.0, 0.18), radius=0.95, depth=0.36, mat=m_stone, segments=8),
        add_part("cube", (0.0, 0.0, 0.72), scale=(0.68, 0.92, 0.78), bevel=0.05, mat=m_stone),
        add_part("cone", (0.0, 0.56, 1.55), rotation=(-math.radians(15), 0, 0), radius=0.18, depth=1.15, mat=m_stone, segments=6),
        add_part("cone", (0.0, -0.56, 1.55), rotation=(math.radians(15), 0, 0), radius=0.18, depth=1.15, mat=m_stone, segments=6),
        add_part("ico", (0.0, 0.0, 1.65), radius=0.28, mat=m_blood),
    ]
    join_and_export(parts, "SM_RiskShrine")


def build_revive_totem():
    clear_scene()
    m_stone = make_mat("M_TotemStone", (0.78, 0.76, 0.72, 1.0), roughness=0.65)
    m_heal = make_mat("M_TotemHeal", (0.22, 1.0, 0.55, 1.0), emission=(0.2, 1.0, 0.5, 1.0), emission_strength=3.0)

    parts = [
        add_part("cylinder", (0.0, 0.0, 0.16), radius=0.72, depth=0.32, mat=m_stone, segments=8),
        add_part("cylinder", (0.0, 0.0, 0.95), radius=0.34, depth=1.35, mat=m_stone, segments=8),
        add_part("cube", (0.0, 0.0, 1.10), scale=(0.24, 0.98, 0.24), bevel=0.03, mat=m_stone),
        add_part("torus", (0.0, 0.0, 1.98), rotation=(0, math.radians(90), 0), radius=0.38, depth=0.06, mat=m_heal, segments=16),
        add_part("sphere", (0.0, 0.0, 1.98), radius=0.16, mat=m_heal, segments=10, rings=8),
    ]
    join_and_export(parts, "SM_ReviveTotem")


def build_crafting_station():
    clear_scene()
    m_iron = make_mat("M_ForgeIron", (0.22, 0.24, 0.28, 1.0), roughness=0.35, metallic=0.8)
    m_wood = make_mat("M_ForgeWood", (0.36, 0.22, 0.12, 1.0), roughness=0.75)
    m_ember = make_mat("M_ForgeEmber", (1.0, 0.52, 0.08, 1.0), emission=(1.0, 0.45, 0.05, 1.0), emission_strength=3.2)

    parts = [
        add_part("cylinder", (0.0, 0.0, 0.35), radius=0.58, depth=0.70, mat=m_wood, segments=10),
        add_part("cube", (0.0, 0.0, 0.84), scale=(0.56, 0.96, 0.30), bevel=0.04, mat=m_iron),
        add_part("cone", (0.0, 0.68, 0.88), rotation=(-math.radians(90), 0, 0), radius=0.18, depth=0.46, mat=m_iron, segments=8),
        add_part("ico", (0.0, 0.0, 1.24), radius=0.18, mat=m_ember),
    ]
    join_and_export(parts, "SM_CraftingStation")


def build_env_props():
    # 1. Stylized faceted boulder
    clear_scene()
    m_rock = make_mat("M_IslandRock", (0.42, 0.45, 0.48, 1.0), roughness=0.85)
    parts = [
        add_part("ico", (0.0, 0.0, 0.55), scale=(1.25, 0.95, 0.72), mat=m_rock),
        add_part("ico", (0.75, 0.42, 0.32), scale=(0.62, 0.55, 0.42), mat=m_rock),
    ]
    join_and_export(parts, "SM_IslandRock")

    # 2. Broken ancient ruin pillar
    clear_scene()
    m_ruin = make_mat("M_RuinStone", (0.68, 0.65, 0.58, 1.0), roughness=0.78)
    parts = [
        add_part("cube", (0.0, 0.0, 0.22), scale=(1.15, 1.15, 0.44), bevel=0.04, mat=m_ruin),
        add_part("cylinder", (0.0, 0.0, 1.55), radius=0.42, depth=2.30, mat=m_ruin, segments=8),
        add_part("cube", (0.0, 0.0, 2.82), rotation=(math.radians(8), -math.radians(5), 0), scale=(1.05, 1.05, 0.30), bevel=0.04, mat=m_ruin),
    ]
    join_and_export(parts, "SM_RuinPillar")

    # 3. Stylized pine/canopy tree
    clear_scene()
    m_trunk = make_mat("M_TreeTrunk", (0.38, 0.24, 0.14, 1.0), roughness=0.85)
    m_leaf = make_mat("M_TreeFoliage", (0.18, 0.62, 0.28, 1.0), roughness=0.65)
    parts = [
        add_part("cylinder", (0.0, 0.0, 0.85), radius=0.22, depth=1.70, mat=m_trunk, segments=7),
        add_part("cone", (0.0, 0.0, 2.05), radius=1.25, depth=1.45, mat=m_leaf, segments=7),
        add_part("cone", (0.0, 0.0, 2.95), radius=0.95, depth=1.30, mat=m_leaf, segments=7),
        add_part("cone", (0.0, 0.0, 3.75), radius=0.62, depth=1.10, mat=m_leaf, segments=7),
    ]
    join_and_export(parts, "SM_StylizedTree")


def main():
    builders = [
        build_duck_hero,
        build_enemy_swarmer,
        build_enemy_spitter,
        build_enemy_charger,
        build_enemy_weaver,
        build_boss_duck,
        build_boss_pylon,
        build_loot_chest,
        build_risk_shrine,
        build_revive_totem,
        build_crafting_station,
        build_env_props,
    ]
    for fn in builders:
        fn()
    print(f"[DuckAssets] All {len(builders)} stylized asset sets generated in {OUT_DIR}")


if __name__ == "__main__":
    main()
