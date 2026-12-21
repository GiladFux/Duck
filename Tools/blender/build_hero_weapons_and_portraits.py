"""Redesigned signature hero weapons, weapon palette JSON, 512x512 Champion Select portraits,
and 2-row Front/Rear studio verification contact sheet for Duck (UE 5.9).

Run headlessly:
    /home/gilad/.local/bin/blender --background --factory-startup --python-exit-code 1 --python Tools/blender/build_hero_weapons_and_portraits.py

Exports:
  1. 5 Redesigned Signature Hero Weapons (AssetsStaging/Meshes/):
     - SM_Weapon_ThundercladBlade.glb  (Ironbeak's Hydraulic Plasma Pilebunker / Rocket Gauntlet-Hammer)
     - SM_Weapon_StarforgedCarbine.glb (Ricochet's Dual-Rail Lever-Action Cyber-Revolver Rifle)
     - SM_Weapon_SolarStaff.glb        (Solaris's Floating Concentric Sun-Astrolabe Scepter)
     - SM_Weapon_VoidfangEdge.glb      (Vex's Razor-Curved Twin-Edged Spectral Void-Scythe)
     - SM_Weapon_GroveHalberd.glb      (Bramble's Gnarled Bio-Alchemical Spore-Injector Scythe/Launcher)
  2. AssetsStaging/Meshes/weapon_palette.json (linear RGB PBR palette for all M_Wep* slots)
  3. 5 Matching 512x512 Studio Portraits (AssetsStaging/Textures/UI/):
     - T_UI_Portrait_{Aegis,Strider,PyreSeer,UmbraBlade,VerdantWarden}.png
  4. Studio Verification Contact Sheets (Saved/DuckQA/):
     - Saved/DuckQA/heroes_preview.png  (2-row Front 3/4 + Rear 3/4 assembled heroes + limbs + weapons!)
     - Saved/DuckQA/weapons_preview.png (clean showcase of all 5 signature weapons)
"""

import json
import math
import os
import sys
from math import cos, pi, radians, sin, tau
from pathlib import Path

import bmesh
import bpy
from mathutils import Euler, Matrix, Vector

PROJECT_ROOT = Path(__file__).resolve().parents[2]
MESH_DIR = PROJECT_ROOT / "AssetsStaging" / "Meshes"
UI_DIR = PROJECT_ROOT / "AssetsStaging" / "Textures" / "UI"
QA_DIR = PROJECT_ROOT / "Saved" / "DuckQA"
MESH_DIR.mkdir(parents=True, exist_ok=True)
UI_DIR.mkdir(parents=True, exist_ok=True)
QA_DIR.mkdir(parents=True, exist_ok=True)

sys.path.insert(0, str(Path(__file__).resolve().parent))
import build_hero_bodies as bhb

# Canonical Unreal M_Wep* material specs (hex sRGB -> linear RGB in weapon_palette.json)
WEAPON_MAT_SPECS = {
    "M_WepSteel": ("8f9fae", 0.88, 0.26, 0.0),
    "M_WepGunmetal": ("272e3a", 0.78, 0.34, 0.0),
    "M_WepGold": ("e49e26", 0.88, 0.24, 0.0),
    "M_WepIron": ("333d38", 0.76, 0.38, 0.0),
    "M_WepLeather": ("4b2a19", 0.04, 0.68, 0.0),
    "M_WepGrip": ("281d18", 0.05, 0.72, 0.0),
    "M_WepObsidian": ("1b1528", 0.74, 0.24, 0.0),
    "M_WepSilver": ("d4cee6", 0.76, 0.24, 0.0),
    "M_WepGlowCyan": ("08d8ff", 0.05, 0.14, 2.5),
    "M_WepGlowEmber": ("ff7810", 0.05, 0.14, 2.6),
    "M_WepGlowVoid": ("c81aff", 0.05, 0.14, 2.8),
    "M_WepGlowEmerald": ("18f058", 0.05, 0.14, 2.6),
    "M_WepGlowArcane": ("1cd8ff", 0.05, 0.14, 2.5),
}


def hex_to_linear(hex_rgb):
    return [(int(hex_rgb[i : i + 2], 16) / 255.0) ** 2.2 for i in (0, 2, 4)]


def get_wep_mat(name):
    hex_rgb, metal, rough, glow = WEAPON_MAT_SPECS[name]
    color = hex_to_linear(hex_rgb)
    mat = bpy.data.materials.get(name)
    if mat is None:
        mat = bpy.data.materials.new(name)
    mat.use_nodes = True
    bsdf = mat.node_tree.nodes.get("Principled BSDF")
    if bsdf:
        bsdf.inputs["Base Color"].default_value = (*color, 1.0)
        bsdf.inputs["Metallic"].default_value = float(metal)
        bsdf.inputs["Roughness"].default_value = float(rough)
        if "Emission Color" in bsdf.inputs:
            bsdf.inputs["Emission Color"].default_value = (*color, 1.0)
            bsdf.inputs["Emission Strength"].default_value = float(glow)
    mat.diffuse_color = (*color, 1.0)
    mat.metallic = float(metal)
    mat.roughness = float(rough)
    return mat


def write_weapon_palette():
    data = {}
    for name, (hex_rgb, metal, rough, glow) in WEAPON_MAT_SPECS.items():
        data[name] = {
            "color": hex_to_linear(hex_rgb),
            "metallic": float(metal),
            "roughness": float(rough),
            "emissive": float(glow),
        }
    out = MESH_DIR / "weapon_palette.json"
    out.write_text(json.dumps(data, indent=2) + "\n")
    print(f"[WEAPON PALETTE] Wrote {len(data)} weapon materials to {out}")


def _export_weapon(asset_name, required_mats):
    parts = bhb.PARTS
    bpy.ops.object.select_all(action="DESELECT")
    for p in parts:
        p.select_set(True)
    bpy.context.view_layer.objects.active = parts[0]
    if len(parts) > 1:
        bpy.ops.object.join()

    obj = bpy.context.active_object
    obj.name = asset_name
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)

    # Smart UV unwrap
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.uv.smart_project(angle_limit=radians(66.0), island_margin=0.015)
    bpy.ops.object.mode_set(mode="OBJECT")

    tris = sum(max(0, len(p.vertices) - 2) for p in obj.data.polygons)
    xs = [v.co.x for v in obj.data.vertices]
    ys = [v.co.y for v in obj.data.vertices]
    zs = [v.co.z for v in obj.data.vertices]
    bmin = (min(xs), min(ys), min(zs))
    bmax = (max(xs), max(ys), max(zs))
    dims = (bmax[0] - bmin[0], bmax[1] - bmin[1], bmax[2] - bmin[2])
    mats = [m.name for m in obj.data.materials if m is not None]

    missing = [m for m in required_mats if m not in mats]
    if missing:
        raise RuntimeError(f"{asset_name} missing required material slots: {missing} (has {mats})")
    for m in mats:
        if m not in WEAPON_MAT_SPECS:
            raise RuntimeError(f"{asset_name} uses non-canonical weapon material {m}")

    out_path = MESH_DIR / f"{asset_name}.glb"
    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    bpy.ops.export_scene.gltf(
        filepath=str(out_path),
        export_format="GLB",
        use_selection=True,
        export_apply=True,
        export_yup=True,
        export_normals=True,
    )
    size_kb = out_path.stat().st_size / 1024.0
    print(
        f"[WEAPON EXPORT] {asset_name}.glb | {tris:4d} tris | {size_kb:5.1f} KB | "
        f"dims=({dims[0]:.2f}, {dims[1]:.2f}, {dims[2]:.2f})m | "
        f"X=[{bmin[0]:.2f},{bmax[0]:.2f}] Z=[{bmin[2]:.2f},{bmax[2]:.2f}] | mats={mats}"
    )

    if not (450 <= tris <= 1400):
        raise RuntimeError(f"{asset_name} tri count {tris} outside target [450, 1400]")

    return {
        "name": asset_name,
        "path": str(out_path),
        "tris": tris,
        "size_kb": round(size_kb, 1),
        "bmin": [round(v, 3) for v in bmin],
        "bmax": [round(v, 3) for v in bmax],
        "dims": [round(v, 3) for v in dims],
        "materials": mats,
    }


