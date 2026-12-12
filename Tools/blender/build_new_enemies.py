"""
Dark-Mythic New Enemy Roster Asset Generator for Duck (UE 5.9).

Builds and exports 9 high-detail stylized dark-mythic .glb meshes into
AssetsStaging/Meshes/ (+X forward, Z-up, meters -> Unreal cm, Smart UV projected):

  1. Ashen Lantern Wraith (~2.15m tall, levitating temple censer wraith):
     - SM_EnemyWraith.glb         (M_WraithRobe, M_WraithBronze, M_WraithEmber)
     - SM_Wraith_LanternL.glb     (pivot (0,0,0) -> mount Blender (0.18, +0.52, 1.48) / UE (18, -52, 148))
     - SM_Wraith_LanternR.glb     (pivot (0,0,0) -> mount Blender (0.18, -0.52, 1.48) / UE (18, +52, 148))

  2. Jade Terracotta Sentinel (~2.60m tall, towering stone-and-bronze guardian golem):
     - SM_EnemySentinel.glb       (M_SentinelStone, M_SentinelGold, M_SentinelJade)
     - SM_Sentinel_ShieldL.glb    (pivot (0,0,0) -> mount Blender (0.22, +0.72, 1.38) / UE (22, -72, 138))
     - SM_Sentinel_ShieldR.glb    (pivot (0,0,0) -> mount Blender (0.22, -0.72, 1.38) / UE (22, +72, 138))

  3. Stormclaw Tengu (~2.00m tall, predatory obsidian-and-lightning avian demon):
     - SM_EnemyTengu.glb          (M_TenguFeather, M_TenguBronze, M_TenguVolt)
     - SM_Tengu_WingL.glb         (pivot (0,0,0) -> mount Blender (-0.16, +0.26, 1.36) / UE (-16, -26, 136))
     - SM_Tengu_WingR.glb         (pivot (0,0,0) -> mount Blender (-0.16, -0.26, 1.36) / UE (-16, +26, 136))

Run headlessly:
    /home/gilad/.local/bin/blender --background --python /home/gilad/Projects/Duck/Tools/blender/build_new_enemies.py
"""

import math
import os
import bpy
import bmesh
from mathutils import Vector, Euler, Matrix, noise

if "__file__" in globals():
    PROJECT_ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
else:
    PROJECT_ROOT = "/home/gilad/Projects/Duck"

OUT_DIR = os.path.join(PROJECT_ROOT, "AssetsStaging", "Meshes")
os.makedirs(OUT_DIR, exist_ok=True)

EXPORT_REPORT = []
MOUNT_OFFSETS = {}

# Exact Manager Contract Mount Points (Blender meters: +X fwd, +Y left, +Z up)
WRAITH_MOUNT_L = (0.18, 0.52, 1.48)
WRAITH_MOUNT_R = (0.18, -0.52, 1.48)
SENTINEL_MOUNT_L = (0.22, 0.72, 1.38)
SENTINEL_MOUNT_R = (0.22, -0.72, 1.38)
TENGU_MOUNT_L = (-0.16, 0.26, 1.36)
TENGU_MOUNT_R = (-0.16, -0.26, 1.36)


# ============================================================================
# Core Scene, Material & Sculpting Utilities (matching build_wukong_creatures)
# ============================================================================

def clear_scene():
    if bpy.context.active_object and bpy.context.active_object.mode != "OBJECT":
        bpy.ops.object.mode_set(mode="OBJECT")
    for obj in list(bpy.data.objects):
        bpy.data.objects.remove(obj, do_unlink=True)
    for mesh in list(bpy.data.meshes):
        bpy.data.meshes.remove(mesh, do_unlink=True)
    for mat in list(bpy.data.materials):
        bpy.data.materials.remove(mat, do_unlink=True)


def make_mat(
    name,
    rgba,
    roughness=0.50,
    metallic=0.0,
    emission=None,
    emission_strength=0.0,
    coat=0.0,
    coat_roughness=0.12,
    specular=0.50,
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


def set_shading(obj, smooth=True, sharp_angle_deg=None):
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
                e.smooth = e.calc_face_angle(0.0) < thresh
            else:
                e.smooth = True
    bm.to_mesh(mesh)
    bm.free()
    mesh.update()


def apply_subsurf(obj, levels=1, simple=False):
    if levels <= 0:
        return
    bpy.context.view_layer.objects.active = obj
    mod = obj.modifiers.new(name="Subsurf", type="SUBSURF")
    mod.subdivision_type = "SIMPLE" if simple else "CATMULL_CLARK"
    mod.levels = levels
    mod.render_levels = levels
    bpy.ops.object.modifier_apply(modifier=mod.name)


def apply_bevel(obj, width=0.015, segments=1, angle_limit_deg=32.0):
    if width <= 0.0:
        return
    bpy.context.view_layer.objects.active = obj
    mod = obj.modifiers.new(name="Bevel", type="BEVEL")
    mod.width = width
    mod.segments = segments
    mod.limit_method = "ANGLE"
    mod.angle_limit = math.radians(angle_limit_deg)
    mod.miter_outer = "MITER_ARC"
    bpy.ops.object.modifier_apply(modifier=mod.name)


def apply_displace_fn(obj, displace_fn):
    mesh = obj.data
    bm = bmesh.new()
    bm.from_mesh(mesh)
    bm.normal_update()
    for v in bm.verts:
        v.co = displace_fn(v.co.copy(), v.normal.copy())
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.to_mesh(mesh)
    bm.free()
    mesh.update()


def create_mesh_from_bmesh(
    bm,
    name="Part",
    mat=None,
    location=(0, 0, 0),
    rotation=(0, 0, 0),
    scale=(1, 1, 1),
    bevel=0.0,
    bevel_segs=1,
    subsurf=0,
    displace_fn=None,
    smooth=True,
    sharp_angle_deg=None,
):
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
        apply_bevel(obj, width=bevel, segments=bevel_segs)
    if subsurf > 0:
        apply_subsurf(obj, levels=subsurf)
    if displace_fn is not None:
        apply_displace_fn(obj, displace_fn)

    set_shading(obj, smooth=smooth, sharp_angle_deg=sharp_angle_deg)
    assign_mat(obj, mat)
    return obj


def add_part(
    kind,
    location=(0, 0, 0),
    rotation=(0, 0, 0),
    scale=(1, 1, 1),
    mat=None,
    segments=14,
    rings=8,
    radius=1.0,
    depth=1.0,
    radius2=0.0,
    minor_segments=8,
    bevel=0.0,
    bevel_segs=1,
    subsurf=0,
    displace_fn=None,
    smooth=True,
    sharp_angle_deg=None,
    name="Part",
):
    if kind == "cube":
        bpy.ops.mesh.primitive_cube_add(size=1.0, location=location, rotation=rotation)
    elif kind == "sphere":
        bpy.ops.mesh.primitive_uv_sphere_add(
            segments=segments, ring_count=rings, radius=radius, location=location, rotation=rotation
        )
    elif kind == "ico":
        bpy.ops.mesh.primitive_ico_sphere_add(
            subdivisions=segments if segments <= 3 else 2, radius=radius, location=location, rotation=rotation
        )
    elif kind == "cylinder":
        bpy.ops.mesh.primitive_cylinder_add(
            vertices=segments, radius=radius, depth=depth, location=location, rotation=rotation
        )
    elif kind == "cone":
        bpy.ops.mesh.primitive_cone_add(
            vertices=segments, radius1=radius, radius2=radius2, depth=depth, location=location, rotation=rotation
        )
    elif kind == "torus":
        bpy.ops.mesh.primitive_torus_add(
            major_segments=segments,
            minor_segments=minor_segments,
            major_radius=radius,
            minor_radius=depth,
            location=location,
            rotation=rotation,
        )
    else:
        raise ValueError(f"Unknown primitive kind: {kind}")

    obj = bpy.context.active_object
    obj.name = name
    obj.scale = scale
    bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)

    if bevel > 0.0:
        apply_bevel(obj, width=bevel, segments=bevel_segs)
    if subsurf > 0:
        apply_subsurf(obj, levels=subsurf)
    if displace_fn is not None:
        apply_displace_fn(obj, displace_fn)

    set_shading(obj, smooth=smooth, sharp_angle_deg=sharp_angle_deg)
    assign_mat(obj, mat)
    return obj


def build_loft(
    rings_pts,
    name="Loft",
    mat=None,
    cap_start=True,
    cap_end=True,
    subsurf=1,
    bevel=0.0,
    bevel_segs=1,
    displace_fn=None,
    smooth=True,
    sharp_angle_deg=None,
    location=(0, 0, 0),
    rotation=(0, 0, 0),
):
    bm = bmesh.new()
    bm_rings = []
    for ring in rings_pts:
        bm_rings.append([bm.verts.new(Vector(p)) for p in ring])

    n_rings = len(bm_rings)
    n_seg = len(bm_rings[0])
    for r in range(n_rings - 1):
        r0 = bm_rings[r]
        r1 = bm_rings[r + 1]
        for i in range(n_seg):
            ni = (i + 1) % n_seg
            bm.faces.new((r0[i], r0[ni], r1[ni], r1[i]))

    if cap_start and n_seg >= 3:
        center = sum((v.co for v in bm_rings[0]), Vector((0, 0, 0))) / n_seg
        if n_seg <= 8:
            bm.faces.new(list(reversed(bm_rings[0])))
        else:
            cv = bm.verts.new(center)
            for i in range(n_seg):
                ni = (i + 1) % n_seg
                bm.faces.new((bm_rings[0][ni], bm_rings[0][i], cv))

    if cap_end and n_seg >= 3:
        center = sum((v.co for v in bm_rings[-1]), Vector((0, 0, 0))) / n_seg
        if n_seg <= 8:
            bm.faces.new(bm_rings[-1])
        else:
            cv = bm.verts.new(center)
            for i in range(n_seg):
                ni = (i + 1) % n_seg
                bm.faces.new((bm_rings[-1][i], bm_rings[-1][ni], cv))

    return create_mesh_from_bmesh(
        bm,
        name=name,
        mat=mat,
        location=location,
        rotation=rotation,
        bevel=bevel,
        bevel_segs=bevel_segs,
        subsurf=subsurf,
        displace_fn=displace_fn,
        smooth=smooth,
        sharp_angle_deg=sharp_angle_deg,
    )


