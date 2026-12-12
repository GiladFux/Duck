"""
High-Resolution Semi-Realistic Stylized 3D Weapon Generator for Duck (UE 5.9).

Generates 3 held hero weapons matching their painted icons:
  1. SM_Weapon_ThundercladBlade.glb  (~1.55m rune-carved storm greatsword)
  2. SM_Weapon_StarforgedCarbine.glb (~1.15m arcane sci-fantasy rifle)
  3. SM_Weapon_VoidfangEdge.glb      (~1.35m curved serrated void-crystal blade)

Orientation & Pivot Contract (Held Weapons):
  - Pivot (0, 0, 0) = grip/handle center where the player duck's wing holds the weapon.
  - Forward / Pointing = +X (blade tip / gun muzzle points along +X).
  - Up / Spine / Sight = +Z.
  - Scale = meters (glTF -> Unreal cm: 1m = 100 UU).

Run headlessly:
    /home/gilad/.local/bin/blender --background --python Tools/blender/build_weapons.py

Optional Cycles studio contact sheet verification:
    /home/gilad/.local/bin/blender --background --python Tools/blender/build_weapons.py -- --contact-sheet /path/to/sheet.png
"""
import math
import os
import sys
import bpy
import bmesh
from mathutils import Vector, Euler, Matrix

if "__file__" in globals():
    PROJECT_ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
else:
    PROJECT_ROOT = "/home/gilad/Projects/Duck"
OUT_DIR = os.path.join(PROJECT_ROOT, "AssetsStaging", "Meshes")
os.makedirs(OUT_DIR, exist_ok=True)


# ---------------------------------------------------------------------------
# Core Scene, Material, Shading & BMesh Helpers
# ---------------------------------------------------------------------------

def clear_scene():
    """Safely clear all scene objects & data blocks (works in both headless & live blender-mcp)."""
    if bpy.context.active_object and bpy.context.active_object.mode != "OBJECT":
        try:
            bpy.ops.object.mode_set(mode="OBJECT")
        except Exception:
            pass
    for obj in list(bpy.data.objects):
        bpy.data.objects.remove(obj, do_unlink=True)
    for col in list(bpy.data.collections):
        bpy.data.collections.remove(col)
    for block_store in (
        bpy.data.meshes,
        bpy.data.materials,
        bpy.data.lights,
        bpy.data.cameras,
        bpy.data.curves,
        bpy.data.images,
    ):
        for item in list(block_store):
            if item.users == 0:
                block_store.remove(item)


def make_mat(
    name,
    rgba,
    roughness=0.4,
    metallic=0.0,
    emission=None,
    emission_strength=0.0,
    coat=0.0,
    coat_roughness=0.1,
    specular=0.5,
):
    mat = bpy.data.materials.get(name)
    if mat is None:
        mat = bpy.data.materials.new(name=name)
    mat.use_nodes = True
    bsdf = mat.node_tree.nodes.get("Principled BSDF")
    if bsdf:
        bsdf.inputs["Base Color"].default_value = rgba
        bsdf.inputs["Roughness"].default_value = roughness
        bsdf.inputs["Metallic"].default_value = metallic
        if "Specular IOR Level" in bsdf.inputs:
            bsdf.inputs["Specular IOR Level"].default_value = specular
        if coat > 0.0 and "Coat Weight" in bsdf.inputs:
            bsdf.inputs["Coat Weight"].default_value = coat
            if "Coat Roughness" in bsdf.inputs:
                bsdf.inputs["Coat Roughness"].default_value = coat_roughness
        if emission is not None and "Emission Color" in bsdf.inputs:
            bsdf.inputs["Emission Color"].default_value = emission
            bsdf.inputs["Emission Strength"].default_value = emission_strength
    return mat


def assign_mat(obj, mat):
    if mat is None:
        return
    if obj.data.materials:
        obj.data.materials[0] = mat
    else:
        obj.data.materials.append(mat)


def set_shading(obj, smooth=True, sharp_angle_deg=38.0):
    mesh = obj.data
    bm = bmesh.new()
    bm.from_mesh(mesh)
    bm.edges.ensure_lookup_table()
    bm.faces.ensure_lookup_table()
    for f in bm.faces:
        f.smooth = smooth
    if smooth and sharp_angle_deg is not None:
        thresh = math.radians(sharp_angle_deg)
        for e in bm.edges:
            if len(e.link_faces) == 2:
                ang = e.calc_face_angle(0.0)
                e.smooth = ang < thresh
            else:
                e.smooth = False
    bm.to_mesh(mesh)
    bm.free()
    mesh.update()


def apply_bevel(obj, width=0.004, segments=1, angle_limit_deg=32.0):
    if width <= 0.0:
        return
    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    mod = obj.modifiers.new(name="Bevel", type="BEVEL")
    mod.width = width
    mod.segments = segments
    mod.limit_method = "ANGLE"
    mod.angle_limit = math.radians(angle_limit_deg)
    mod.miter_outer = "MITER_ARC"
    mod.use_clamp_overlap = True
    bpy.ops.object.modifier_apply(modifier=mod.name)


def apply_weighted_normal(obj):
    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    mod = obj.modifiers.new(name="WeightedNormal", type="WEIGHTED_NORMAL")
    mod.keep_sharp = True
    mod.weight = 50
    bpy.ops.object.modifier_apply(modifier=mod.name)


def finish_bmesh(
    bm,
    name,
    mat,
    location=(0, 0, 0),
    rotation=(0, 0, 0),
    scale=(1, 1, 1),
    bevel=0.0,
    bevel_segs=1,
    bevel_angle=32.0,
    smooth=True,
    sharp_angle_deg=38.0,
):
    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-5)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    mesh = bpy.data.meshes.new(name)
    bm.to_mesh(mesh)
    bm.free()

    obj = bpy.data.objects.new(name, mesh)
    bpy.context.collection.objects.link(obj)
    obj.location = location
    obj.rotation_euler = rotation
    obj.scale = scale

    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)

    if bevel > 0.0:
        apply_bevel(obj, width=bevel, segments=bevel_segs, angle_limit_deg=bevel_angle)

    set_shading(obj, smooth=smooth, sharp_angle_deg=sharp_angle_deg)
    assign_mat(obj, mat)
    return obj


def build_loft(
    rings_pts,
    name="Loft",
    mat=None,
    cap_start=True,
    cap_end=True,
    tip_start=None,
    tip_end=None,
    bevel=0.0,
    bevel_segs=1,
    bevel_angle=35.0,
    smooth=True,
    sharp_angle_deg=38.0,
    location=(0, 0, 0),
    rotation=(0, 0, 0),
):
    """Build a watertight quad-lofted mesh from ordered vertex rings."""
    bm = bmesh.new()
    bm_rings = [[bm.verts.new(Vector(p)) for p in ring] for ring in rings_pts]
    n_rings = len(bm_rings)
    n_seg = len(bm_rings[0])

    for r in range(n_rings - 1):
        r0 = bm_rings[r]
        r1 = bm_rings[r + 1]
        for i in range(n_seg):
            ni = (i + 1) % n_seg
            bm.faces.new((r0[i], r0[ni], r1[ni], r1[i]))

    if tip_start is not None:
        tv = bm.verts.new(Vector(tip_start))
        r0 = bm_rings[0]
        for i in range(n_seg):
            ni = (i + 1) % n_seg
            bm.faces.new((r0[ni], r0[i], tv))
    elif cap_start and n_seg >= 3:
        if n_seg <= 6:
            bm.faces.new(list(reversed(bm_rings[0])))
        else:
            center = sum((v.co for v in bm_rings[0]), Vector((0, 0, 0))) / n_seg
            cv = bm.verts.new(center)
            for i in range(n_seg):
                ni = (i + 1) % n_seg
                bm.faces.new((bm_rings[0][ni], bm_rings[0][i], cv))

    if tip_end is not None:
        tv = bm.verts.new(Vector(tip_end))
        rl = bm_rings[-1]
        for i in range(n_seg):
            ni = (i + 1) % n_seg
            bm.faces.new((rl[i], rl[ni], tv))
    elif cap_end and n_seg >= 3:
        if n_seg <= 6:
            bm.faces.new(bm_rings[-1])
        else:
            center = sum((v.co for v in bm_rings[-1]), Vector((0, 0, 0))) / n_seg
            cv = bm.verts.new(center)
            for i in range(n_seg):
                ni = (i + 1) % n_seg
                bm.faces.new((bm_rings[-1][i], bm_rings[-1][ni], cv))

    return finish_bmesh(
        bm,
        name=name,
        mat=mat,
        location=location,
        rotation=rotation,
        bevel=bevel,
        bevel_segs=bevel_segs,
        bevel_angle=bevel_angle,
        smooth=smooth,
        sharp_angle_deg=sharp_angle_deg,
    )