# ---------------------------------------------------------------------------
# WEAPON 1: SM_Weapon_ThundercladBlade — Ironbeak's Hydraulic Plasma Pilebunker Hammer
# Grip at (0,0,0), extends along +X
# ---------------------------------------------------------------------------

def build_thunderclad_pilebunker():
    bhb.clear_scene()
    gun = get_wep_mat("M_WepGunmetal")
    gold = get_wep_mat("M_WepGold")
    steel = get_wep_mat("M_WepSteel")
    grip = get_wep_mat("M_WepGrip")
    cyan = get_wep_mat("M_WepGlowCyan")

    # 1. Heavy Battery Counterweight Pommel + Pneumatic Grip at (0,0,0)
    bhb.add_box((-0.24, 0.0, 0.0), (0.12, 0.095, 0.105), gun, bevel=0.010, name="PommelBlock")
    bhb.add_box((-0.27, 0.0, 0.0), (0.04, 0.065, 0.065), cyan, bevel=0.005, name="PommelCell")
    bhb.add_cyl((-0.18, 0.0, 0.0), (0.14, 0.0, 0.0), 0.028, 0.030, grip, segs=8, name="GripShaft")
    for gx in (-0.15, 0.13):
        bhb.add_cyl((gx - 0.02, 0.0, 0.0), (gx + 0.02, 0.0, 0.0), 0.044, 0.044, gold, segs=8, name="GripCollar")
    # Industrial D-knuckle guard cage around grip
    bhb.add_tube(
        [(-0.15, 0.0, -0.04), (-0.12, 0.0, -0.105), (0.11, 0.0, -0.105), (0.14, 0.0, -0.04)],
        [0.014, 0.015, 0.015, 0.014],
        steel,
        segs=5,
        name="KnuckleGuard",
    )

    # 2. Reinforced Hydraulic Shaft & Twin Side Piston Rods (X = 0.14..0.72)
    bhb.add_box((0.43, 0.0, 0.0), (0.58, 0.072, 0.088), gun, bevel=0.010, name="MainBoom")
    for s in (-1, 1):
        bhb.add_cyl((0.16, s * 0.056, 0.025), (0.72, s * 0.056, 0.025), 0.016, 0.016, steel, segs=6, name="HydraulicRod")
        bhb.add_cyl((0.20, s * 0.056, 0.025), (0.44, s * 0.056, 0.025), 0.026, 0.026, gold, segs=6, name="PistonSleeve")

    # 3. Massive Boxy Industrial Hazard-Gold & Gunmetal Pilebunker Hammer Head (X = 0.68..1.08)
    bhb.add_box((0.88, 0.0, 0.02), (0.36, 0.25, 0.36), gun, bevel=0.018, name="HammerCore")
    # Top & side hazard-yellow armored impact plates
    bhb.add_box((0.88, 0.0, 0.19), (0.39, 0.28, 0.13), gold, bevel=0.016, taper_top=(0.86, 0.88), name="HammerImpactCrown")
    for s in (-1, 1):
        bhb.add_box((0.88, s * 0.135, 0.02), (0.30, 0.05, 0.24), gold, bevel=0.010, name="HammerSidePlate")
        # Glowing cyan plasma coil windows along both sides
        bhb.add_box((0.88, s * 0.155, 0.02), (0.16, 0.03, 0.08), cyan, bevel=0.005, name="HammerPlasmaWindow")

    # Heavy striking face bolts & top steel anvil pad (+Z)
    bhb.add_box((0.88, 0.0, 0.265), (0.30, 0.22, 0.045), steel, bevel=0.008, name="AnvilPad")

    # 4. Forward-Jutting Hydraulic Plasma Pilebunker Ram Spike (+X tip -> 1.28 m!)
    bhb.add_cyl((1.04, 0.0, 0.02), (1.13, 0.0, 0.02), 0.088, 0.072, steel, segs=8, name="RamCollar")
    bhb.add_cyl((1.12, 0.0, 0.02), (1.20, 0.0, 0.02), 0.062, 0.056, cyan, segs=8, name="RamPlasmaRing")
    bhb.add_cyl((1.19, 0.0, 0.02), (1.32, 0.0, 0.02), 0.056, 0.008, steel, segs=6, name="PilebunkerSpike")

    # 5. Rear Twin-Nozzle Rocket Thruster Boosters (-Z face of hammer head!)
    bhb.add_box((0.88, 0.0, -0.175), (0.28, 0.22, 0.07), gun, bevel=0.010, name="RocketManifold")
    for dx in (-0.075, 0.075):
        bhb.add_cyl((0.88 + dx, 0.0, -0.20), (0.88 + dx, 0.0, -0.28), 0.055, 0.072, steel, segs=8, name="RocketNozzle")
        bhb.add_cyl((0.88 + dx, 0.0, -0.25), (0.88 + dx, 0.0, -0.295), 0.044, 0.048, cyan, segs=8, name="RocketFlameCore")

    return _export_weapon(
        "SM_Weapon_ThundercladBlade",
        ["M_WepGunmetal", "M_WepGold", "M_WepSteel", "M_WepGrip", "M_WepGlowCyan"],
    )


# ---------------------------------------------------------------------------
# WEAPON 2: SM_Weapon_StarforgedCarbine — Ricochet's Dual-Rail Lever-Action Cyber-Revolver Rifle
# Grip at (0,0,0), barrel straight along +X, muzzle at (+0.785, 0.0, +0.14)
# ---------------------------------------------------------------------------