def make_ellipse_ring(
    center,
    rx,
    ry,
    segments=10,
    tilt_y=0.0,
    tilt_x=0.0,
    rot_z=0.0,
    flute_amp=0.0,
    flute_count=0,
    phase=0.0,
    pinch_x=0.0,
    keel_x=0.0,
):
    c = Vector(center)
    rot_m = Euler((tilt_x, tilt_y, rot_z), "XYZ").to_matrix()
    pts = []
    for i in range(segments):
        a = phase + (2.0 * math.pi * i / segments)
        ca = math.cos(a)
        sa = math.sin(a)
        r_mod = 1.0
        if flute_amp != 0.0 and flute_count > 0:
            r_mod += flute_amp * math.cos(flute_count * a)
        x = ca * rx * r_mod
        y = sa * ry * r_mod
        if pinch_x != 0.0 and ca > 0.0:
            y *= max(0.22, 1.0 - pinch_x * ca)
        if keel_x != 0.0 and ca > 0.0:
            x += keel_x * (ca ** 3) * rx
        pts.append(c + (rot_m @ Vector((x, y, 0.0))))
    return pts


def build_tube_along_spine(
    spine_pts,
    radii,
    segments=8,
    name="Tube",
    mat=None,
    cap_start=True,
    cap_end=True,
    subsurf=0,
    aspect_y=1.0,
    flute_count=0,
    flute_amp=0.0,
    displace_fn=None,
    smooth=True,
    sharp_angle_deg=None,
):
    rings = []
    n = len(spine_pts)
    prev_up = Vector((0, 0, 1))
    for idx, pt in enumerate(spine_pts):
        p = Vector(pt)
        if idx == 0:
            tangent = (Vector(spine_pts[1]) - p).normalized()
        elif idx == n - 1:
            tangent = (p - Vector(spine_pts[idx - 1])).normalized()
        else:
            tangent = (Vector(spine_pts[idx + 1]) - Vector(spine_pts[idx - 1])).normalized()

        if abs(tangent.dot(prev_up)) > 0.95:
            ref = Vector((1, 0, 0))
        else:
            ref = prev_up
        side = tangent.cross(ref).normalized()
        up = side.cross(tangent).normalized()
        prev_up = up

        r_val = radii[idx]
        if isinstance(r_val, (tuple, list)):
            rx, ry = r_val
        else:
            rx, ry = r_val, r_val * aspect_y

        ring = []
        for s in range(segments):
            a = 2.0 * math.pi * s / segments
            f_mod = 1.0 + (flute_amp * math.cos(flute_count * a) if flute_count > 0 else 0.0)
            offset = side * (math.cos(a) * rx * f_mod) + up * (math.sin(a) * ry * f_mod)
            ring.append(p + offset)
        rings.append(ring)

    return build_loft(
        rings,
        name=name,
        mat=mat,
        cap_start=cap_start,
        cap_end=cap_end,
        subsurf=subsurf,
        displace_fn=displace_fn,
        smooth=smooth,
        sharp_angle_deg=sharp_angle_deg,
    )


def build_blade_sweep(
    spine_pts,
    widths,
    thicknesses,
    normal_hint=Vector((0, 1, 0)),
    name="Blade",
    mat=None,
    sharp_edge_bias=0.35,
    subsurf=0,
    bevel=0.0,
    sharp_angle_deg=38.0,
):
    rings = []
    n = len(spine_pts)
    hint = Vector(normal_hint).normalized()
    for idx, pt in enumerate(spine_pts):
        p = Vector(pt)
        if idx == 0:
            t = (Vector(spine_pts[1]) - p).normalized()
        elif idx == n - 1:
            t = (p - Vector(spine_pts[idx - 1])).normalized()
        else:
            t = (Vector(spine_pts[idx + 1]) - Vector(spine_pts[idx - 1])).normalized()

        if abs(t.dot(hint)) > 0.94:
            alt = Vector((0, 0, 1)) if abs(t.z) < 0.9 else Vector((1, 0, 0))
            side = t.cross(alt).normalized()
        else:
            side = t.cross(hint).normalized()
        thick_dir = side.cross(t).normalized()

        w = widths[idx]
        th = thicknesses[idx]
        w_front = w * (0.5 + sharp_edge_bias)
        w_back = w * (0.5 - sharp_edge_bias)
        ring = [
            p + side * w_front,
            p + side * (w_front * 0.25) + thick_dir * th,
            p - side * (w_back * 0.55) + thick_dir * (th * 0.78),
            p - side * w_back,
            p - side * (w_back * 0.55) - thick_dir * (th * 0.78),
            p + side * (w_front * 0.25) - thick_dir * th,
        ]
        rings.append(ring)

    return build_loft(
        rings,
        name=name,
        mat=mat,
        cap_start=True,
        cap_end=True,
        subsurf=subsurf,
        bevel=bevel,
        smooth=True,
        sharp_angle_deg=sharp_angle_deg,
    )


def build_crystal_shard(
    location,
    rotation,
    radius=0.12,
    height_top=0.40,
    height_bot=0.22,
    sides=6,
    mat=None,
    bevel=0.008,
    name="Crystal",
):
    bm = bmesh.new()
    top_v = bm.verts.new(Vector((0, 0, height_top)))
    bot_v = bm.verts.new(Vector((0, 0, -height_bot)))
    mid_top = []
    mid_bot = []
    for i in range(sides):
        a = 2.0 * math.pi * i / sides
        r_var = radius * (0.92 + 0.14 * math.sin(i * 2.1))
        mid_top.append(bm.verts.new(Vector((math.cos(a) * r_var, math.sin(a) * r_var, height_top * 0.32))))
        mid_bot.append(bm.verts.new(Vector((math.cos(a) * r_var * 0.95, math.sin(a) * r_var * 0.95, -height_bot * 0.24))))
    for i in range(sides):
        ni = (i + 1) % sides
        bm.faces.new((mid_bot[i], mid_bot[ni], mid_top[ni], mid_top[i]))
        bm.faces.new((mid_top[i], mid_top[ni], top_v))
        bm.faces.new((mid_bot[ni], mid_bot[i], bot_v))
    return create_mesh_from_bmesh(
        bm,
        name=name,
        mat=mat,
        location=location,
        rotation=rotation,
        bevel=bevel,
        bevel_segs=1,
        smooth=True,
        sharp_angle_deg=35.0,
    )


def build_hex_slab(
    radius_y,
    radius_z,
    thickness_x,
    bevel=0.015,
    mat=None,
    location=(0, 0, 0),
    rotation=(0, 0, 0),
    name="HexSlab",
):
    """Build a beveled hexagonal temple slab in the YZ plane (thickness along X)."""
    bm = bmesh.new()
    # Elongated hexagonal temple-shield silhouette: pointed top & bottom, flared shoulders
    pts_2d = [
        (0.0, radius_z),
        (radius_y * 0.92, radius_z * 0.46),
        (radius_y * 0.82, -radius_z * 0.48),
        (0.0, -radius_z),
        (-radius_y * 0.82, -radius_z * 0.48),
        (-radius_y * 0.92, radius_z * 0.46),
    ]
    half_x = thickness_x * 0.5
    front = [bm.verts.new(Vector((half_x, py, pz))) for py, pz in pts_2d]
    back = [bm.verts.new(Vector((-half_x, py, pz))) for py, pz in pts_2d]
    n = len(pts_2d)
    bm.faces.new(front)
    bm.faces.new(list(reversed(back)))
    for i in range(n):
        ni = (i + 1) % n
        bm.faces.new((back[i], back[ni], front[ni], front[i]))
    return create_mesh_from_bmesh(
        bm,
        name=name,
        mat=mat,
        location=location,
        rotation=rotation,
        bevel=bevel,
        bevel_segs=2,
        smooth=True,
        sharp_angle_deg=35.0,
    )


def join_and_export(parts, asset_name, shift_min_z=True, target_min_z=None):
    bpy.ops.object.select_all(action="DESELECT")
    for p in parts:
        p.select_set(True)
    bpy.context.view_layer.objects.active = parts[0]
    if len(parts) > 1:
        bpy.ops.object.join()
    obj = bpy.context.active_object
    obj.name = asset_name

    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)

    min_z_before = min(v.co.z for v in obj.data.vertices)
    z_delta = 0.0
    if target_min_z is not None:
        z_delta = target_min_z - min_z_before
        for v in obj.data.vertices:
            v.co.z += z_delta
        obj.data.update()
    elif shift_min_z:
        z_delta = -min_z_before
        for v in obj.data.vertices:
            v.co.z += z_delta
        obj.data.update()

    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.uv.smart_project(angle_limit=math.radians(66.0), island_margin=0.015)
    bpy.ops.object.mode_set(mode="OBJECT")

    tri_count = sum(max(0, len(p.vertices) - 2) for p in obj.data.polygons)
    poly_count = len(obj.data.polygons)
    xs = [v.co.x for v in obj.data.vertices]
    ys = [v.co.y for v in obj.data.vertices]
    zs = [v.co.z for v in obj.data.vertices]
    bmin = (min(xs), min(ys), min(zs))
    bmax = (max(xs), max(ys), max(zs))
    dims = (bmax[0] - bmin[0], bmax[1] - bmin[1], bmax[2] - bmin[2])
    mat_names = [m.name for m in obj.data.materials if m is not None]

    out_path = os.path.join(OUT_DIR, f"{asset_name}.glb")
    bpy.ops.export_scene.gltf(
        filepath=out_path,
        export_format="GLB",
        use_selection=True,
        export_apply=True,
        export_yup=True,
        export_normals=True,
    )
    size_bytes = os.path.getsize(out_path) if os.path.exists(out_path) else 0

    info = {
        "name": asset_name,
        "tris": tri_count,
        "polys": poly_count,
        "bmin": bmin,
        "bmax": bmax,
        "dims": dims,
        "materials": mat_names,
        "z_delta": z_delta,
        "size_bytes": size_bytes,
        "size_kb": size_bytes / 1024.0,
        "path": out_path,
    }
    EXPORT_REPORT.append(info)
    print(
        f"[NewEnemies] {asset_name}.glb | {tri_count:5d} tris | {size_bytes:7d} B ({size_bytes/1024.0:5.1f} KB) | "
        f"X=[{bmin[0]:+.2f},{bmax[0]:+.2f}] Y=[{bmin[1]:+.2f},{bmax[1]:+.2f}] Z=[{bmin[2]:+.2f},{bmax[2]:+.2f}] | "
        f"mats={mat_names}"
    )
    return info


def record_mount(key, blender_xyz, note=""):
    bx, by, bz = blender_xyz
    MOUNT_OFFSETS[key] = {
        "blender_m": (round(bx, 4), round(by, 4), round(bz, 4)),
        "ue_uu": (round(bx * 100.0, 2), round(-by * 100.0, 2), round(bz * 100.0, 2)),
        "note": note,
    }


# ============================================================================
# ENEMY 1: ASHEN LANTERN WRAITH (SM_EnemyWraith + SM_Wraith_LanternL/R)
# Levitating dark-mythic temple censer wraith (~2.15m tall)
# ============================================================================