def build_extruded_xz(
    pts_xz,
    half_y,
    name="PlateXZ",
    mat=None,
    y_center=0.0,
    chamfer_y=0.0,
    inset_frac=0.0,
    bevel=0.0,
    bevel_segs=1,
    bevel_angle=32.0,
    smooth=True,
    sharp_angle_deg=36.0,
):
    """
    Build a crisp stylized solid from a CCW 2D polygon in the XZ plane extruded symmetrically in Y.
    Optionally adds a clean beveled face taper (chamfer_y / inset_frac) on +/-Y without boolean mess.
    """
    bm = bmesh.new()
    n = len(pts_xz)
    cx = sum(p[0] for p in pts_xz) / n
    cz = sum(p[1] for p in pts_xz) / n

    if chamfer_y > 0.0 and inset_frac > 0.0:
        inner_y = max(0.0005, half_y - chamfer_y)
        r_neg_outer = []
        r_neg_inner = []
        r_pos_inner = []
        r_pos_outer = []
        for x, z in pts_xz:
            ix = cx + (x - cx) * (1.0 - inset_frac)
            iz = cz + (z - cz) * (1.0 - inset_frac)
            r_neg_outer.append(bm.verts.new(Vector((ix, y_center - half_y, iz))))
            r_neg_inner.append(bm.verts.new(Vector((x, y_center - inner_y, z))))
            r_pos_inner.append(bm.verts.new(Vector((x, y_center + inner_y, z))))
            r_pos_outer.append(bm.verts.new(Vector((ix, y_center + half_y, iz))))

        for i in range(n):
            ni = (i + 1) % n
            bm.faces.new((r_neg_outer[i], r_neg_outer[ni], r_neg_inner[ni], r_neg_inner[i]))
            bm.faces.new((r_neg_inner[i], r_neg_inner[ni], r_pos_inner[ni], r_pos_inner[i]))
            bm.faces.new((r_pos_inner[i], r_pos_inner[ni], r_pos_outer[ni], r_pos_outer[i]))

        # Cap faces (triangulate cleanly for concave polygons using earclip via bmesh.ops)
        f_neg = bm.faces.new(list(reversed(r_neg_outer)))
        f_pos = bm.faces.new(r_pos_outer)
        bmesh.ops.triangulate(bm, faces=[f_neg, f_pos])
    else:
        r_neg = [bm.verts.new(Vector((x, y_center - half_y, z))) for x, z in pts_xz]
        r_pos = [bm.verts.new(Vector((x, y_center + half_y, z))) for x, z in pts_xz]
        for i in range(n):
            ni = (i + 1) % n
            bm.faces.new((r_neg[i], r_neg[ni], r_pos[ni], r_pos[i]))
        f_neg = bm.faces.new(list(reversed(r_neg)))
        f_pos = bm.faces.new(r_pos)
        bmesh.ops.triangulate(bm, faces=[f_neg, f_pos])

    return finish_bmesh(
        bm,
        name=name,
        mat=mat,
        bevel=bevel,
        bevel_segs=bevel_segs,
        bevel_angle=bevel_angle,
        smooth=smooth,
        sharp_angle_deg=sharp_angle_deg,
    )


def build_box_prism(
    x0, x1, y0, y1, z0, z1,
    name="Box",
    mat=None,
    rotation=(0, 0, 0),
    bevel=0.003,
    bevel_segs=1,
    sharp_angle_deg=38.0,
):
    """Axis-aligned beveled box with optional rotation around its center."""
    cx = 0.5 * (x0 + x1)
    cy = 0.5 * (y0 + y1)
    cz = 0.5 * (z0 + z1)
    sx = abs(x1 - x0)
    sy = abs(y1 - y0)
    sz = abs(z1 - z0)
    bm = bmesh.new()
    bmesh.ops.create_cube(bm, size=1.0)
    for v in bm.verts:
        v.co.x *= sx
        v.co.y *= sy
        v.co.z *= sz
    return finish_bmesh(
        bm,
        name=name,
        mat=mat,
        location=(cx, cy, cz),
        rotation=rotation,
        bevel=bevel,
        bevel_segs=bevel_segs,
        sharp_angle_deg=sharp_angle_deg,
    )


def build_cyl_x(
    x0, x1, ry0, rz0, ry1=None, rz1=None,
    y_off=0.0, z_off=0.0,
    segments=12,
    flute_amp=0.0,
    flute_count=0,
    name="CylX",
    mat=None,
    cap_start=True,
    cap_end=True,
    bevel=0.0,
    bevel_segs=1,
    sharp_angle_deg=38.0,
):
    """Cylinder or tapered/fluted tube aligned along +X."""
    if ry1 is None:
        ry1 = ry0
    if rz1 is None:
        rz1 = rz0
    rings = []
    for x, ry, rz in ((x0, ry0, rz0), (x1, ry1, rz1)):
        ring = []
        for i in range(segments):
            a = 2.0 * math.pi * i / segments
            r_mod = 1.0 + (flute_amp * math.cos(flute_count * a) if flute_count > 0 else 0.0)
            ring.append((x, y_off + math.cos(a) * ry * r_mod, z_off + math.sin(a) * rz * r_mod))
        rings.append(ring)
    return build_loft(
        rings,
        name=name,
        mat=mat,
        cap_start=cap_start,
        cap_end=cap_end,
        bevel=bevel,
        bevel_segs=bevel_segs,
        sharp_angle_deg=sharp_angle_deg,
    )


def build_ring_x(
    x_center, width_x, ry, rz,
    y_off=0.0, z_off=0.0,
    tilt_y=0.0,
    segments=12,
    chamfer=0.0025,
    name="RingX",
    mat=None,
    sharp_angle_deg=38.0,
):
    """Beveled oval collar or leather-wrap ring around the X axis."""
    rot = Euler((0.0, tilt_y, 0.0), "XYZ").to_matrix()
    hx = 0.5 * width_x
    c = Vector((x_center, y_off, z_off))
    profiles = [
        (-hx, 0.88),
        (-hx + chamfer, 1.00),
        (hx - chamfer, 1.00),
        (hx, 0.88),
    ]
    rings = []
    for lx, r_mul in profiles:
        ring = []
        for i in range(segments):
            a = 2.0 * math.pi * i / segments
            local_pt = Vector((lx, math.cos(a) * ry * r_mul, math.sin(a) * rz * r_mul))
            ring.append(c + (rot @ local_pt))
        rings.append(ring)
    return build_loft(
        rings,
        name=name,
        mat=mat,
        cap_start=True,
        cap_end=True,
        sharp_angle_deg=sharp_angle_deg,
    )


def build_faceted_gem_y(
    center_xz, half_x, half_z, half_y,
    table_scale=0.48,
    y_center=0.0,
    sides=4,
    name="Gem",
    mat=None,
    sharp_angle_deg=25.0,
):
    """Symmetric double-sided faceted crystal gem protruding along +/-Y (viewed in XZ plane)."""
    cx, cz = center_xz
    bm = bmesh.new()
    angles = [2.0 * math.pi * i / sides for i in range(sides)]

    # Girdle ring at y_center
    girdle = [
        bm.verts.new(Vector((cx + math.cos(a) * half_x, y_center, cz + math.sin(a) * half_z)))
        for a in angles
    ]
    # Crown table rings at +/-Y
    pos_table = [
        bm.verts.new(Vector((cx + math.cos(a) * half_x * table_scale, y_center + half_y * 0.72, cz + math.sin(a) * half_z * table_scale)))
        for a in angles
    ]
    neg_table = [
        bm.verts.new(Vector((cx + math.cos(a) * half_x * table_scale, y_center - half_y * 0.72, cz + math.sin(a) * half_z * table_scale)))
        for a in angles
    ]
    pos_tip = bm.verts.new(Vector((cx, y_center + half_y, cz)))
    neg_tip = bm.verts.new(Vector((cx, y_center - half_y, cz)))

    for i in range(sides):
        ni = (i + 1) % sides
        bm.faces.new((girdle[i], girdle[ni], pos_table[ni], pos_table[i]))
        bm.faces.new((pos_table[i], pos_table[ni], pos_tip))
        bm.faces.new((girdle[ni], girdle[i], neg_table[i], neg_table[ni]))
        bm.faces.new((neg_table[ni], neg_table[i], neg_tip))

    return finish_bmesh(bm, name=name, mat=mat, smooth=True, sharp_angle_deg=sharp_angle_deg)


def join_and_export_weapon(parts, asset_name, expected_mats):
    """
    Join weapon sub-parts preserving exact (0,0,0) grip pivot and +X forward orientation.
    Applies clean transforms, weighted normals, smart UV unwrap, and exports GLB.
    """
    bpy.ops.object.select_all(action="DESELECT")
    for p in parts:
        p.select_set(True)
    bpy.context.view_layer.objects.active = parts[0]
    if len(parts) > 1:
        bpy.ops.object.join()

    obj = bpy.context.active_object
    obj.name = asset_name

    # Apply transforms cleanly while keeping grip center at exact world origin (0, 0, 0)
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)

    # Order material slots cleanly to match expected_mats order
    # (keep only assigned slots, verify all expected exist)
    present_names = [m.name for m in obj.data.materials if m is not None]
    for m_name in expected_mats:
        if m_name not in present_names:
            raise RuntimeError(f"{asset_name} missing expected material slot: {m_name} (has {present_names})")

    # Compute weighted normals respecting sharp edges for silky stylized hard-surface shading
    apply_weighted_normal(obj)

    # Clean Smart UV unwrap for UE5 lightmaps & stylized shaders
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.uv.smart_project(angle_limit=math.radians(66.0), island_margin=0.015)
    bpy.ops.object.mode_set(mode="OBJECT")

    # Metrics
    tri_count = sum(max(0, len(p.vertices) - 2) for p in obj.data.polygons)
    xs = [v.co.x for v in obj.data.vertices]
    ys = [v.co.y for v in obj.data.vertices]
    zs = [v.co.z for v in obj.data.vertices]
    bounds = (min(xs), max(xs), min(ys), max(ys), min(zs), max(zs))
    dims = (bounds[1] - bounds[0], bounds[3] - bounds[2], bounds[5] - bounds[4])
    mat_slots = [m.name for m in obj.data.materials if m is not None]

    out_path = os.path.join(OUT_DIR, f"{asset_name}.glb")
    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    bpy.ops.export_scene.gltf(
        filepath=out_path,
        export_format="GLB",
        use_selection=True,
        export_apply=True,
        export_yup=True,
        export_normals=True,
    )

    info = {
        "name": asset_name,
        "path": out_path,
        "tris": tri_count,
        "dims": dims,
        "bounds": bounds,
        "materials": mat_slots,
    }
    print(
        f"[WEAPON EXPORT] {asset_name}: {tri_count} tris | "
        f"dims=({dims[0]:.3f}m, {dims[1]:.3f}m, {dims[2]:.3f}m) | "
        f"X=[{bounds[0]:.3f}, {bounds[1]:.3f}] Z=[{bounds[4]:.3f}, {bounds[5]:.3f}] | "
        f"mats={mat_slots}"
    )
    return info


# ---------------------------------------------------------------------------
# Weapon 1: SM_Weapon_ThundercladBlade (~1.55m Storm Greatsword)
# ---------------------------------------------------------------------------