def build_starforged_revolver_rifle():
    bhb.clear_scene()
    gun = get_wep_mat("M_WepGunmetal")
    gold = get_wep_mat("M_WepGold")
    steel = get_wep_mat("M_WepSteel")
    grip = get_wep_mat("M_WepGrip")
    ember = get_wep_mat("M_WepGlowEmber")

    # 1. Sculpted Outlaw Buttstock bridged solidly into Receiver & Ergonomic Grip at (0,0,0)
    bhb.add_box((-0.24, 0.0, 0.050), (0.28, 0.054, 0.115), grip, rot=(0.0, radians(10), 0.0), bevel=0.010, taper_bot=(0.90, 0.80), name="OutlawStock")
    bhb.add_box((-0.075, 0.0, 0.078), (0.14, 0.052, 0.072), gun, rot=(0.0, radians(-14), 0.0), bevel=0.008, name="StockWrist")
    bhb.add_box((-0.375, 0.0, 0.030), (0.03, 0.060, 0.125), gold, rot=(0.0, radians(10), 0.0), bevel=0.006, name="ButtPlate")
    # Grip centered cleanly at (0,0,0)
    bhb.add_box((0.0, 0.0, 0.01), (0.075, 0.046, 0.145), grip, rot=(0.0, radians(-22), 0.0), bevel=0.008, name="PistolGrip")
    # Iconic Oversized Brass Lever-Action Loop underneath!
    bhb.add_tube(
        [(-0.04, 0.0, -0.02), (-0.02, 0.0, -0.095), (0.14, 0.0, -0.095), (0.18, 0.0, -0.01), (0.16, 0.0, 0.06)],
        [0.012, 0.013, 0.013, 0.013, 0.012],
        gold,
        segs=5,
        name="LeverActionLoop",
    )

    # 2. Cyber-Revolver Receiver Frame + Prominent Fluted 6-Chamber Plasma Drum Cylinder!
    bhb.add_box((0.11, 0.0, 0.125), (0.26, 0.072, 0.105), gun, bevel=0.010, name="ReceiverBody")
    bhb.add_box((0.22, 0.0, 0.182), (0.16, 0.056, 0.026), gold, bevel=0.005, name="TopStrap")
    # Glowing plasma revolver cylinder core + 6 rotating steel chambers around it!
    bhb.add_cyl((0.145, 0.0, 0.125), (0.275, 0.0, 0.125), 0.056, 0.056, ember, segs=10, name="RevolverPlasmaCore")
    for i in range(6):
        a = i * tau / 6.0
        cy = 0.044 * cos(a)
        cz = 0.125 + 0.044 * sin(a)
        bhb.add_cyl((0.140, cy, cz), (0.280, cy, cz), 0.021, 0.021, steel, segs=6, name="RevolverChamber")
    # Brass cylinder end-rings
    for rx in (0.142, 0.278):
        bhb.add_cyl((rx - 0.010, 0.0, 0.125), (rx + 0.010, 0.0, 0.125), 0.064, 0.064, gold, segs=10, name="CylinderRing")

    # 3. Dual-Rail Accelerator Long Barrels straight along +X -> Muzzle at (0.785, 0.0, 0.14)!
    # Upper rail & lower rail with blazing amber energy gap between them
    bhb.add_box((0.525, 0.0, 0.174), (0.48, 0.038, 0.032), gun, bevel=0.006, name="UpperRailBarrel")
    bhb.add_box((0.510, 0.0, 0.104), (0.45, 0.042, 0.036), gun, bevel=0.006, name="LowerRailBarrel")
    # Glowing amber rail-accelerator plasma channel between barrels
    bhb.add_box((0.520, 0.0, 0.140), (0.46, 0.024, 0.022), ember, bevel=0.004, name="RailPlasmaSpine")
    # Under-barrel outlaw wooden/leather handguard
    bhb.add_box((0.39, 0.0, 0.072), (0.19, 0.054, 0.042), grip, bevel=0.008, name="ForendGrip")
    # 3 angled brass/copper magnetic accelerator barrel clamps
    for cx in (0.36, 0.51, 0.65):
        bhb.add_box((cx, 0.0, 0.140), (0.036, 0.064, 0.105), gold, bevel=0.006, name="RailClamp")
    # Ported cyber-muzzle brake terminating cleanly at (0.785, 0.0, 0.140)!
    bhb.add_box((0.765, 0.0, 0.140), (0.072, 0.062, 0.098), steel, bevel=0.008, name="MuzzleBrake")
    bhb.add_cyl((0.770, 0.0, 0.140), (0.810, 0.0, 0.140), 0.026, 0.022, ember, segs=8, name="MuzzleCore")

    # 4. Glowing Amber Holographic Reflex Sight perched above receiver!
    bhb.add_box((0.18, 0.0, 0.212), (0.15, 0.044, 0.030), gun, bevel=0.005, name="HoloSightBase")
    # Open holographic emitter hood
    for s in (-1, 1):
        bhb.add_box((0.20, s * 0.026, 0.245), (0.10, 0.012, 0.056), gold, bevel=0.003, name="HoloHoodSide")
    bhb.add_box((0.20, 0.0, 0.272), (0.10, 0.064, 0.014), gold, bevel=0.003, name="HoloHoodTop")
    # Floating glowing amber holo-reticle lens!
    bhb.add_prism((0.205, 0.0, 0.244), 0.008, 0.024, 0.024, ember, sides=4, name="HoloReticle")

    return _export_weapon(
        "SM_Weapon_StarforgedCarbine",
        ["M_WepGunmetal", "M_WepGold", "M_WepSteel", "M_WepGrip", "M_WepGlowEmber"],
    )


# ---------------------------------------------------------------------------
# WEAPON 3: SM_Weapon_SolarStaff — Solaris's Floating Concentric Sun-Astrolabe Scepter
# Grip at (0,0,0), shaft rises along +Z, floating star orb at muzzle (0.12, 0.0, 1.18)
# ---------------------------------------------------------------------------