def _wraith_materials():
    return {
        "robe": make_mat(
            "M_WraithRobe",
            (0.14, 0.04, 0.05, 1.0),
            roughness=0.74,
            specular=0.35,
        ),
        "bronze": make_mat(
            "M_WraithBronze",
            (0.58, 0.42, 0.20, 1.0),
            roughness=0.28,
            metallic=0.88,
            coat=0.20,
        ),
        "ember": make_mat(
            "M_WraithEmber",
            (1.00, 0.58, 0.14, 1.0),
            roughness=0.14,
            emission=(1.00, 0.46, 0.06, 1.0),
            emission_strength=4.8,
        ),
    }


def build_ashen_lantern_wraith():
    clear_scene()
    M = _wraith_materials()
    parts = []

    # --- 1. Draped Tattered Charcoal-Crimson Robes Tapering to Hovering Ember Wisps ---
    # Swirling asymmetric fluted robe column from Z=0.18m up to shoulders Z=1.56m
    robe_rings = [
        make_ellipse_ring((-0.10, 0.00, 0.18), 0.10, 0.09, segments=10, flute_amp=0.16, flute_count=5, rot_z=0.3),
        make_ellipse_ring((-0.07, 0.01, 0.44), 0.24, 0.26, segments=10, flute_amp=0.14, flute_count=5, rot_z=0.2),
        make_ellipse_ring((-0.03, 0.00, 0.78), 0.31, 0.34, segments=10, flute_amp=0.10, flute_count=5, rot_z=0.1),
        make_ellipse_ring((0.01, 0.00, 1.08), 0.20, 0.23, segments=10, flute_amp=0.06, flute_count=4),
        make_ellipse_ring((0.04, 0.00, 1.34), 0.27, 0.34, segments=10, flute_amp=0.05, flute_count=4),
        make_ellipse_ring((0.03, 0.00, 1.56), 0.24, 0.36, segments=10, flute_amp=0.04, flute_count=4),
        make_ellipse_ring((0.00, 0.00, 1.66), 0.15, 0.17, segments=10),
    ]
    parts.append(
        build_loft(
            robe_rings,
            name="WraithRobeBody",
            mat=M["robe"],
            subsurf=1,
            sharp_angle_deg=52.0,
        )
    )

    # 7 Swirling Tattered Robe Tails flaring down around the base (lowest ember-tail touches Z=0.00m)
    for ti in range(7):
        ang = math.radians(ti * (360.0 / 7.0) + 18.0)
        ca, sa = math.cos(ang), math.sin(ang)
        drift_x = -0.14 if ca < 0 else -0.04
        tail_pts = [
            (ca * 0.26, sa * 0.28, 0.78),
            (ca * 0.34 + drift_x * 0.4, sa * 0.36, 0.50),
            (ca * 0.28 + drift_x * 0.8, sa * 0.30, 0.26),
            (ca * 0.16 + drift_x * 1.1, sa * 0.18, 0.06 + (ti % 3) * 0.04),
        ]
        parts.append(
            build_blade_sweep(
                tail_pts,
                widths=[0.13, 0.11, 0.075, 0.014],
                thicknesses=[0.018, 0.016, 0.012, 0.004],
                normal_hint=Vector((-sa, ca, 0.0)),
                mat=M["robe"],
                sharp_angle_deg=44.0,
                name=f"WraithTatter_{ti}",
            )
        )

    # Hovering Molten Ember Wisps swirling beneath the tattered robe (ground anchor at Z=0.00m!)
    wisp_specs = [
        (-0.08, 0.00, 0.09, 0.055, 0.09, 0.09),  # touches Z=0.00 cleanly!
        (0.14, 0.18, 0.18, 0.042, 0.12, 0.08),
        (0.12, -0.20, 0.22, 0.040, 0.11, 0.08),
        (-0.22, 0.16, 0.28, 0.038, 0.13, 0.07),
        (-0.24, -0.15, 0.16, 0.040, 0.12, 0.08),
        (0.02, 0.28, 0.36, 0.032, 0.10, 0.06),
        (0.02, -0.28, 0.34, 0.032, 0.10, 0.06),
    ]
    for wi, (wx, wy, wz, wr, ht, hb) in enumerate(wisp_specs):
        parts.append(
            build_crystal_shard(
                (wx, wy, wz),
                (math.radians(10 * math.sin(wi)), math.radians(-12), wi * 0.8),
                radius=wr,
                height_top=ht,
                height_bot=hb,
                sides=5,
                mat=M["ember"],
                bevel=0.004,
                name=f"WraithEmberWisp_{wi}",
            )
        )

    # --- 2. Ritual Bronze Waist Censer-Belt, Chest Stole & Ember Spine ---
    parts.append(
        add_part(
            "torus",
            (0.01, 0.0, 1.07),
            rotation=(0.0, math.radians(6), 0.0),
            scale=(0.94, 1.06, 1.15),
            radius=0.225,
            depth=0.032,
            segments=16,
            minor_segments=6,
            mat=M["bronze"],
            sharp_angle_deg=36.0,
            name="WraithWaistRing",
        )
    )
    # Front ceremonial hanging stole with bronze incense plates & glowing ember core-slits
    for pi, pz in enumerate((1.38, 1.22, 0.92, 0.72, 0.52)):
        px = 0.25 if pz > 1.05 else 0.29 - (1.0 - pz) * 0.08
        pw = 0.15 if pz > 1.05 else 0.12
        parts.append(
            add_part(
                "cube",
                (px, 0.0, pz),
                rotation=(0.0, math.radians(-8 if pz > 1.05 else 10), 0.0),
                scale=(0.032, pw, 0.13),
                bevel=0.007,
                mat=M["bronze"],
                sharp_angle_deg=35.0,
                name=f"WraithStolePlate_{pi}",
            )
        )
        parts.append(
            add_part(
                "cube",
                (px + 0.014, 0.0, pz),
                rotation=(0.0, math.radians(-8 if pz > 1.05 else 10), 0.0),
                scale=(0.014, pw * 0.34, 0.085),
                bevel=0.003,
                mat=M["ember"],
                name=f"WraithStoleEmber_{pi}",
            )
        )

    # --- 3. Floating Censer Collar & Upturned Pagoda Shoulder Mantle ---
    # Floating circular bronze censer-collar hovering around shoulders/neck
    parts.append(
        add_part(
            "torus",
            (-0.02, 0.0, 1.62),
            rotation=(0.0, math.radians(14), 0.0),
            radius=0.38,
            depth=0.026,
            segments=24,
            minor_segments=6,
            mat=M["bronze"],
            sharp_angle_deg=35.0,
            name="WraithCenserCollar",
        )
    )
    # 6 miniature incense ember-beads studded along floating censer collar
    for bi in range(6):
        a = math.radians(30 + bi * 60)
        bx = -0.02 + math.cos(a) * 0.38 * math.cos(math.radians(14))
        by = math.sin(a) * 0.38
        bz = 1.62 - math.cos(a) * 0.38 * math.sin(math.radians(14))
        parts.append(
            add_part(
                "sphere",
                (bx, by, bz),
                radius=0.034,
                segments=8,
                rings=6,
                mat=M["ember"],
                name=f"WraithCollarEmber_{bi}",
            )
        )
        parts.append(
            add_part(
                "torus",
                (bx, by, bz),
                rotation=(0.0, math.radians(14), a),
                radius=0.044,
                depth=0.010,
                segments=10,
                minor_segments=5,
                mat=M["bronze"],
                name=f"WraithCollarBezel_{bi}",
            )
        )

    # Twin sweeping bronze pagoda-eave shoulder pauldrons & draped lantern-bearing arms
    for sy in (1, -1):
        # Pagoda shoulder eave
        parts.append(
            build_blade_sweep(
                [
                    (0.02, sy * 0.24, 1.56),
                    (0.00, sy * 0.42, 1.58),
                    (-0.04, sy * 0.56, 1.67),
                ],
                widths=[0.22, 0.18, 0.028],
                thicknesses=[0.032, 0.024, 0.008],
                normal_hint=Vector((0, 0, 1)),
                mat=M["bronze"],
                sharp_angle_deg=34.0,
                name=f"WraithShoulderEave_{sy}",
            )
        )
        # Draped sleeve & outstretched ritual censer arm terminating at EXACT mount (0.18, sy*0.52, 1.48)
        parts.append(
            build_tube_along_spine(
                [
                    (0.02, sy * 0.30, 1.48),
                    (0.09, sy * 0.42, 1.44),
                    (0.15, sy * 0.49, 1.47),
                    (0.18, sy * 0.52, 1.48),
                ],
                radii=[(0.10, 0.11), (0.11, 0.10), (0.07, 0.07), (0.032, 0.032)],
                segments=8,
                subsurf=1,
                mat=M["robe"],
                name=f"WraithArmSleeve_{sy}",
            )
        )
        # Bronze lantern-hook eyelet right at EXACT mount pivot (0.18, sy*0.52, 1.48)
        parts.append(
            add_part(
                "torus",
                (0.18, sy * 0.52, 1.48),
                rotation=(math.radians(90), 0.0, 0.0),
                radius=0.038,
                depth=0.011,
                segments=12,
                minor_segments=6,
                mat=M["bronze"],
                name=f"WraithMountHook_{sy}",
            )
        )

    # --- 4. Ornate Bronze Pagoda-Helm Hood & Glowing Molten-Gold Faceplate Slits ---
    # Deep draped cowl hood
    hood_rings = [
        make_ellipse_ring((0.02, 0.0, 1.64), 0.16, 0.18, segments=10),
        make_ellipse_ring((0.03, 0.0, 1.79), 0.20, 0.21, segments=10),
        make_ellipse_ring((0.00, 0.0, 1.92), 0.18, 0.19, segments=10),
        make_ellipse_ring((-0.03, 0.0, 1.99), 0.11, 0.12, segments=10),
    ]
    parts.append(build_loft(hood_rings, name="WraithCowlHood", mat=M["robe"], subsurf=1))

    # Sculpted dark-bronze ritual faceplate mask
    mask_rings = [
        make_ellipse_ring((0.14, 0.0, 1.66), 0.07, 0.07, segments=8, tilt_y=math.radians(82)),
        make_ellipse_ring((0.20, 0.0, 1.77), 0.11, 0.13, segments=8, tilt_y=math.radians(88)),
        make_ellipse_ring((0.20, 0.0, 1.88), 0.10, 0.13, segments=8, tilt_y=math.radians(94)),
        make_ellipse_ring((0.15, 0.0, 1.95), 0.06, 0.09, segments=8, tilt_y=math.radians(102)),
    ]
    parts.append(build_loft(mask_rings, name="WraithBronzeMask", mat=M["bronze"], subsurf=1, sharp_angle_deg=36.0))

    # Glowing molten-gold faceplate slits (twin fierce eye slits + vertical forehead incense slit)
    for sy in (1, -1):
        parts.append(
            add_part(
                "cube",
                (0.245, sy * 0.056, 1.82),
                rotation=(sy * math.radians(16), math.radians(8), sy * math.radians(-22)),
                scale=(0.022, 0.064, 0.017),
                bevel=0.004,
                mat=M["ember"],
                name=f"WraithEyeSlit_{sy}",
            )
        )
    parts.append(
        add_part(
            "cube",
            (0.255, 0.0, 1.875),
            rotation=(0.0, math.radians(-6), 0.0),
            scale=(0.024, 0.016, 0.075),
            bevel=0.004,
            mat=M["ember"],
            name="WraithForeheadSlit",
        )
    )
    parts.append(
        add_part(
            "cube",
            (0.242, 0.0, 1.735),
            rotation=(0.0, math.radians(8), 0.0),
            scale=(0.020, 0.014, 0.068),
            bevel=0.003,
            mat=M["ember"],
            name="WraithMouthSlit",
        )
    )

    # Ornate Tiered Bronze Pagoda-Helm Roof & Crown Spire (reaches Z = 2.15m!)
    # Lower upturned hexagonal pagoda eave roof
    eave_rings = [
        make_ellipse_ring((0.02, 0.0, 1.91), 0.28, 0.29, segments=6, flute_amp=0.08, flute_count=6),
        make_ellipse_ring((0.02, 0.0, 1.96), 0.21, 0.22, segments=6),
        make_ellipse_ring((0.02, 0.0, 2.00), 0.14, 0.15, segments=6),
    ]
    parts.append(build_loft(eave_rings, name="WraithPagodaLowerEave", mat=M["bronze"], subsurf=0, bevel=0.008, sharp_angle_deg=34.0))

    # Glowing molten ember lantern-chamber inside helm tier
    parts.append(
        add_part(
            "cylinder",
            (0.02, 0.0, 2.025),
            radius=0.095,
            depth=0.055,
            segments=6,
            mat=M["ember"],
            name="WraithHelmEmberTier",
        )
    )
    # 6 corner bronze struts around helm ember tier + upturned upper pagoda roof cap + spire to Z=2.15m
    upper_eave = [
        make_ellipse_ring((0.02, 0.0, 2.045), 0.19, 0.20, segments=6, flute_amp=0.09, flute_count=6),
        make_ellipse_ring((0.02, 0.0, 2.095), 0.10, 0.10, segments=6),
        make_ellipse_ring((0.02, 0.0, 2.150), 0.016, 0.016, segments=6),
    ]
    parts.append(build_loft(upper_eave, name="WraithPagodaUpperCap", mat=M["bronze"], subsurf=0, bevel=0.006, sharp_angle_deg=34.0))

    body_info = join_and_export(parts, "SM_EnemyWraith", shift_min_z=True)
    assert abs(body_info["z_delta"]) < 0.015, f"Wraith z_delta shifted mounts: {body_info['z_delta']}"

    # --- 5. Articulated Hexagonal Bronze Spirit-Lanterns (SM_Wraith_LanternL & R) ---
    # Exact pivot at (0, 0, 0) = top chain suspension hook!
    for side_tag, sy in [("L", 1), ("R", -1)]:
        clear_scene()
        M = _wraith_materials()
        lparts = []

        # 3 Short Forged Chain Links descending from pivot (0, 0, 0) to Z = -0.15m
        for li in range(3):
            lz = -0.025 - li * 0.052
            rot_z = math.radians(90) if li % 2 == 1 else 0.0
            lparts.append(
                add_part(
                    "torus",
                    (0.0, 0.0, lz),
                    rotation=(math.radians(90), 0.0, rot_z),
                    scale=(0.82, 1.0, 1.32),
                    radius=0.028,
                    depth=0.008,
                    segments=12,
                    minor_segments=6,
                    mat=M["bronze"],
                    name=f"WraithChain_{side_tag}_{li}",
                )
            )

        # Top pagoda lantern roof canopy (hexagonal with upturned eaves, Z = -0.15 -> -0.25m)
        roof_rings = [
            make_ellipse_ring((0.0, 0.0, -0.15), 0.045, 0.045, segments=6),
            make_ellipse_ring((0.0, 0.0, -0.19), 0.135, 0.135, segments=6),
            make_ellipse_ring((0.0, 0.0, -0.245), 0.215, 0.215, segments=6, flute_amp=0.10, flute_count=6),
        ]
        lparts.append(
            build_loft(
                roof_rings,
                name=f"WraithLanternRoof_{side_tag}",
                mat=M["bronze"],
                subsurf=0,
                bevel=0.006,
                sharp_angle_deg=34.0,
            )
        )
        # 6 upturned corner eave hooks
        for ci in range(6):
            a = 2.0 * math.pi * ci / 6.0
            ca, sa = math.cos(a), math.sin(a)
            lparts.append(
                build_blade_sweep(
                    [
                        (ca * 0.17, sa * 0.17, -0.24),
                        (ca * 0.24, sa * 0.24, -0.22),
                        (ca * 0.26, sa * 0.26, -0.18),
                    ],
                    widths=[0.032, 0.022, 0.006],
                    thicknesses=[0.012, 0.009, 0.003],
                    normal_hint=Vector((-sa, ca, 0.0)),
                    mat=M["bronze"],
                    name=f"WraithLanternEave_{side_tag}_{ci}",
                )
            )

        # Hexagonal bronze lantern cage frame (upper/lower hex collars + 6 sculpted corner mullions)
        for ring_z, ring_r in ((-0.255, 0.145), (-0.455, 0.125)):
            lparts.append(
                add_part(
                    "torus",
                    (0.0, 0.0, ring_z),
                    radius=ring_r,
                    depth=0.018,
                    segments=6,
                    minor_segments=6,
                    mat=M["bronze"],
                    sharp_angle_deg=35.0,
                    name=f"WraithLanternRing_{side_tag}_{ring_z:.2f}",
                )
            )
        for ci in range(6):
            a = 2.0 * math.pi * ci / 6.0
            ca, sa = math.cos(a), math.sin(a)
            lparts.append(
                build_tube_along_spine(
                    [
                        (ca * 0.145, sa * 0.145, -0.25),
                        (ca * 0.155, sa * 0.155, -0.35),
                        (ca * 0.125, sa * 0.125, -0.46),
                    ],
                    radii=[0.016, 0.014, 0.016],
                    segments=6,
                    mat=M["bronze"],
                    sharp_angle_deg=35.0,
                    name=f"WraithLanternStrut_{side_tag}_{ci}",
                )
            )

        # Glowing Molten-Gold Inner Spirit Flame Core (M_WraithEmber)
        lparts.append(
            build_crystal_shard(
                (0.0, 0.0, -0.355),
                (0.0, 0.0, math.radians(30)),
                radius=0.095,
                height_top=0.115,
                height_bot=0.105,
                sides=6,
                mat=M["ember"],
                bevel=0.008,
                name=f"WraithLanternCore_{side_tag}",
            )
        )

        # Bottom tapered bronze lotus bowl & glowing molten ember drop finial
        bot_rings = [
            make_ellipse_ring((0.0, 0.0, -0.455), 0.135, 0.135, segments=6),
            make_ellipse_ring((0.0, 0.0, -0.520), 0.075, 0.075, segments=6),
            make_ellipse_ring((0.0, 0.0, -0.585), 0.016, 0.016, segments=6),
        ]
        lparts.append(
            build_loft(
                bot_rings,
                name=f"WraithLanternBase_{side_tag}",
                mat=M["bronze"],
                subsurf=0,
                bevel=0.005,
                sharp_angle_deg=35.0,
            )
        )
        # Subtle outward-swaying ember bead tassel at bottom
        lparts.append(
            add_part(
                "sphere",
                (0.0, sy * 0.012, -0.615),
                radius=0.026,
                segments=8,
                rings=6,
                mat=M["ember"],
                name=f"WraithLanternDrop_{side_tag}",
            )
        )

        join_and_export(lparts, f"SM_Wraith_Lantern{side_tag}", shift_min_z=False)
        mount = WRAITH_MOUNT_L if side_tag == "L" else WRAITH_MOUNT_R
        record_mount(f"SM_Wraith_Lantern{side_tag}", mount, "Top chain ring pivot at local (0,0,0)")