def build_thunderclad_blade():
    clear_scene()
    parts = []

    mat_steel = make_mat(
        "M_WepSteel",
        (0.25, 0.29, 0.36, 1.0),
        roughness=0.28,
        metallic=0.88,
        specular=0.6,
    )
    mat_gold = make_mat(
        "M_WepGold",
        (0.86, 0.62, 0.17, 1.0),
        roughness=0.26,
        metallic=0.92,
        specular=0.65,
    )
    mat_leather = make_mat(
        "M_WepLeather",
        (0.23, 0.12, 0.07, 1.0),
        roughness=0.72,
        metallic=0.0,
        specular=0.35,
    )
    mat_glow = make_mat(
        "M_WepGlowCyan",
        (0.05, 0.78, 1.0, 1.0),
        roughness=0.14,
        metallic=0.05,
        emission=(0.04, 0.76, 1.0, 1.0),
        emission_strength=3.2,
    )

    # 1. Faceted Antique-Gold Pommel (X = -0.25 to -0.14)
    pommel_stations = [
        (-0.240, 0.014, 0.020),
        (-0.222, 0.032, 0.048),
        (-0.194, 0.036, 0.054),
        (-0.168, 0.028, 0.038),
        (-0.145, 0.022, 0.027),
    ]
    pommel_rings = []
    for x, ry, rz in pommel_stations:
        ring = []
        for i in range(8):
            a = (2.0 * math.pi * i / 8.0) + (math.pi / 8.0)
            ring.append((x, math.cos(a) * ry, math.sin(a) * rz))
        pommel_rings.append(ring)
    parts.append(
        build_loft(
            pommel_rings,
            tip_start=(-0.252, 0.0, 0.0),
            cap_end=True,
            name="PommelBody",
            mat=mat_gold,
            sharp_angle_deg=28.0,
        )
    )
    # Faceted diamond pyramid bosses on +/-Y sides of pommel (matching icon)
    parts.append(
        build_faceted_gem_y(
            (-0.205, 0.0),
            half_x=0.028,
            half_z=0.034,
            half_y=0.044,
            table_scale=0.32,
            sides=4,
            name="PommelBoss",
            mat=mat_gold,
            sharp_angle_deg=25.0,
        )
    )
    # Rear & Front Gold Grip Collars
    parts.append(build_ring_x(-0.136, 0.026, 0.025, 0.031, segments=12, name="RearCollar", mat=mat_gold))
    parts.append(build_ring_x(0.092, 0.026, 0.027, 0.034, segments=12, name="FrontCollar", mat=mat_gold))

    # 2. Leather-Wrapped Grip centered cleanly around (0, 0, 0) (X = -0.135 to +0.095)
    grip_stations = [
        (-0.134, 0.019, 0.024),
        (-0.075, 0.021, 0.027),
        (-0.015, 0.023, 0.029),
        (0.042, 0.022, 0.028),
        (0.092, 0.021, 0.026),
    ]
    grip_rings = []
    for x, ry, rz in grip_stations:
        ring = [(x, math.cos(2.0 * math.pi * i / 12) * ry, math.sin(2.0 * math.pi * i / 12) * rz) for i in range(12)]
        grip_rings.append(ring)
    parts.append(build_loft(grip_rings, name="GripCore", mat=mat_leather, sharp_angle_deg=45.0))

    # 7 diagonal wrapped leather strap bands
    for idx in range(7):
        gx = -0.108 + idx * 0.030
        swell = 1.0 + 0.09 * math.sin(math.pi * (idx + 0.5) / 7.0)
        parts.append(
            build_ring_x(
                gx,
                width_x=0.024,
                ry=0.0225 * swell,
                rz=0.0285 * swell,
                tilt_y=math.radians(17.0),
                segments=12,
                chamfer=0.0035,
                name=f"LeatherWrap_{idx}",
                mat=mat_leather,
                sharp_angle_deg=42.0,
            )
        )

    # 3. Ornate Winged Antique-Gold Crossguard (X = +0.09 to +0.28, Z = -0.265 to +0.265)
    # Central stepped diamond medallion shield
    medallion_pts = [
        (0.088, 0.0),
        (0.135, 0.082),
        (0.195, 0.092),
        (0.258, 0.0),
        (0.195, -0.092),
        (0.135, -0.082),
    ]
    parts.append(
        build_extruded_xz(
            medallion_pts,
            half_y=0.033,
            chamfer_y=0.010,
            inset_frac=0.18,
            name="GuardMedallion",
            mat=mat_gold,
            sharp_angle_deg=32.0,
        )
    )
    # Raised hollow-bezel gold diamond frame (4 mitered bars around the glowing cyan storm gem!)
    bezel_outer = [(0.114, 0.0), (0.178, 0.068), (0.246, 0.0), (0.178, -0.068)]
    bezel_inner = [(0.136, 0.0), (0.178, 0.044), (0.222, 0.0), (0.178, -0.044)]
    for i in range(4):
        ni = (i + 1) % 4
        bar_pts = [bezel_outer[i], bezel_outer[ni], bezel_inner[ni], bezel_inner[i]]
        parts.append(
            build_extruded_xz(
                bar_pts,
                half_y=0.042,
                chamfer_y=0.007,
                inset_frac=0.22,
                name=f"GuardBezelBar_{i}",
                mat=mat_gold,
                sharp_angle_deg=26.0,
            )
        )
    # Glowing storm-cyan faceted crystal gem set proudly inside the gold diamond bezel
    parts.append(
        build_faceted_gem_y(
            (0.179, 0.0),
            half_x=0.040,
            half_z=0.042,
            half_y=0.048,
            table_scale=0.50,
            sides=4,
            name="GuardStormGem",
            mat=mat_glow,
            sharp_angle_deg=22.0,
        )
    )

    # Sculpted Golden Winged Crossguard Arms (symmetric +Z and -Z, matching the 4-feather wing fan in icon!)
    def build_wing_feather(side_sign, base_xz, tip_xz, width, thickness, y_offset=0.0, name="WingFeather"):
        bx, bz = base_xz
        tx, tz = tip_xz
        dx, dz = tx - bx, tz - bz
        length = math.hypot(dx, dz)
        ux, uz = dx / length, dz / length
        # Perpendicular in XZ plane
        px, pz = -uz * side_sign, ux * side_sign
        stations = [
            (0.00, 0.65, 1.00, 0.00),
            (0.28, 1.00, 0.92, 0.006),
            (0.66, 0.84, 0.68, 0.010),
            (0.90, 0.42, 0.35, 0.006),
        ]
        rings = []
        for t, w_mul, h_mul, bow in stations:
            cx = bx + ux * (t * length) + px * bow
            cz = bz + uz * (t * length) + pz * bow
            hw = 0.5 * width * w_mul
            hy = 0.5 * thickness * h_mul
            # 6-point diamond-beveled feather blade profile
            ring = [
                (cx + px * hw, y_offset, cz + pz * hw),
                (cx + px * (hw * 0.40), y_offset + hy, cz + pz * (hw * 0.40)),
                (cx - px * (hw * 0.40), y_offset + hy, cz - pz * (hw * 0.40)),
                (cx - px * hw, y_offset, cz - pz * hw),
                (cx - px * (hw * 0.40), y_offset - hy, cz - pz * (hw * 0.40)),
                (cx + px * (hw * 0.40), y_offset - hy, cz + pz * (hw * 0.40)),
            ]
            rings.append(ring)
        tip_pt = (tx, y_offset, tz)
        return build_loft(rings, cap_start=True, tip_end=tip_pt, name=name, mat=mat_gold, sharp_angle_deg=26.0)

    for s_idx, sign in enumerate((1.0, -1.0)):
        tag = "Top" if sign > 0 else "Bot"
        # Sweeping wing bridge arm connecting medallion to feather fan
        arm_pts = [
            (0.132, sign * 0.055),
            (0.205, sign * 0.072),
            (0.242, sign * 0.155),
            (0.215, sign * 0.175),
            (0.155, sign * 0.125),
        ]
        if sign < 0:
            arm_pts = list(reversed(arm_pts))
        parts.append(
            build_extruded_xz(
                arm_pts,
                half_y=0.025,
                chamfer_y=0.007,
                inset_frac=0.22,
                name=f"WingSpar_{tag}",
                mat=mat_gold,
                sharp_angle_deg=28.0,
            )
        )
        # 5 sculpted tiered golden wing feathers fanning crisply outward with clean separation gaps!
        feather_specs = [
            ((0.200, sign * 0.115), (0.305, sign * 0.278), 0.040, 0.036),
            ((0.184, sign * 0.106), (0.232, sign * 0.258), 0.037, 0.032),
            ((0.168, sign * 0.095), (0.168, sign * 0.228), 0.034, 0.029),
            ((0.152, sign * 0.082), (0.112, sign * 0.190), 0.031, 0.025),
            ((0.138, sign * 0.068), (0.072, sign * 0.142), 0.026, 0.022),
        ]
        for f_idx, (b_xz, t_xz, fw, fh) in enumerate(feather_specs):
            parts.append(
                build_wing_feather(
                    sign, b_xz, t_xz, fw, fh, name=f"WingFeather_{tag}_{f_idx}"
                )
            )

    # 4. Wide Beveled Fuller-Grooved Dark-Steel Broadblade (X = +0.20 to +1.30)
    # 12-vertex sculpted cross-section with crisp cutting edge, primary bevel ridge, and recessed central fuller!
    # (x, half_width_z, bevel_ridge_frac, fuller_frac, ridge_y, fuller_y, top_notch, bot_notch)
    blade_profile = [
        (0.195, 0.088, 0.62, 0.30, 0.024, 0.015, 0.000, 0.000),
        (0.260, 0.116, 0.65, 0.30, 0.025, 0.014, 0.000, 0.000),
        (0.305, 0.132, 0.66, 0.29, 0.025, 0.013, 0.000, 0.000),  # Flared ricasso shoulders
        (0.355, 0.106, 0.65, 0.28, 0.024, 0.012, 0.000, 0.000),  # Waist step
        (0.420, 0.118, 0.66, 0.27, 0.024, 0.012, 0.000, 0.000),
        (0.620, 0.122, 0.66, 0.26, 0.023, 0.011, 0.000, 0.000),
        (0.660, 0.122, 0.66, 0.26, 0.023, 0.011, -0.011, 0.000), # Subtle top battle notch
        (0.695, 0.122, 0.66, 0.26, 0.023, 0.011, 0.000, 0.000),
        (0.870, 0.118, 0.65, 0.24, 0.021, 0.010, 0.000, 0.000),
        (0.905, 0.117, 0.65, 0.24, 0.021, 0.010, 0.000, -0.010), # Subtle bot battle notch
        (0.940, 0.116, 0.65, 0.23, 0.020, 0.010, 0.000, 0.000),
        (1.065, 0.106, 0.64, 0.20, 0.019, 0.010, 0.000, 0.000),  # Tip shoulder
        (1.185, 0.056, 0.56, 0.14, 0.013, 0.009, 0.000, 0.000),
        (1.265, 0.018, 0.48, 0.10, 0.006, 0.005, 0.000, 0.000),
    ]
    blade_rings = []
    for x, hw, br, ff, ry, fy, tn, bn in blade_profile:
        zt = hw + tn
        zb = -(hw + bn)
        z_rt = hw * br
        z_rb = -hw * br
        z_ft = hw * ff
        z_fb = -hw * ff
        # Ordered CCW looking from +X so normals face outward cleanly
        ring = [
            (x, 0.0, zt),          # 0: Top sharp cutting edge
            (x, -ry, z_rt),        # 1: -Y top bevel ridge
            (x, -fy, z_ft),        # 2: -Y top fuller floor
            (x, -fy, z_fb),        # 3: -Y bot fuller floor
            (x, -ry, z_rb),        # 4: -Y bot bevel ridge
            (x, 0.0, zb),          # 5: Bot sharp cutting edge
            (x, ry, z_rb),         # 6: +Y bot bevel ridge
            (x, fy, z_fb),         # 7: +Y bot fuller floor
            (x, fy, z_ft),         # 8: +Y top fuller floor
            (x, ry, z_rt),         # 9: +Y top bevel ridge
        ]
        blade_rings.append(ring)
    parts.append(
        build_loft(
            blade_rings,
            cap_start=True,
            tip_end=(1.300, 0.0, 0.0),
            name="StormBroadblade",
            mat=mat_steel,
            sharp_angle_deg=24.0,
        )
    )

    # 5. Glowing Storm-Cyan Fuller Energy Inlay & Lightning Spine (X = +0.23 to +1.10)
    # Recessed inside the fuller groove on both +/-Y sides
    inlay_stations = [
        (0.245, 0.019, 0.020),
        (0.295, 0.022, 0.034),  # Diamond energy core flare just past guard
        (0.370, 0.019, 0.022),
        (0.620, 0.018, 0.020),
        (0.880, 0.017, 0.017),
        (1.035, 0.014, 0.011),
    ]
    inlay_rings = []
    for x, hy, hz in inlay_stations:
        ring = [
            (x, 0.0, hz),
            (x, -hy * 0.72, hz * 0.55),
            (x, -hy, 0.0),
            (x, -hy * 0.72, -hz * 0.55),
            (x, 0.0, -hz),
            (x, hy * 0.72, -hz * 0.55),
            (x, hy, 0.0),
            (x, hy * 0.72, hz * 0.55),
        ]
        inlay_rings.append(ring)
    parts.append(
        build_loft(
            inlay_rings,
            tip_start=(0.220, 0.0, 0.0),
            tip_end=(1.095, 0.0, 0.0),
            name="StormFullerCore",
            mat=mat_glow,
            sharp_angle_deg=26.0,
        )
    )

    # Subtle jagged lightning crystal inlay chevrons fused along the fuller on +/-Y
    bolt_segments = [
        ((0.35, 0.000), (0.48, 0.026)),
        ((0.47, 0.024), (0.61, -0.025)),
        ((0.60, -0.023), (0.76, 0.024)),
        ((0.75, 0.022), (0.91, -0.019)),
        ((0.90, -0.017), (1.03, 0.004)),
    ]
    for b_idx, ((x0, z0), (x1, z1)) in enumerate(bolt_segments):
        dx, dz = x1 - x0, z1 - z0
        ln = math.hypot(dx, dz)
        ang_y = -math.atan2(dz, dx)
        cx, cz = 0.5 * (x0 + x1), 0.5 * (z0 + z1)
        parts.append(
            build_box_prism(
                cx - 0.52 * ln, cx + 0.52 * ln,
                -0.0195, 0.0195,
                cz - 0.0055, cz + 0.0055,
                rotation=(0.0, ang_y, 0.0),
                bevel=0.0015,
                name=f"LightningInlay_{b_idx}",
                mat=mat_glow,
                sharp_angle_deg=28.0,
            )
        )

    return join_and_export_weapon(
        parts,
        "SM_Weapon_ThundercladBlade",
        ["M_WepSteel", "M_WepGold", "M_WepLeather", "M_WepGlowCyan"],
    )