def build_solar_astrolabe_scepter():
    bhb.clear_scene()
    obs = get_wep_mat("M_WepObsidian")
    gold = get_wep_mat("M_WepGold")
    grip = get_wep_mat("M_WepGrip")
    ember = get_wep_mat("M_WepGlowEmber")
    arcane = get_wep_mat("M_WepGlowArcane")

    # 1. Counterweight Crystal Finial + Wrapped Grip at (0,0,0) + Slender Celestial Shaft along +Z
    bhb.add_prism((0.0, 0.0, -0.45), 0.036, 0.036, 0.085, gold, sides=6, name="StaffFinial")
    bhb.add_prism((0.0, 0.0, -0.49), 0.024, 0.024, 0.045, arcane, sides=4, name="FinialCrystal")
    bhb.add_tube(
        [(0.0, 0.0, -0.39), (0.0, 0.0, -0.14), (0.0, 0.0, 0.14), (0.03, 0.0, 0.52), (0.08, 0.0, 0.78), (0.12, 0.0, 0.92)],
        [0.022, 0.026, 0.027, 0.024, 0.028, 0.036],
        obs,
        segs=8,
        bands={1: grip, 4: gold},
        name="ScepterShaft",
    )
    # Gilded ornate collars framing grip & upper throat
    for cz, cx, r_c in [(-0.14, 0.0, 0.038), (0.14, 0.0, 0.040), (0.76, 0.075, 0.046)]:
        bhb.add_torus((cx, 0.0, cz), r_c, 0.012, gold, major_segs=10, minor_segs=4, name="ShaftCollar")

    # 2. Gilded Crescent Moon Cradle supporting the Floating Astrolabe Head (Z = 0.88..1.08)
    for s in (-1, 1):
        bhb.add_tube(
            [
                (0.12, 0.0, 0.90),
                (0.12 + s * 0.12, 0.0, 0.96),
                (0.12 + s * 0.24, 0.0, 1.07),
                (0.12 + s * 0.27, 0.0, 1.18),
            ],
            [0.026, 0.022, 0.016, 0.005],
            gold,
            segs=5,
            name="CrescentCradle",
        )
        # Side celestial feather-wings below the cradle
        bhb.add_ribbon(
            [(0.10, s * 0.03, 0.86), (0.11, s * 0.14, 0.90), (0.12, s * 0.22, 0.98)],
            [0.06, 0.08, 0.02],
            [0.018, 0.014, 0.008],
            gold,
            normal_hint=(1.0, 0.0, 0.0),
            bands={1: ember},
            tip_point=True,
            name="ScepterWing",
        )

    # 3. Floating Concentric Sun-Astrolabe Rings & Glowing Star Orb centered at (0.12, 0.0, 1.18)!
    orb_c = Vector((0.12, 0.0, 1.18))
    # Outer vertical sun-astrolabe ring (in XZ plane so silhouette pops from side AND front!)
    bhb.add_torus(orb_c, 0.23, 0.017, gold, rot=(radians(90.0), 0.0, 0.0), major_segs=18, minor_segs=5, name="AstrolabeOuterRing")
    # Inner tilted armillary ring (diagonal 3D depth!)
    bhb.add_torus(orb_c, 0.16, 0.013, gold, rot=(radians(62.0), radians(24.0), radians(42.0)), major_segs=14, minor_segs=4, name="AstrolabeInnerRing")
    # Second crossed equatorial ring in obsidian/arcane
    bhb.add_torus(orb_c, 0.19, 0.010, obs, rot=(radians(30.0), radians(-28.0), radians(-35.0)), major_segs=14, minor_segs=4, name="AstrolabeDarkRing")

    # 8 Golden Sunburst Rays radiating from the outer Astrolabe ring (top ray -> Z = 1.48 m)
    for i in range(8):
        a = i * tau / 8.0
        d = Vector((cos(a), 0.0, sin(a)))
        p0 = orb_c + d * 0.23
        p1 = orb_c + d * (0.32 if i % 2 == 0 else 0.285)
        bhb.add_cyl(p0, p1, 0.018 if i % 2 == 0 else 0.013, 0.003, gold, segs=4, name="SunRaySpike")

    # Blazing Faceted Solar Star Orb suspended at exact muzzle (0.12, 0.0, 1.18)!
    bhb.add_prism(orb_c, 0.088, 0.088, 0.096, ember, sides=6, name="SolarStarOrb")
    # 2 orbiting starlight-cyan satellite prisms!
    bhb.add_prism(orb_c + Vector((0.0, 0.21, 0.14)), 0.026, 0.026, 0.052, arcane, sides=4, name="SatellitePrismL")
    bhb.add_prism(orb_c + Vector((0.0, -0.21, -0.10)), 0.026, 0.026, 0.052, arcane, sides=4, name="SatellitePrismR")

    return _export_weapon(
        "SM_Weapon_SolarStaff",
        ["M_WepObsidian", "M_WepGold", "M_WepGrip", "M_WepGlowEmber", "M_WepGlowArcane"],
    )


# ---------------------------------------------------------------------------
# WEAPON 4: SM_Weapon_VoidfangEdge — Vex's Razor-Curved Twin-Edged Spectral Void-Scythe
# Grip at (0,0,0), extends along +X
# ---------------------------------------------------------------------------

def build_voidfang_spectral_scythe():
    bhb.clear_scene()
    obs = get_wep_mat("M_WepObsidian")
    silver = get_wep_mat("M_WepSilver")
    grip = get_wep_mat("M_WepGrip")
    void = get_wep_mat("M_WepGlowVoid")

    # 1. Rear Curved Spectral Counter-Blade / Pommel Fang (X = -0.44..0.0)
    bhb.add_ribbon(
        [(-0.14, 0.0, 0.0), (-0.28, 0.0, 0.04), (-0.43, 0.0, 0.14)],
        [0.055, 0.072, 0.014],
        [0.024, 0.018, 0.008],
        silver,
        normal_hint=(0.0, 1.0, 0.0),
        bands={1: void},
        tip_point=True,
        name="RearFangBlade",
    )

    # 2. Angular Curved Obsidian Reaper Shaft (grip at 0,0,0 -> head at X=1.02)
    shaft_pts = [
        (-0.15, 0.0, 0.00),
        (0.00, 0.0, 0.00),
        (0.18, 0.0, 0.01),
        (0.52, 0.0, 0.05),
        (0.84, 0.0, 0.04),
        (1.06, 0.0, -0.02),
    ]
    bhb.add_tube(
        shaft_pts,
        [0.024, 0.026, 0.027, 0.028, 0.032, 0.038],
        obs,
        segs=6,
        bands={0: grip, 1: grip, 4: silver},
        name="ScytheShaft",
    )
    # Bone-silver knuckle collars, void energy vein & dorsal serrations along shaft
    for cx, cz in [(-0.14, 0.0), (0.18, 0.01), (0.52, 0.05), (0.82, 0.04)]:
        bhb.add_torus((cx, 0.0, cz), 0.038, 0.011, silver, rot=(0.0, radians(90), 0.0), major_segs=8, minor_segs=4, name="ShaftBand")
    bhb.add_tube(
        [(0.22, 0.0, 0.045), (0.52, 0.0, 0.088), (0.82, 0.0, 0.078)],
        [0.010, 0.012, 0.010],
        void,
        segs=5,
        name="ShaftVoidVein",
    )
    for sx, sz in [(0.34, 0.065), (0.66, 0.082), (0.92, 0.055)]:
        bhb.add_cyl((sx, 0.0, sz), (sx - 0.05, 0.0, sz + 0.075), 0.018, 0.003, silver, segs=4, name="ShaftSpike")

    # 3. Scythe Throat Housing + Floating Violet Void Core + Side Wing Flanges
    bhb.add_box((1.03, 0.0, 0.01), (0.16, 0.068, 0.13), obs, rot=(0.0, radians(14), 0.0), bevel=0.010, name="ScytheThroat")
    for s in (-1, 1):
        bhb.add_box((1.02, s * 0.042, 0.01), (0.12, 0.018, 0.085), silver, rot=(0.0, radians(14), 0.0), bevel=0.005, name="ThroatSidePlate")
    bhb.add_prism((0.97, 0.0, -0.06), 0.045, 0.038, 0.062, void, sides=4, name="VoidThroatCrystal")

    # 4. Primary Razor-Curved Crescent Scythe Blade arcing down & back (Z = +0.08 -> -0.54!)
    # Outer obsidian + bone-silver spine
    blade_spine = [
        (1.06, 0.0, 0.08),
        (1.18, 0.0, -0.08),
        (1.14, 0.0, -0.28),
        (0.98, 0.0, -0.44),
        (0.76, 0.0, -0.53),
    ]
    bhb.add_ribbon(
        blade_spine,
        [0.11, 0.14, 0.13, 0.095, 0.025],
        [0.032, 0.028, 0.024, 0.018, 0.008],
        obs,
        normal_hint=(0.0, 1.0, 0.0),
        bands={1: silver, 3: silver},
        tip_point=True,
        name="ScytheBladeSpine",
    )
    # Jagged Blazing Neon-Violet Spectral Energy Cutting Edge hugging inner curve!
    energy_edge = [
        (1.00, 0.0, -0.02),
        (1.09, 0.0, -0.14),
        (1.05, 0.0, -0.30),
        (0.91, 0.0, -0.42),
        (0.70, 0.0, -0.51),
    ]
    bhb.add_ribbon(
        energy_edge,
        [0.055, 0.095, 0.090, 0.065, 0.018],
        [0.016, 0.014, 0.012, 0.010, 0.006],
        void,
        normal_hint=(0.0, 1.0, 0.0),
        tip_point=True,
        name="ScytheEnergyEdge",
    )

    # 5. Twin Upper Curved Thorn-Blade arching upward (+Z -> +0.34 m!) for iconic twin-edged silhouette
    bhb.add_ribbon(
        [(1.02, 0.0, 0.08), (1.06, 0.0, 0.21), (0.94, 0.0, 0.34)],
        [0.085, 0.075, 0.018],
        [0.026, 0.020, 0.008],
        silver,
        normal_hint=(0.0, 1.0, 0.0),
        bands={1: void},
        tip_point=True,
        name="ScytheUpperHook",
    )

    return _export_weapon(
        "SM_Weapon_VoidfangEdge",
        ["M_WepObsidian", "M_WepSilver", "M_WepGrip", "M_WepGlowVoid"],
    )