# ============================================================================
# ENEMY 2: JADE TERRACOTTA SENTINEL (SM_EnemySentinel + SM_Sentinel_ShieldL/R)
# Broad-shouldered towering ancient stone-and-bronze guardian golem (~2.60m tall)
# ============================================================================

def _sentinel_materials():
    return {
        "stone": make_mat(
            "M_SentinelStone",
            (0.22, 0.25, 0.22, 1.0),
            roughness=0.82,
            specular=0.35,
        ),
        "gold": make_mat(
            "M_SentinelGold",
            (0.76, 0.58, 0.22, 1.0),
            roughness=0.28,
            metallic=0.88,
            coat=0.20,
        ),
        "jade": make_mat(
            "M_SentinelJade",
            (0.12, 0.92, 0.56, 1.0),
            roughness=0.16,
            emission=(0.10, 0.96, 0.54, 1.0),
            emission_strength=4.2,
        ),
    }


def build_jade_terracotta_sentinel():
    clear_scene()
    M = _sentinel_materials()
    parts = []

    # --- 1. Heavy Armored Greaves & Planted Guardian Sabatons (Z = 0.00 -> 1.08m) ---
    for sy in (1, -1):
        # Solid chiseled basalt boot base resting flat on Z = 0.00m
        parts.append(
            add_part(
                "cube",
                (0.06, sy * 0.34, 0.11),
                scale=(0.46, 0.28, 0.22),
                bevel=0.024,
                bevel_segs=2,
                mat=M["stone"],
                sharp_angle_deg=36.0,
                name=f"SentinelBoot_{sy}",
            )
        )
        # Gilded bronze armored toe-cap
        parts.append(
            add_part(
                "cube",
                (0.24, sy * 0.34, 0.095),
                rotation=(0.0, math.radians(16), 0.0),
                scale=(0.16, 0.24, 0.14),
                bevel=0.016,
                mat=M["gold"],
                sharp_angle_deg=35.0,
                name=f"SentinelToePlate_{sy}",
            )
        )
        # Flared chiseled basalt shin greaves (Z = 0.18 -> 0.68m)
        greave_rings = [
            make_ellipse_ring((0.02, sy * 0.34, 0.18), 0.16, 0.15, segments=8),
            make_ellipse_ring((0.03, sy * 0.35, 0.44), 0.19, 0.18, segments=8, flute_amp=0.06, flute_count=4),
            make_ellipse_ring((0.04, sy * 0.34, 0.68), 0.21, 0.20, segments=8),
        ]
        parts.append(build_loft(greave_rings, name=f"SentinelGreave_{sy}", mat=M["stone"], subsurf=0, bevel=0.014, sharp_angle_deg=36.0))
        # Bronze knee-cop & jade knee gem
        parts.append(
            add_part(
                "cube",
                (0.21, sy * 0.34, 0.64),
                rotation=(0.0, math.radians(-12), sy * math.radians(-8)),
                scale=(0.12, 0.20, 0.20),
                bevel=0.016,
                mat=M["gold"],
                sharp_angle_deg=34.0,
                name=f"SentinelKneeCop_{sy}",
            )
        )
        parts.append(
            add_part(
                "sphere",
                (0.265, sy * 0.34, 0.64),
                scale=(0.032, 0.045, 0.055),
                segments=8,
                rings=6,
                mat=M["jade"],
                name=f"SentinelKneeGem_{sy}",
            )
        )
        # Thick basalt thigh pillar (Z = 0.64 -> 1.12m)
        thigh_rings = [
            make_ellipse_ring((0.02, sy * 0.33, 0.64), 0.19, 0.19, segments=8),
            make_ellipse_ring((0.01, sy * 0.30, 0.90), 0.22, 0.22, segments=8),
            make_ellipse_ring((0.00, sy * 0.25, 1.12), 0.22, 0.22, segments=8),
        ]
        parts.append(build_loft(thigh_rings, name=f"SentinelThigh_{sy}", mat=M["stone"], subsurf=0, bevel=0.014, sharp_angle_deg=36.0))

    # --- 2. Terracotta War-Skirt Faulds & Heavy Waist Belt (Z = 0.72 -> 1.24m) ---
    parts.append(
        add_part(
            "cylinder",
            (0.0, 0.0, 1.14),
            radius=0.42,
            depth=0.22,
            segments=8,
            scale=(0.86, 1.12, 1.0),
            bevel=0.018,
            mat=M["gold"],
            sharp_angle_deg=34.0,
            name="SentinelWaistBelt",
        )
    )
    # 6 Hanging Lamellar Basalt & Bronze War-Skirt Tassets
    for ti, (tx, ty, rot_z) in enumerate([
        (0.32, 0.00, 0.0),
        (-0.32, 0.00, math.pi),
        (0.14, 0.44, math.radians(65)),
        (0.14, -0.44, math.radians(-65)),
        (-0.14, 0.44, math.radians(115)),
        (-0.14, -0.44, math.radians(-115)),
    ]):
        parts.append(
            add_part(
                "cube",
                (tx, ty, 0.88),
                rotation=(0.0, math.radians(-10 if tx >= 0 else 10), rot_z),
                scale=(0.075, 0.26, 0.42),
                bevel=0.012,
                mat=M["stone"],
                sharp_angle_deg=36.0,
                name=f"SentinelTasset_{ti}",
            )
        )
        parts.append(
            add_part(
                "cube",
                (tx * 1.08, ty * 1.08, 0.88),
                rotation=(0.0, math.radians(-10 if tx >= 0 else 10), rot_z),
                scale=(0.025, 0.065, 0.26),
                bevel=0.005,
                mat=M["jade"] if ti < 2 else M["gold"],
                name=f"SentinelTassetInlay_{ti}",
            )
        )

    # --- 3. Massive Broad-Shouldered Basalt Torso & Inlaid Jade Energy Core (Z = 1.18 -> 2.02m) ---
    torso_rings = [
        make_ellipse_ring((0.00, 0.0, 1.18), 0.30, 0.34, segments=8),
        make_ellipse_ring((0.02, 0.0, 1.44), 0.39, 0.49, segments=8, flute_amp=0.07, flute_count=4),
        make_ellipse_ring((0.04, 0.0, 1.74), 0.46, 0.64, segments=8, flute_amp=0.08, flute_count=4),
        make_ellipse_ring((0.00, 0.0, 1.99), 0.36, 0.56, segments=8, flute_amp=0.05, flute_count=4),
    ]
    parts.append(build_loft(torso_rings, name="SentinelTorsoCore", mat=M["stone"], subsurf=0, bevel=0.018, sharp_angle_deg=36.0))

    # Layered Chiseled Breastplate Slabs & Dorsal Spine Armor
    for sy in (1, -1):
        parts.append(
            add_part(
                "cube",
                (0.32, sy * 0.25, 1.66),
                rotation=(sy * math.radians(-8), math.radians(-12), sy * math.radians(-18)),
                scale=(0.18, 0.34, 0.42),
                bevel=0.018,
                mat=M["stone"],
                sharp_angle_deg=34.0,
                name=f"SentinelPecPlate_{sy}",
            )
        )
        # Bronze pectoral trim bar + glowing jade energy conduit vein
        parts.append(
            add_part(
                "cube",
                (0.39, sy * 0.28, 1.72),
                rotation=(sy * math.radians(-8), math.radians(-12), sy * math.radians(-18)),
                scale=(0.045, 0.26, 0.055),
                bevel=0.008,
                mat=M["gold"],
                name=f"SentinelPecTrim_{sy}",
            )
        )
        parts.append(
            add_part(
                "cube",
                (0.38, sy * 0.28, 1.63),
                rotation=(sy * math.radians(-8), math.radians(-12), sy * math.radians(-18)),
                scale=(0.036, 0.22, 0.036),
                bevel=0.005,
                mat=M["jade"],
                name=f"SentinelPecVein_{sy}",
            )
        )

    # Dorsal jagged temple-ridge stone plates down back
    for bi, bz in enumerate((1.36, 1.58, 1.80)):
        parts.append(
            add_part(
                "cube",
                (-0.42, 0.0, bz),
                rotation=(0.0, math.radians(14), 0.0),
                scale=(0.14, 0.36 - bi * 0.04, 0.18),
                bevel=0.014,
                mat=M["stone"],
                sharp_angle_deg=35.0,
                name=f"SentinelBackPlate_{bi}",
            )
        )
        parts.append(
            add_part(
                "cube",
                (-0.48, 0.0, bz),
                rotation=(0.0, math.radians(14), 0.0),
                scale=(0.04, 0.08, 0.12),
                bevel=0.006,
                mat=M["jade"],
                name=f"SentinelBackCore_{bi}",
            )
        )

    # Carved Recessed Bronze Bezel & Luminous Emerald-Jade Chest Core!
    parts.append(
        add_part(
            "torus",
            (0.41, 0.0, 1.62),
            rotation=(0.0, math.radians(90), 0.0),
            radius=0.175,
            depth=0.040,
            segments=8,
            minor_segments=6,
            mat=M["gold"],
            sharp_angle_deg=34.0,
            name="SentinelChestBezel",
        )
    )
    parts.append(
        build_crystal_shard(
            (0.42, 0.0, 1.62),
            (0.0, math.radians(90), 0.0),
            radius=0.145,
            height_top=0.12,
            height_bot=0.08,
            sides=6,
            mat=M["jade"],
            bevel=0.010,
            name="SentinelChestJadeCore",
        )
    )

    # --- 4. Ornate Temple-Lion Shoulder Pauldrons & Guardian Arms ---
    for sy in (1, -1):
        # Towering layered temple-lion pauldron dome (Z = 1.68 -> 2.16m)
        parts.append(
            add_part(
                "cube",
                (0.02, sy * 0.66, 1.88),
                rotation=(sy * math.radians(22), 0.0, 0.0),
                scale=(0.50, 0.40, 0.42),
                bevel=0.042,
                bevel_segs=2,
                mat=M["stone"],
                sharp_angle_deg=36.0,
                name=f"SentinelPauldronBase_{sy}",
            )
        )
        # Sculpted bronze lion-brow crest & sweeping curled mane horns on pauldron
        parts.append(
            add_part(
                "cube",
                (0.06, sy * 0.72, 2.02),
                rotation=(sy * math.radians(28), math.radians(-10), 0.0),
                scale=(0.44, 0.34, 0.14),
                bevel=0.018,
                mat=M["gold"],
                sharp_angle_deg=34.0,
                name=f"SentinelPauldronCrest_{sy}",
            )
        )
        # Upturned guardian pauldron wing-horn
        parts.append(
            build_blade_sweep(
                [
                    (0.00, sy * 0.56, 1.98),
                    (-0.04, sy * 0.76, 2.10),
                    (-0.08, sy * 0.88, 2.22),
                ],
                widths=[0.18, 0.13, 0.022],
                thicknesses=[0.045, 0.032, 0.010],
                normal_hint=Vector((1, 0, 0)),
                mat=M["gold"],
                sharp_angle_deg=34.0,
                name=f"SentinelPauldronFin_{sy}",
            )
        )
        # Glowing jade lion-eye gem inset on outer pauldron face
        parts.append(
            add_part(
                "sphere",
                (0.04, sy * 0.84, 1.86),
                scale=(0.075, 0.035, 0.085),
                segments=8,
                rings=6,
                mat=M["jade"],
                name=f"SentinelPauldronGem_{sy}",
            )
        )
        # Sculpted bronze temple-lion mane-scroll rings flanking each pauldron
        for mi, (mx, mz) in enumerate([(0.22, 1.88), (-0.18, 1.88), (0.04, 1.72)]):
            parts.append(
                add_part(
                    "torus",
                    (mx, sy * 0.78, mz),
                    rotation=(math.radians(90), 0.0, sy * math.radians(-18 if mi == 0 else 18)),
                    radius=0.085,
                    depth=0.024,
                    segments=10,
                    minor_segments=6,
                    mat=M["gold"],
                    name=f"SentinelLionScroll_{sy}_{mi}",
                )
            )

        # Heavy armored stone arms ending near flank shield-anchors (0.22, sy*0.72, 1.38)
        parts.append(
            build_tube_along_spine(
                [
                    (0.02, sy * 0.58, 1.72),
                    (0.06, sy * 0.64, 1.48),
                    (0.18, sy * 0.62, 1.36),
                ],
                radii=[(0.16, 0.16), (0.15, 0.15), (0.16, 0.16)],
                segments=8,
                mat=M["stone"],
                sharp_angle_deg=36.0,
                name=f"SentinelArm_{sy}",
            )
        )
        # Heavy bronze gauntlet cuff & glowing jade shield-tether node right beside mount
        parts.append(
            add_part(
                "cylinder",
                (0.18, sy * 0.62, 1.36),
                rotation=(0.0, math.radians(78), sy * math.radians(15)),
                radius=0.175,
                depth=0.16,
                segments=8,
                bevel=0.012,
                mat=M["gold"],
                sharp_angle_deg=34.0,
                name=f"SentinelGauntlet_{sy}",
            )
        )
        parts.append(
            add_part(
                "sphere",
                (0.22, sy * 0.72, 1.38),
                radius=0.048,
                segments=8,
                rings=6,
                mat=M["jade"],
                name=f"SentinelShieldAnchor_{sy}",
            )
        )

    # --- 5. Horned Terracotta War-Mask & Imperial Guardian Helm (Z = 1.98 -> 2.60m) ---
    # Armored neck collar gorget
    parts.append(
        add_part(
            "cylinder",
            (0.02, 0.0, 2.02),
            radius=0.23,
            depth=0.14,
            segments=8,
            bevel=0.012,
            mat=M["gold"],
            sharp_angle_deg=34.0,
            name="SentinelGorget",
        )
    )
    # Sculpted chiseled terracotta head block & war-mask
    head_rings = [
        make_ellipse_ring((0.04, 0.0, 2.06), 0.21, 0.19, segments=8),
        make_ellipse_ring((0.08, 0.0, 2.22), 0.25, 0.23, segments=8, flute_amp=0.05, flute_count=4),
        make_ellipse_ring((0.06, 0.0, 2.38), 0.23, 0.22, segments=8),
        make_ellipse_ring((0.02, 0.0, 2.48), 0.15, 0.15, segments=8),
    ]
    parts.append(build_loft(head_rings, name="SentinelWarMaskHead", mat=M["stone"], subsurf=0, bevel=0.014, sharp_angle_deg=36.0))

    # Fierce bronze brow ridge, flared cheek-plates & chin-plate
    parts.append(
        add_part(
            "cube",
            (0.26, 0.0, 2.30),
            rotation=(0.0, math.radians(12), 0.0),
            scale=(0.10, 0.36, 0.085),
            bevel=0.012,
            mat=M["gold"],
            sharp_angle_deg=34.0,
            name="SentinelBrowPlate",
        )
    )
    for sy in (1, -1):
        parts.append(
            build_blade_sweep(
                [
                    (0.16, sy * 0.19, 2.26),
                    (0.14, sy * 0.27, 2.16),
                    (0.10, sy * 0.24, 2.04),
                ],
                widths=[0.11, 0.13, 0.05],
                thicknesses=[0.032, 0.028, 0.014],
                normal_hint=Vector((1, 0, 0)),
                mat=M["gold"],
                sharp_angle_deg=34.0,
                name=f"SentinelCheekGuard_{sy}",
            )
        )
    parts.append(
        add_part(
            "cube",
            (0.24, 0.0, 2.13),
            rotation=(0.0, math.radians(-10), 0.0),
            scale=(0.10, 0.24, 0.10),
            bevel=0.012,
            mat=M["gold"],
            sharp_angle_deg=34.0,
            name="SentinelChinGuard",
        )
    )
    # Glowing emerald-jade warrior eye slits & forehead third-eye rune
    for sy in (1, -1):
        parts.append(
            add_part(
                "cube",
                (0.285, sy * 0.085, 2.24),
                rotation=(sy * math.radians(14), math.radians(6), sy * math.radians(-20)),
                scale=(0.032, 0.082, 0.028),
                bevel=0.005,
                mat=M["jade"],
                name=f"SentinelEye_{sy}",
            )
        )
        # Dramatic sweeping bronze-trimmed terracotta war-horns rising to Z = 2.60m!
        parts.append(
            build_blade_sweep(
                [
                    (0.10, sy * 0.16, 2.36),
                    (0.14, sy * 0.32, 2.44),
                    (0.10, sy * 0.40, 2.54),
                    (0.04, sy * 0.32, 2.60),
                ],
                widths=[0.095, 0.075, 0.046, 0.010],
                thicknesses=[0.040, 0.032, 0.020, 0.006],
                normal_hint=Vector((1, 0, 0)),
                mat=M["gold"],
                sharp_angle_deg=34.0,
                name=f"SentinelWarHorn_{sy}",
            )
        )
    # Central imperial jade crest & crown spire (Z = 2.56m)
    parts.append(
        build_crystal_shard(
            (0.24, 0.0, 2.39),
            (0.0, math.radians(-16), 0.0),
            radius=0.048,
            height_top=0.14,
            height_bot=0.05,
            sides=6,
            mat=M["jade"],
            bevel=0.005,
            name="SentinelCrownJade",
        )
    )

    body_info = join_and_export(parts, "SM_EnemySentinel", shift_min_z=True)
    assert abs(body_info["z_delta"]) < 0.015, f"Sentinel z_delta shifted mounts: {body_info['z_delta']}"

    # --- 6. Articulated Floating Hexagonal Temple-Slab Shields (SM_Sentinel_ShieldL & R) ---
    # Exact pivot at (0, 0, 0) so C++ orbits/guards at (22, +-72, 138)!
    for side_tag, sy in [("L", 1), ("R", -1)]:
        clear_scene()
        M = _sentinel_materials()
        sparts = []

        # Orient shield so its armored face looks outward (sy*Y) and slightly forward (+X)
        yaw = sy * math.radians(56.0)
        rot_eul = Euler((0.0, math.radians(-6.0), yaw), "XYZ")
        rot_m = rot_eul.to_matrix()

        # Primary heavy beveled hexagonal basalt temple slab
        sparts.append(
            build_hex_slab(
                radius_y=0.31,
                radius_z=0.49,
                thickness_x=0.11,
                bevel=0.018,
                mat=M["stone"],
                location=(0.0, 0.0, 0.0),
                rotation=tuple(rot_eul),
                name=f"SentinelShieldSlab_{side_tag}",
            )
        )

        # Bronze perimeter trim armor frame bars around hexagonal rim
        hex_rim = [
            Vector((0.0, 0.0, 0.49)),
            Vector((0.0, 0.285, 0.225)),
            Vector((0.0, 0.255, -0.235)),
            Vector((0.0, 0.0, -0.49)),
            Vector((0.0, -0.255, -0.235)),
            Vector((0.0, -0.285, 0.225)),
        ]
        for ei in range(6):
            p0 = rot_m @ hex_rim[ei]
            p1 = rot_m @ hex_rim[(ei + 1) % 6]
            sparts.append(
                build_tube_along_spine(
                    [p0, p1],
                    radii=[(0.068, 0.036), (0.068, 0.036)],
                    segments=6,
                    mat=M["gold"],
                    sharp_angle_deg=34.0,
                    name=f"SentinelShieldRim_{side_tag}_{ei}",
                )
            )
            # Corner bronze temple lug boss
            sparts.append(
                add_part(
                    "cube",
                    tuple(p0),
                    rotation=tuple(rot_eul),
                    scale=(0.14, 0.075, 0.075),
                    bevel=0.010,
                    mat=M["gold"],
                    sharp_angle_deg=34.0,
                    name=f"SentinelShieldLug_{side_tag}_{ei}",
                )
            )

        # Central sculpted bronze guardian boss & glowing jade rune core on outer face (+X local)
        boss_pos = rot_m @ Vector((0.065, 0.0, 0.0))
        sparts.append(
            add_part(
                "torus",
                tuple(boss_pos),
                rotation=(rot_eul.x, rot_eul.y + math.radians(90), rot_eul.z),
                radius=0.145,
                depth=0.028,
                segments=6,
                minor_segments=6,
                mat=M["gold"],
                sharp_angle_deg=34.0,
                name=f"SentinelShieldBoss_{side_tag}",
            )
        )
        sparts.append(
            build_crystal_shard(
                tuple(rot_m @ Vector((0.075, 0.0, 0.0))),
                (rot_eul.x, rot_eul.y + math.radians(90), rot_eul.z),
                radius=0.115,
                height_top=0.075,
                height_bot=0.050,
                sides=6,
                mat=M["jade"],
                bevel=0.008,
                name=f"SentinelShieldCore_{side_tag}",
            )
        )
        # 4 Glowing Jade Rune Inlay Bars radiating along the slab face
        for ri, (ry_off, rz_off, r_len, r_ang) in enumerate([
            (0.0, 0.28, 0.16, 0.0),
            (0.0, -0.28, 0.16, 0.0),
            (0.16, 0.0, 0.11, math.radians(90)),
            (-0.16, 0.0, 0.11, math.radians(90)),
        ]):
            r_pos = rot_m @ Vector((0.062, ry_off, rz_off))
            sparts.append(
                add_part(
                    "cube",
                    tuple(r_pos),
                    rotation=(rot_eul.x + r_ang, rot_eul.y, rot_eul.z),
                    scale=(0.026, 0.036, r_len),
                    bevel=0.005,
                    mat=M["jade"],
                    name=f"SentinelShieldRune_{side_tag}_{ri}",
                )
            )
        # Inner energy-tether node on back face (-X local)
        sparts.append(
            add_part(
                "sphere",
                tuple(rot_m @ Vector((-0.065, 0.0, 0.0))),
                radius=0.055,
                segments=8,
                rings=6,
                mat=M["jade"],
                name=f"SentinelShieldBackNode_{side_tag}",
            )
        )

        join_and_export(sparts, f"SM_Sentinel_Shield{side_tag}", shift_min_z=False)
        mount = SENTINEL_MOUNT_L if side_tag == "L" else SENTINEL_MOUNT_R
        record_mount(f"SM_Sentinel_Shield{side_tag}", mount, "Hexagonal flank shield centered at local (0,0,0)")