# ---------------------------------------------------------------------------
# Weapon 2: SM_Weapon_StarforgedCarbine (~1.15m Arcane Sci-Fantasy Rifle)
# ---------------------------------------------------------------------------

def build_starforged_carbine():
    clear_scene()
    parts = []

    mat_gun = make_mat(
        "M_WepGunmetal",
        (0.22, 0.25, 0.30, 1.0),
        roughness=0.32,
        metallic=0.85,
        specular=0.58,
    )
    mat_gold = make_mat(
        "M_WepGold",
        (0.88, 0.65, 0.20, 1.0),
        roughness=0.25,
        metallic=0.92,
        specular=0.65,
    )
    mat_grip = make_mat(
        "M_WepGrip",
        (0.19, 0.13, 0.10, 1.0),
        roughness=0.62,
        metallic=0.05,
        specular=0.38,
    )
    mat_glow = make_mat(
        "M_WepGlowArcane",
        (0.06, 0.84, 1.0, 1.0),
        roughness=0.12,
        metallic=0.05,
        emission=(0.06, 0.82, 1.0, 1.0),
        emission_strength=3.4,
    )

    # 1. Ergonomic Sculpted Pistol Grip centered cleanly at (0, 0, 0)
    # Sweeps gently down-back from receiver base (Z=+0.06) to pommel (Z=-0.095)
    grip_levels = [
        (-0.095, -0.022, 0.036, 0.022),  # Bottom
        (-0.065, -0.015, 0.034, 0.023),  # Finger swell 1
        (-0.035, -0.008, 0.031, 0.022),  # Groove
        (0.000,  0.000, 0.034, 0.023),   # Pivot center (0,0,0)!
        (0.032,  0.006, 0.035, 0.024),   # Upper grip
        (0.068,  0.004, 0.042, 0.027),   # Merges into receiver
    ]
    grip_rings = []
    for z, cx, rx, ry in grip_levels:
        ring = []
        for i in range(10):
            a = 2.0 * math.pi * i / 10.0
            # Slightly flatter sides, fuller front/back
            px = cx + math.cos(a) * rx
            py = math.sin(a) * ry
            ring.append((px, py, z))
        grip_rings.append(ring)
    parts.append(build_loft(grip_rings, name="PistolGrip", mat=mat_grip, sharp_angle_deg=42.0))

    # Beveled Gold Pistol Grip Pommel Cap
    grip_cap_pts = [
        (-0.064, -0.096),
        (-0.058, -0.114),
        (0.024, -0.104),
        (0.026, -0.086),
    ]
    parts.append(
        build_extruded_xz(
            grip_cap_pts,
            half_y=0.026,
            chamfer_y=0.005,
            inset_frac=0.14,
            name="GripGoldCap",
            mat=mat_gold,
        )
    )

    # Trigger Guard Loop & Gold Trigger
    tg_bottom = [
        (0.018, -0.022),
        (0.116, -0.022),
        (0.145, 0.042),
        (0.126, 0.046),
        (0.103, -0.006),
        (0.022, -0.006),
    ]
    parts.append(
        build_extruded_xz(
            tg_bottom,
            half_y=0.014,
            chamfer_y=0.003,
            inset_frac=0.12,
            name="TriggerGuard",
            mat=mat_gun,
        )
    )
    trig_pts = [
        (0.056, 0.042),
        (0.072, 0.042),
        (0.076, 0.014),
        (0.092, 0.001),
        (0.078, -0.004),
        (0.060, 0.012),
    ]
    parts.append(
        build_extruded_xz(
            trig_pts,
            half_y=0.006,
            chamfer_y=0.0015,
            inset_frac=0.15,
            name="Trigger",
            mat=mat_gold,
        )
    )

    # 2. Skeletonized Carved Stock (X = -0.36 to -0.065) — matching icon's triangular cutout!
    # Upper stock bar
    stock_top_pts = [
        (-0.335, 0.095),
        (-0.320, 0.056),
        (-0.065, 0.072),
        (-0.065, 0.114),
    ]
    parts.append(
        build_extruded_xz(
            stock_top_pts,
            half_y=0.024,
            chamfer_y=0.005,
            inset_frac=0.12,
            name="StockTopStrut",
            mat=mat_gun,
        )
    )
    # Lower angled stock strut
    stock_bot_pts = [
        (-0.335, -0.088),
        (-0.295, -0.096),
        (-0.065, 0.046),
        (-0.078, 0.076),
    ]
    parts.append(
        build_extruded_xz(
            stock_bot_pts,
            half_y=0.022,
            chamfer_y=0.005,
            inset_frac=0.12,
            name="StockBotStrut",
            mat=mat_gun,
        )
    )
    # Rear vertical stock spine closing the triangle
    stock_rear_pts = [
        (-0.340, -0.092),
        (-0.296, -0.092),
        (-0.296, 0.092),
        (-0.340, 0.096),
    ]
    parts.append(
        build_extruded_xz(
            stock_rear_pts,
            half_y=0.025,
            chamfer_y=0.005,
            inset_frac=0.12,
            name="StockRearStrut",
            mat=mat_gun,
        )
    )
    # Carved Dark Walnut Cheek Rest Pad on top of stock
    cheek_pts = [
        (-0.312, 0.082),
        (-0.155, 0.096),
        (-0.165, 0.130),
        (-0.315, 0.118),
    ]
    parts.append(
        build_extruded_xz(
            cheek_pts,
            half_y=0.028,
            chamfer_y=0.006,
            inset_frac=0.16,
            name="StockCheekRest",
            mat=mat_grip,
        )
    )
    # Gold cheek-rest trim rim
    cheek_trim_pts = [
        (-0.320, 0.074),
        (-0.145, 0.088),
        (-0.148, 0.104),
        (-0.320, 0.090),
    ]
    parts.append(
        build_extruded_xz(
            cheek_trim_pts,
            half_y=0.030,
            chamfer_y=0.005,
            inset_frac=0.14,
            name="StockCheekTrim",
            mat=mat_gold,
        )
    )
    # Ornate Beveled Gold Buttplate
    butt_pts = [
        (-0.362, -0.102),
        (-0.326, -0.106),
        (-0.326, 0.118),
        (-0.362, 0.112),
    ]
    parts.append(
        build_extruded_xz(
            butt_pts,
            half_y=0.030,
            chamfer_y=0.006,
            inset_frac=0.14,
            name="StockButtplate",
            mat=mat_gold,
        )
    )
    # Stock-to-Receiver Gold Collar
    parts.append(
        build_box_prism(
            -0.092, -0.062, -0.034, 0.034, 0.044, 0.124,
            bevel=0.004, name="StockCollar", mat=mat_gold
        )
    )

    # 3. Main Gunmetal Receiver Housing (X = -0.075 to +0.35, Z = +0.025 to +0.205)
    recv_pts = [
        (-0.074, 0.055),
        (-0.030, 0.038),
        (0.140, 0.028),
        (0.285, 0.042),
        (0.350, 0.090),
        (0.345, 0.188),
        (0.265, 0.205),
        (-0.020, 0.205),
        (-0.074, 0.142),
    ]
    parts.append(
        build_extruded_xz(
            recv_pts,
            half_y=0.044,
            chamfer_y=0.009,
            inset_frac=0.10,
            name="ReceiverBody",
            mat=mat_gun,
            sharp_angle_deg=34.0,
        )
    )

    # Ornate Gold Receiver Upper Shoulder Collar & Trim Band (matching icon)
    gold_bridge_pts = [
        (0.215, 0.185),
        (0.335, 0.182),
        (0.375, 0.148),
        (0.355, 0.124),
        (0.275, 0.158),
        (0.205, 0.165),
    ]
    parts.append(
        build_extruded_xz(
            gold_bridge_pts,
            half_y=0.047,
            chamfer_y=0.007,
            inset_frac=0.12,
            name="ReceiverGoldBridge",
            mat=mat_gold,
        )
    )
    # Rear receiver gold accent plate
    rear_gold_pts = [
        (-0.076, 0.055),
        (-0.048, 0.055),
        (-0.048, 0.155),
        (-0.076, 0.140),
    ]
    parts.append(
        build_extruded_xz(
            rear_gold_pts,
            half_y=0.046,
            chamfer_y=0.006,
            inset_frac=0.12,
            name="ReceiverRearGold",
            mat=mat_gold,
        )
    )

    # Signature Hollow Hexagonal Ornate Gold Frame + Big Faceted Glowing Arcane Crystal Core!
    # Built as 6 mitered beveled gold bezel bars around an open window so the ENTIRE glowing crystal shines!
    hex_outer = [
        (-0.015, 0.115),
        (0.052, 0.172),
        (0.218, 0.172),
        (0.276, 0.120),
        (0.214, 0.064),
        (0.052, 0.064),
    ]
    hex_inner = [
        (0.018, 0.115),
        (0.064, 0.152),
        (0.205, 0.152),
        (0.246, 0.120),
        (0.202, 0.084),
        (0.064, 0.084),
    ]
    for i in range(6):
        ni = (i + 1) % 6
        bar_pts = [hex_outer[i], hex_outer[ni], hex_inner[ni], hex_inner[i]]
        parts.append(
            build_extruded_xz(
                bar_pts,
                half_y=0.054,
                chamfer_y=0.007,
                inset_frac=0.22,
                name=f"CoreChamberGoldBar_{i}",
                mat=mat_gold,
                sharp_angle_deg=26.0,
            )
        )
    # Multi-faceted Glowing Arcane Energy Crystal filling the entire hollow gold window on both +/-Y sides!
    # Custom faceted elongated hexagonal crystal prism for crisp icon-accurate gem facets!
    c_bm = bmesh.new()
    cx_c, cz_c = 0.132, 0.118
    crystal_outer = [
        (0.016, 0.115),
        (0.064, 0.153),
        (0.206, 0.153),
        (0.248, 0.120),
        (0.203, 0.083),
        (0.064, 0.083),
    ]
    crystal_mid = [
        (0.042, 0.116),
        (0.082, 0.140),
        (0.186, 0.140),
        (0.222, 0.119),
        (0.184, 0.096),
        (0.082, 0.096),
    ]
    g_ring = [c_bm.verts.new(Vector((x, 0.0, z))) for x, z in crystal_outer]
    p_mid = [c_bm.verts.new(Vector((x, 0.049, z))) for x, z in crystal_mid]
    n_mid = [c_bm.verts.new(Vector((x, -0.049, z))) for x, z in crystal_mid]
    p_ridge_l = c_bm.verts.new(Vector((0.088, 0.059, 0.118)))
    p_ridge_r = c_bm.verts.new(Vector((0.178, 0.059, 0.118)))
    n_ridge_l = c_bm.verts.new(Vector((0.088, -0.059, 0.118)))
    n_ridge_r = c_bm.verts.new(Vector((0.178, -0.059, 0.118)))
    for i in range(6):
        ni = (i + 1) % 6
        c_bm.faces.new((g_ring[i], g_ring[ni], p_mid[ni], p_mid[i]))
        c_bm.faces.new((g_ring[ni], g_ring[i], n_mid[i], n_mid[ni]))
    # Crisp faceted crown ridges on +Y
    c_bm.faces.new((p_mid[0], p_mid[1], p_ridge_l))
    c_bm.faces.new((p_mid[1], p_mid[2], p_ridge_r, p_ridge_l))
    c_bm.faces.new((p_mid[2], p_mid[3], p_ridge_r))
    c_bm.faces.new((p_mid[3], p_mid[4], p_ridge_r))
    c_bm.faces.new((p_mid[4], p_mid[5], p_ridge_l, p_ridge_r))
    c_bm.faces.new((p_mid[5], p_mid[0], p_ridge_l))
    # Crisp faceted crown ridges on -Y
    c_bm.faces.new((n_mid[1], n_mid[0], n_ridge_l))
    c_bm.faces.new((n_mid[2], n_mid[1], n_ridge_l, n_ridge_r))
    c_bm.faces.new((n_mid[3], n_mid[2], n_ridge_r))
    c_bm.faces.new((n_mid[4], n_mid[3], n_ridge_r))
    c_bm.faces.new((n_mid[5], n_mid[4], n_ridge_r, n_ridge_l))
    c_bm.faces.new((n_mid[0], n_mid[5], n_ridge_l))
    parts.append(finish_bmesh(c_bm, name="ArcaneCrystalCore", mat=mat_glow, smooth=True, sharp_angle_deg=20.0))

    # 4. Forward-Angled Stylized Magazine (X = +0.15 to +0.30, Z = -0.095 to +0.045)
    mag_pts = [
        (0.145, 0.040),
        (0.240, 0.050),
        (0.292, -0.068),
        (0.202, -0.088),
    ]
    parts.append(
        build_extruded_xz(
            mag_pts,
            half_y=0.028,
            chamfer_y=0.005,
            inset_frac=0.10,
            name="MagazineBody",
            mat=mat_gun,
        )
    )
    # Gold magwell collar
    magwell_pts = [
        (0.132, 0.025),
        (0.252, 0.044),
        (0.260, 0.022),
        (0.140, 0.004),
    ]
    parts.append(
        build_extruded_xz(
            magwell_pts,
            half_y=0.035,
            chamfer_y=0.005,
            inset_frac=0.12,
            name="MagwellGoldCollar",
            mat=mat_gold,
        )
    )
    # Gold magazine base bumper
    magbase_pts = [
        (0.194, -0.072),
        (0.298, -0.052),
        (0.306, -0.078),
        (0.204, -0.102),
    ]
    parts.append(
        build_extruded_xz(
            magbase_pts,
            half_y=0.032,
            chamfer_y=0.005,
            inset_frac=0.14,
            name="MagGoldBase",
            mat=mat_gold,
        )
    )

    # 5. Top Rail & Arcane Scope Sight (Z = +0.20 to +0.305)
    parts.append(
        build_box_prism(
            -0.020, 0.255, -0.018, 0.018, 0.200, 0.220,
            bevel=0.003, name="TopRailBar", mat=mat_gun
        )
    )
    for r_idx in range(6):
        rx0 = 0.005 + r_idx * 0.038
        parts.append(
            build_box_prism(
                rx0, rx0 + 0.022, -0.022, 0.022, 0.214, 0.227,
                bevel=0.002, name=f"RailTooth_{r_idx}", mat=mat_gun
            )
        )
    # Twin Gold Scope Mount Stanchions
    for m_idx, mx in enumerate((0.048, 0.178)):
        parts.append(
            build_box_prism(
                mx - 0.016, mx + 0.016, -0.020, 0.020, 0.218, 0.262,
                bevel=0.003, name=f"ScopeMount_{m_idx}", mat=mat_gold
            )
        )
        parts.append(
            build_ring_x(
                mx, width_x=0.028, ry=0.031, rz=0.031, z_off=0.268,
                segments=12, chamfer=0.003, name=f"ScopeRing_{m_idx}", mat=mat_gold
            )
        )
    # Main Scope Tube (beveled cylindrical body with flared objective bell)
    scope_stations = [
        (-0.018, 0.026, 0.026),
        (0.015, 0.025, 0.025),
        (0.035, 0.022, 0.022),
        (0.185, 0.022, 0.022),
        (0.210, 0.032, 0.032),
        (0.255, 0.033, 0.033),
    ]
    scope_rings = []
    for x, ry, rz in scope_stations:
        ring = [(x, math.cos(2.0 * math.pi * i / 12) * ry, 0.268 + math.sin(2.0 * math.pi * i / 12) * rz) for i in range(12)]
        scope_rings.append(ring)
    parts.append(build_loft(scope_rings, name="ArcaneScopeTube", mat=mat_gun, sharp_angle_deg=35.0))
    # Top Gold Turret Cap on scope
    parts.append(
        build_box_prism(
            0.095, 0.128, -0.016, 0.016, 0.286, 0.306,
            bevel=0.003, name="ScopeTurret", mat=mat_gold
        )
    )
    # Glowing Arcane Scope Lenses (front objective & rear ocular)
    parts.append(
        build_cyl_x(
            0.248, 0.260, 0.026, 0.026, 0.022, 0.022, z_off=0.268,
            segments=12, name="ScopeLensFront", mat=mat_glow
        )
    )
    parts.append(
        build_cyl_x(
            -0.022, -0.014, 0.019, 0.019, 0.021, 0.021, z_off=0.268,
            segments=12, name="ScopeLensRear", mat=mat_glow
        )
    )

    # 6. Fluted Brushed-Steel Barrel, Ribbed Under-Handguard, Gold Rails & Muzzle Brake (X = +0.30 to +0.79)
    # Upper Fluted Barrel (16-sided with 8 flutes)
    parts.append(
        build_cyl_x(
            0.310, 0.745,
            ry0=0.034, rz0=0.034,
            ry1=0.031, rz1=0.031,
            z_off=0.162,
            segments=16,
            flute_amp=0.09,
            flute_count=8,
            name="FlutedBarrel",
            mat=mat_gun,
            sharp_angle_deg=32.0,
        )
    )
    # Lower Secondary Stabilizer Barrel / Gas Tube
    parts.append(
        build_cyl_x(
            0.320, 0.740,
            ry0=0.022, rz0=0.022,
            ry1=0.020, rz1=0.020,
            z_off=0.104,
            segments=12,
            name="LowerGasTube",
            mat=mat_gun,
            sharp_angle_deg=36.0,
        )
    )
    # Glowing Arcane Energy Conduit running along both sides of the barrel seam!
    parts.append(
        build_box_prism(
            0.335, 0.735, -0.033, 0.033, 0.123, 0.141,
            bevel=0.002, name="BarrelEnergyConduit", mat=mat_glow
        )
    )
    # Bold Ornate Gold Side Shroud Rails flanking the barrel (matching icon)
    gold_rail_pts = [
        (0.325, 0.132),
        (0.715, 0.132),
        (0.735, 0.155),
        (0.700, 0.158),
        (0.340, 0.152),
    ]
    parts.append(
        build_extruded_xz(
            gold_rail_pts,
            half_y=0.038,
            chamfer_y=0.006,
            inset_frac=0.14,
            name="BarrelGoldRails",
            mat=mat_gold,
        )
    )
    # Ribbed Carved Under-Handguard (X = +0.32 to +0.62, Z = +0.055 to +0.118)
    handguard_pts = [
        (0.315, 0.062),
        (0.585, 0.068),
        (0.625, 0.114),
        (0.320, 0.118),
    ]
    parts.append(
        build_extruded_xz(
            handguard_pts,
            half_y=0.031,
            chamfer_y=0.006,
            inset_frac=0.14,
            name="HandguardBody",
            mat=mat_grip,
        )
    )
    # 5 crisp transverse grip/cooling ribs along the handguard
    for h_idx in range(5):
        hx = 0.355 + h_idx * 0.048
        parts.append(
            build_box_prism(
                hx - 0.013, hx + 0.013, -0.034, 0.034, 0.058, 0.098,
                bevel=0.003, name=f"HandguardRib_{h_idx}", mat=mat_grip
            )
        )
    # Lower Gold Guard Bar wrapping the handguard
    low_gold_pts = [
        (0.305, 0.056),
        (0.355, 0.096),
        (0.618, 0.106),
        (0.635, 0.122),
        (0.345, 0.116),
        (0.295, 0.072),
    ]
    parts.append(
        build_extruded_xz(
            low_gold_pts,
            half_y=0.035,
            chamfer_y=0.005,
            inset_frac=0.12,
            name="HandguardGoldTrim",
            mat=mat_gold,
        )
    )

    # Forked Muzzle Brake Shroud (Gold Upper Crown + Gunmetal Lower Jaw + Glowing Arcane Muzzle Core)
    muzzle_top_gold = [
        (0.680, 0.172),
        (0.708, 0.214),  # Iconic front sight fin!
        (0.742, 0.214),
        (0.785, 0.184),
        (0.785, 0.156),
        (0.735, 0.156),
        (0.705, 0.172),
    ]
    parts.append(
        build_extruded_xz(
            muzzle_top_gold,
            half_y=0.036,
            chamfer_y=0.007,
            inset_frac=0.16,
            name="MuzzleGoldCrown",
            mat=mat_gold,
        )
    )
    muzzle_bot_gun = [
        (0.695, 0.088),
        (0.785, 0.094),
        (0.785, 0.124),
        (0.735, 0.126),
        (0.695, 0.116),
    ]
    parts.append(
        build_extruded_xz(
            muzzle_bot_gun,
            half_y=0.032,
            chamfer_y=0.006,
            inset_frac=0.14,
            name="MuzzleBotJaw",
            mat=mat_gun,
        )
    )
    # Recessed Glowing Arcane Muzzle Emitter Core
    parts.append(
        build_cyl_x(
            0.720, 0.772,
            ry0=0.023, rz0=0.023,
            ry1=0.017, rz1=0.017,
            z_off=0.140,
            segments=10,
            name="MuzzleArcaneCore",
            mat=mat_glow,
        )
    )

    return join_and_export_weapon(
        parts,
        "SM_Weapon_StarforgedCarbine",
        ["M_WepGunmetal", "M_WepGold", "M_WepGrip", "M_WepGlowArcane"],
    )