# ---------------------------------------------------------------------------
# WEAPON 5: SM_Weapon_GroveHalberd — Bramble's Gnarled Bio-Alchemical Spore-Injector Scythe
# Grip at (0,0,0), gnarled shaft rises along +Z, injector nozzle at muzzle (0.16, 0.0, 1.12)
# ---------------------------------------------------------------------------

def build_grove_bio_injector_scythe():
    bhb.clear_scene()
    iron = get_wep_mat("M_WepIron")
    gold = get_wep_mat("M_WepGold")
    grip = get_wep_mat("M_WepGrip")
    em = get_wep_mat("M_WepGlowEmerald")

    # 1. Twisted Root-Wood & Iron Pommel + Organically Gnarled Crooked Shaft along +Z
    bhb.add_prism((0.0, 0.0, -0.45), 0.042, 0.042, 0.075, iron, sides=5, name="RootPommel")
    shaft_pts = [
        (0.00, 0.00, -0.39),
        (-0.01, 0.01, -0.14),
        (0.00, 0.00, 0.00),
        (0.02, -0.01, 0.22),
        (-0.02, 0.015, 0.54),
        (0.03, 0.00, 0.84),
        (0.08, 0.00, 1.08),
    ]
    bhb.add_tube(
        shaft_pts,
        [0.026, 0.030, 0.030, 0.032, 0.034, 0.040, 0.046],
        grip,
        segs=7,
        bands={4: iron, 5: iron},
        name="GnarledShaft",
    )
    # Tarnished brass hose-clamps & root bands along the gnarled shaft
    for px, py, pz in [(0.02, -0.01, 0.22), (-0.01, 0.01, 0.58), (0.04, 0.0, 0.88)]:
        bhb.add_torus((px, py, pz), 0.046, 0.012, gold, major_segs=8, minor_segs=4, name="BrassShaftBand")

    # 2. Twin Pressurized Glowing Toxic-Emerald Glass Alchemy Vials mounted on Upper Shaft!
    for s, dz in [(1, 0.0), (-1, -0.08)]:
        vx, vy, vz0, vz1 = 0.01, s * 0.095, 0.68 + dz, 0.94 + dz
        bhb.add_cyl((vx, vy, vz0), (vx, vy, vz1), 0.042, 0.042, em, segs=8, name="SporeVialGlass")
        bhb.add_cyl((vx, vy, vz0 - 0.03), (vx, vy, vz0 + 0.02), 0.048, 0.046, gold, segs=8, name="VialBotCap")
        bhb.add_cyl((vx, vy, vz1 - 0.02), (vx, vy, vz1 + 0.035), 0.046, 0.038, gold, segs=8, name="VialTopCap")
        # Curved brass feeder pipe from top of vial into injector chamber
        bhb.add_tube(
            [(vx, vy, vz1 + 0.03), (0.04, s * 0.08, 1.06), (0.09, s * 0.03, 1.11)],
            [0.014, 0.013, 0.014],
            gold,
            segs=5,
            name="VialFeederPipe",
        )

    # 3. Forward-Pointing Brass Pressurized Spore-Injector Nozzle right at Muzzle (0.16, 0.0, 1.12)!
    bhb.add_box((0.08, 0.0, 1.11), (0.13, 0.10, 0.13), iron, bevel=0.012, name="InjectorBreach")
    bhb.add_cyl((0.12, 0.0, 1.12), (0.21, 0.0, 1.12), 0.046, 0.036, gold, segs=8, name="InjectorNozzle")
    bhb.add_cyl((0.18, 0.0, 1.12), (0.24, 0.0, 1.12), 0.026, 0.030, em, segs=8, name="InjectorCore")

    # 4. Fierce Curved Bio-Alchemical Scythe Blade + Venom Channels arching over the nozzle (Z -> 1.44, X -> 0.44)!
    bhb.add_ribbon(
        [(0.06, 0.0, 1.18), (0.14, 0.0, 1.36), (0.31, 0.0, 1.38), (0.45, 0.0, 1.16), (0.42, 0.0, 0.90)],
        [0.10, 0.13, 0.13, 0.10, 0.025],
        [0.034, 0.028, 0.024, 0.018, 0.008],
        iron,
        normal_hint=(0.0, 1.0, 0.0),
        bands={2: gold},
        tip_point=True,
        name="BioScytheSpine",
    )
    # Glowing toxic-emerald bio-venom cutting edge inside the curve!
    bhb.add_ribbon(
        [(0.15, 0.0, 1.29), (0.28, 0.0, 1.30), (0.38, 0.0, 1.13), (0.38, 0.0, 0.92)],
        [0.055, 0.075, 0.065, 0.020],
        [0.014, 0.012, 0.010, 0.006],
        em,
        normal_hint=(0.0, 1.0, 0.0),
        tip_point=True,
        name="BioVenomEdge",
    )
    # Rear thorny counterweight spike on -X back of injector head
    bhb.add_cyl((0.03, 0.0, 1.13), (-0.14, 0.0, 1.22), 0.036, 0.006, iron, segs=5, name="RearThornSpike")

    return _export_weapon(
        "SM_Weapon_GroveHalberd",
        ["M_WepIron", "M_WepGold", "M_WepGrip", "M_WepGlowEmerald"],
    )


# ---------------------------------------------------------------------------
# Studio Lighting, GLB Import + Material Binding & Portrait / Contact Sheet Renders
# ---------------------------------------------------------------------------

def _apply_palette_to_imported(objs, palette):
    """Ensure imported GLB materials match exact linear PBR + emissive values for Cycles."""
    for obj in objs:
        if obj.type != "MESH" or not obj.data:
            continue
        for mat in obj.data.materials:
            if mat is None:
                continue
            spec = palette.get(mat.name)
            if not spec:
                # Handle Blender .001 suffixes on re-import
                base = mat.name.split(".")[0]
                spec = palette.get(base)
            if not spec:
                continue
            mat.use_nodes = True
            bsdf = mat.node_tree.nodes.get("Principled BSDF")
            if bsdf:
                c = spec["color"]
                bsdf.inputs["Base Color"].default_value = (c[0], c[1], c[2], 1.0)
                bsdf.inputs["Metallic"].default_value = float(spec["metallic"])
                bsdf.inputs["Roughness"].default_value = float(spec["roughness"])
                if "Emission Color" in bsdf.inputs:
                    bsdf.inputs["Emission Color"].default_value = (c[0], c[1], c[2], 1.0)
                    bsdf.inputs["Emission Strength"].default_value = float(spec["emissive"])