# ============================================================================
# ENEMY 3: STORMCLAW TENGU (SM_EnemyTengu + SM_Tengu_WingL/R)
# Sleek predatory obsidian-and-lightning avian demon (~2.00m tall)
# ============================================================================

def _tengu_materials():
    return {
        "feather": make_mat(
            "M_TenguFeather",
            (0.07, 0.08, 0.15, 1.0),
            roughness=0.56,
            specular=0.48,
            coat=0.14,
        ),
        "bronze": make_mat(
            "M_TenguBronze",
            (0.42, 0.30, 0.16, 1.0),
            roughness=0.28,
            metallic=0.88,
            coat=0.22,
        ),
        "volt": make_mat(
            "M_TenguVolt",
            (0.22, 0.90, 1.00, 1.0),
            roughness=0.12,
            emission=(0.24, 0.84, 1.00, 1.0),
            emission_strength=5.2,
        ),
    }


def build_stormclaw_tengu():
    clear_scene()
    M = _tengu_materials()
    parts = []

    # --- 1. Predatory Digitigrade Avian Legs & Razor Talons (Z = 0.00 -> 0.96m) ---
    for sy in (1, -1):
        # 3 Splayed forward bronze-clawed talons + 1 rear dewclaw resting solidly on Z=0.00m
        for ti, (ang_deg, tlen) in enumerate([(-26.0, 0.24), (0.0, 0.28), (26.0, 0.24), (180.0, 0.16)]):
            a = math.radians(ang_deg)
            ca, sa = math.cos(a), math.sin(a)
            base_x = 0.06
            base_y = sy * 0.23
            parts.append(
                build_tube_along_spine(
                    [
                        (base_x, base_y, 0.055),
                        (base_x + ca * tlen * 0.58, base_y + sa * tlen * 0.58, 0.042),
                        (base_x + ca * tlen, base_y + sa * tlen, 0.018),
                    ],
                    radii=[0.032, 0.025, 0.010],
                    segments=6,
                    mat=M["bronze"],
                    sharp_angle_deg=35.0,
                    name=f"TenguTalon_{sy}_{ti}",
                )
            )
            # Curved needle talon tip touching Z = 0.00m!
            parts.append(
                add_part(
                    "cone",
                    (base_x + ca * (tlen + 0.025), base_y + sa * (tlen + 0.025), 0.024),
                    rotation=(0.0, math.radians(110), a),
                    radius=0.015,
                    radius2=0.002,
                    depth=0.058,
                    segments=6,
                    mat=M["bronze"],
                    name=f"TenguClawTip_{sy}_{ti}",
                )
            )

        # Digitigrade avian leg: ankle -> reverse hock -> feathered predatory thigh
        parts.append(
            build_tube_along_spine(
                [
                    (0.06, sy * 0.23, 0.055),
                    (-0.08, sy * 0.25, 0.34),
                    (0.10, sy * 0.26, 0.68),
                    (-0.02, sy * 0.20, 0.96),
                ],
                radii=[(0.048, 0.048), (0.056, 0.058), (0.115, 0.105), (0.135, 0.125)],
                segments=8,
                subsurf=1,
                mat=M["feather"],
                name=f"TenguLeg_{sy}",
            )
        )
        # Bronze shin-greave clasp rings & glowing voltaic hock spur
        parts.append(
            add_part(
                "torus",
                (-0.03, sy * 0.24, 0.22),
                rotation=(0.0, math.radians(-22), 0.0),
                radius=0.064,
                depth=0.018,
                segments=10,
                minor_segments=6,
                mat=M["bronze"],
                name=f"TenguAnkleRing_{sy}",
            )
        )
        parts.append(
            build_blade_sweep(
                [
                    (-0.09, sy * 0.25, 0.34),
                    (-0.18, sy * 0.26, 0.39),
                    (-0.24, sy * 0.27, 0.45),
                ],
                widths=[0.048, 0.034, 0.006],
                thicknesses=[0.016, 0.012, 0.004],
                normal_hint=Vector((0, 1, 0)),
                mat=M["volt"],
                name=f"TenguHockSpur_{sy}",
            )
        )

    # --- 2. Sleek Hunched Predator Torso & Layered Crow-Feather Mantle (Z = 0.84 -> 1.62m) ---
    torso_rings = [
        make_ellipse_ring((-0.06, 0.0, 0.86), 0.18, 0.21, segments=10, tilt_y=math.radians(18)),
        make_ellipse_ring((0.02, 0.0, 1.10), 0.22, 0.24, segments=10, tilt_y=math.radians(22), keel_x=0.16),
        make_ellipse_ring((0.08, 0.0, 1.36), 0.26, 0.31, segments=10, tilt_y=math.radians(24), keel_x=0.22),
        make_ellipse_ring((0.12, 0.0, 1.56), 0.18, 0.22, segments=10, tilt_y=math.radians(20)),
    ]
    parts.append(build_loft(torso_rings, name="TenguTorso", mat=M["feather"], subsurf=1, sharp_angle_deg=48.0))

    # Sculpted dark-bronze chest harness & glowing electric-cyan storm-sigil core
    parts.append(
        add_part(
            "cube",
            (0.28, 0.0, 1.32),
            rotation=(0.0, math.radians(-22), 0.0),
            scale=(0.09, 0.26, 0.30),
            bevel=0.014,
            mat=M["bronze"],
            sharp_angle_deg=34.0,
            name="TenguChestCuirass",
        )
    )
    parts.append(
        build_crystal_shard(
            (0.325, 0.0, 1.34),
            (0.0, math.radians(68), 0.0),
            radius=0.068,
            height_top=0.09,
            height_bot=0.06,
            sides=4,
            mat=M["volt"],
            bevel=0.005,
            name="TenguVoltCore",
        )
    )
    # Ceremonial Tengu braided bronze waist sash & hanging storm-talisman
    parts.append(
        add_part(
            "torus",
            (-0.02, 0.0, 0.96),
            rotation=(0.0, math.radians(16), 0.0),
            radius=0.23,
            depth=0.034,
            segments=16,
            minor_segments=6,
            mat=M["bronze"],
            sharp_angle_deg=35.0,
            name="TenguWaistSash",
        )
    )

    # Layered Dark-Indigo Crow-Feather Mantle Cascading Over Shoulders & Upper Back (16 overlapping blades)
    for fi in range(16):
        ang = math.radians(-160 + fi * (320.0 / 15.0))
        ca, sa = math.cos(ang), math.sin(ang)
        p0 = Vector((0.08 + ca * 0.19, sa * 0.23, 1.56))
        p1 = Vector((0.04 + ca * 0.34, sa * 0.39, 1.45))
        p2 = Vector((-0.04 + ca * 0.44, sa * 0.46, 1.22))
        parts.append(
            build_blade_sweep(
                [p0, p1, p2],
                widths=[0.125, 0.115, 0.016],
                thicknesses=[0.020, 0.015, 0.004],
                normal_hint=Vector((-sa, ca, 0.0)),
                mat=M["feather"],
                sharp_angle_deg=42.0,
                name=f"TenguMantleFeather_{fi}",
            )
        )

    # Swept-back Fanned Obsidian Tail-Plumes with Glowing Voltaic Center Tail-Blades
    for ti in range(5):
        ang = math.radians(-26 + ti * 13.0)
        ca, sa = math.cos(ang), math.sin(ang)
        tlen = 0.72 if ti == 2 else (0.64 if ti in (1, 3) else 0.54)
        parts.append(
            build_blade_sweep(
                [
                    (-0.18, sa * 0.08, 0.88),
                    (-0.18 - ca * tlen * 0.48, sa * (0.08 + tlen * 0.36), 0.82),
                    (-0.18 - ca * tlen, sa * (0.08 + tlen * 0.65), 0.70),
                ],
                widths=[0.085, 0.095, 0.012],
                thicknesses=[0.016, 0.012, 0.004],
                normal_hint=Vector((0, 0, 1)),
                mat=M["volt"] if ti in (1, 3) else M["feather"],
                sharp_angle_deg=36.0,
                name=f"TenguTailPlume_{ti}",
            )
        )

    # Coiled Predatory Clawed Forearms (hunched slash stance)
    for sy in (1, -1):
        parts.append(
            build_tube_along_spine(
                [
                    (0.12, sy * 0.28, 1.40),
                    (0.24, sy * 0.36, 1.18),
                    (0.42, sy * 0.26, 1.06),
                ],
                radii=[0.072, 0.058, 0.048],
                segments=8,
                subsurf=1,
                mat=M["feather"],
                name=f"TenguForearm_{sy}",
            )
        )
        parts.append(
            add_part(
                "torus",
                (0.38, sy * 0.29, 1.09),
                rotation=(0.0, math.radians(60), sy * math.radians(-28)),
                radius=0.058,
                depth=0.016,
                segments=10,
                minor_segments=6,
                mat=M["bronze"],
                name=f"TenguBracer_{sy}",
            )
        )
        for ci, dz in enumerate((-0.032, 0.0, 0.032)):
            parts.append(
                build_blade_sweep(
                    [
                        (0.42, sy * 0.25, 1.06 + dz),
                        (0.52, sy * 0.20, 1.03 + dz * 1.2),
                        (0.60, sy * 0.14, 0.96 + dz * 1.3),
                    ],
                    widths=[0.024, 0.018, 0.004],
                    thicknesses=[0.010, 0.008, 0.003],
                    normal_hint=Vector((0, sy, 0.2)),
                    mat=M["volt"] if ci == 1 else M["bronze"],
                    name=f"TenguHandClaw_{sy}_{ci}",
                )
            )

        # Clean Bronze Dorsal Wing-Mount Socket at EXACT contract (-0.16, sy*0.26, 1.36)
        parts.append(
            add_part(
                "torus",
                (-0.16, sy * 0.26, 1.36),
                rotation=(math.radians(90), 0.0, sy * math.radians(-22)),
                radius=0.074,
                depth=0.020,
                segments=12,
                minor_segments=6,
                mat=M["bronze"],
                name=f"TenguWingSocket_{sy}",
            )
        )

    # --- 3. Sculpted Hooked Dark-Bronze Tengu Beak-Mask & Electric-Cyan Eyes (Z = 1.54 -> 2.00m) ---
    # Predatory avian cranium
    head_rings = [
        make_ellipse_ring((0.14, 0.0, 1.56), 0.14, 0.14, segments=10, tilt_y=math.radians(12)),
        make_ellipse_ring((0.20, 0.0, 1.70), 0.17, 0.16, segments=10, tilt_y=math.radians(10), keel_x=0.22),
        make_ellipse_ring((0.18, 0.0, 1.82), 0.14, 0.13, segments=10),
        make_ellipse_ring((0.10, 0.0, 1.88), 0.07, 0.07, segments=10),
    ]
    parts.append(build_loft(head_rings, name="TenguHeadSkull", mat=M["feather"], subsurf=1, sharp_angle_deg=44.0))

    # Iconic Sculpted Hooked Dark-Bronze Tengu War-Beak Mask (+X forward!)
    # Upper curved raptor beak
    parts.append(
        build_blade_sweep(
            [
                (0.28, 0.0, 1.72),
                (0.44, 0.0, 1.71),
                (0.56, 0.0, 1.64),
                (0.60, 0.0, 1.56),
            ],
            widths=[0.115, 0.088, 0.048, 0.008],
            thicknesses=[0.062, 0.046, 0.024, 0.005],
            normal_hint=Vector((0, 0, 1)),
            sharp_edge_bias=0.40,
            mat=M["bronze"],
            sharp_angle_deg=34.0,
            name="TenguUpperBeak",
        )
    )
    # Lower beak mandible
    parts.append(
        build_blade_sweep(
            [
                (0.26, 0.0, 1.62),
                (0.40, 0.0, 1.60),
                (0.49, 0.0, 1.58),
            ],
            widths=[0.082, 0.056, 0.010],
            thicknesses=[0.036, 0.024, 0.006],
            normal_hint=Vector((0, 0, 1)),
            mat=M["bronze"],
            sharp_angle_deg=34.0,
            name="TenguLowerBeak",
        )
    )
    # Sculpted Bronze Brow-Mask Wings & Intense Glowing Electric-Cyan Hunter Eyes
    for sy in (1, -1):
        parts.append(
            build_blade_sweep(
                [
                    (0.32, sy * 0.05, 1.78),
                    (0.26, sy * 0.16, 1.82),
                    (0.14, sy * 0.24, 1.90),
                ],
                widths=[0.048, 0.042, 0.008],
                thicknesses=[0.018, 0.015, 0.005],
                normal_hint=Vector((0, 0, 1)),
                mat=M["bronze"],
                sharp_angle_deg=34.0,
                name=f"TenguBrowFin_{sy}",
            )
        )
        parts.append(
            add_part(
                "sphere",
                (0.335, sy * 0.088, 1.745),
                rotation=(sy * math.radians(16), math.radians(12), sy * math.radians(-26)),
                scale=(0.052, 0.022, 0.018),
                segments=10,
                rings=6,
                mat=M["volt"],
                name=f"TenguVoltEye_{sy}",
            )
        )

    # Swept-back Tengu Head Crest Plumes & Central Voltaic Lightning Horn (reaches Z = 2.00m!)
    for ci, (sy_off, h_top, mkey) in enumerate([
        (0.00, 2.00, "volt"),
        (0.08, 1.95, "feather"),
        (-0.08, 1.95, "feather"),
        (0.14, 1.89, "feather"),
        (-0.14, 1.89, "feather"),
    ]):
        parts.append(
            build_blade_sweep(
                [
                    (0.22, sy_off * 0.6, 1.82),
                    (0.08, sy_off, h_top - 0.06),
                    (-0.12, sy_off * 1.25, h_top),
                ],
                widths=[0.054, 0.044, 0.008],
                thicknesses=[0.018, 0.014, 0.004],
                normal_hint=Vector((0, 1, 0)),
                mat=M[mkey],
                sharp_angle_deg=35.0,
                name=f"TenguHeadCrest_{ci}",
            )
        )

    body_info = join_and_export(parts, "SM_EnemyTengu", shift_min_z=True)
    assert abs(body_info["z_delta"]) < 0.015, f"Tengu z_delta shifted mounts: {body_info['z_delta']}"

    # --- 4. Articulated Sweeping Thunder-Wings (SM_Tengu_WingL & SM_Tengu_WingR) ---
    # Exact shoulder pivot at (0, 0, 0) -> flares outward ±Y (~1.35m span) & swept back -X!
    for side_tag, sy in [("L", 1), ("R", -1)]:
        clear_scene()
        M = _tengu_materials()
        wparts = []

        # Armored bronze leading-edge wing spar rising from shoulder (0,0,0) -> high arch -> outer wingtip
        spar_pts = [
            (0.00, 0.00, 0.00),
            (-0.14, sy * 0.30, 0.24),
            (-0.28, sy * 0.66, 0.48),
            (-0.42, sy * 1.04, 0.56),
            (-0.56, sy * 1.36, 0.44),
        ]
        wparts.append(
            build_tube_along_spine(
                spar_pts,
                radii=[0.048, 0.042, 0.036, 0.026, 0.008],
                segments=8,
                mat=M["bronze"],
                sharp_angle_deg=36.0,
                name=f"TenguWingSpar_{side_tag}",
            )
        )
        # Predatory bronze wing-knuckle claw spur at high wing arch
        wparts.append(
            build_blade_sweep(
                [
                    (-0.28, sy * 0.66, 0.48),
                    (-0.20, sy * 0.74, 0.64),
                    (-0.08, sy * 0.78, 0.72),
                ],
                widths=[0.068, 0.046, 0.008],
                thicknesses=[0.022, 0.016, 0.004],
                normal_hint=Vector((0, sy, 0.2)),
                mat=M["bronze"],
                sharp_angle_deg=34.0,
                name=f"TenguWingClawSpur_{side_tag}",
            )
        )

        # 11 Dramatic Overlapping Blade Primary & Secondary Crow Feathers + Glowing Voltaic Tips!
        feather_specs = [
            # (t_spar, span_len, width, sweep_x, drop_z, has_volt_tip)
            (0.97, 0.68, 0.18, -0.38, -0.12, True),
            (0.89, 0.78, 0.19, -0.36, -0.24, True),
            (0.80, 0.84, 0.20, -0.34, -0.36, False),
            (0.71, 0.84, 0.20, -0.30, -0.46, True),
            (0.62, 0.80, 0.19, -0.26, -0.54, False),
            (0.53, 0.74, 0.19, -0.23, -0.58, True),
            (0.44, 0.68, 0.18, -0.20, -0.60, False),
            (0.35, 0.60, 0.17, -0.17, -0.58, True),
            (0.26, 0.52, 0.16, -0.14, -0.52, False),
            (0.18, 0.44, 0.15, -0.11, -0.44, True),
            (0.10, 0.36, 0.14, -0.08, -0.36, False),
        ]
        for fi, (t_spar, flen, fw, sx, dz, volt_tip) in enumerate(feather_specs):
            idx_f = t_spar * (len(spar_pts) - 1)
            i0 = min(len(spar_pts) - 2, int(idx_f))
            frac = idx_f - i0
            p0 = Vector(spar_pts[i0]).lerp(Vector(spar_pts[i0 + 1]), frac)
            p1 = p0 + Vector((sx * 0.42, sy * (flen * 0.36), dz * 0.36))
            p2 = p0 + Vector((sx * 0.78, sy * (flen * 0.68), dz * 0.72))
            p3 = p0 + Vector((sx * 1.08, sy * flen, dz * 1.02))

            if volt_tip:
                # Base dark-indigo crow feather (0 -> 70%) + Glowing electric-cyan voltaic blade tip (66 -> 100%)
                wparts.append(
                    build_blade_sweep(
                        [p0, p1, p2],
                        widths=[fw * 0.58, fw, fw * 0.82],
                        thicknesses=[0.018, 0.014, 0.011],
                        normal_hint=Vector((1, 0, 0.25)),
                        sharp_edge_bias=0.30,
                        mat=M["feather"],
                        sharp_angle_deg=35.0,
                        name=f"TenguFeatherBase_{side_tag}_{fi}",
                    )
                )
                p_join = p1.lerp(p2, 0.82)
                wparts.append(
                    build_blade_sweep(
                        [p_join, p2, p3],
                        widths=[fw * 0.84, fw * 0.76, 0.008],
                        thicknesses=[0.012, 0.011, 0.004],
                        normal_hint=Vector((1, 0, 0.25)),
                        sharp_edge_bias=0.32,
                        mat=M["volt"],
                        sharp_angle_deg=35.0,
                        name=f"TenguFeatherVoltTip_{side_tag}_{fi}",
                    )
                )
            else:
                wparts.append(
                    build_blade_sweep(
                        [p0, p1, p2, p3],
                        widths=[fw * 0.58, fw, fw * 0.78, 0.008],
                        thicknesses=[0.018, 0.014, 0.010, 0.004],
                        normal_hint=Vector((1, 0, 0.25)),
                        sharp_edge_bias=0.30,
                        mat=M["feather"],
                        sharp_angle_deg=35.0,
                        name=f"TenguFeatherFull_{side_tag}_{fi}",
                    )
                )

            # Upper covert feather layering along spar for lush mythic avian depth
            if fi % 2 == 0:
                c1 = p0 + Vector((sx * 0.24 + 0.02, sy * (flen * 0.22), dz * 0.20 + 0.04))
                c2 = p0 + Vector((sx * 0.48 + 0.03, sy * (flen * 0.42), dz * 0.44 + 0.03))
                wparts.append(
                    build_blade_sweep(
                        [p0 + Vector((0.02, 0, 0.02)), c1, c2],
                        widths=[fw * 0.55, fw * 0.65, 0.010],
                        thicknesses=[0.014, 0.011, 0.004],
                        normal_hint=Vector((1, 0, 0.3)),
                        mat=M["feather"],
                        sharp_angle_deg=38.0,
                        name=f"TenguCovert_{side_tag}_{fi}",
                    )
                )

        # Crackling voltaic lightning-arc vane bridging along upper wing arch
        wparts.append(
            build_tube_along_spine(
                [
                    (-0.14, sy * 0.32, 0.26),
                    (-0.22, sy * 0.52, 0.36),
                    (-0.26, sy * 0.68, 0.50),
                    (-0.36, sy * 0.90, 0.48),
                    (-0.46, sy * 1.16, 0.54),
                ],
                radii=[0.010, 0.014, 0.016, 0.014, 0.008],
                segments=6,
                mat=M["volt"],
                name=f"TenguWingVoltArc_{side_tag}",
            )
        )

        join_and_export(wparts, f"SM_Tengu_Wing{side_tag}", shift_min_z=False)
        mount = TENGU_MOUNT_L if side_tag == "L" else TENGU_MOUNT_R
        record_mount(f"SM_Tengu_Wing{side_tag}", mount, "Shoulder wing pivot at local (0,0,0); flares ±Y (~1.35m span)")