# ---------------------------------------------------------------------------
# Weapon 3: SM_Weapon_VoidfangEdge (~1.35m Curved Serrated Void-Crystal Blade)
# ---------------------------------------------------------------------------

def build_voidfang_edge():
    clear_scene()
    parts = []

    mat_obs = make_mat(
        "M_WepObsidian",
        (0.09, 0.06, 0.14, 1.0),
        roughness=0.18,
        metallic=0.35,
        coat=0.75,
        coat_roughness=0.08,
        specular=0.65,
    )
    mat_silver = make_mat(
        "M_WepSilver",
        (0.58, 0.54, 0.70, 1.0),
        roughness=0.26,
        metallic=0.90,
        specular=0.65,
    )
    mat_grip = make_mat(
        "M_WepGrip",
        (0.16, 0.10, 0.22, 1.0),
        roughness=0.68,
        metallic=0.05,
        specular=0.35,
    )
    mat_glow = make_mat(
        "M_WepGlowVoid",
        (0.92, 0.14, 0.98, 1.0),
        roughness=0.12,
        metallic=0.05,
        emission=(0.90, 0.10, 0.98, 1.0),
        emission_strength=3.4,
    )

    # 1. Spiked Faceted Obsidian Pommel (X = -0.25 to -0.13)
    pommel_stations = [
        (-0.232, 0.012, 0.018),
        (-0.188, 0.032, 0.048),
        (-0.155, 0.028, 0.040),
        (-0.130, 0.020, 0.026),
    ]
    pommel_rings = []
    for x, ry, rz in pommel_stations:
        ring = [
            (x, 0.0, rz),
            (x, -ry * 0.72, rz * 0.55),
            (x, -ry, 0.0),
            (x, -ry * 0.72, -rz * 0.55),
            (x, 0.0, -rz),
            (x, ry * 0.72, -rz * 0.55),
            (x, ry, 0.0),
            (x, ry * 0.72, rz * 0.55),
        ]
        pommel_rings.append(ring)
    parts.append(
        build_loft(
            pommel_rings,
            tip_start=(-0.252, 0.0, 0.0),
            cap_end=True,
            name="VoidPommel",
            mat=mat_obs,
            sharp_angle_deg=26.0,
        )
    )
    # Glowing Magenta-Violet Pommel Gem (matches icon)
    parts.append(
        build_faceted_gem_y(
            (-0.194, 0.0),
            half_x=0.026,
            half_z=0.022,
            half_y=0.037,
            table_scale=0.40,
            sides=4,
            name="PommelVoidGem",
            mat=mat_glow,
            sharp_angle_deg=22.0,
        )
    )
    parts.append(build_ring_x(-0.130, 0.020, 0.024, 0.030, segments=12, name="PommelCollar", mat=mat_silver))

    # 2. Ribbed Obsidian-Wrapped Hilt centered at (0, 0, 0) (X = -0.13 to +0.11)
    hilt_stations = [
        (-0.128, 0.018, 0.024),
        (-0.065, 0.020, 0.026),
        (0.000,  0.021, 0.027),
        (0.060,  0.021, 0.028),
        (0.110,  0.022, 0.030),
    ]
    hilt_rings = []
    for x, ry, rz in hilt_stations:
        ring = [(x, math.cos(2.0 * math.pi * i / 12) * ry, math.sin(2.0 * math.pi * i / 12) * rz) for i in range(12)]
        hilt_rings.append(ring)
    parts.append(build_loft(hilt_rings, name="VoidHiltCore", mat=mat_grip, sharp_angle_deg=45.0))

    # 5 Crisp Metallic Silver-Violet Binding Rings along the hilt (matching icon!)
    for idx in range(5):
        hx = -0.094 + idx * 0.046
        parts.append(
            build_ring_x(
                hx,
                width_x=0.015,
                ry=0.0235,
                rz=0.0305,
                segments=12,
                chamfer=0.0025,
                name=f"HiltSilverRing_{idx}",
                mat=mat_silver,
                sharp_angle_deg=34.0,
            )
        )

    # 3. Swept Clawed Silver-Violet Crossguard & Glowing Void Heart Crystal (X = +0.095 to +0.28)
    guard_hub_pts = [
        (0.098, 0.0),
        (0.135, 0.072),
        (0.228, 0.078),
        (0.268, 0.005),
        (0.222, -0.078),
        (0.135, -0.072),
    ]
    parts.append(
        build_extruded_xz(
            guard_hub_pts,
            half_y=0.031,
            chamfer_y=0.008,
            inset_frac=0.18,
            name="GuardHubSilver",
            mat=mat_silver,
            sharp_angle_deg=28.0,
        )
    )

    # Swept sculpted multi-tiered curved claw quillons (upper spine fang & lower guard fang)
    def build_curved_claw(pts_spine_xz, widths, thicknesses, name="Claw", mat=None):
        rings = []
        n = len(pts_spine_xz)
        for i in range(n - 1):
            x, z = pts_spine_xz[i]
            nx, nz = pts_spine_xz[i + 1]
            dx, dz = nx - x, nz - z
            ln = max(1e-5, math.hypot(dx, dz))
            px, pz = -dz / ln, dx / ln
            hw = 0.5 * widths[i]
            hy = 0.5 * thicknesses[i]
            ring = [
                (x + px * hw, 0.0, z + pz * hw),
                (x + px * (hw * 0.35), hy, z + pz * (hw * 0.35)),
                (x - px * (hw * 0.35), hy, z - pz * (hw * 0.35)),
                (x - px * hw, 0.0, z - pz * hw),
                (x - px * (hw * 0.35), -hy, z - pz * (hw * 0.35)),
                (x + px * (hw * 0.35), -hy, z + pz * (hw * 0.35)),
            ]
            rings.append(ring)
        tip = (pts_spine_xz[-1][0], 0.0, pts_spine_xz[-1][1])
        return build_loft(rings, cap_start=True, tip_end=tip, name=name, mat=mat, sharp_angle_deg=26.0)

    # Upper sweeping silver claw + dark obsidian outer fang blade
    parts.append(
        build_curved_claw(
            [(0.155, 0.048), (0.185, 0.112), (0.228, 0.168), (0.278, 0.205)],
            widths=[0.068, 0.052, 0.036, 0.010],
            thicknesses=[0.046, 0.036, 0.024, 0.008],
            name="TopClawSilverMain",
            mat=mat_silver,
        )
    )
    parts.append(
        build_curved_claw(
            [(0.142, 0.072), (0.150, 0.132), (0.175, 0.182), (0.212, 0.212)],
            widths=[0.048, 0.040, 0.028, 0.008],
            thicknesses=[0.034, 0.028, 0.018, 0.006],
            name="TopClawObsidianTalon",
            mat=mat_obs,
        )
    )
    # Lower sweeping silver claw + forward-hooked obsidian fang talon
    parts.append(
        build_curved_claw(
            [(0.155, -0.048), (0.195, -0.115), (0.248, -0.168), (0.312, -0.190)],
            widths=[0.070, 0.054, 0.038, 0.010],
            thicknesses=[0.046, 0.036, 0.024, 0.008],
            name="BotClawSilverMain",
            mat=mat_silver,
        )
    )
    parts.append(
        build_curved_claw(
            [(0.145, -0.072), (0.162, -0.138), (0.202, -0.188), (0.256, -0.208)],
            widths=[0.048, 0.040, 0.028, 0.008],
            thicknesses=[0.034, 0.028, 0.018, 0.006],
            name="BotClawObsidianTalon",
            mat=mat_obs,
        )
    )
    # Prominent Faceted Void Heart Crystal Gem at the guard hub (matches icon's bright orb-gem)
    parts.append(
        build_faceted_gem_y(
            (0.180, 0.0),
            half_x=0.048,
            half_z=0.046,
            half_y=0.044,
            table_scale=0.52,
            sides=8,
            name="GuardVoidHeart",
            mat=mat_glow,
            sharp_angle_deg=24.0,
        )
    )
    # 4 Miniature Silver Claw Prongs grasping the Void Heart Gem on both +/-Y sides!
    for p_idx, (sx, sz) in enumerate(((1, 1), (1, -1), (-1, 1), (-1, -1))):
        for y_sign in (1.0, -1.0):
            prong_rings = [
                [
                    (0.180 + sx * 0.056, y_sign * 0.022, sz * 0.050),
                    (0.180 + sx * 0.044, y_sign * 0.028, sz * 0.044),
                    (0.180 + sx * 0.048, y_sign * 0.018, sz * 0.034),
                    (0.180 + sx * 0.060, y_sign * 0.012, sz * 0.040),
                ],
                [
                    (0.180 + sx * 0.036, y_sign * 0.039, sz * 0.034),
                    (0.180 + sx * 0.028, y_sign * 0.042, sz * 0.030),
                    (0.180 + sx * 0.031, y_sign * 0.034, sz * 0.022),
                    (0.180 + sx * 0.039, y_sign * 0.031, sz * 0.026),
                ],
            ]
            parts.append(
                build_loft(
                    prong_rings,
                    cap_start=True,
                    tip_end=(0.180 + sx * 0.018, y_sign * 0.045, sz * 0.016),
                    name=f"GemProng_{p_idx}_{int(y_sign)}",
                    mat=mat_silver,
                    sharp_angle_deg=28.0,
                )
            )

    # 4. Sweeping Curved Serrated Dark-Obsidian Blade (X = +0.185 to +1.102)
    # Parametric curve for spine (+Z) and sweeping belly cutting edge (-Z)
    # Seated solidly with wide root into the clawed guard (no pinch!)
    def blade_curve(t):
        """Return (x, z_spine, z_edge, thick_y) along normalized blade param t in [0, 1]."""
        x = 0.185 + t * 0.915
        # Graceful upward scimitar sweep
        z_spine = 0.062 + 0.032 * t + 0.076 * (t ** 2.15)
        # Full broad root (0.128m at t=0) swelling slightly to 0.146m mid-belly, tapering cleanly to tip!
        width = 0.130 * (1.0 - (t ** 2.35)) + 0.034 * math.sin(math.pi * (t ** 0.85))
        if t > 0.985:
            width = max(0.002, width)
        z_edge = z_spine - width
        thick_y = 0.024 * (1.0 - 0.78 * (t ** 1.35))
        return x, z_spine, z_edge, thick_y

    # 16 stations x 12-vertex fuller-grooved single-edged curved blade cross-section for AAA silky curvature
    blade_ts = [0.00, 0.05, 0.11, 0.18, 0.25, 0.33, 0.41, 0.49, 0.57, 0.65, 0.73, 0.80, 0.86, 0.91, 0.95, 0.98]
    blade_rings = []
    for t in blade_ts:
        x, zs, ze, ty = blade_curve(t)
        w = zs - ze
        # 12-point beveled single-edged scimitar cross-section with sculpted fuller groove!
        z_sp_sh = zs - w * 0.12    # Spine shoulder
        z_fl_hi = zs - w * 0.28    # Recessed fuller upper lip
        z_fl_lo = zs - w * 0.48    # Recessed fuller lower lip
        z_ridge = zs - w * 0.58    # Primary bevel ridge
        z_bev = ze + w * 0.22      # Lower cutting edge bevel
        ring = [
            (x, 0.0, zs),               # 0: Spine crest
            (x, -ty * 0.80, z_sp_sh),   # 1: -Y spine shoulder
            (x, -ty * 0.55, z_fl_hi),   # 2: -Y fuller upper floor
            (x, -ty * 0.55, z_fl_lo),   # 3: -Y fuller lower floor
            (x, -ty * 1.00, z_ridge),   # 4: -Y main bevel ridge
            (x, -ty * 0.56, z_bev),     # 5: -Y edge bevel
            (x, 0.0, ze),               # 6: Razor cutting edge (-Z)
            (x, ty * 0.56, z_bev),      # 7: +Y edge bevel
            (x, ty * 1.00, z_ridge),    # 8: +Y main bevel ridge
            (x, ty * 0.55, z_fl_lo),    # 9: +Y fuller lower floor
            (x, ty * 0.55, z_fl_hi),    # 10: +Y fuller upper floor
            (x, ty * 0.80, z_sp_sh),    # 11: +Y spine shoulder
        ]
        blade_rings.append(ring)

    x_tip, zs_tip, _, _ = blade_curve(1.0)
    parts.append(
        build_loft(
            blade_rings,
            cap_start=True,
            tip_end=(x_tip, 0.0, zs_tip),
            name="VoidObsidianBlade",
            mat=mat_obs,
            sharp_angle_deg=24.0,
        )
    )

    # Sculpted Silver-Violet Spine Rail & 5 Aggressive Serrated Fang Teeth along the Spine (+Z)
    spine_ts = [0.00, 0.10, 0.20, 0.30, 0.40, 0.50, 0.60, 0.70, 0.80, 0.86]
    spine_rings = []
    for t in spine_ts:
        x, zs, ze, ty = blade_curve(t)
        sy = ty * 0.90
        sh = 0.014 * (1.0 - 0.45 * t)
        ring = [
            (x, 0.0, zs + sh),
            (x, -sy, zs + sh * 0.25),
            (x, -sy * 0.85, zs - sh * 1.1),
            (x, 0.0, zs - sh * 1.4),
            (x, sy * 0.85, zs - sh * 1.1),
            (x, sy, zs + sh * 0.25),
        ]
        spine_rings.append(ring)
    x_se, zs_se, _, _ = blade_curve(0.91)
    parts.append(
        build_loft(
            spine_rings,
            cap_start=True,
            tip_end=(x_se, 0.0, zs_se + 0.002),
            name="SilverSpineRail",
            mat=mat_silver,
            sharp_angle_deg=26.0,
        )
    )
    # 5 Serrated Spine Fang Teeth (raked backward aggressively like void fangs)
    for f_idx, ft in enumerate((0.14, 0.28, 0.42, 0.56, 0.70)):
        x0, zs0, _, ty0 = blade_curve(ft)
        x1, zs1, _, _ = blade_curve(ft + 0.090)
        tooth_h = 0.030 * (1.0 - 0.18 * f_idx)
        tooth_pts = [
            (x0, zs0 - 0.007),
            (x1, zs1 - 0.007),
            (x0 + 0.024, zs0 + tooth_h),
            (x0 - 0.014, zs0 + tooth_h * 0.80),
        ]
        parts.append(
            build_extruded_xz(
                tooth_pts,
                half_y=max(0.006, ty0 * 0.66),
                chamfer_y=0.003,
                inset_frac=0.36,
                name=f"SpineFangTooth_{f_idx}",
                mat=mat_silver,
                sharp_angle_deg=24.0,
            )
        )

    # 5. Glowing Magenta-Violet Void-Crystal Edge Inlay & 5 Carved Rune Slots (matches icon!)
    edge_ts = [0.02, 0.10, 0.20, 0.32, 0.44, 0.56, 0.68, 0.78, 0.87, 0.94]
    edge_rings = []
    for t in edge_ts:
        x, zs, ze, ty = blade_curve(t)
        w = zs - ze
        flare = 0.23 + 0.22 * math.exp(-((t - 0.06) / 0.10) ** 2) + 0.32 * (t ** 2.2)
        z_hi = ze + min(w * 0.72, w * flare)
        ey = max(0.0055, ty * 0.64)
        ring = [
            (x, 0.0, z_hi),
            (x, -ey, 0.5 * (z_hi + ze)),
            (x, 0.0, ze - 0.0035),
            (x, ey, 0.5 * (z_hi + ze)),
        ]
        edge_rings.append(ring)
    parts.append(
        build_loft(
            edge_rings,
            tip_start=(0.192, 0.0, blade_curve(0.00)[2] + 0.015),
            tip_end=(x_tip + 0.002, 0.0, zs_tip),
            name="VoidCrystalEdge",
            mat=mat_glow,
            sharp_angle_deg=24.0,
        )
    )

    # 5 Recessed/Raised Glowing Void Rune Dashes along the curved fuller channel (matching icon!)
    for r_idx, rt in enumerate((0.17, 0.32, 0.47, 0.62, 0.76)):
        x0, zs0, ze0, ty0 = blade_curve(rt - 0.034)
        x1, zs1, ze1, ty1 = blade_curve(rt + 0.034)
        zm0 = zs0 - (zs0 - ze0) * 0.38
        zm1 = zs1 - (zs1 - ze1) * 0.38
        cx, cz = 0.5 * (x0 + x1), 0.5 * (zm0 + zm1)
        dx, dz = x1 - x0, zm1 - zm0
        ln = math.hypot(dx, dz)
        ang_y = -math.atan2(dz, dx)
        ry = max(0.0085, 0.5 * (ty0 + ty1) * 0.98)
        parts.append(
            build_box_prism(
                cx - 0.48 * ln, cx + 0.48 * ln,
                -ry, ry,
                cz - 0.0075, cz + 0.0075,
                rotation=(0.0, ang_y, 0.0),
                bevel=0.002,
                name=f"VoidRuneSlot_{r_idx}",
                mat=mat_glow,
                sharp_angle_deg=24.0,
            )
        )

    return join_and_export_weapon(
        parts,
        "SM_Weapon_VoidfangEdge",
        ["M_WepObsidian", "M_WepSilver", "M_WepGrip", "M_WepGlowVoid"],
    )