def _import_glb(path, loc=(0, 0, 0), rot=(0, 0, 0), scale=1.0, palette=None, parent=None):
    before = set(bpy.data.objects)
    bpy.ops.import_scene.gltf(filepath=str(path))
    new_objs = [o for o in bpy.data.objects if o not in before]
    if palette:
        _apply_palette_to_imported(new_objs, palette)
    root = bpy.data.objects.new("Root_" + Path(path).stem, None)
    bpy.context.collection.objects.link(root)
    if parent is not None:
        root.parent = parent
    root.location = loc
    root.rotation_euler = rot
    root.scale = (scale, scale, scale)
    for o in new_objs:
        if o.parent is None:
            o.parent = root
    return root, new_objs


def _recolor_limb_from_hero(limb_objs, hero, hero_palette):
    """Mirror ADuckPlayerCharacter::RefreshVisualsFromClass() material sharing on FootL/R & WingL/R."""
    mapping = {
        "M_HeroArmor": f"M_{hero}Plate",
        "M_HeroGold": f"M_{hero}Trim",
        "M_FeatherYellow": f"M_{hero}Down",
        "M_FeatherCream": f"M_{hero}Down",
        "M_BeakOrange": "M_PortraitBill",
        "M_HeroLeather": "M_PortraitLeather",
    }
    for obj in limb_objs:
        if obj.type != "MESH" or not obj.data:
            continue
        for i, mat in enumerate(obj.data.materials):
            if not mat:
                continue
            base = mat.name.split(".")[0]
            target_key = mapping.get(base)
            if not target_key or target_key not in hero_palette:
                continue
            spec = hero_palette[target_key]
            m_copy = bpy.data.materials.get(f"Preview_{hero}_{target_key}")
            if m_copy is None:
                m_copy = bpy.data.materials.new(f"Preview_{hero}_{target_key}")
                m_copy.use_nodes = True
                bsdf = m_copy.node_tree.nodes.get("Principled BSDF")
                c = spec["color"]
                bsdf.inputs["Base Color"].default_value = (c[0], c[1], c[2], 1.0)
                bsdf.inputs["Metallic"].default_value = float(spec["metallic"])
                bsdf.inputs["Roughness"].default_value = float(spec["roughness"])
                if "Emission Color" in bsdf.inputs:
                    bsdf.inputs["Emission Color"].default_value = (c[0], c[1], c[2], 1.0)
                    bsdf.inputs["Emission Strength"].default_value = float(spec["emissive"])
            obj.data.materials[i] = m_copy


def _add_area_light(name, loc, target, energy, size, color):
    ldata = bpy.data.lights.new(name=name, type="AREA")
    ldata.energy = energy
    ldata.size = size
    ldata.color = color
    lobj = bpy.data.objects.new(name=name, object_data=ldata)
    bpy.context.collection.objects.link(lobj)
    lobj.location = Vector(loc)
    direction = Vector(target) - Vector(loc)
    lobj.rotation_euler = direction.to_track_quat("-Z", "Y").to_euler()
    return lobj


def _point_camera(cam_obj, loc, target, lens=52.0):
    cam_obj.location = Vector(loc)
    direction = Vector(target) - Vector(loc)
    cam_obj.rotation_euler = direction.to_track_quat("-Z", "Y").to_euler()
    cam_obj.data.lens = lens


def _setup_cycles(res_x, res_y, samples=48, bg_rgb=(0.025, 0.032, 0.048)):
    scene = bpy.context.scene
    scene.render.engine = "CYCLES"
    scene.cycles.device = "CPU"
    scene.cycles.samples = samples
    scene.cycles.use_denoising = True
    scene.cycles.max_bounces = 6
    scene.cycles.diffuse_bounces = 3
    scene.cycles.glossy_bounces = 3
    scene.render.resolution_x = res_x
    scene.render.resolution_y = res_y
    scene.render.resolution_percentage = 100
    scene.render.image_settings.file_format = "PNG"
    scene.render.image_settings.color_mode = "RGBA"
    scene.view_settings.view_transform = "AgX"
    scene.view_settings.look = "AgX - Medium High Contrast"

    world = bpy.data.worlds.new("StudioWorld")
    scene.world = world
    world.use_nodes = True
    bg = world.node_tree.nodes.get("Background")
    if bg:
        bg.inputs["Color"].default_value = (*bg_rgb, 1.0)
        bg.inputs["Strength"].default_value = 0.65


# ---------------------------------------------------------------------------
# 5 Matching 512x512 Champion Select Studio Portraits
# ---------------------------------------------------------------------------

PORTRAIT_SPECS = {
    "Aegis": {
        "cam_loc": (1.85, -1.15, 1.38),
        "target": (0.04, 0.00, 1.12),
        "lens": 56.0,
        "bg_dark": (0.018, 0.032, 0.052),
        "bg_glow": (0.06, 0.24, 0.34),
        "rim_color": (0.35, 0.90, 1.0),
        "key_color": (1.0, 0.93, 0.82),
    },
    "Strider": {
        "cam_loc": (1.92, -1.15, 1.40),
        "target": (0.04, 0.02, 1.18),
        "lens": 54.0,
        "bg_dark": (0.024, 0.032, 0.044),
        "bg_glow": (0.28, 0.14, 0.04),
        "rim_color": (1.0, 0.68, 0.25),
        "key_color": (0.98, 0.95, 0.90),
    },
    "PyreSeer": {
        "cam_loc": (2.28, -1.25, 1.46),
        "target": (-0.02, 0.00, 1.28),
        "lens": 52.0,
        "bg_dark": (0.032, 0.014, 0.058),
        "bg_glow": (0.34, 0.12, 0.06),
        "rim_color": (1.0, 0.72, 0.30),
        "key_color": (1.0, 0.92, 0.80),
    },
    "UmbraBlade": {
        "cam_loc": (2.02, -1.18, 1.36),
        "target": (0.04, 0.02, 1.16),
        "lens": 54.0,
        "bg_dark": (0.024, 0.012, 0.042),
        "bg_glow": (0.30, 0.06, 0.36),
        "rim_color": (0.88, 0.32, 1.0),
        "key_color": (0.94, 0.90, 1.0),
    },
    "VerdantWarden": {
        "cam_loc": (2.24, -1.26, 1.44),
        "target": (0.02, 0.02, 1.24),
        "lens": 52.0,
        "bg_dark": (0.014, 0.036, 0.024),
        "bg_glow": (0.08, 0.30, 0.14),
        "rim_color": (0.35, 1.0, 0.55),
        "key_color": (1.0, 0.95, 0.84),
    },
}