# ============================================================================
# Main Entrypoint & Verification Summary
# ============================================================================

def build_all():
    EXPORT_REPORT.clear()
    MOUNT_OFFSETS.clear()

    print("=" * 92)
    print("[NewEnemies] Building 3 Articulated Dark-Mythic Fantasy Enemies (9 GLB Assets)...")
    print("=" * 92)

    build_ashen_lantern_wraith()
    build_jade_terracotta_sentinel()
    build_stormclaw_tengu()

    print("\n" + "=" * 92)
    print(f"VERIFICATION SUMMARY — {len(EXPORT_REPORT)} NEW ENEMY GLB ASSETS EXPORTED TO {OUT_DIR}")
    print("=" * 92)
    for r in EXPORT_REPORT:
        exists = os.path.isfile(r["path"])
        bmin, bmax, dims = r["bmin"], r["bmax"], r["dims"]
        print(
            f"  [{'OK' if exists else 'MISSING'}] {r['name']:22s} | "
            f"tris={r['tris']:5d} | {r['size_bytes']:7d} B ({r['size_kb']:5.1f} KB) | "
            f"X=[{bmin[0]:+.2f},{bmax[0]:+.2f}] Y=[{bmin[1]:+.2f},{bmax[1]:+.2f}] Z=[{bmin[2]:+.2f},{bmax[2]:+.2f}] | "
            f"dims=({dims[0]:.2f},{dims[1]:.2f},{dims[2]:.2f})m | mats={r['materials']}"
        )

    print("\n" + "=" * 92)
    print("EXACT MOUNT CONTRACTS (Blender meters -> Unreal Engine UU = cm, UE Y = -Blender Y)")
    print("=" * 92)
    for k, v in MOUNT_OFFSETS.items():
        bx, by, bz = v["blender_m"]
        ux, uy, uz = v["ue_uu"]
        print(
            f"  {k:22s} | Blender=({bx:+.2f}, {by:+.2f}, {bz:+.2f})m | "
            f"UE FVector({ux:+.1f}f, {uy:+.1f}f, {uz:+.1f}f) | {v['note']}"
        )
    print("=" * 92)


if __name__ == "__main__":
    build_all()