# ---------------------------------------------------------------------------
# Cycles Studio Contact Sheet Verification Renderer
# ---------------------------------------------------------------------------

def render_contact_sheet(weapon_infos, out_png_path):
    """
    Imports all 3 exported .glb weapons into a clean studio Cycles scene and renders a
    high-resolution contact sheet showing:
      - Top row: Exact side-profile (+X right, +Z up) with red +X arrow & cyan grip-origin crosshairs at (0,0,0)
      - Bottom row: Hero 3/4 angled showcase showing 3D bevels, blade thickness, scope/barrel depth & glow
    """
    clear_scene()
    scene = bpy.context.scene
    scene.render.engine = "CYCLES"
    scene.cycles.device = "CPU"
    scene.cycles.samples = 48
    scene.cycles.use_denoising = True
    scene.render.resolution_x = 1920
    scene.render.resolution_y = 1200
    scene.render.resolution_percentage = 100
    scene.render.filepath = out_png_path
    scene.view_settings.view_transform = "AgX"
    scene.view_settings.look = "AgX - Medium High Contrast"

    # Dark moody studio world background
    world = bpy.data.worlds.new("StudioWorld")
    scene.world = world
    world.use_nodes = True
    bg = world.node_tree.nodes.get("Background")
    if bg:
        bg.inputs["Color"].default_value = (0.035, 0.042, 0.060, 1.0)
        bg.inputs["Strength"].default_value = 0.85

    # Helper materials for subtle pivot/orientation gizmos (render-only, not in GLBs)
    mat_axis_x = make_mat("GizmoX", (1.0, 0.2, 0.2, 1.0), emission=(1.0, 0.15, 0.15, 1.0), emission_strength=3.0)
    mat_pivot = make_mat("GizmoPivot", (0.2, 1.0, 0.4, 1.0), emission=(0.2, 1.0, 0.4, 1.0), emission_strength=3.0)

    def import_glb_at(glb_path, loc, rot_euler):
        before = set(bpy.data.objects)
        bpy.ops.import_scene.gltf(filepath=glb_path)
        new_objs = [o for o in bpy.data.objects if o not in before]
        # Create empty parent to position/rotate cleanly preserving imported transform hierarchy
        root = bpy.data.objects.new("Root_" + os.path.basename(glb_path), None)
        bpy.context.collection.objects.link(root)
        root.location = loc
        root.rotation_euler = rot_euler
        for o in new_objs:
            if o.parent is None:
                o.parent = root
        return root

    def add_pivot_gizmo(loc):
        # Small glowing green sphere at exact (0,0,0) grip pivot + red +X arrow
        bpy.ops.mesh.primitive_uv_sphere_add(segments=12, ring_count=8, radius=0.016, location=(loc[0], loc[1] - 0.12, loc[2]))
        sp = bpy.context.active_object
        assign_mat(sp, mat_pivot)
        # Red +X shaft pointing right
        bpy.ops.mesh.primitive_cylinder_add(vertices=8, radius=0.005, depth=0.14, location=(loc[0] + 0.08, loc[1] - 0.12, loc[2]), rotation=(0, math.pi * 0.5, 0))
        cy = bpy.context.active_object
        assign_mat(cy, mat_axis_x)
        bpy.ops.mesh.primitive_cone_add(vertices=8, radius1=0.014, depth=0.035, location=(loc[0] + 0.16, loc[1] - 0.12, loc[2]), rotation=(0, math.pi * 0.5, 0))
        co = bpy.context.active_object
        assign_mat(co, mat_axis_x)

    # Layout 3 weapons cleanly in a 2-row studio grid (camera looking from -Y toward +Y):
    # Row 1 (Z = +0.42): Side profiles (X = -1.65, 0.0, +1.55) with pivot gizmo showing exact (0,0,0) & +X
    # Row 2 (Z = -0.35): Hero 3/4 showcase rotated to reveal 3D bevels, guard depth, barrel fluting & glow
    x_slots = [-1.75, -0.05, 1.55]
    for idx, info in enumerate(weapon_infos):
        # Offset slightly left so each weapon's center sits cleanly in its column
        mid_x = 0.5 * (info["bounds"][0] + info["bounds"][1])
        base_x = x_slots[idx] - mid_x
        # Top row: exact side profile (+X pointing right, +Z pointing up)
        import_glb_at(info["path"], (base_x, 0.0, 0.44), (0.0, 0.0, 0.0))
        add_pivot_gizmo((base_x, 0.0, 0.44))
        # Bottom row: dramatic 3/4 view showing 3D bevel depth & symmetry
        import_glb_at(
            info["path"],
            (base_x, 0.0, -0.34),
            (math.radians(24.0), math.radians(-16.0), math.radians(-30.0)),
        )

    # Studio backdrop plane
    bpy.ops.mesh.primitive_plane_add(size=14.0, location=(0.0, 1.2, 0.05), rotation=(math.pi * 0.5, 0.0, 0.0))
    bg_plane = bpy.context.active_object
    assign_mat(bg_plane, make_mat("StudioBackdrop", (0.024, 0.028, 0.044, 1.0), roughness=0.92))

    # Three-point studio area lighting (Key, Cool Fill, Warm Rim)
    def add_area_light(name, loc, rot, energy, size, color):
        ldata = bpy.data.lights.new(name=name, type="AREA")
        ldata.energy = energy
        ldata.size = size
        ldata.color = color
        lobj = bpy.data.objects.new(name=name, object_data=ldata)
        bpy.context.collection.objects.link(lobj)
        lobj.location = loc
        lobj.rotation_euler = rot

    add_area_light("KeyLight", (-2.2, -3.5, 2.8), (math.radians(52), 0.0, math.radians(-28)), 420.0, 2.6, (1.0, 0.96, 0.90))
    add_area_light("FillLight", (2.8, -3.2, 1.2), (math.radians(72), 0.0, math.radians(38)), 220.0, 3.0, (0.76, 0.88, 1.0))
    add_area_light("RimLight", (0.0, 0.85, 2.6), (math.radians(148), 0.0, 0.0), 340.0, 4.0, (0.85, 0.94, 1.0))
    add_area_light("LowBounce", (0.0, -2.6, -2.2), (math.radians(130), 0.0, 0.0), 120.0, 3.5, (0.82, 0.84, 0.95))

    # Orthographic-like telephoto camera from -Y looking straight at +Y for distortion-free inspection
    cam_data = bpy.data.cameras.new("StudioCam")
    cam_data.type = "ORTHO"
    cam_data.ortho_scale = 4.65
    cam_obj = bpy.data.objects.new("StudioCam", cam_data)
    bpy.context.collection.objects.link(cam_obj)
    cam_obj.location = (-0.05, -4.5, 0.06)
    cam_obj.rotation_euler = (math.pi * 0.5, 0.0, 0.0)
    scene.camera = cam_obj

    os.makedirs(os.path.dirname(out_png_path), exist_ok=True)
    bpy.ops.render.render(write_still=True)
    print(f"[CONTACT SHEET] Rendered studio verification sheet to {out_png_path}")


# ---------------------------------------------------------------------------
# Entry Point
# ---------------------------------------------------------------------------

def run_build(contact_sheet_path=None):
    results = [
        build_thunderclad_blade(),
        build_starforged_carbine(),
        build_voidfang_edge(),
    ]

    print("\n=== DUCK WEAPON ASSET BUILD SUMMARY ===")
    for r in results:
        print(
            f"  - {r['name']}: {r['tris']} tris | "
            f"dims=({r['dims'][0]:.2f}m x {r['dims'][1]:.2f}m x {r['dims'][2]:.2f}m) | "
            f"mats={r['materials']}"
        )

    if contact_sheet_path:
        render_contact_sheet(results, contact_sheet_path)
    return results


def main():
    contact_sheet_path = None
    if "--" in sys.argv:
        extra = sys.argv[sys.argv.index("--") + 1:]
        if "--contact-sheet" in extra:
            idx = extra.index("--contact-sheet")
            if idx + 1 < len(extra):
                contact_sheet_path = extra[idx + 1]
    run_build(contact_sheet_path=contact_sheet_path)


if __name__ == "__main__":
    main()