def render_portraits():
    hero_palette = json.loads((MESH_DIR / "hero_palette.json").read_text())
    outputs = []
    for hero, spec in PORTRAIT_SPECS.items():
        bhb.clear_scene()
        _setup_cycles(512, 512, samples=48, bg_rgb=spec["bg_dark"])

        # Import hero body
        _import_glb(MESH_DIR / f"SM_DuckHero_{hero}.glb", palette=hero_palette)

        # Smooth seamless giant backdrop plane centered along camera axis with radial studio vignette (ZERO hard line!)
        view_dir = (Vector(spec["target"]) - Vector(spec["cam_loc"])).normalized()
        bg_pos = Vector(spec["target"]) + view_dir * 3.0
        bpy.ops.mesh.primitive_plane_add(size=18.0, location=bg_pos)
        backdrop = bpy.context.active_object
        backdrop.rotation_euler = (-view_dir).to_track_quat("Z", "Y").to_euler()
        bg_mat = bpy.data.materials.new("PortraitBackdrop")
        bg_mat.use_nodes = True
        nt = bg_mat.node_tree
        nt.nodes.clear()
        out_n = nt.nodes.new("ShaderNodeOutputMaterial")
        em_n = nt.nodes.new("ShaderNodeEmission")
        em_n.inputs["Strength"].default_value = 1.0
        mix_n = nt.nodes.new("ShaderNodeMix")
        mix_n.data_type = "RGBA"
        # Fac=0 (outer edges) -> bg_dark, Fac=1 (center behind hero) -> bg_glow
        mix_n.inputs["A"].default_value = (*spec["bg_dark"], 1.0)
        mix_n.inputs["B"].default_value = (*spec["bg_glow"], 1.0)
        grad_n = nt.nodes.new("ShaderNodeTexGradient")
        grad_n.gradient_type = "SPHERICAL"
        map_n = nt.nodes.new("ShaderNodeMapping")
        map_n.inputs["Scale"].default_value = (0.55, 0.55, 1.0)
        tc_n = nt.nodes.new("ShaderNodeTexCoord")
        ramp_n = nt.nodes.new("ShaderNodeValToRGB")
        ramp_n.color_ramp.elements[0].position = 0.0
        ramp_n.color_ramp.elements[0].color = (0.0, 0.0, 0.0, 1.0)
        ramp_n.color_ramp.elements[1].position = 0.92
        ramp_n.color_ramp.elements[1].color = (1.0, 1.0, 1.0, 1.0)
        nt.links.new(tc_n.outputs["Object"], map_n.inputs["Vector"])
        nt.links.new(map_n.outputs["Vector"], grad_n.inputs["Vector"])
        nt.links.new(grad_n.outputs["Fac"], ramp_n.inputs["Fac"])
        nt.links.new(ramp_n.outputs["Color"], mix_n.inputs["Factor"])
        nt.links.new(mix_n.outputs["Result"], em_n.inputs["Color"])
        nt.links.new(em_n.outputs["Emission"], out_n.inputs["Surface"])
        backdrop.data.materials.append(bg_mat)

        # Heroic 3-point studio portrait lighting (clean key, cool fill, hero-colored rim!)
        _add_area_light("KeyLight", (2.4, -2.2, 2.5), spec["target"], 250.0, 1.8, spec["key_color"])
        _add_area_light("FillLight", (1.6, 2.2, 1.3), spec["target"], 95.0, 2.2, (0.76, 0.86, 1.0))
        _add_area_light("RimLight", (-1.5, 1.1, 2.4), spec["target"], 300.0, 1.6, spec["rim_color"])
        _add_area_light("FrontRim", (1.2, 1.5, 2.2), spec["target"], 85.0, 1.4, spec["rim_color"])

        cam_data = bpy.data.cameras.new("PortraitCam")
        cam_obj = bpy.data.objects.new("PortraitCam", cam_data)
        bpy.context.collection.objects.link(cam_obj)
        _point_camera(cam_obj, spec["cam_loc"], spec["target"], lens=spec["lens"])
        bpy.context.scene.camera = cam_obj

        out_png = UI_DIR / f"T_UI_Portrait_{hero}.png"
        bpy.context.scene.render.filepath = str(out_png)
        bpy.ops.render.render(write_still=True)
        outputs.append(str(out_png))
        print(f"[PORTRAIT] Rendered 512x512 studio portrait -> {out_png}")
    return outputs


# ---------------------------------------------------------------------------
# 2-Row Front 3/4 + Rear 3/4 Studio Contact Sheet (Heroes + Limbs + Weapons!)
# ---------------------------------------------------------------------------

HERO_WEAPON_LOADOUT = [
    ("Aegis", "SM_Weapon_ThundercladBlade", (0.18, -0.48, 0.56), (radians(8), radians(-34), radians(-14)), 0.84),
    ("Strider", "SM_Weapon_StarforgedCarbine", (0.18, -0.44, 0.56), (0.0, 0.0, radians(-4)), 0.80),
    ("PyreSeer", "SM_Weapon_SolarStaff", (0.18, -0.46, 0.54), (radians(-10), radians(16), radians(-8)), 0.86),
    ("UmbraBlade", "SM_Weapon_VoidfangEdge", (0.18, -0.48, 0.56), (radians(6), radians(-26), radians(-18)), 0.84),
    ("VerdantWarden", "SM_Weapon_GroveHalberd", (0.18, -0.48, 0.54), (radians(-10), radians(18), radians(-10)), 0.86),
]


def _spawn_full_hero_stage(hero, wep_name, wep_off, wep_rot, wep_scale, loc, yaw_deg, hero_palette, wep_palette):
    root = bpy.data.objects.new(f"Stage_{hero}_{int(yaw_deg)}", None)
    bpy.context.collection.objects.link(root)
    root.location = Vector(loc)
    root.rotation_euler = (0.0, 0.0, radians(yaw_deg))

    # Body
    _import_glb(MESH_DIR / f"SM_DuckHero_{hero}.glb", palette=hero_palette, parent=root)

    # Shared articulated Feet & Wings recolored via RefreshVisualsFromClass() contract!
    limb_mounts = [
        ("SM_DuckHero_FootL.glb", (-0.02, 0.15, 0.26)),
        ("SM_DuckHero_FootR.glb", (-0.02, -0.15, 0.26)),
        ("SM_DuckHero_WingL.glb", (-0.04, 0.32, 0.56)),
        ("SM_DuckHero_WingR.glb", (-0.04, -0.32, 0.56)),
    ]
    for glb_name, l_off in limb_mounts:
        p = MESH_DIR / glb_name
        if p.is_file():
            _, objs = _import_glb(p, loc=l_off, palette=None, parent=root)
            _recolor_limb_from_hero(objs, hero, hero_palette)

    # Signature Weapon mounted in right hand!
    _import_glb(
        MESH_DIR / f"{wep_name}.glb",
        loc=wep_off,
        rot=wep_rot,
        scale=wep_scale,
        palette=wep_palette,
        parent=root,
    )

    # Subtle dark plinth disk underneath feet (Z = -0.02..0.0)
    bpy.ops.mesh.primitive_cylinder_add(vertices=20, radius=0.58, depth=0.04, location=(loc[0], loc[1], loc[2] - 0.02))
    plinth = bpy.context.active_object
    pm = bpy.data.materials.get("PreviewPlinth")
    if pm is None:
        pm = bpy.data.materials.new("PreviewPlinth")
        pm.use_nodes = True
        bsdf = pm.node_tree.nodes.get("Principled BSDF")
        bsdf.inputs["Base Color"].default_value = (0.04, 0.05, 0.075, 1.0)
        bsdf.inputs["Roughness"].default_value = 0.55
        bsdf.inputs["Metallic"].default_value = 0.25
    plinth.data.materials.append(pm)


def render_heroes_contact_sheet():
    bhb.clear_scene()
    hero_palette = json.loads((MESH_DIR / "hero_palette.json").read_text())
    wep_palette = json.loads((MESH_DIR / "weapon_palette.json").read_text())
    _setup_cycles(2400, 1200, samples=40, bg_rgb=(0.032, 0.038, 0.056))

    # Camera looks from -Y toward +Y (X = left-to-right across 5 heroes, Z = top row & bottom row!)
    x_cols = [-4.0, -2.0, 0.0, 2.0, 4.0]
    for idx, (hero, wep_name, wep_off, wep_rot, wep_scale) in enumerate(HERO_WEAPON_LOADOUT):
        xc = x_cols[idx]
        # Top Row (Z = +0.25): FRONT 3/4 view (hero +X faces camera -Y + slight +X angle => yaw = -62 deg!)
        _spawn_full_hero_stage(hero, wep_name, wep_off, wep_rot, wep_scale, (xc, 0.0, 0.25), -62.0, hero_palette, wep_palette)
        # Bottom Row (Z = -2.25): REAR 3/4 view (exact 3rd-person gameplay angle => yaw = +118 deg!)
        _spawn_full_hero_stage(hero, wep_name, wep_off, wep_rot, wep_scale, (xc, 0.0, -2.25), 118.0, hero_palette, wep_palette)

    # Studio backdrop plane
    bpy.ops.mesh.primitive_plane_add(size=24.0, location=(0.0, 2.4, -0.3), rotation=(radians(90), 0.0, 0.0))
    bg_plane = bpy.context.active_object
    bm = bpy.data.materials.new("SheetBG")
    bm.use_nodes = True
    bm.node_tree.nodes.get("Principled BSDF").inputs["Base Color"].default_value = (0.025, 0.030, 0.048, 1.0)
    bm.node_tree.nodes.get("Principled BSDF").inputs["Roughness"].default_value = 0.92
    bg_plane.data.materials.append(bm)

    # Clean studio lighting covering both rows
    _add_area_light("KeyTop", (-4.0, -7.0, 5.5), (0.0, 0.0, -0.1), 1600.0, 5.0, (1.0, 0.96, 0.90))
    _add_area_light("FillRight", (5.5, -6.5, 1.5), (0.0, 0.0, -0.3), 850.0, 5.5, (0.76, 0.88, 1.0))
    _add_area_light("RimBack", (0.0, 1.8, 5.0), (0.0, 0.0, -0.3), 1200.0, 8.0, (0.85, 0.94, 1.0))
    _add_area_light("LowFill", (0.0, -6.0, -3.5), (0.0, 0.0, -1.2), 650.0, 6.0, (0.88, 0.90, 1.0))

    cam_data = bpy.data.cameras.new("SheetCam")
    cam_data.type = "ORTHO"
    cam_data.ortho_scale = 10.6
    cam_obj = bpy.data.objects.new("SheetCam", cam_data)
    bpy.context.collection.objects.link(cam_obj)
    cam_obj.location = (0.0, -9.0, -0.12)
    cam_obj.rotation_euler = (radians(90), 0.0, 0.0)
    bpy.context.scene.camera = cam_obj

    out_png = QA_DIR / "heroes_preview.png"
    bpy.context.scene.render.filepath = str(out_png)
    bpy.ops.render.render(write_still=True)
    print(f"[CONTACT SHEET] Rendered 2-row Heroes + Weapons preview -> {out_png}")
    return str(out_png)


def render_weapons_contact_sheet(weapon_infos):
    bhb.clear_scene()
    wep_palette = json.loads((MESH_DIR / "weapon_palette.json").read_text())
    _setup_cycles(2200, 900, samples=36, bg_rgb=(0.032, 0.038, 0.056))

    x_cols = [-3.6, -1.8, 0.0, 1.8, 3.6]
    # Rotate vertical polearms slightly or keep upright while angling horizontal weapons cleanly to fill columns
    rot_map = {
        "SM_Weapon_ThundercladBlade": (radians(18), radians(-42), radians(-18)),
        "SM_Weapon_StarforgedCarbine": (radians(14), radians(-12), radians(-20)),
        "SM_Weapon_SolarStaff": (radians(10), radians(16), radians(-24)),
        "SM_Weapon_VoidfangEdge": (radians(16), radians(-34), radians(-22)),
        "SM_Weapon_GroveHalberd": (radians(12), radians(18), radians(-24)),
    }
    for idx, info in enumerate(weapon_infos):
        xc = x_cols[idx]
        bmin, bmax = info["bmin"], info["bmax"]
        cx = 0.5 * (bmin[0] + bmax[0])
        cz = 0.5 * (bmin[2] + bmax[2])
        rot = rot_map[info["name"]]
        # Center bounding box center cleanly at (xc, 0, 0)
        offset = -(Euler(rot, "XYZ").to_matrix() @ Vector((cx, 0.0, cz)))
        _import_glb(info["path"], loc=(xc + offset.x, offset.y, offset.z), rot=rot, palette=wep_palette)

    _add_area_light("KeyWep", (-3.5, -5.5, 4.0), (0.0, 0.0, 0.0), 1100.0, 4.0, (1.0, 0.96, 0.90))
    _add_area_light("FillWep", (4.0, -5.0, 1.0), (0.0, 0.0, 0.0), 600.0, 4.5, (0.76, 0.88, 1.0))
    _add_area_light("RimWep", (0.0, 2.2, 3.5), (0.0, 0.0, 0.0), 850.0, 6.0, (0.85, 0.94, 1.0))

    cam_data = bpy.data.cameras.new("WepCam")
    cam_data.type = "ORTHO"
    cam_data.ortho_scale = 9.4
    cam_obj = bpy.data.objects.new("WepCam", cam_data)
    bpy.context.collection.objects.link(cam_obj)
    cam_obj.location = (0.0, -7.5, 0.0)
    cam_obj.rotation_euler = (radians(90), 0.0, 0.0)
    bpy.context.scene.camera = cam_obj

    out_png = QA_DIR / "weapons_preview.png"
    bpy.context.scene.render.filepath = str(out_png)
    bpy.ops.render.render(write_still=True)
    print(f"[WEAPON SHEET] Rendered standalone 5-weapon showcase -> {out_png}")
    return str(out_png)


def run_all():
    write_weapon_palette()
    weapon_infos = [
        build_thunderclad_pilebunker(),
        build_starforged_revolver_rifle(),
        build_solar_astrolabe_scepter(),
        build_voidfang_spectral_scythe(),
        build_grove_bio_injector_scythe(),
    ]
    portraits = render_portraits()
    heroes_sheet = render_heroes_contact_sheet()
    weapons_sheet = render_weapons_contact_sheet(weapon_infos)
    summary = {
        "weapons": weapon_infos,
        "portraits": portraits,
        "heroes_preview": heroes_sheet,
        "weapons_preview": weapons_sheet,
    }
    print("DUCK_HERO_WEAPONS_AND_PORTRAITS_OK " + json.dumps(summary))


if __name__ == "__main__":
    run_all()
