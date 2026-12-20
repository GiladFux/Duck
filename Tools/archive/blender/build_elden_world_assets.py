"""
High-Craft Elden Ring (Limgrave / Altus Plateau) World Landmarks, Foliage & Hero Weapons
for Duck (Unreal Engine 5.9).

Generates 9 stylized .glb meshes in AssetsStaging/Meshes/:
  A. Architectural & Biome Landmarks (Z=0 ground pivot, except GreatTree roots Z=-2..42m):
     1. SM_EldenGreatTree.glb    (~6,500-9,500 tris, 42m tall sacred Erdtree-inspired world tree)
     2. SM_GoldenTree.glb        (~2,400-3,600 tris, 8.5m tall Altus Plateau golden autumn tree)
     3. SM_EldenRuinsArch.glb    (~2,800-4,200 tris, 11.0m wide x 9.5m tall Gothic ruined aqueduct arch)
     4. SM_EldenWatchtower.glb   (~3,500-5,200 tris, 13.5m tall x 6.8m wide crumbling watchtower)
     5. SM_GraceBrazier.glb      (~1,600-2,400 tris, 2.85m tall Site-of-Grace carved lantern brazier)
     6. SM_EldenMonument.glb     (~2,200-3,400 tris, 5.8m tall ancient shrine altar & sacred obelisk)
     7. SM_WildflowerPatch.glb   (~700-1,200 tris,   2.4m wide x 0.85m tall lush Limgrave meadow clump)
  B. Held Hero Weapons (Grip pivot at (0,0,0), +X forward, +Z up):
     8. SM_Weapon_SolarStaff.glb   (~2,000-2,800 tris, ~1.80m Pyre Seer's Ember-Sage Staff)
     9. SM_Weapon_GroveHalberd.glb (~2,000-2,800 tris, ~1.85m Verdant Warden's Crescent Halberd)

Run headlessly:
    /home/gilad/.local/bin/blender --background --python Tools/blender/build_elden_world_assets.py

Optional Cycles studio verification sheets:
    /home/gilad/.local/bin/blender --background --python Tools/blender/build_elden_world_assets.py -- \
        --preview-dir /path/to/scratch
"""
import math
import os
import random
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
# Core Scene, Material, Shading & Geometry Primitives
# ---------------------------------------------------------------------------

def clear_scene():
    """Safely clear all scene objects & unused data blocks (safe in headless & live blender-mcp)."""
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
    roughness=0.5,
    metallic=0.0,
    emission=None,
    emission_strength=0.0,
    specular=0.45,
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
                e.smooth = e.calc_face_angle(0.0) < thresh
            else:
                e.smooth = False
    bm.to_mesh(mesh)
    bm.free()
    mesh.update()


def apply_bevel(obj, width=0.02, segments=1, angle_limit_deg=32.0):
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
    sharp_angle_deg=42.0,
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


def build_spline_tube(
    pts,
    radii,
    segments=8,
    twist_total=0.0,
    flute_amp=0.0,
    flute_count=0,
    oval_scale=(1.0, 1.0),
    cap_start=True,
    cap_end=True,
    tip_end=None,
    name="Tube",
    mat=None,
    sharp_angle_deg=52.0,
):
    """Parallel-transport framed organic tube along a 3D polyline (zero twisting glitches)."""
    vecs = [Vector(p) for p in pts]
    n = len(vecs)
    if n < 2:
        raise ValueError("Need at least 2 points for spline tube")

    tangents = []
    for i in range(n):
        if i == 0:
            t = (vecs[1] - vecs[0]).normalized()
        elif i == n - 1:
            t = (vecs[-1] - vecs[-2]).normalized()
        else:
            t = (vecs[i + 1] - vecs[i - 1]).normalized()
        if t.length < 1e-6:
            t = Vector((0, 0, 1))
        tangents.append(t)

    # Initial frame
    ref = Vector((0, 0, 1)) if abs(tangents[0].z) < 0.92 else Vector((1, 0, 0))
    normal = tangents[0].cross(ref).normalized()
    binormal = tangents[0].cross(normal).normalized()

    rings = []
    for i in range(n):
        if i > 0:
            prev_t = tangents[i - 1]
            cur_t = tangents[i]
            axis = prev_t.cross(cur_t)
            dot = max(-1.0, min(1.0, prev_t.dot(cur_t)))
            if axis.length > 1e-6:
                angle = math.acos(dot)
                q = Matrix.Rotation(angle, 3, axis.normalized())
                normal = (q @ normal).normalized()
                binormal = cur_t.cross(normal).normalized()

        frac = i / max(1, n - 1)
        twist = twist_total * frac
        r_base = radii[i]
        ring = []
        for s in range(segments):
            a = 2.0 * math.pi * s / segments
            flute = 1.0 + (flute_amp * math.cos(flute_count * a) if flute_count > 0 else 0.0)
            ca = math.cos(a + twist) * oval_scale[0] * r_base * flute
            sa = math.sin(a + twist) * oval_scale[1] * r_base * flute
            p = vecs[i] + normal * ca + binormal * sa
            ring.append(p)
        rings.append(ring)

    return build_loft(
        rings,
        name=name,
        mat=mat,
        cap_start=cap_start,
        cap_end=cap_end,
        tip_end=tip_end,
        smooth=True,
        sharp_angle_deg=sharp_angle_deg,
    )


def eval_cubic_bezier(p0, p1, p2, p3, steps):
    v0, v1, v2, v3 = Vector(p0), Vector(p1), Vector(p2), Vector(p3)
    out = []
    for i in range(steps + 1):
        t = i / steps
        u = 1.0 - t
        p = (u**3) * v0 + 3 * (u**2) * t * v1 + 3 * u * (t**2) * v2 + (t**3) * v3
        out.append(p)
    return out


def build_box(
    x0, x1, y0, y1, z0, z1,
    name="Box",
    mat=None,
    rotation=(0, 0, 0),
    bevel=0.025,
    bevel_segs=1,
    sharp_angle_deg=36.0,
):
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


def build_cyl_z(
    z0, z1, r0, r1=None,
    x_off=0.0, y_off=0.0,
    segments=12,
    angle_offset=0.0,
    flute_amp=0.0,
    flute_count=0,
    twist=0.0,
    n_rings=2,
    name="CylZ",
    mat=None,
    cap_start=True,
    cap_end=True,
    bevel=0.0,
    sharp_angle_deg=36.0,
):
    if r1 is None:
        r1 = r0
    rings = []
    for ri in range(n_rings):
        f = ri / max(1, n_rings - 1)
        z = z0 + (z1 - z0) * f
        r = r0 + (r1 - r0) * f
        tw = twist * f
        ring = []
        for i in range(segments):
            a = 2.0 * math.pi * i / segments + angle_offset
            fl = 1.0 + (flute_amp * math.cos(flute_count * a) if flute_count > 0 else 0.0)
            ring.append((x_off + math.cos(a + tw) * r * fl, y_off + math.sin(a + tw) * r * fl, z))
        rings.append(ring)
    return build_loft(
        rings,
        name=name,
        mat=mat,
        cap_start=cap_start,
        cap_end=cap_end,
        bevel=bevel,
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
    sharp_angle_deg=34.0,
):
    bm = bmesh.new()
    n = len(pts_xz)
    cx = sum(p[0] for p in pts_xz) / n
    cz = sum(p[1] for p in pts_xz) / n

    if chamfer_y > 0.0 and inset_frac > 0.0:
        inner_y = max(0.0005, half_y - chamfer_y)
        r_no, r_ni, r_pi, r_po = [], [], [], []
        for x, z in pts_xz:
            ix = cx + (x - cx) * (1.0 - inset_frac)
            iz = cz + (z - cz) * (1.0 - inset_frac)
            r_no.append(bm.verts.new(Vector((ix, y_center - half_y, iz))))
            r_ni.append(bm.verts.new(Vector((x, y_center - inner_y, z))))
            r_pi.append(bm.verts.new(Vector((x, y_center + inner_y, z))))
            r_po.append(bm.verts.new(Vector((ix, y_center + half_y, iz))))
        for i in range(n):
            ni = (i + 1) % n
            bm.faces.new((r_no[i], r_no[ni], r_ni[ni], r_ni[i]))
            bm.faces.new((r_ni[i], r_ni[ni], r_pi[ni], r_pi[i]))
            bm.faces.new((r_pi[i], r_pi[ni], r_po[ni], r_po[i]))
        f_neg = bm.faces.new(list(reversed(r_no)))
        f_pos = bm.faces.new(r_po)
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


def build_cyl_x(
    x0, x1, ry0, rz0, ry1=None, rz1=None,
    y_off=0.0, z_off=0.0,
    segments=12,
    flute_amp=0.0,
    flute_count=0,
    twist=0.0,
    n_rings=2,
    name="CylX",
    mat=None,
    cap_start=True,
    cap_end=True,
    bevel=0.0,
    sharp_angle_deg=38.0,
):
    if ry1 is None:
        ry1 = ry0
    if rz1 is None:
        rz1 = rz0
    rings = []
    for ri in range(n_rings):
        f = ri / max(1, n_rings - 1)
        x = x0 + (x1 - x0) * f
        ry = ry0 + (ry1 - ry0) * f
        rz = rz0 + (rz1 - rz0) * f
        tw = twist * f
        ring = []
        for i in range(segments):
            a = 2.0 * math.pi * i / segments
            r_mod = 1.0 + (flute_amp * math.cos(flute_count * a) if flute_count > 0 else 0.0)
            ring.append((x, y_off + math.cos(a + tw) * ry * r_mod, z_off + math.sin(a + tw) * rz * r_mod))
        rings.append(ring)
    return build_loft(
        rings,
        name=name,
        mat=mat,
        cap_start=cap_start,
        cap_end=cap_end,
        bevel=bevel,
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
    return build_loft(rings, name=name, mat=mat, cap_start=True, cap_end=True, sharp_angle_deg=sharp_angle_deg)


def build_faceted_gem_y(
    center_xz, half_x, half_z, half_y,
    table_scale=0.48,
    y_center=0.0,
    sides=6,
    name="Gem",
    mat=None,
    sharp_angle_deg=22.0,
):
    cx, cz = center_xz
    bm = bmesh.new()
    angles = [2.0 * math.pi * i / sides for i in range(sides)]
    girdle = [bm.verts.new(Vector((cx + math.cos(a) * half_x, y_center, cz + math.sin(a) * half_z))) for a in angles]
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


def build_sculpted_foliage_puff(
    center,
    radii_xyz,
    subdiv=2,
    seed=0,
    lobe_amp=0.24,
    bottom_flatten=0.42,
    droop=0.14,
    yaw=0.0,
    pitch=0.0,
    name="CanopyPuff",
    mat=None,
):
    """Organic painterly multi-lobed foliage crown cluster (billowy bough fronds, NOT primitive spheres)."""
    rng = random.Random(seed)
    p1 = rng.uniform(0, 6.28)
    p2 = rng.uniform(0, 6.28)
    p3 = rng.uniform(0, 6.28)
    rx, ry, rz = radii_xyz

    bm = bmesh.new()
    bmesh.ops.create_icosphere(bm, subdivisions=subdiv, radius=1.0)
    for v in bm.verts:
        d = v.co.normalized()
        az = math.atan2(d.y, d.x)
        el = math.asin(max(-1.0, min(1.0, d.z)))
        # Multi-frequency organic painterly foliage lobes
        lobe = (
            0.55 * math.sin(3.0 * az + p1) * math.cos(2.0 * el + p2)
            + 0.30 * math.cos(5.0 * az + p3) * (1.0 - 0.5 * abs(d.z))
            + 0.15 * math.sin(4.0 * el - 2.0 * az + p1)
        )
        r_mul = 1.0 + lobe_amp * lobe
        x = d.x * rx * r_mul
        y = d.y * ry * r_mul
        z = d.z * rz * r_mul
        # Gently flatten lower face & droop outer tips like painted Miyazaki/Elden canopy clouds
        if z < 0.0:
            z *= (1.0 - bottom_flatten)
        horiz = math.hypot(d.x, d.y)
        z -= droop * rz * (horiz ** 2.2) * (0.6 + 0.4 * math.sin(4.0 * az + p2))
        v.co = Vector((x, y, z))

    return finish_bmesh(
        bm,
        name=name,
        mat=mat,
        location=center,
        rotation=(0.0, pitch, yaw),
        smooth=True,
        sharp_angle_deg=75.0,
    )


def build_moss_patch(
    center,
    radii_xyz,
    subdiv=2,
    seed=0,
    drape_z=0.18,
    yaw=0.0,
    name="MossPatch",
    mat=None,
):
    """Sculpted organic moss pillow with gentle overhanging edge drape."""
    rng = random.Random(seed)
    p1 = rng.uniform(0, 6.28)
    p2 = rng.uniform(0, 6.28)
    rx, ry, rz = radii_xyz
    bm = bmesh.new()
    bmesh.ops.create_icosphere(bm, subdivisions=subdiv, radius=1.0)
    for v in bm.verts:
        d = v.co.normalized()
        az = math.atan2(d.y, d.x)
        w = 1.0 + 0.22 * math.sin(3.0 * az + p1) + 0.12 * math.cos(5.0 * az + p2)
        x = d.x * rx * w
        y = d.y * ry * w
        z = d.z * rz * (0.45 if d.z < 0 else 1.0)
        # Edge overhang drape
        horiz = math.hypot(d.x, d.y)
        if horiz > 0.65:
            z -= drape_z * ((horiz - 0.65) / 0.35) ** 1.5 * (0.5 + 0.5 * math.sin(4.0 * az + p1))
        v.co = Vector((x, y, z))
    return finish_bmesh(
        bm,
        name=name,
        mat=mat,
        location=center,
        rotation=(0.0, 0.0, yaw),
        smooth=True,
        sharp_angle_deg=70.0,
    )


def reorder_material_slots(obj, expected_mats):
    mesh = obj.data
    old_names = [m.name if m else None for m in mesh.materials]
    for name in expected_mats:
        if name not in old_names:
            raise RuntimeError(f"{obj.name} missing expected material slot: {name} (has {old_names})")
    new_mats = [bpy.data.materials[name] for name in expected_mats]
    idx_map = {old_i: expected_mats.index(old_name) for old_i, old_name in enumerate(old_names) if old_name in expected_mats}
    # CRITICAL: capture remapped material indices BEFORE clearing slots, because mesh.materials.clear() resets all poly indices to 0!
    remapped = [idx_map[poly.material_index] for poly in mesh.polygons]
    mesh.materials.clear()
    for m in new_mats:
        mesh.materials.append(m)
    for poly, new_idx in zip(mesh.polygons, remapped):
        poly.material_index = new_idx
    mesh.update()


def finalize_and_export(
    parts,
    asset_name,
    expected_mats,
    shift_min_z_to_zero=True,
    center_xy=False,
    use_weighted_normal=True,
    uv_angle_deg=66.0,
):
    """Join parts, apply transforms, optionally shift Z=0, reorder mats, UV unwrap, and export GLB."""
    bpy.ops.object.select_all(action="DESELECT")
    for p in parts:
        p.select_set(True)
    bpy.context.view_layer.objects.active = parts[0]
    if len(parts) > 1:
        bpy.ops.object.join()

    obj = bpy.context.active_object
    obj.name = asset_name

    # Apply all transforms
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)

    # Shift lowest Z to 0 (and optionally center X/Y)
    verts = obj.data.vertices
    if shift_min_z_to_zero or center_xy:
        min_z = min(v.co.z for v in verts) if shift_min_z_to_zero else 0.0
        cx = 0.5 * (min(v.co.x for v in verts) + max(v.co.x for v in verts)) if center_xy else 0.0
        cy = 0.5 * (min(v.co.y for v in verts) + max(v.co.y for v in verts)) if center_xy else 0.0
        for v in verts:
            v.co.x -= cx
            v.co.y -= cy
            v.co.z -= min_z
        obj.data.update()

    reorder_material_slots(obj, expected_mats)

    if use_weighted_normal:
        apply_weighted_normal(obj)

    # Clean Smart UV Project
    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.uv.smart_project(angle_limit=math.radians(uv_angle_deg), island_margin=0.012)
    bpy.ops.object.mode_set(mode="OBJECT")

    # Gather metrics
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
    byte_size = os.path.getsize(out_path)
    info = {
        "name": asset_name,
        "path": out_path,
        "bytes": byte_size,
        "tris": tri_count,
        "dims": dims,
        "bounds": bounds,
        "materials": mat_slots,
    }
    print(
        f"[EXPORT] {asset_name}: {tri_count} tris | {byte_size:,} B | "
        f"dims=({dims[0]:.2f}x{dims[1]:.2f}x{dims[2]:.2f}m) | "
        f"Z=[{bounds[4]:.2f}, {bounds[5]:.2f}] | mats={mat_slots}"
    )
    return info


# ---------------------------------------------------------------------------
# 1. SM_EldenGreatTree (~6,500-9,500 tris, 42m tall sacred Erdtree!)
# ---------------------------------------------------------------------------

def build_elden_great_tree():
    clear_scene()
    parts = []
    rng = random.Random(101)

    mat_bark = make_mat("M_GreatTreeBark", (0.28, 0.21, 0.14, 1.0), roughness=0.82, metallic=0.05)
    mat_canopy = make_mat(
        "M_GreatTreeGoldCanopy",
        (0.95, 0.72, 0.16, 1.0),
        roughness=0.42,
        metallic=0.08,
        emission=(0.98, 0.68, 0.10, 1.0),
        emission_strength=1.35,
    )
    mat_glow = make_mat(
        "M_GreatTreeGlow",
        (1.0, 0.86, 0.35, 1.0),
        roughness=0.18,
        metallic=0.0,
        emission=(1.0, 0.78, 0.20, 1.0),
        emission_strength=4.8,
    )

    # 1. Monumental Gnarled Fluted Cathedral Trunk (Z = -2.0m .. 25.5m)
    trunk_z = [
        (-2.0, 5.2, 0.26),
        (0.0, 4.4, 0.24),
        (2.5, 3.6, 0.20),
        (5.5, 3.1, 0.18),
        (9.0, 2.75, 0.16),
        (12.5, 2.55, 0.15),
        (16.0, 2.50, 0.16),
        (19.5, 2.75, 0.18),
        (22.5, 2.30, 0.16),
        (25.2, 1.45, 0.12),
    ]
    n_seg = 28
    trunk_rings = []
    for idx, (z, r, fl_amp) in enumerate(trunk_z):
        frac = idx / (len(trunk_z) - 1)
        twist = 0.65 * frac
        # Subtle organic cathedral S-sway
        cx = 0.45 * math.sin(frac * math.pi * 1.15)
        cy = 0.32 * math.cos(frac * math.pi * 0.9) - 0.32
        ring = []
        for s in range(n_seg):
            a = 2.0 * math.pi * s / n_seg
            # 7 major gnarled cathedral bark flutes + finer secondary ripples
            flute = 1.0 + fl_amp * math.cos(7.0 * a) + 0.055 * math.sin(14.0 * a + 0.4)
            ring.append((cx + math.cos(a + twist) * r * flute, cy + math.sin(a + twist) * r * flute, z))
        trunk_rings.append(ring)

    parts.append(
        build_loft(
            trunk_rings,
            name="GreatTreeTrunk",
            mat=mat_bark,
            cap_start=True,
            cap_end=True,
            sharp_angle_deg=55.0,
        )
    )

    # 2. 7 Massive Sweeping Buttress Roots (anchoring into Z = -2.0m, radius ~14.5-15.8m)
    for i in range(7):
        ang = (2.0 * math.pi * i / 7.0) + rng.uniform(-0.10, 0.10)
        reach = rng.uniform(13.2, 15.6)
        curve_yaw = rng.uniform(-0.22, 0.22)
        p0 = (math.cos(ang) * 2.2, math.sin(ang) * 2.2, 7.2 + rng.uniform(-0.6, 0.8))
        p1 = (math.cos(ang + curve_yaw * 0.3) * (reach * 0.34), math.sin(ang + curve_yaw * 0.3) * (reach * 0.34), 2.4)
        p2 = (math.cos(ang + curve_yaw * 0.75) * (reach * 0.72), math.sin(ang + curve_yaw * 0.75) * (reach * 0.72), 0.75)
        p3 = (math.cos(ang + curve_yaw) * reach, math.sin(ang + curve_yaw) * reach, -1.55)
        pts = eval_cubic_bezier(p0, p1, p2, p3, steps=9)
        radii = [1.55 * (1.0 - 0.68 * (k / 9.0)) ** 0.85 for k in range(10)]
        parts.append(
            build_spline_tube(
                pts,
                radii,
                segments=10,
                flute_amp=0.10,
                flute_count=4,
                oval_scale=(0.82, 1.32),
                name=f"ButtressRoot_{i}",
                mat=mat_bark,
            )
        )
        # Secondary forked surface root spur
        spur_ang = ang + curve_yaw * 0.65 + (0.36 if i % 2 == 0 else -0.36)
        sp0 = pts[4]
        sp1 = sp0 + Vector((math.cos(spur_ang) * 2.8, math.sin(spur_ang) * 2.8, -0.25))
        sp2 = sp0 + Vector((math.cos(spur_ang + 0.12) * 5.2, math.sin(spur_ang + 0.12) * 5.2, -0.85))
        sp3 = sp0 + Vector((math.cos(spur_ang + 0.18) * 6.8, math.sin(spur_ang + 0.18) * 6.8, -1.55))
        spts = eval_cubic_bezier(sp0, sp1, sp2, sp3, steps=6)
        sradii = [0.78 * (1.0 - 0.65 * (k / 6.0)) for k in range(7)]
        parts.append(
            build_spline_tube(spts, sradii, segments=7, name=f"RootSpur_{i}", mat=mat_bark)
        )

    # 3. 7 Soaring Twisting Main Cathedral Boughs + 14 Secondary Sub-Branches
    bough_tips = []
    sub_tips = []
    for i in range(7):
        ang = (2.0 * math.pi * i / 7.0) + 0.35 + rng.uniform(-0.12, 0.12)
        b_start_z = rng.uniform(17.5, 21.8)
        b_reach = rng.uniform(11.8, 14.8)
        b_top_z = rng.uniform(33.5, 38.2)
        swirl = 0.28 if i % 2 == 0 else -0.24

        p0 = (math.cos(ang) * 1.4, math.sin(ang) * 1.4, b_start_z)
        p1 = (math.cos(ang + swirl * 0.35) * (b_reach * 0.48), math.sin(ang + swirl * 0.35) * (b_reach * 0.48), b_start_z + 5.0)
        p2 = (math.cos(ang + swirl * 0.78) * (b_reach * 0.92), math.sin(ang + swirl * 0.78) * (b_reach * 0.92), b_top_z - 4.2)
        p3 = (math.cos(ang + swirl) * (b_reach * 0.85), math.sin(ang + swirl) * (b_reach * 0.85), b_top_z)
        pts = eval_cubic_bezier(p0, p1, p2, p3, steps=8)
        radii = [1.38 * (1.0 - 0.74 * (k / 8.0)) ** 0.9 for k in range(9)]
        parts.append(
            build_spline_tube(
                pts,
                radii,
                segments=8,
                twist_total=0.5,
                flute_amp=0.08,
                flute_count=4,
                name=f"MainBough_{i}",
                mat=mat_bark,
            )
        )
        bough_tips.append((pts[-1], ang + swirl))
        bough_tips.append((pts[5], ang + swirl * 0.6))

        # Two sweeping secondary branches per main bough
        for s_idx, side in enumerate((-1.0, 1.0)):
            anchor = pts[3 + s_idx * 2]
            sub_ang = ang + swirl * 0.55 + side * rng.uniform(0.38, 0.62)
            sub_len = rng.uniform(5.2, 7.6)
            sub_dz = rng.uniform(3.2, 6.2)
            sp0 = anchor
            sp1 = anchor + Vector((math.cos(sub_ang) * sub_len * 0.45, math.sin(sub_ang) * sub_len * 0.45, sub_dz * 0.35))
            sp2 = anchor + Vector((math.cos(sub_ang) * sub_len * 0.88, math.sin(sub_ang) * sub_len * 0.88, sub_dz * 0.85))
            sp3 = anchor + Vector((math.cos(sub_ang) * sub_len, math.sin(sub_ang) * sub_len, sub_dz))
            spts = eval_cubic_bezier(sp0, sp1, sp2, sp3, steps=5)
            sradii = [0.64 * (1.0 - 0.72 * (k / 5.0)) for k in range(6)]
            parts.append(
                build_spline_tube(spts, sradii, segments=6, name=f"SubBough_{i}_{s_idx}", mat=mat_bark)
            )
            sub_tips.append(spts[-1])

    # Central soaring cathedral crown spire boughs (reaching up to Z=38.5m)
    for c_i in range(3):
        c_ang = 2.0 * math.pi * c_i / 3.0 + 0.5
        cp0 = (math.cos(c_ang) * 0.8, math.sin(c_ang) * 0.8, 23.0)
        cp1 = (math.cos(c_ang + 0.25) * 3.8, math.sin(c_ang + 0.25) * 3.8, 29.0)
        cp2 = (math.cos(c_ang + 0.45) * 4.2, math.sin(c_ang + 0.45) * 4.2, 34.5)
        cp3 = (math.cos(c_ang + 0.55) * 2.4, math.sin(c_ang + 0.55) * 2.4, 38.6)
        cpts = eval_cubic_bezier(cp0, cp1, cp2, cp3, steps=6)
        cradii = [1.05 * (1.0 - 0.72 * (k / 6.0)) for k in range(7)]
        parts.append(build_spline_tube(cpts, cradii, segments=7, name=f"CrownSpireBough_{c_i}", mat=mat_bark))

    # 4. Luminous Glowing Golden Energy Veins Spiraling up the Trunk & Boughs
    for v_i in range(5):
        base_ang = 2.0 * math.pi * v_i / 5.0 + 0.22
        vein_pts = []
        vein_radii = []
        n_steps = 16
        for k in range(n_steps + 1):
            f = k / n_steps
            z = -0.5 + 26.5 * f
            # Match trunk radius closely so veins hug the bark flutes and gleam cleanly!
            r_tr = 4.65 * ((1.0 - f) ** 1.35) + 2.55 * (1.0 - 0.35 * f) * (f ** 0.4)
            if z < 3.0:
                r_tr = 4.6 - 0.35 * max(0.0, z)
            elif z < 16.0:
                r_tr = 3.55 - 0.08 * (z - 3.0)
            else:
                r_tr = 2.55 + 0.16 * math.sin((z - 16.0) * 0.35)
            ang = base_ang + 1.35 * f + 0.15 * math.sin(f * math.pi * 3.0)
            cx = 0.45 * math.sin(f * math.pi * 1.15)
            cy = 0.32 * math.cos(f * math.pi * 0.9) - 0.32
            r_out = r_tr + 0.24
            vein_pts.append((cx + math.cos(ang) * r_out, cy + math.sin(ang) * r_out, z))
            vein_radii.append(0.24 * (1.0 - 0.35 * abs(f - 0.45)))
        parts.append(
            build_spline_tube(
                vein_pts,
                vein_radii,
                segments=6,
                oval_scale=(0.65, 1.35),
                name=f"SacredEnergyVein_{v_i}",
                mat=mat_glow,
            )
        )

    # Sacred glowing cathedral heart-fissure at front (+X) lower-mid trunk (classic Erdtree arch gleam!)
    fissure_pts = [
        (3.85, 0.0, 0.4),
        (3.45, 0.0, 3.8),
        (3.12, 0.0, 7.6),
        (2.86, 0.0, 11.4),
        (2.74, 0.0, 14.5),
    ]
    fissure_r = [0.68, 0.56, 0.44, 0.30, 0.12]
    parts.append(
        build_spline_tube(
            fissure_pts,
            fissure_r,
            segments=6,
            oval_scale=(0.45, 1.45),
            name="SacredHeartFissure",
            mat=mat_glow,
        )
    )

    # 5. Lush Overlapping Multi-Tiered Luminous Amber-Gold Canopy Clusters (reaching Z = 42.0m!)
    canopy_specs = []
    # Tier 1: Outer sweeping bough skirts (around main bough tips & sub-tips, Z=25..34m)
    for idx, (pt, yaw) in enumerate(bough_tips):
        rx = rng.uniform(4.2, 5.6)
        ry = rng.uniform(3.8, 5.2)
        rz = rng.uniform(2.3, 3.1)
        canopy_specs.append((Vector((pt.x, pt.y, pt.z + 0.9)), (rx, ry, rz), yaw, 500 + idx))

    for idx, pt in enumerate(sub_tips):
        rx = rng.uniform(3.2, 4.4)
        ry = rng.uniform(3.0, 4.1)
        rz = rng.uniform(1.8, 2.5)
        canopy_specs.append((Vector((pt.x, pt.y, pt.z + 0.7)), (rx, ry, rz), rng.uniform(0, 6.28), 600 + idx))

    # Tier 2: Upper cathedral dome ring (7 grand billowing golden bough clouds, Z=35..39.5m)
    for i in range(7):
        a = 2.0 * math.pi * i / 7.0 + 0.18
        rad = rng.uniform(5.6, 7.6)
        cz = rng.uniform(35.8, 38.4)
        canopy_specs.append(
            (Vector((math.cos(a) * rad, math.sin(a) * rad, cz)), (rng.uniform(4.6, 5.6), rng.uniform(4.2, 5.2), rng.uniform(2.6, 3.3)), a, 700 + i)
        )

    # Tier 3: Soaring apex golden crown crest (reaching exact ~42.0m!)
    canopy_specs.append((Vector((0.2, -0.1, 38.7)), (5.4, 5.1, 3.05), 0.4, 801))
    canopy_specs.append((Vector((-1.8, 1.4, 38.0)), (4.4, 4.1, 2.70), 1.9, 802))
    canopy_specs.append((Vector((1.9, 1.2, 37.8)), (4.2, 4.3, 2.60), 3.1, 803))
    canopy_specs.append((Vector((0.0, -2.0, 37.6)), (4.5, 4.0, 2.55), 4.7, 804))

    for idx, (pos, rads, yaw, seed) in enumerate(canopy_specs):
        parts.append(
            build_sculpted_foliage_puff(
                pos,
                rads,
                subdiv=2,
                seed=seed,
                lobe_amp=0.22,
                bottom_flatten=0.44,
                droop=0.16,
                yaw=yaw,
                name=f"GreatCanopy_{idx}",
                mat=mat_canopy,
            )
        )

    # Note: Keep GreatTree roots anchored down to Z = -2.0m and crown reaching ~42.0m per spec!
    return finalize_and_export(
        parts,
        "SM_EldenGreatTree",
        ["M_GreatTreeBark", "M_GreatTreeGoldCanopy", "M_GreatTreeGlow"],
        shift_min_z_to_zero=False,
        center_xy=False,
        use_weighted_normal=False,
    )


# ---------------------------------------------------------------------------
# 2. SM_GoldenTree (~2,400-3,600 tris, 8.5m tall Altus Plateau golden tree)
# ---------------------------------------------------------------------------

def build_golden_tree():
    clear_scene()
    parts = []
    rng = random.Random(202)

    mat_bark = make_mat("M_GoldenTreeBark", (0.72, 0.67, 0.58, 1.0), roughness=0.78, metallic=0.0)
    mat_leaves = make_mat("M_GoldenTreeLeaves", (0.92, 0.64, 0.12, 1.0), roughness=0.52, metallic=0.0)

    # 1. Gracefully curved twisted pale-bark trunk (Z = 0.0 .. 5.2m)
    trunk_pts = eval_cubic_bezier(
        (0.0, 0.0, 0.0),
        (0.28, -0.14, 1.6),
        (-0.22, 0.24, 3.5),
        (0.12, 0.08, 5.15),
        steps=9,
    )
    trunk_r = [0.56, 0.44, 0.37, 0.33, 0.30, 0.28, 0.26, 0.24, 0.21, 0.17]
    parts.append(
        build_spline_tube(
            trunk_pts,
            trunk_r,
            segments=12,
            twist_total=0.85,
            flute_amp=0.08,
            flute_count=5,
            name="GoldenTrunk",
            mat=mat_bark,
        )
    )

    # 2. 5 Splayed Organic Root Flares gripping Z = 0
    for i in range(5):
        ang = 2.0 * math.pi * i / 5.0 + rng.uniform(-0.18, 0.18)
        reach = rng.uniform(1.15, 1.55)
        rp0 = (math.cos(ang) * 0.26, math.sin(ang) * 0.26, 0.95)
        rp1 = (math.cos(ang + 0.12) * reach * 0.48, math.sin(ang + 0.12) * reach * 0.48, 0.32)
        rp2 = (math.cos(ang + 0.20) * reach * 0.82, math.sin(ang + 0.20) * reach * 0.82, 0.10)
        rp3 = (math.cos(ang + 0.24) * reach, math.sin(ang + 0.24) * reach, 0.02)
        rpts = eval_cubic_bezier(rp0, rp1, rp2, rp3, steps=5)
        rr = [0.24, 0.20, 0.16, 0.12, 0.08, 0.04]
        parts.append(build_spline_tube(rpts, rr, segments=7, name=f"RootFlare_{i}", mat=mat_bark))

    # 3. 5 Organic Spreading Limbs + Secondary Forks
    canopy_anchors = []
    for i in range(5):
        ang = 2.0 * math.pi * i / 5.0 + 0.4 + rng.uniform(-0.15, 0.15)
        start_idx = 5 + (i % 4)
        base = trunk_pts[start_idx]
        reach = rng.uniform(2.15, 2.85)
        dz = rng.uniform(1.85, 2.75)
        p0 = base
        p1 = base + Vector((math.cos(ang) * reach * 0.40, math.sin(ang) * reach * 0.40, dz * 0.48))
        p2 = base + Vector((math.cos(ang + 0.22) * reach * 0.82, math.sin(ang + 0.22) * reach * 0.82, dz * 0.82))
        p3 = base + Vector((math.cos(ang + 0.28) * reach, math.sin(ang + 0.28) * reach, dz))
        lpts = eval_cubic_bezier(p0, p1, p2, p3, steps=6)
        lr = [0.19 * (1.0 - 0.70 * (k / 6.0)) for k in range(7)]
        parts.append(build_spline_tube(lpts, lr, segments=7, name=f"GoldenLimb_{i}", mat=mat_bark))
        canopy_anchors.append((lpts[-1], rng.uniform(1.35, 1.65), rng.uniform(0.82, 1.05)))
        canopy_anchors.append((lpts[4], rng.uniform(1.15, 1.40), rng.uniform(0.75, 0.95)))

        # Forked twig branch
        side = 1.0 if i % 2 == 0 else -1.0
        fang = ang + side * 0.58
        fb = lpts[3]
        fpts = eval_cubic_bezier(
            fb,
            fb + Vector((math.cos(fang) * 0.7, math.sin(fang) * 0.7, 0.55)),
            fb + Vector((math.cos(fang) * 1.25, math.sin(fang) * 1.25, 1.05)),
            fb + Vector((math.cos(fang) * 1.55, math.sin(fang) * 1.55, 1.35)),
            steps=4,
        )
        fr = [0.11, 0.09, 0.07, 0.05, 0.03]
        parts.append(build_spline_tube(fpts, fr, segments=5, name=f"GoldenFork_{i}", mat=mat_bark))
        canopy_anchors.append((fpts[-1], rng.uniform(1.05, 1.32), rng.uniform(0.68, 0.88)))

    # 4. Layered Painterly Golden-Amber Foliage Crowns (reaching ~8.5m!)
    # Add upper crown tier puffs to give a lofty graceful Altus silhouette
    canopy_anchors.extend([
        (Vector((0.05, 0.08, 7.22)), 1.55, 0.96),
        (Vector((0.95, 0.65, 6.65)), 1.38, 0.85),
        (Vector((-1.05, 0.55, 6.72)), 1.42, 0.86),
        (Vector((-0.35, -1.05, 6.55)), 1.35, 0.84),
        (Vector((0.72, -0.88, 6.20)), 1.28, 0.78),
    ])

    for idx, (pt, r_xy, r_z) in enumerate(canopy_anchors):
        parts.append(
            build_sculpted_foliage_puff(
                pt + Vector((0, 0, 0.12)),
                (r_xy, r_xy * rng.uniform(0.88, 1.12), r_z),
                subdiv=2,
                seed=300 + idx,
                lobe_amp=0.25,
                bottom_flatten=0.45,
                droop=0.18,
                yaw=rng.uniform(0, 6.28),
                name=f"GoldenCanopy_{idx}",
                mat=mat_leaves,
            )
        )

    return finalize_and_export(
        parts,
        "SM_GoldenTree",
        ["M_GoldenTreeBark", "M_GoldenTreeLeaves"],
        shift_min_z_to_zero=True,
        use_weighted_normal=False,
    )


# ---------------------------------------------------------------------------
# 3. SM_EldenRuinsArch (~2,800-4,200 tris, 11.0m wide x 9.5m tall Gothic arch)
# ---------------------------------------------------------------------------

def build_elden_ruins_arch():
    clear_scene()
    parts = []

    mat_stone = make_mat("M_RuinStone", (0.50, 0.48, 0.43, 1.0), roughness=0.86, metallic=0.0)
    mat_gold = make_mat("M_RuinTrimGold", (0.76, 0.57, 0.22, 1.0), roughness=0.34, metallic=0.88)
    mat_moss = make_mat("M_RuinMoss", (0.18, 0.34, 0.14, 1.0), roughness=0.84, metallic=0.0)

    # Clear opening: Y in [-3.1, +3.1] (6.2m wide), apex Z = 6.8m!
    # Total width: Y in [-5.5, +5.5] (11.0m wide). Depth along X ~2.4m. Height up to 9.5m.
    pier_y_centers = (-4.3, 4.3)
    pier_half_y = 1.05
    pier_half_x = 1.05

    # 1. Twin Stepped Fluted Stone Piers (Z = 0.0 .. 4.35m)
    for s_idx, py in enumerate(pier_y_centers):
        side = -1.0 if py < 0 else 1.0
        tag = "L" if py < 0 else "R"

        # Stepped monumental plinth base (reaches +/-5.5m wide at Y)
        parts.append(build_box(-1.32, 1.32, py - 1.20, py + 1.20, 0.0, 0.42, name=f"PlinthBot_{tag}", mat=mat_stone, bevel=0.04))
        parts.append(build_box(-1.18, 1.18, py - 1.12, py + 1.12, 0.42, 0.85, name=f"PlinthMid_{tag}", mat=mat_stone, bevel=0.035))
        parts.append(build_box(-1.08, 1.08, py - 1.04, py + 1.04, 0.85, 1.12, name=f"PlinthTop_{tag}", mat=mat_stone, bevel=0.03))

        # Stacked ashlar pier shaft courses with subtle organic weathered shifts
        courses = [
            (1.12, 1.92, 0.98, 0.98),
            (1.92, 2.74, 0.95, 0.95),
            (2.74, 3.56, 0.97, 0.96),
            (3.56, 4.25, 0.94, 0.95),
        ]
        for c_i, (z0, z1, hx, hy) in enumerate(courses):
            parts.append(
                build_box(
                    -hx, hx, py - hy, py + hy, z0, z1,
                    name=f"PierCourse_{tag}_{c_i}",
                    mat=mat_stone,
                    bevel=0.03,
                )
            )

        # 4 Carved Fluted Corner Pilaster Columns per pier (catching epic rim light!)
        for cx in (-0.96, 0.96):
            for cy_off in (-0.92, 0.92):
                parts.append(
                    build_cyl_z(
                        0.85, 4.28, 0.22, 0.20,
                        x_off=cx, y_off=py + cy_off,
                        segments=10,
                        flute_amp=0.09,
                        flute_count=5,
                        name=f"PierPilaster_{tag}_{cx:.1f}_{cy_off:.1f}",
                        mat=mat_stone,
                    )
                )

        # Pier Capital Molding + Ornate Bronze Relief Inlay Band (Z = 4.25..4.78m)
        parts.append(build_box(-1.14, 1.14, py - 1.12, py + 1.12, 4.25, 4.50, name=f"CapLow_{tag}", mat=mat_stone, bevel=0.03))
        parts.append(build_box(-1.20, 1.20, py - 1.18, py + 1.18, 4.50, 4.64, name=f"CapBronze_{tag}", mat=mat_gold, bevel=0.02))
        parts.append(build_box(-1.24, 1.24, py - 1.22, py + 1.22, 4.64, 4.88, name=f"CapTop_{tag}", mat=mat_stone, bevel=0.035))

        # Outer buttress wing extension (Z = 0..7.5m) flanking the arch spandrels
        out_y0 = py + side * 0.45
        out_y1 = py + side * 1.18
        lo_y, hi_y = min(out_y0, out_y1), max(out_y0, out_y1)
        parts.append(build_box(-0.92, 0.92, lo_y, hi_y, 4.88, 7.65, name=f"OuterButtress_{tag}", mat=mat_stone, bevel=0.035))

    # 2. Pointed Gothic Arch Ribs (Clear opening Y = -3.1 .. +3.1m, spring Z = 4.45m, apex Z = 6.85m!)
    def build_gothic_arch_half(side_sign, r_inner, r_outer, half_x, z_spring, z_apex, n_steps, mat, name):
        """True pointed Gothic lancet arch half-curve from spring to apex."""
        span = r_inner
        h = z_apex - z_spring
        # Circular arc center on the opposite side of centerline such that circle passes through (span, 0) and (0, h)
        # Solve (span + d)^2 = d^2 + h^2 => d = (h^2 - span^2) / (2 * span) ... if h < span, use smooth pointed Bezier
        # Use crisp pointed Gothic lancet Bezier curve for authentic cathedral arch peak!
        p0 = Vector((0.0, side_sign * r_inner, z_spring))
        p1 = Vector((0.0, side_sign * r_inner * 0.94, z_spring + h * 0.44))
        p2 = Vector((0.0, side_sign * r_inner * 0.52, z_apex - h * 0.24))
        p3 = Vector((0.0, 0.0, z_apex))
        inner_pts = eval_cubic_bezier(p0, p1, p2, p3, steps=n_steps)

        thickness = r_outer - r_inner
        rings = []
        for i, ip in enumerate(inner_pts):
            # Outward normal in YZ plane
            if i == 0:
                t = (inner_pts[1] - inner_pts[0]).normalized()
            elif i == len(inner_pts) - 1:
                t = (inner_pts[-1] - inner_pts[-2]).normalized()
            else:
                t = (inner_pts[i + 1] - inner_pts[i - 1]).normalized()
            # Outward perpendicular in YZ
            out_n = Vector((0.0, side_sign * t.z, -side_sign * t.y)).normalized()
            if out_n.z < -0.1:
                out_n = -out_n
            op = ip + out_n * thickness
            if i == len(inner_pts) - 1:
                # Meet cleanly at vertical centerline Y = 0
                op = Vector((0.0, 0.0, ip.z + thickness * 1.08))
            # 6-point chamfered Gothic rib cross-section
            ch = min(0.08, half_x * 0.18)
            mid_in = ip + out_n * (thickness * 0.15)
            mid_out = op - out_n * (thickness * 0.15)
            ring = [
                (half_x - ch, ip.y, ip.z),
                (half_x, mid_in.y, mid_in.z),
                (half_x, mid_out.y, mid_out.z),
                (half_x - ch, op.y, op.z),
                (-half_x + ch, op.y, op.z),
                (-half_x, mid_out.y, mid_out.z),
                (-half_x, mid_in.y, mid_in.z),
                (-half_x + ch, ip.y, ip.z),
            ]
            rings.append(ring)
        return build_loft(rings, name=name, mat=mat, cap_start=True, cap_end=True, sharp_angle_deg=36.0)

    for sign, tag in ((-1.0, "L"), (1.0, "R")):
        # Primary deep stone archivolt rib (clear soffit at Y = +/-3.15m, apex Z = 6.85m)
        parts.append(build_gothic_arch_half(sign, 3.22, 3.92, 0.96, 4.45, 6.85, 11, mat_stone, f"ArchMain_{tag}"))
        # Outer stepped Gothic hood-molding rib
        parts.append(build_gothic_arch_half(sign, 3.88, 4.24, 1.12, 4.55, 7.52, 11, mat_stone, f"ArchOuter_{tag}"))
        # Inner bronze filigree trim rib recessed along the arch soffit
        parts.append(build_gothic_arch_half(sign, 3.16, 3.30, 0.72, 4.48, 6.88, 10, mat_gold, f"ArchBronzeTrim_{tag}"))

    # 3. Spandrel Masonry Walls filling between the pointed arch and upper entablature
    for sign, tag in ((-1.0, "L"), (1.0, "R")):
        spandrel_blocks = [
            (2.95, 4.85, 4.88, 6.25),
            (2.20, 4.85, 6.25, 7.12),
            (0.95, 4.85, 7.12, 7.72),
        ]
        for b_i, (y_in, y_out, z0, z1) in enumerate(spandrel_blocks):
            ya, yb = sign * y_in, sign * y_out
            lo_y, hi_y = min(ya, yb), max(ya, yb)
            parts.append(build_box(-0.84, 0.84, lo_y, hi_y, z0, z1, name=f"Spandrel_{tag}_{b_i}", mat=mat_stone, bevel=0.03))

    # 4. Ornate Carved Keystone Medallion at Arch Apex (Y = 0, Z = 6.75 .. 7.95m)
    parts.append(build_box(-1.18, 1.18, -0.44, 0.44, 6.72, 7.96, name="KeystoneCore", mat=mat_stone, bevel=0.045))
    # Bronze sacred sun-medallion inlay on both +X and -X faces of keystone
    for x_sign, xtag in ((-1.0, "Back"), (1.0, "Front")):
        parts.append(
            build_cyl_x(
                x_sign * 1.12, x_sign * 1.28, 0.36, 0.36, 0.28, 0.28,
                z_off=7.34,
                segments=12,
                name=f"KeystoneMedallion_{xtag}",
                mat=mat_gold,
            )
        )
        parts.append(
            build_cyl_x(
                x_sign * 1.24, x_sign * 1.33, 0.16, 0.16, 0.10, 0.10,
                z_off=7.34,
                segments=8,
                name=f"KeystoneBoss_{xtag}",
                mat=mat_gold,
            )
        )

    # 5. Upper Aqueduct Entablature & Dramatic Broken Parapet Silhouette (Z = 7.65 .. 9.50m)
    # Bronze inlay cornice frieze band running across the intact entablature
    parts.append(build_box(-1.14, 1.14, -5.25, 4.85, 7.62, 7.82, name="UpperBronzeFrieze", mat=mat_gold, bevel=0.02))
    parts.append(build_box(-1.22, 1.22, -5.35, 5.15, 7.82, 8.15, name="UpperCornice", mat=mat_stone, bevel=0.035))

    # Broken ruined parapet stones (asymmetric dramatic Elden Ring silhouette reaching 9.50m on left, crumbled on right!)
    parapet_stones = [
        (-5.25, -3.55, 8.15, 9.50, 0.92),  # Tallest left corner pinnacle (9.50m!)
        (-3.50, -1.85, 8.15, 9.18, 0.88),
        (-1.80, -0.55, 8.15, 8.75, 0.84),
        (-0.50, 0.50, 8.15, 8.55, 0.90),   # Low weathered center notch
        (0.60, 1.95, 8.15, 8.68, 0.82),
        (2.45, 3.85, 8.15, 9.05, 0.86),
        (3.92, 5.15, 8.15, 8.78, 0.88),    # Crumbled lower right corner
    ]
    for p_i, (y0, y1, z0, z1, hx) in enumerate(parapet_stones):
        tilt = 0.025 if p_i % 2 == 0 else -0.02
        parts.append(
            build_box(
                -hx, hx, y0, y1, z0, z1,
                name=f"ParapetBlock_{p_i}",
                mat=mat_stone,
                rotation=(tilt, 0.0, 0.0),
                bevel=0.04,
            )
        )

    # 6. Draped Organic Moss Patches along Upper Ledges, Pier Capitals & Plinth Corners
    moss_specs = [
        ((0.0, -4.4, 9.48), (0.98, 1.05, 0.24), 0.34, 401),
        ((0.15, -2.55, 9.16), (0.85, 0.92, 0.22), 0.30, 402),
        ((-0.1, 3.15, 9.04), (0.82, 0.88, 0.22), 0.32, 403),
        ((0.2, 4.55, 8.76), (0.88, 0.78, 0.20), 0.28, 404),
        ((0.65, -3.55, 4.92), (0.68, 0.62, 0.20), 0.26, 405),
        ((-0.65, 3.55, 4.92), (0.66, 0.60, 0.20), 0.26, 406),
        ((0.88, -5.05, 0.44), (0.62, 0.58, 0.22), 0.16, 407),
        ((-0.85, 5.02, 0.44), (0.64, 0.60, 0.22), 0.16, 408),
    ]
    for m_i, (pos, rads, drape, seed) in enumerate(moss_specs):
        parts.append(build_moss_patch(pos, rads, subdiv=2, seed=seed, drape_z=drape, name=f"ArchMoss_{m_i}", mat=mat_moss))

    return finalize_and_export(
        parts,
        "SM_EldenRuinsArch",
        ["M_RuinStone", "M_RuinTrimGold", "M_RuinMoss"],
        shift_min_z_to_zero=True,
    )


# ---------------------------------------------------------------------------
# 4. SM_EldenWatchtower (~3,500-5,200 tris, 13.5m tall x 6.8m wide tower)
# ---------------------------------------------------------------------------

def build_elden_watchtower():
    clear_scene()
    parts = []

    mat_stone = make_mat("M_RuinStone", (0.48, 0.46, 0.41, 1.0), roughness=0.86, metallic=0.0)
    mat_gold = make_mat("M_RuinTrimGold", (0.76, 0.57, 0.22, 1.0), roughness=0.34, metallic=0.88)
    mat_moss = make_mat("M_RuinMoss", (0.18, 0.34, 0.14, 1.0), roughness=0.84, metallic=0.0)

    # 1. Stepped Octagonal Stone Terrace Plinth (R = 3.4m -> diameter 6.8m, Z = 0..1.45m)
    parts.append(build_cyl_z(0.0, 0.52, 3.40, 3.32, segments=8, angle_offset=math.pi / 8, name="TowerPlinth0", mat=mat_stone, bevel=0.04))
    parts.append(build_cyl_z(0.52, 1.05, 3.12, 2.98, segments=8, angle_offset=math.pi / 8, name="TowerPlinth1", mat=mat_stone, bevel=0.04))
    parts.append(build_cyl_z(1.05, 1.48, 2.86, 2.74, segments=8, angle_offset=math.pi / 8, name="TowerPlinth2", mat=mat_stone, bevel=0.035))

    # 2. Main Octagonal-Cylindrical Weathered Stone Shaft (Z = 1.48 .. 9.65m)
    # Build recessed inner core + outer octagonal masonry ribs so arrow slits & Gothic lancet niches have genuine 3D depth!
    parts.append(build_cyl_z(1.48, 9.65, 2.30, 2.12, segments=16, name="TowerInnerCore", mat=mat_stone))

    # 8 Vertical Corner Buttress Pilasters & Stepped Spires wrapping the octagon
    for i in range(8):
        ang = 2.0 * math.pi * i / 8.0 + math.pi / 8.0
        # Radial buttress foot at base
        bx = math.cos(ang) * 2.92
        by = math.sin(ang) * 2.92
        parts.append(
            build_box(
                -0.36, 0.36, -0.44, 0.44, 0.0, 2.65,
                name=f"ButtressFoot_{i}",
                mat=mat_stone,
                rotation=(0.0, 0.0, ang),
                bevel=0.035,
            )
        )
        # Position properly
        parts[-1].location = (bx, by, 1.325)

        # Full-height vertical corner pilaster rib (Z = 1.45..10.1m)
        px = math.cos(ang) * 2.48
        py = math.sin(ang) * 2.48
        parts.append(
            build_cyl_z(
                1.45, 9.95, 0.34, 0.28,
                x_off=px, y_off=py,
                segments=6,
                angle_offset=ang,
                name=f"TowerPilaster_{i}",
                mat=mat_stone,
                bevel=0.025,
            )
        )

    # 3. 8 Outer Facade Wall Panels with Recessed Gothic Lancet Arch Openings & Arrow Slits
    for i in range(8):
        ang = 2.0 * math.pi * i / 8.0
        ca, sa = math.cos(ang), math.sin(ang)
        tx, ty = -sa, ca  # Tangent along face

        def add_face_block(r_mid, t0, t1, z0, z1, thick, nm, mat=mat_stone, use_bevel=0.0):
            t_mid = 0.5 * (t0 + t1)
            cx = ca * r_mid + tx * t_mid
            cy = sa * r_mid + ty * t_mid
            cz = 0.5 * (z0 + z1)
            b = build_box(
                -0.5 * thick, 0.5 * thick,
                -0.5 * abs(t1 - t0), 0.5 * abs(t1 - t0),
                -0.5 * abs(z1 - z0), 0.5 * abs(z1 - z0),
                name=nm,
                mat=mat,
                rotation=(0.0, 0.0, ang),
                bevel=use_bevel,
            )
            b.location = (cx, cy, cz)
            return b

        # Lower tier (Z = 1.48 .. 4.65m): Tall Gothic doorway on face 0 (+X), deep arrow-slit niches on other 7 faces
        if i == 0:
            # Pointed Gothic sanctum entrance frame (+X face)
            parts.append(add_face_block(2.44, -0.88, -0.44, 1.48, 4.35, 0.34, "DoorJambL"))
            parts.append(add_face_block(2.44, 0.44, 0.88, 1.48, 4.35, 0.34, "DoorJambR"))
            parts.append(add_face_block(2.46, -0.88, 0.88, 4.05, 4.60, 0.36, "DoorLintel"))
            # Gilded Gothic arch trim over doorway
            parts.append(add_face_block(2.58, -0.56, 0.56, 3.92, 4.10, 0.16, "DoorBronzeTrim", mat=mat_gold))
        else:
            # Recessed arrow-slit window flanking walls
            parts.append(add_face_block(2.42, -0.86, -0.18, 1.48, 4.60, 0.30, f"LowWallL_{i}"))
            parts.append(add_face_block(2.42, 0.18, 0.86, 1.48, 4.60, 0.30, f"LowWallR_{i}"))
            parts.append(add_face_block(2.42, -0.22, 0.22, 1.48, 2.35, 0.30, f"LowSill_{i}"))
            parts.append(add_face_block(2.42, -0.22, 0.22, 3.90, 4.60, 0.30, f"LowHead_{i}"))

        # Upper tier (Z = 5.05 .. 9.35m): Dramatic tall recessed Gothic lancet window slits on every face
        parts.append(add_face_block(2.34, -0.82, -0.24, 5.05, 9.35, 0.28, f"UpWallL_{i}"))
        parts.append(add_face_block(2.34, 0.24, 0.82, 5.05, 9.35, 0.28, f"UpWallR_{i}"))
        parts.append(add_face_block(2.34, -0.28, 0.28, 5.05, 5.85, 0.28, f"UpSill_{i}"))
        parts.append(add_face_block(2.34, -0.28, 0.28, 8.35, 9.35, 0.28, f"UpHead_{i}"))
        # Gothic bronze sill/header accent
        parts.append(add_face_block(2.44, -0.34, 0.34, 8.24, 8.40, 0.14, f"UpWindowGold_{i}", mat=mat_gold))

    # 4. Carved Bronze Ring-Cornices & Corbel Belts (Z = 4.60..5.08m and Z = 9.35..10.15m)
    parts.append(build_cyl_z(4.60, 4.82, 2.66, 2.74, segments=8, angle_offset=math.pi / 8, name="MidCorniceGold", mat=mat_gold, bevel=0.025))
    parts.append(build_cyl_z(4.82, 5.06, 2.72, 2.58, segments=8, angle_offset=math.pi / 8, name="MidCorniceStone", mat=mat_stone, bevel=0.03))

    parts.append(build_cyl_z(9.35, 9.60, 2.56, 2.68, segments=8, angle_offset=math.pi / 8, name="TopCorniceGold", mat=mat_gold, bevel=0.025))
    parts.append(build_cyl_z(9.60, 10.12, 2.74, 2.82, segments=8, angle_offset=math.pi / 8, name="TopParapetLedge", mat=mat_stone, bevel=0.04))

    # 16 Carved Bronze Corbel Brackets beneath upper cornice
    for i in range(16):
        ang = 2.0 * math.pi * i / 16.0
        b = build_box(-0.22, 0.22, -0.14, 0.14, -0.28, 0.28, name=f"Corbel_{i}", mat=mat_gold, rotation=(0.0, 0.0, ang), bevel=0.0)
        b.location = (math.cos(ang) * 2.52, math.sin(ang) * 2.52, 9.20)
        parts.append(b)

    # 5. Dramatic Jagged Broken Upper Battlement Silhouette (Z = 10.12 .. 13.50m!)
    # One half rises to a soaring shattered gothic turret pinnacle at 13.50m; opposite side crumbled down to 10.4m!
    battlement_heights = [
        13.50,  # Face 0: Soaring main Gothic pinnacle (13.5m!)
        12.75,  # Face 1: High jagged merlon
        11.65,  # Face 2: Stepped broken parapet
        10.75,  # Face 3: Crumbled low wall
        10.42,  # Face 4: Sheared lowest break
        10.88,  # Face 5: Crumbled edge
        11.95,  # Face 6: Rising shattered wall
        12.95,  # Face 7: High secondary pinnacle
    ]
    for i, top_z in enumerate(battlement_heights):
        ang = 2.0 * math.pi * i / 8.0
        ca, sa = math.cos(ang), math.sin(ang)
        tx, ty = -sa, ca
        # Main battlement wall block
        h_mid = 0.5 * (10.12 + top_z)
        h_sz = top_z - 10.12
        b = build_box(
            -0.28, 0.28, -0.92, 0.92, -0.5 * h_sz, 0.5 * h_sz,
            name=f"BattlementWall_{i}",
            mat=mat_stone,
            rotation=(0.0, 0.0, ang),
            bevel=0.04,
        )
        b.location = (ca * 2.46, sa * 2.46, h_mid)
        parts.append(b)

        # Jagged broken crenellation teeth / Gothic coping caps on taller segments
        if top_z > 11.4:
            # Corner spire pinnacle between taller walls
            sp_h = min(13.50, top_z + 0.0) - 10.12
            sp = build_cyl_z(
                10.10, top_z, 0.36, 0.16,
                x_off=math.cos(ang + math.pi / 8) * 2.58,
                y_off=math.sin(ang + math.pi / 8) * 2.58,
                segments=6,
                name=f"TurretSpire_{i}",
                mat=mat_stone,
            )
            parts.append(sp)

        # Stepped broken ashlar stone tooth on one edge for authentic crumbled silhouette
        if i in (1, 2, 6, 7):
            tooth_z1 = top_z - 0.55
            tb = build_box(
                -0.24, 0.24, -0.38, 0.38, -0.35, 0.35,
                name=f"BrokenTooth_{i}",
                mat=mat_stone,
                rotation=(0.04, -0.05, ang),
                bevel=0.03,
            )
            tb.location = (ca * 2.46 + tx * 0.52, sa * 2.46 + ty * 0.52, tooth_z1)
            parts.append(tb)

    # 6. Overgrown Emerald Moss Ledges along Terrace, Cornices & Broken Battlements
    moss_spots = [
        ((2.2, 1.5, 1.12), (0.85, 0.72, 0.22), 0.22, 501),
        ((-2.3, -1.3, 0.58), (0.92, 0.78, 0.24), 0.18, 502),
        ((0.4, -2.7, 5.08), (0.86, 0.65, 0.20), 0.30, 503),
        ((-2.5, 1.0, 5.08), (0.78, 0.72, 0.20), 0.28, 504),
        ((-2.3, -0.6, 10.45), (0.95, 0.85, 0.26), 0.38, 505),
        ((0.2, -2.35, 11.68), (0.82, 0.74, 0.24), 0.34, 506),
        ((1.8, 1.7, 12.76), (0.75, 0.68, 0.22), 0.32, 507),
    ]
    for m_i, (pos, rads, drape, seed) in enumerate(moss_spots):
        parts.append(build_moss_patch(pos, rads, subdiv=2, seed=seed, drape_z=drape, name=f"TowerMoss_{m_i}", mat=mat_moss))

    return finalize_and_export(
        parts,
        "SM_EldenWatchtower",
        ["M_RuinStone", "M_RuinTrimGold", "M_RuinMoss"],
        shift_min_z_to_zero=True,
    )


# ---------------------------------------------------------------------------
# 5. SM_GraceBrazier (~1,600-2,400 tris, 2.85m tall Site-of-Grace lantern)
# ---------------------------------------------------------------------------

def build_grace_brazier():
    clear_scene()
    parts = []

    mat_stone = make_mat("M_RuinStone", (0.50, 0.47, 0.42, 1.0), roughness=0.84, metallic=0.0)
    mat_gold = make_mat("M_RuinTrimGold", (0.84, 0.64, 0.22, 1.0), roughness=0.28, metallic=0.92)
    mat_flame = make_mat(
        "M_GraceFlame",
        (1.0, 0.86, 0.28, 1.0),
        roughness=0.14,
        metallic=0.0,
        emission=(1.0, 0.76, 0.16, 1.0),
        emission_strength=5.5,
    )

    # 1. Hexagonal Stepped Stone Pedestal (Z = 0.0 .. 0.56m)
    parts.append(build_cyl_z(0.0, 0.18, 0.58, 0.54, segments=6, name="PedestalStep0", mat=mat_stone, bevel=0.02))
    parts.append(build_cyl_z(0.18, 0.36, 0.48, 0.43, segments=6, name="PedestalStep1", mat=mat_stone, bevel=0.018))
    parts.append(build_cyl_z(0.36, 0.54, 0.38, 0.31, segments=6, name="PedestalStep2", mat=mat_stone, bevel=0.016))
    parts.append(build_cyl_z(0.50, 0.58, 0.34, 0.32, segments=12, name="PedestalGoldRing", mat=mat_gold))

    # 2. Carved Twisted Fluted Stone Column (Z = 0.56 .. 1.66m)
    parts.append(
        build_cyl_z(
            0.56, 1.64, 0.23, 0.19,
            segments=18,
            flute_amp=0.11,
            flute_count=6,
            twist=math.pi * 0.65,
            n_rings=9,
            name="TwistedFlutedColumn",
            mat=mat_stone,
            sharp_angle_deg=48.0,
        )
    )
    # Mid-column gilded collar band
    parts.append(build_cyl_z(1.06, 1.15, 0.24, 0.24, segments=12, name="MidColumnGoldRing", mat=mat_gold))

    # 3. Flared Stone & Bronze Brazier Basin / Capital (Z = 1.62 .. 1.98m)
    basin_stations = [
        (1.60, 0.22),
        (1.70, 0.32),
        (1.80, 0.44),
        (1.90, 0.48),
        (1.96, 0.42),
    ]
    basin_rings = []
    for z, r in basin_stations:
        ring = [(math.cos(2 * math.pi * i / 12) * r, math.sin(2 * math.pi * i / 12) * r, z) for i in range(12)]
        basin_rings.append(ring)
    parts.append(build_loft(basin_rings, name="StoneBasin", mat=mat_stone, sharp_angle_deg=35.0))

    # Gilded bronze rim & scalloped petal bowl crown
    parts.append(build_cyl_z(1.88, 1.98, 0.49, 0.51, segments=12, name="BasinGoldRim", mat=mat_gold))

    # 4. Ornate Gilded Bronze Lantern Crown with 6 Curved Gothic Ribs & Finials (Z = 1.94 .. 2.85m!)
    for i in range(6):
        ang = 2.0 * math.pi * i / 6.0
        # Curved sweeping gothic rib arching outward then meeting at the finial spire
        p0 = (math.cos(ang) * 0.45, math.sin(ang) * 0.45, 1.94)
        p1 = (math.cos(ang) * 0.54, math.sin(ang) * 0.54, 2.24)
        p2 = (math.cos(ang) * 0.34, math.sin(ang) * 0.34, 2.54)
        p3 = (math.cos(ang) * 0.08, math.sin(ang) * 0.08, 2.66)
        rpts = eval_cubic_bezier(p0, p1, p2, p3, steps=7)
        rr = [0.036, 0.034, 0.032, 0.030, 0.028, 0.025, 0.022, 0.020]
        parts.append(build_spline_tube(rpts, rr, segments=6, name=f"LanternRib_{i}", mat=mat_gold))

        # Delicate outward-curling decorative gothic side finial hook at shoulder
        fp0 = rpts[2]
        fp1 = (math.cos(ang) * 0.62, math.sin(ang) * 0.62, 2.18)
        fp2 = (math.cos(ang) * 0.68, math.sin(ang) * 0.68, 2.34)
        fp3 = (math.cos(ang) * 0.58, math.sin(ang) * 0.58, 2.44)
        fpts = eval_cubic_bezier(fp0, fp1, fp2, fp3, steps=4)
        fr = [0.026, 0.022, 0.018, 0.013, 0.006]
        parts.append(build_spline_tube(fpts, fr, segments=5, name=f"LanternFinialHook_{i}", mat=mat_gold))

    # Top lantern crown cap & pointed spire reaching exact 2.85m
    spire_stations = [
        (2.60, 0.16),
        (2.66, 0.19),
        (2.71, 0.11),
        (2.77, 0.06),
        (2.85, 0.01),
    ]
    spire_rings = [
        [(math.cos(2 * math.pi * i / 8) * r, math.sin(2 * math.pi * i / 8) * r, z) for i in range(8)]
        for z, r in spire_stations
    ]
    parts.append(build_loft(spire_rings, tip_end=(0.0, 0.0, 2.85), name="LanternCrownSpire", mat=mat_gold, sharp_angle_deg=30.0))

    # 5. Sculpted Stylized Curling Golden Site-of-Grace Flame Core (Z = 1.92 .. 2.56m)
    # Central graceful twisting flame tongue
    core_pts = eval_cubic_bezier(
        (0.0, 0.0, 1.94),
        (0.05, 0.03, 2.14),
        (-0.04, 0.05, 2.36),
        (0.01, -0.02, 2.56),
        steps=7,
    )
    core_r = [0.14, 0.18, 0.17, 0.13, 0.095, 0.06, 0.03, 0.006]
    parts.append(
        build_spline_tube(
            core_pts, core_r, segments=8, twist_total=1.2, flute_amp=0.14, flute_count=3,
            tip_end=(0.01, -0.02, 2.58), name="GraceFlameCore", mat=mat_flame
        )
    )
    # 3 Dancing curling golden flame wisps spiraling around the core
    for w_i in range(3):
        wa = 2.0 * math.pi * w_i / 3.0
        wpts = eval_cubic_bezier(
            (math.cos(wa) * 0.18, math.sin(wa) * 0.18, 1.95),
            (math.cos(wa + 0.55) * 0.24, math.sin(wa + 0.55) * 0.24, 2.14),
            (math.cos(wa + 1.15) * 0.16, math.sin(wa + 1.15) * 0.16, 2.34),
            (math.cos(wa + 1.70) * 0.06, math.sin(wa + 1.70) * 0.06, 2.50),
            steps=6,
        )
        wr = [0.065, 0.062, 0.050, 0.038, 0.024, 0.014, 0.004]
        parts.append(build_spline_tube(wpts, wr, segments=6, name=f"GraceFlameWisp_{w_i}", mat=mat_flame))

    return finalize_and_export(
        parts,
        "SM_GraceBrazier",
        ["M_RuinStone", "M_RuinTrimGold", "M_GraceFlame"],
        shift_min_z_to_zero=True,
    )


# ---------------------------------------------------------------------------
# 6. SM_EldenMonument (~2,200-3,400 tris, 5.8m tall shrine altar & obelisk)
# ---------------------------------------------------------------------------

def build_elden_monument():
    clear_scene()
    parts = []

    mat_stone = make_mat("M_RuinStone", (0.51, 0.49, 0.44, 1.0), roughness=0.84, metallic=0.0)
    mat_gold = make_mat("M_RuinTrimGold", (0.82, 0.62, 0.22, 1.0), roughness=0.30, metallic=0.90)
    mat_moss = make_mat("M_RuinMoss", (0.18, 0.34, 0.14, 1.0), roughness=0.84, metallic=0.0)

    # 1. Tiered Circular Ceremonial Stone Dais (R = 2.60m, 3 steps Z = 0.0 .. 0.68m)
    parts.append(build_cyl_z(0.00, 0.22, 2.60, 2.56, segments=24, name="DaisTier0", mat=mat_stone, bevel=0.025))
    parts.append(build_cyl_z(0.22, 0.45, 2.22, 2.18, segments=24, name="DaisTier1", mat=mat_stone, bevel=0.025))
    parts.append(build_cyl_z(0.45, 0.68, 1.84, 1.80, segments=24, name="DaisTier2", mat=mat_stone, bevel=0.025))
    # Gilded bronze ceremonial inlay ring set into the top dais platform
    parts.append(build_cyl_z(0.66, 0.72, 1.62, 1.58, segments=24, name="DaisGoldRing", mat=mat_gold))

    # 8 Low Carved Perimeter Kerb Pillars around dais edge
    for i in range(8):
        ang = 2.0 * math.pi * i / 8.0 + math.pi / 8.0
        b = build_box(-0.18, 0.18, -0.26, 0.26, 0.20, 0.64, name=f"DaisKerb_{i}", mat=mat_stone, rotation=(0.0, 0.0, ang), bevel=0.025)
        b.location = (math.cos(ang) * 2.24, math.sin(ang) * 2.24, 0.42)
        parts.append(b)

    # 2. Central Carved Altar Plinth (Z = 0.68 .. 1.72m)
    parts.append(build_box(-0.78, 0.78, -1.22, 1.22, 0.68, 1.15, name="AltarBase", mat=mat_stone, bevel=0.035))
    parts.append(build_box(-0.66, 0.66, -1.06, 1.06, 1.15, 1.54, name="AltarMid", mat=mat_stone, bevel=0.03))
    parts.append(build_box(-0.74, 0.74, -1.16, 1.16, 1.54, 1.66, name="AltarGoldBand", mat=mat_gold, bevel=0.02))
    parts.append(build_box(-0.82, 0.82, -1.26, 1.26, 1.66, 1.86, name="AltarTable", mat=mat_stone, bevel=0.035))

    # 3. Rising Twin Weathered Stone Guardian Wings / Split Sacred Obelisk (Z = 1.65 .. 5.80m!)
    # Sculpted curved stone wings sweeping gracefully up along +/-Y and slightly inward at top
    for side, tag in ((-1.0, "L"), (1.0, "R")):
        # Asymmetric slight weathered height variation (5.80m on left, 5.52m on right)
        top_z = 5.80 if side < 0 else 5.52
        stations = [
            (1.65, 0.94, 0.46, 0.42),
            (2.25, 1.18, 0.50, 0.38),
            (2.95, 1.38, 0.48, 0.34),
            (3.70, 1.44, 0.44, 0.30),
            (4.45, 1.26, 0.36, 0.25),
            (5.15, 0.94, 0.26, 0.19),
            (top_z, 0.66, 0.12, 0.11),
        ]
        rings = []
        for z, y_c, hy, hx in stations:
            yc = side * y_c
            # Crisp 8-point faceted Gothic obelisk wing profile
            ring = [
                (hx, yc - hy * 0.45, z),
                (hx * 0.55, yc - hy, z),
                (-hx * 0.55, yc - hy, z),
                (-hx, yc - hy * 0.45, z),
                (-hx, yc + hy * 0.45, z),
                (-hx * 0.55, yc + hy, z),
                (hx * 0.55, yc + hy, z),
                (hx, yc + hy * 0.45, z),
            ]
            rings.append(ring)
        parts.append(
            build_loft(
                rings,
                tip_end=(0.0, side * 0.64, top_z + 0.08 if side < 0 else top_z + 0.06),
                name=f"GuardianWing_{tag}",
                mat=mat_stone,
                sharp_angle_deg=34.0,
            )
        )
        # Carved inner bronze spine rib edging each guardian wing
        rib_pts = [
            (0.0, side * 0.58, 1.85),
            (0.0, side * 0.78, 2.75),
            (0.0, side * 0.96, 3.70),
            (0.0, side * 0.86, 4.65),
            (0.0, side * 0.62, top_z - 0.35),
        ]
        rib_r = [0.09, 0.085, 0.08, 0.065, 0.04]
        parts.append(build_spline_tube(rib_pts, rib_r, segments=6, name=f"WingBronzeSpine_{tag}", mat=mat_gold))

    # 4. Ornate Engraved Antique-Bronze Sun-Halo Medallion cradled between the wings (center Z = 3.65m)
    halo_z = 3.65
    # Outer beveled bronze halo ring (R = 0.82m, facing +/-X)
    def build_torus_yz(center_z, major_r, minor_rx, minor_ryz, n_major=24, n_minor=8, name="Halo", mat=mat_gold):
        bm = bmesh.new()
        rings = []
        for i in range(n_major):
            a = 2.0 * math.pi * i / n_major
            cy = math.cos(a) * major_r
            cz = center_z + math.sin(a) * major_r
            ny = math.cos(a)
            nz = math.sin(a)
            ring = []
            for j in range(n_minor):
                b = 2.0 * math.pi * j / n_minor
                px = math.cos(b) * minor_rx
                pr = math.sin(b) * minor_ryz
                ring.append(bm.verts.new(Vector((px, cy + ny * pr, cz + nz * pr))))
            rings.append(ring)
        for i in range(n_major):
            ni = (i + 1) % n_major
            for j in range(n_minor):
                nj = (j + 1) % n_minor
                bm.faces.new((rings[i][j], rings[ni][j], rings[ni][nj], rings[i][nj]))
        return finish_bmesh(bm, name=name, mat=mat, smooth=True, sharp_angle_deg=42.0)

    parts.append(build_torus_yz(halo_z, 0.80, 0.085, 0.075, n_major=24, n_minor=8, name="SunHaloOuter"))
    parts.append(build_torus_yz(halo_z, 0.46, 0.065, 0.055, n_major=20, n_minor=6, name="SunHaloInner"))
    # Vertical sacred spear-axis through the halo (Elden Rune motif!)
    parts.append(build_cyl_z(1.85, 5.15, 0.065, 0.055, segments=8, name="SacredRuneAxis", mat=mat_gold))
    # Horizontal cross-arc bar & central faceted sun-core medallion
    parts.append(build_cyl_x(-0.14, 0.14, 0.24, 0.24, 0.18, 0.18, z_off=halo_z, segments=12, name="SunCoreBoss", mat=mat_gold))

    # 8 Radiating carved bronze sun-rays bridging inner & outer halo
    for r_i in range(8):
        a = 2.0 * math.pi * r_i / 8.0 + math.pi / 8.0
        p0 = (0.0, math.cos(a) * 0.42, halo_z + math.sin(a) * 0.42)
        p1 = (0.0, math.cos(a) * 0.96, halo_z + math.sin(a) * 0.96)
        parts.append(build_spline_tube([p0, p1], [0.05, 0.018], segments=6, tip_end=(0.0, math.cos(a) * 1.05, halo_z + math.sin(a) * 1.05), name=f"SunRay_{r_i}", mat=mat_gold))

    # 5. Moss-Draped Patches along Dais Steps & Altar Base
    moss_spots = [
        ((1.45, 1.25, 0.48), (0.68, 0.58, 0.18), 0.18, 601),
        ((-1.55, -1.10, 0.24), (0.76, 0.64, 0.20), 0.14, 602),
        ((0.68, -1.12, 1.88), (0.48, 0.52, 0.16), 0.24, 603),
        ((-0.65, 1.15, 1.88), (0.46, 0.50, 0.16), 0.22, 604),
        ((0.45, -1.48, 0.70), (0.58, 0.48, 0.18), 0.16, 605),
    ]
    for m_i, (pos, rads, drape, seed) in enumerate(moss_spots):
        parts.append(build_moss_patch(pos, rads, subdiv=2, seed=seed, drape_z=drape, name=f"MonumentMoss_{m_i}", mat=mat_moss))

    return finalize_and_export(
        parts,
        "SM_EldenMonument",
        ["M_RuinStone", "M_RuinTrimGold", "M_RuinMoss"],
        shift_min_z_to_zero=True,
    )


# ---------------------------------------------------------------------------
# 7. SM_WildflowerPatch (~700-1,200 tris, 2.4m wide x 0.85m tall meadow clump)
# ---------------------------------------------------------------------------

def build_wildflower_patch():
    clear_scene()
    parts = []
    rng = random.Random(707)

    mat_grass = make_mat("M_MeadowGrass", (0.28, 0.44, 0.16, 1.0), roughness=0.72, metallic=0.0)
    mat_flowers = make_mat(
        "M_GoldenFlowers",
        (0.98, 0.78, 0.18, 1.0),
        roughness=0.45,
        metallic=0.0,
        emission=(0.95, 0.72, 0.14, 1.0),
        emission_strength=0.45,
    )

    # Combine all grass blades into a single clean BMesh & all golden blossoms into a second BMesh
    bm_grass = bmesh.new()
    bm_flowers = bmesh.new()

    def add_curved_blade(bm, bx, by, yaw, height, base_w, arch, twist, segs=4):
        """Arched tapered wheat-grass blade with subtle V-fold depth so it catches light naturally."""
        ca, sa = math.cos(yaw), math.sin(yaw)
        tx, ty = -sa, ca  # Width axis perpendicular to bend direction
        rows = []
        for s in range(segs):
            f = s / segs
            # Graceful parabolic outward arch
            fwd = arch * (f ** 1.75)
            z = height * (f - 0.18 * (f ** 2.6))
            w = base_w * (1.0 - 0.82 * (f ** 1.2))
            v_crease = 0.018 * (1.0 - f)
            ang = yaw + twist * f
            ltx, lty = -math.sin(ang), math.cos(ang)
            cx = bx + ca * fwd
            cy = by + sa * fwd
            # 3-vertex V-profile (left edge, slightly raised center rib, right edge)
            vl = bm.verts.new(Vector((cx - ltx * w, cy - lty * w, z)))
            vm = bm.verts.new(Vector((cx + ca * v_crease, cy + sa * v_crease, z + 0.006)))
            vr = bm.verts.new(Vector((cx + ltx * w, cy + lty * w, z)))
            rows.append((vl, vm, vr))

        # Tapered tip point
        tip_x = bx + ca * arch
        tip_y = by + sa * arch
        tip_z = height * 0.82
        vtip = bm.verts.new(Vector((tip_x, tip_y, tip_z)))

        for s in range(segs - 1):
            l0, m0, r0 = rows[s]
            l1, m1, r1 = rows[s + 1]
            bm.faces.new((l0, m0, m1, l1))
            bm.faces.new((m0, r0, r1, m1))
        l_last, m_last, r_last = rows[-1]
        bm.faces.new((l_last, m_last, vtip))
        bm.faces.new((m_last, r_last, vtip))

    # 38 Natural asymmetric curved wheat-grass blades spanning ~2.4m wide x 0.85m tall!
    # Clustered naturally in 4 organic sub-tufts for lush Limgrave meadow silhouette
    tuft_centers = [(-0.46, 0.24), (0.50, -0.26), (-0.18, -0.44), (0.16, 0.42)]
    for i in range(38):
        tcx, tcy = tuft_centers[i % len(tuft_centers)]
        rad = rng.uniform(0.06, 0.62)
        a_pos = rng.uniform(0, 2.0 * math.pi)
        bx = max(-0.98, min(0.98, tcx + math.cos(a_pos) * rad))
        by = max(-0.98, min(0.98, tcy + math.sin(a_pos) * rad))
        # Bias outward arch slightly away from center for natural fountain-like wild grass clump
        out_yaw = math.atan2(by, bx) + rng.uniform(-0.85, 0.85)
        h = rng.uniform(0.42, 0.92) if i < 28 else rng.uniform(0.76, 1.02)
        w = rng.uniform(0.038, 0.058)
        arch = rng.uniform(0.28, 0.48)
        twist = rng.uniform(-0.35, 0.35)
        add_curved_blade(bm_grass, bx, by, out_yaw, h, w, arch, twist, segs=4)

    # 12 Slender curved wildflower stems + delicate sculpted 5-petal golden blossoms!
    def add_wildflower(bm_st, bm_fl, bx, by, yaw, h, lean, petal_r):
        ca, sa = math.cos(yaw), math.sin(yaw)
        tx, ty = -sa, ca
        # 3-segment curved slender stem
        s_rows = []
        sw = 0.011
        for k in range(4):
            f = k / 3.0
            cx = bx + ca * lean * (f ** 1.6)
            cy = by + sa * lean * (f ** 1.6)
            cz = h * f
            v0 = bm_st.verts.new(Vector((cx - tx * sw, cy - ty * sw, cz)))
            v1 = bm_st.verts.new(Vector((cx + tx * sw, cy + ty * sw, cz)))
            v2 = bm_st.verts.new(Vector((cx + ca * sw, cy + sa * sw, cz)))
            s_rows.append((v0, v1, v2))
        for k in range(3):
            a0, b0, c0 = s_rows[k]
            a1, b1, c1 = s_rows[k + 1]
            bm_st.faces.new((a0, b0, b1, a1))
            bm_st.faces.new((b0, c0, c1, b1))
            bm_st.faces.new((c0, a0, a1, c1))

        # Sculpted 5-petal cupped golden wildflower blossom at stem tip
        fx = bx + ca * lean
        fy = by + sa * lean
        fz = h
        center_v = bm_fl.verts.new(Vector((fx, fy, fz - 0.008)))
        tilt_x = ca * 0.22
        tilt_y = sa * 0.22
        for p in range(5):
            pa = yaw + 2.0 * math.pi * p / 5.0
            cpa, spa = math.cos(pa), math.sin(pa)
            pa_l = pa - 0.38
            pa_r = pa + 0.38
            # Petal mid-left, tip, mid-right forming a graceful cupped diamond petal
            pl = bm_fl.verts.new(Vector((fx + math.cos(pa_l) * petal_r * 0.62, fy + math.sin(pa_l) * petal_r * 0.62, fz + petal_r * 0.22 + tilt_x * math.cos(pa_l) * 0.1)))
            pr = bm_fl.verts.new(Vector((fx + math.cos(pa_r) * petal_r * 0.62, fy + math.sin(pa_r) * petal_r * 0.62, fz + petal_r * 0.22 + tilt_x * math.cos(pa_r) * 0.1)))
            pt = bm_fl.verts.new(Vector((fx + cpa * petal_r * 1.15, fy + spa * petal_r * 1.15, fz + petal_r * 0.34 + (tilt_x * cpa + tilt_y * spa) * 0.12)))
            bm_fl.faces.new((center_v, pl, pt, pr))

    for f_i in range(14):
        fa = 2.0 * math.pi * f_i / 14.0 + rng.uniform(-0.22, 0.22)
        frad = rng.uniform(0.24, 0.95)
        bx = math.cos(fa) * frad
        by = math.sin(fa) * frad
        fh = rng.uniform(0.46, 0.84)
        flean = rng.uniform(0.16, 0.30)
        pr = rng.uniform(0.075, 0.108)
        add_wildflower(bm_grass, bm_flowers, bx, by, fa + rng.uniform(-0.4, 0.4), fh, flean, pr)

    parts.append(finish_bmesh(bm_grass, name="MeadowGrassBlades", mat=mat_grass, smooth=True, sharp_angle_deg=65.0))
    parts.append(finish_bmesh(bm_flowers, name="GoldenWildflowers", mat=mat_flowers, smooth=True, sharp_angle_deg=65.0))

    return finalize_and_export(
        parts,
        "SM_WildflowerPatch",
        ["M_MeadowGrass", "M_GoldenFlowers"],
        shift_min_z_to_zero=True,
        use_weighted_normal=False,
    )


# ---------------------------------------------------------------------------
# 8. SM_Weapon_SolarStaff (~2,000-2,800 tris, ~1.80m Pyre Seer's Ember-Sage Staff)
#    Grip at (0,0,0), shaft along +X (-0.55..+1.25m), crest +Z
# ---------------------------------------------------------------------------

def build_weapon_solar_staff():
    clear_scene()
    parts = []

    mat_obsidian = make_mat("M_WepObsidian", (0.10, 0.09, 0.12, 1.0), roughness=0.24, metallic=0.82, specular=0.65)
    mat_gold = make_mat("M_WepGold", (0.88, 0.64, 0.18, 1.0), roughness=0.25, metallic=0.94, specular=0.70)
    mat_grip = make_mat("M_WepGrip", (0.18, 0.10, 0.07, 1.0), roughness=0.74, metallic=0.0)
    mat_glow = make_mat(
        "M_WepGlowEmber",
        (1.0, 0.44, 0.06, 1.0),
        roughness=0.12,
        metallic=0.05,
        emission=(1.0, 0.40, 0.05, 1.0),
        emission_strength=4.5,
    )

    # 1. Pointed Obsidian & Gold Butt-Cap Finial (X = -0.55 .. -0.38m)
    butt_stations = [
        (-0.51, 0.012, 0.012),
        (-0.46, 0.028, 0.032),
        (-0.41, 0.022, 0.025),
        (-0.38, 0.018, 0.020),
    ]
    butt_rings = [
        [(x, math.cos(2 * math.pi * i / 8) * ry, math.sin(2 * math.pi * i / 8) * rz) for i in range(8)]
        for x, ry, rz in butt_stations
    ]
    parts.append(build_loft(butt_rings, tip_start=(-0.55, 0.0, 0.0), name="StaffButtFinial", mat=mat_gold, sharp_angle_deg=28.0))
    parts.append(build_ring_x(-0.385, 0.024, 0.026, 0.028, segments=10, name="ButtCollar", mat=mat_gold))

    # 2. Fluted Obsidian-Iron Staff Shaft (X = -0.38 .. +0.76m)
    parts.append(
        build_cyl_x(
            -0.38, -0.14, 0.019, 0.021, 0.021, 0.023,
            segments=12, flute_amp=0.08, flute_count=6, twist=0.8, n_rings=4,
            name="ShaftLower", mat=mat_obsidian,
        )
    )
    parts.append(
        build_cyl_x(
            0.14, 0.76, 0.021, 0.023, 0.026, 0.030,
            segments=12, flute_amp=0.09, flute_count=6, twist=1.4, n_rings=6,
            name="ShaftUpper", mat=mat_obsidian,
        )
    )

    # 3. Wrapped Dark Leather Grip centered at (0, 0, 0) (X = -0.14 .. +0.14m)
    parts.append(build_cyl_x(-0.14, 0.14, 0.021, 0.024, 0.021, 0.024, segments=10, name="GripCore", mat=mat_grip))
    for idx in range(7):
        gx = -0.114 + idx * 0.038
        swell = 1.0 + 0.08 * math.sin(math.pi * (idx + 0.5) / 7.0)
        parts.append(
            build_ring_x(
                gx, 0.027, 0.0235 * swell, 0.0265 * swell,
                tilt_y=math.radians(16.0), segments=10, chamfer=0.003,
                name=f"LeatherWrap_{idx}", mat=mat_grip,
            )
        )
    parts.append(build_ring_x(-0.145, 0.028, 0.027, 0.030, segments=10, name="GripCollarRear", mat=mat_gold))
    parts.append(build_ring_x(0.145, 0.028, 0.027, 0.030, segments=10, name="GripCollarFront", mat=mat_gold))

    # Decorative mid-shaft antique-gold rune bands
    parts.append(build_ring_x(0.42, 0.028, 0.028, 0.032, segments=10, name="MidShaftGoldRing0", mat=mat_gold))
    parts.append(build_ring_x(0.68, 0.032, 0.032, 0.036, segments=10, name="MidShaftGoldRing1", mat=mat_gold))

    # 4. Flared Phoenix-Cradle Collar & Sculpted Sweeping Phoenix-Wing Bronze Finial (X = +0.74 .. +1.25m)
    ferrule_stations = [
        (0.72, 0.026, 0.032),
        (0.79, 0.042, 0.056),
        (0.85, 0.036, 0.068),
        (0.90, 0.026, 0.048),
    ]
    ferrule_rings = [
        [(x, math.cos(2 * math.pi * i / 10) * ry, math.sin(2 * math.pi * i / 10) * rz) for i in range(10)]
        for x, ry, rz in ferrule_stations
    ]
    parts.append(build_loft(ferrule_rings, name="CradleFerrule", mat=mat_gold, sharp_angle_deg=30.0))

    # Sculpted curved phoenix-wing cradle prongs (+Z and -Z symmetric dramatic flare!)
    def build_phoenix_feather(sign, base_xz, tip_xz, width, thick, mat, name):
        bx, bz = base_xz
        tx, tz = tip_xz
        dx, dz = tx - bx, tz - bz
        length = math.hypot(dx, dz)
        ux, uz = dx / length, dz / length
        px, pz = -uz * sign, ux * sign
        stations = [
            (0.00, 0.65, 1.00, 0.000),
            (0.30, 1.00, 0.90, 0.008),
            (0.65, 0.82, 0.65, 0.014),
            (0.90, 0.42, 0.34, 0.008),
        ]
        rings = []
        for t, w_mul, h_mul, bow in stations:
            cx = bx + ux * (t * length) + px * bow
            cz = bz + uz * (t * length) + pz * bow
            hw = 0.5 * width * w_mul
            hy = 0.5 * thick * h_mul
            ring = [
                (cx + px * hw, 0.0, cz + pz * hw),
                (cx + px * hw * 0.42, hy, cz + pz * hw * 0.42),
                (cx - px * hw * 0.42, hy, cz - pz * hw * 0.42),
                (cx - px * hw, 0.0, cz - pz * hw),
                (cx - px * hw * 0.42, -hy, cz - pz * hw * 0.42),
                (cx + px * hw * 0.42, -hy, cz + pz * hw * 0.42),
            ]
            rings.append(ring)
        return build_loft(rings, cap_start=True, tip_end=(tx, 0.0, tz), name=name, mat=mat, sharp_angle_deg=26.0)

    for sign, tag in ((1.0, "Top"), (-1.0, "Bot")):
        # Sweeping inner curved cradle horn framing the floating solar crystal
        horn_pts = eval_cubic_bezier(
            (0.84, 0.0, sign * 0.032),
            (0.95, 0.0, sign * 0.155),
            (1.13, 0.0, sign * 0.168),
            (1.23, 0.0, sign * 0.072),
            steps=8,
        )
        horn_r = [0.026, 0.025, 0.023, 0.021, 0.019, 0.016, 0.013, 0.010, 0.004]
        parts.append(build_spline_tube(horn_pts, horn_r, segments=8, oval_scale=(0.72, 1.35), name=f"CradleHorn_{tag}", mat=mat_gold))

        # Obsidian inner wing-backing spar
        spar_pts = [
            (0.81, sign * 0.042),
            (0.92, sign * 0.085),
            (1.06, sign * 0.185),
            (1.00, sign * 0.210),
            (0.84, sign * 0.125),
        ]
        if sign < 0:
            spar_pts = list(reversed(spar_pts))
        parts.append(build_extruded_xz(spar_pts, half_y=0.018, chamfer_y=0.005, inset_frac=0.22, name=f"WingSpar_{tag}", mat=mat_obsidian))

        # 4 tiered golden phoenix wing feathers fanning dramatically outward & forward!
        feather_specs = [
            ((0.94, sign * 0.120), (1.25, sign * 0.215), 0.042, 0.028, mat_gold),
            ((0.90, sign * 0.105), (1.16, sign * 0.250), 0.038, 0.025, mat_gold),
            ((0.86, sign * 0.088), (1.03, sign * 0.235), 0.034, 0.022, mat_obsidian),
            ((0.82, sign * 0.070), (0.91, sign * 0.188), 0.028, 0.019, mat_gold),
        ]
        for f_i, (b_xz, t_xz, fw, fh, fmat) in enumerate(feather_specs):
            parts.append(build_phoenix_feather(sign, b_xz, t_xz, fw, fh, fmat, f"PhoenixFeather_{tag}_{f_i}"))

    # 5. Floating Faceted Blazing Solar Crystal Orb + Orbiting Bronze Sun-Ring (center X = +1.05m)
    orb_x = 1.055
    # Faceted double-octahedral solar crystal core
    bm_orb = bmesh.new()
    bmesh.ops.create_icosphere(bm_orb, subdivisions=2, radius=0.074)
    for v in bm_orb.verts:
        # Subtle elongated solar crystal facet stretch along X
        v.co.x *= 1.15
        v.co.y *= 0.94
        v.co.z *= 1.06
    parts.append(finish_bmesh(bm_orb, name="SolarCrystalOrb", mat=mat_glow, location=(orb_x, 0.0, 0.0), smooth=False, sharp_angle_deg=15.0))

    # Orbiting tilted antique-gold sun-ring encircling the blazing crystal
    bm_ring = bmesh.new()
    n_maj, n_min = 18, 6
    maj_r = 0.122
    min_r = 0.010
    tilt_m = Euler((math.radians(32.0), math.radians(24.0), math.radians(15.0)), "XYZ").to_matrix()
    r_verts = []
    for i in range(n_maj):
        a = 2.0 * math.pi * i / n_maj
        c_local = Vector((math.cos(a) * maj_r, math.sin(a) * maj_r, 0.0))
        rad_dir = Vector((math.cos(a), math.sin(a), 0.0))
        z_dir = Vector((0.0, 0.0, 1.0))
        ring = []
        for j in range(n_min):
            b = 2.0 * math.pi * j / n_min
            pt_local = c_local + rad_dir * (math.cos(b) * min_r * 1.35) + z_dir * (math.sin(b) * min_r * 0.85)
            ring.append(bm_ring.verts.new(Vector((orb_x, 0.0, 0.0)) + (tilt_m @ pt_local)))
        r_verts.append(ring)
    for i in range(n_maj):
        ni = (i + 1) % n_maj
        for j in range(n_min):
            nj = (j + 1) % n_min
            bm_ring.faces.new((r_verts[i][j], r_verts[ni][j], r_verts[ni][nj], r_verts[i][nj]))
    parts.append(finish_bmesh(bm_ring, name="OrbitingSunRing", mat=mat_gold, smooth=True, sharp_angle_deg=35.0))

    # 8 Tiny radiant bronze sun-spikes around the orbiting ring
    for s_i in range(8):
        a = 2.0 * math.pi * s_i / 8.0
        p0_l = Vector((math.cos(a) * (maj_r + 0.005), math.sin(a) * (maj_r + 0.005), 0.0))
        p1_l = Vector((math.cos(a) * (maj_r + 0.036), math.sin(a) * (maj_r + 0.036), 0.0))
        p0 = Vector((orb_x, 0.0, 0.0)) + (tilt_m @ p0_l)
        p1 = Vector((orb_x, 0.0, 0.0)) + (tilt_m @ p1_l)
        parts.append(build_spline_tube([p0, p1], [0.009, 0.002], segments=4, tip_end=p1, name=f"SunRingSpike_{s_i}", mat=mat_gold))

    # Subtle glowing ember gem inlaid on the ferrule neck
    parts.append(build_faceted_gem_y((0.83, 0.0), 0.026, 0.030, 0.038, sides=4, name="FerruleEmberGem", mat=mat_glow))

    return finalize_and_export(
        parts,
        "SM_Weapon_SolarStaff",
        ["M_WepObsidian", "M_WepGold", "M_WepGrip", "M_WepGlowEmber"],
        shift_min_z_to_zero=False,
        center_xy=False,
        use_weighted_normal=True,
    )


# ---------------------------------------------------------------------------
# 9. SM_Weapon_GroveHalberd (~2,000-2,800 tris, ~1.85m Verdant Warden Halberd)
#    Grip at (0,0,0), shaft along +X (-0.55..+1.30m), crest +Z
# ---------------------------------------------------------------------------

def build_weapon_grove_halberd():
    clear_scene()
    parts = []

    mat_iron = make_mat("M_WepIron", (0.20, 0.22, 0.24, 1.0), roughness=0.30, metallic=0.88, specular=0.62)
    mat_gold = make_mat("M_WepGold", (0.85, 0.64, 0.20, 1.0), roughness=0.26, metallic=0.92, specular=0.68)
    mat_grip = make_mat("M_WepGrip", (0.16, 0.12, 0.08, 1.0), roughness=0.74, metallic=0.0)
    mat_glow = make_mat(
        "M_WepGlowEmerald",
        (0.08, 0.88, 0.42, 1.0),
        roughness=0.12,
        metallic=0.05,
        emission=(0.06, 0.85, 0.38, 1.0),
        emission_strength=4.2,
    )

    # 1. Forged Counterweight Pommel Spike (X = -0.55 .. -0.37m)
    pom_stations = [
        (-0.50, 0.011, 0.013),
        (-0.44, 0.027, 0.032),
        (-0.39, 0.022, 0.025),
        (-0.37, 0.018, 0.021),
    ]
    pom_rings = [
        [(x, math.cos(2 * math.pi * i / 8) * ry, math.sin(2 * math.pi * i / 8) * rz) for i in range(8)]
        for x, ry, rz in pom_stations
    ]
    parts.append(build_loft(pom_rings, tip_start=(-0.55, 0.0, 0.0), name="HalberdPommel", mat=mat_gold, sharp_angle_deg=26.0))
    parts.append(build_ring_x(-0.375, 0.024, 0.025, 0.028, segments=10, name="PommelCollar", mat=mat_gold))

    # 2. Octagonal-Fluted Forged Iron Polearm Shaft (X = -0.37 .. +0.96m)
    parts.append(build_cyl_x(-0.37, -0.15, 0.018, 0.021, 0.020, 0.023, segments=10, name="PoleLower", mat=mat_iron))
    parts.append(build_cyl_x(0.15, 0.78, 0.020, 0.023, 0.023, 0.027, segments=10, flute_amp=0.06, flute_count=5, n_rings=4, name="PoleUpper", mat=mat_iron))

    # 3. Wrapped Leather Grip centered at (0, 0, 0) (X = -0.15 .. +0.15m)
    parts.append(build_cyl_x(-0.15, 0.15, 0.020, 0.024, 0.020, 0.024, segments=12, name="GripCore", mat=mat_grip))
    for idx in range(9):
        gx = -0.128 + idx * 0.032
        swell = 1.0 + 0.07 * math.sin(math.pi * (idx + 0.5) / 9.0)
        parts.append(
            build_ring_x(
                gx, 0.024, 0.0225 * swell, 0.0265 * swell,
                tilt_y=math.radians(-16.0), segments=12, chamfer=0.003,
                name=f"GripWrap_{idx}", mat=mat_grip,
            )
        )
    parts.append(build_ring_x(-0.155, 0.028, 0.026, 0.030, segments=12, name="GripRingRear", mat=mat_gold))
    parts.append(build_ring_x(0.155, 0.028, 0.026, 0.030, segments=12, name="GripRingFront", mat=mat_gold))
    parts.append(build_ring_x(0.46, 0.026, 0.026, 0.030, segments=10, name="MidPoleBand", mat=mat_gold))

    # 4. Ornate Antique-Gold Botanical Socket & Crescent Fork Collar (X = +0.74 .. +1.04m)
    sock_stations = [
        (0.73, 0.024, 0.030),
        (0.80, 0.036, 0.052),
        (0.88, 0.038, 0.072),
        (0.97, 0.032, 0.058),
        (1.03, 0.024, 0.038),
    ]
    sock_rings = [
        [(x, math.cos(2 * math.pi * i / 10) * ry, math.sin(2 * math.pi * i / 10) * rz) for i in range(10)]
        for x, ry, rz in sock_stations
    ]
    parts.append(build_loft(sock_rings, name="BotanicalSocket", mat=mat_gold, sharp_angle_deg=30.0))

    # 5. Forward-Thrusting Central Lotus Spear-Tip (X = +1.00 .. +1.30m)
    spear_stations = [
        (0.99, 0.032, 0.018),
        (1.05, 0.052, 0.020),
        (1.12, 0.044, 0.017),
        (1.20, 0.028, 0.012),
        (1.26, 0.014, 0.007),
    ]
    spear_rings = []
    for x, hz, hy in spear_stations:
        # Crisp 6-point diamond-beveled spear blade cross-section
        spear_rings.append([
            (x, 0.0, hz),
            (x, hy, hz * 0.38),
            (x, hy, -hz * 0.38),
            (x, 0.0, -hz),
            (x, -hy, -hz * 0.38),
            (x, -hy, hz * 0.38),
        ])
    parts.append(build_loft(spear_rings, tip_end=(1.30, 0.0, 0.0), name="LotusSpearTip", mat=mat_iron, sharp_angle_deg=24.0))
    # Gilded central lotus spine rib along spear blade
    parts.append(build_cyl_x(0.98, 1.18, 0.014, 0.016, 0.004, 0.006, segments=6, name="SpearGoldSpine", mat=mat_gold))

    # 6. Sweeping Wide Crescent Lotus Halberd Blade (+Z side, X = +0.70 .. +1.22m, Z = +0.04 .. +0.34m!)
    # Sculpted 11-station silky-curved crescent arc with graceful lotus-hook tips & razor-beveled cutting edge!
    blade_curve_inner = [
        (0.76, 0.088),
        (0.80, 0.070),
        (0.84, 0.112),
        (0.88, 0.144),
        (0.93, 0.160),
        (0.98, 0.158),
        (1.03, 0.142),
        (1.07, 0.118),
        (1.10, 0.088),
        (1.12, 0.068),
        (1.14, 0.064),
    ]
    blade_curve_outer = [
        (0.70, 0.155),
        (0.73, 0.215),
        (0.78, 0.270),
        (0.84, 0.312),
        (0.92, 0.336),
        (1.00, 0.338),
        (1.08, 0.314),
        (1.14, 0.270),
        (1.18, 0.216),
        (1.20, 0.164),
        (1.21, 0.122),
    ]
    blade_rings = []
    for idx, ((ix, iz), (ox, oz)) in enumerate(zip(blade_curve_inner, blade_curve_outer)):
        f_mid = math.sin(math.pi * (idx + 0.5) / len(blade_curve_inner))
        mx = ix + (ox - ix) * 0.64
        mz = iz + (oz - iz) * 0.64
        hx_y = 0.014 + 0.008 * f_mid
        bevel_y = 0.009 + 0.005 * f_mid
        blade_rings.append([
            (ix, 0.0, iz),
            (ix + (ox - ix) * 0.26, hx_y, iz + (oz - iz) * 0.26),
            (mx, bevel_y, mz),
            (ox, 0.0, oz),
            (mx, -bevel_y, mz),
            (ix + (ox - ix) * 0.26, -hx_y, iz + (oz - iz) * 0.26),
        ])
    parts.append(
        build_loft(
            blade_rings,
            tip_start=(0.68, 0.0, 0.125),
            tip_end=(1.22, 0.0, 0.088),
            name="CrescentLotusBlade",
            mat=mat_iron,
            sharp_angle_deg=24.0,
        )
    )

    # Ornate Antique-Gold Botanical Cheek-Plate & Leaf-Scroll Overlay cradling the crescent blade!
    cheek_pts = [
        (0.80, 0.048),
        (0.82, 0.145),
        (0.87, 0.205),
        (0.94, 0.232),
        (1.01, 0.226),
        (1.07, 0.185),
        (1.10, 0.118),
        (1.04, 0.048),
    ]
    parts.append(build_extruded_xz(cheek_pts, half_y=0.024, chamfer_y=0.006, inset_frac=0.22, name="BladeGoldCheek", mat=mat_gold))

    # Sweeping curved golden lotus leaf-scroll bracket wrapping the blade throat
    scroll_pts = eval_cubic_bezier(
        (0.75, 0.0, 0.045),
        (0.76, 0.0, 0.155),
        (0.87, 0.0, 0.242),
        (1.01, 0.0, 0.235),
        steps=9,
    )
    scroll_r = [0.022, 0.020, 0.019, 0.018, 0.016, 0.015, 0.013, 0.011, 0.009, 0.006]
    parts.append(build_spline_tube(scroll_pts, scroll_r, segments=7, oval_scale=(0.75, 1.3), name="BladeLeafScroll", mat=mat_gold))

    # 7. Opposite Curved Back-Beak / Thorn-Hook (-Z side, balancing classic halberd silhouette!)
    beak_pts = eval_cubic_bezier(
        (0.86, 0.0, -0.045),
        (0.89, 0.0, -0.115),
        (0.86, 0.0, -0.175),
        (0.78, 0.0, -0.218),
        steps=7,
    )
    beak_r = [0.028, 0.025, 0.022, 0.018, 0.014, 0.010, 0.006, 0.002]
    parts.append(build_spline_tube(beak_pts, beak_r, segments=6, oval_scale=(0.65, 1.45), tip_end=(0.75, 0.0, -0.228), name="HalberdBackBeak", mat=mat_iron))
    # Gold base collar for back-beak
    parts.append(build_extruded_xz([(0.82, -0.038), (0.93, -0.038), (0.92, -0.095), (0.84, -0.088)], half_y=0.024, chamfer_y=0.006, inset_frac=0.22, name="BackBeakCollar", mat=mat_gold))

    # 8. Luminous Carved Emerald-Jade Spirit Gem nestled in the Crescent Fork + Accent Jewels!
    # Main emerald spirit gem framed by a raised 6-sided antique-gold bezel
    parts.append(build_faceted_gem_y((0.948, 0.128), 0.056, 0.068, 0.042, sides=6, name="CrescentEmeraldGem", mat=mat_glow))
    # Raised gold bezel ring around the emerald gem
    for b_i in range(6):
        a0 = 2.0 * math.pi * b_i / 6.0
        a1 = 2.0 * math.pi * (b_i + 1) / 6.0
        p0 = (0.948 + math.cos(a0) * 0.060, 0.0, 0.128 + math.sin(a0) * 0.072)
        p1 = (0.948 + math.cos(a1) * 0.060, 0.0, 0.128 + math.sin(a1) * 0.072)
        parts.append(build_spline_tube([p0, p1], [0.013, 0.013], segments=6, oval_scale=(1.7, 0.85), name=f"EmeraldBezel_{b_i}", mat=mat_gold))

    # Secondary small emerald accent jewel in the socket collar
    parts.append(build_faceted_gem_y((0.88, -0.015), 0.028, 0.032, 0.045, sides=4, name="SocketEmeraldGem", mat=mat_glow))

    return finalize_and_export(
        parts,
        "SM_Weapon_GroveHalberd",
        ["M_WepIron", "M_WepGold", "M_WepGrip", "M_WepGlowEmerald"],
        shift_min_z_to_zero=False,
        center_xy=False,
        use_weighted_normal=True,
    )


# ---------------------------------------------------------------------------
# Cycles Studio Verification Sheet Renderer
# ---------------------------------------------------------------------------

def render_preview_sheets(infos, preview_dir):
    """
    Renders TWO crisp Cycles verification sheets:
      1. elden_landmarks_sheet.png — All 7 Elden Ring Landmarks/Ruins/Foliage normalized into a 2-row studio grid
      2. elden_weapons_sheet.png   — Both new held weapons (side profile + grip gizmo top row, 3/4 view bottom row)
    """
    os.makedirs(preview_dir, exist_ok=True)
    world_infos = [i for i in infos if not i["name"].startswith("SM_Weapon_")]
    wep_infos = [i for i in infos if i["name"].startswith("SM_Weapon_")]

    def import_glb_normalized(glb_path, target_loc, target_size, rot_euler=(0, 0, 0), ground_align=True):
        before = set(bpy.data.objects)
        bpy.ops.import_scene.gltf(filepath=glb_path)
        new_objs = [o for o in bpy.data.objects if o not in before]
        mesh_objs = [o for o in new_objs if o.type == "MESH"]
        # Compute world bbox of imported meshes
        min_v = Vector((1e9, 1e9, 1e9))
        max_v = Vector((-1e9, -1e9, -1e9))
        for mo in mesh_objs:
            for corner in mo.bound_box:
                wc = mo.matrix_world @ Vector(corner)
                min_v.x = min(min_v.x, wc.x)
                min_v.y = min(min_v.y, wc.y)
                min_v.z = min(min_v.z, wc.z)
                max_v.x = max(max_v.x, wc.x)
                max_v.y = max(max_v.y, wc.y)
                max_v.z = max(max_v.z, wc.z)
        ext = max_v - min_v
        max_dim = max(ext.x, ext.y, ext.z, 1e-4)
        sc = target_size / max_dim
        center = 0.5 * (min_v + max_v)
        z_anchor = min_v.z if ground_align else center.z

        root = bpy.data.objects.new("Prev_" + os.path.basename(glb_path), None)
        bpy.context.collection.objects.link(root)
        root.location = target_loc
        root.rotation_euler = rot_euler
        root.scale = (sc, sc, sc)

        # Offset child wrapper so center X/Y and z_anchor align cleanly to root
        inner = bpy.data.objects.new("Inner_" + os.path.basename(glb_path), None)
        bpy.context.collection.objects.link(inner)
        inner.parent = root
        inner.location = (-center.x, -center.y, -z_anchor)
        for o in new_objs:
            if o.parent is None:
                o.parent = inner
        return root

    def setup_studio(out_png, res_x=1920, res_y=1080, ortho_scale=6.4, cam_loc=(0, -8.0, 0.2), bg_col=(0.045, 0.052, 0.068, 1.0)):
        scene = bpy.context.scene
        scene.render.engine = "CYCLES"
        scene.cycles.device = "CPU"
        scene.cycles.samples = 36
        scene.cycles.use_denoising = True
        scene.render.resolution_x = res_x
        scene.render.resolution_y = res_y
        scene.render.resolution_percentage = 100
        scene.render.filepath = out_png
        scene.view_settings.view_transform = "AgX"
        scene.view_settings.look = "AgX - Medium High Contrast"

        world = bpy.data.worlds.new("PreviewWorld")
        scene.world = world
        world.use_nodes = True
        bg = world.node_tree.nodes.get("Background")
        if bg:
            bg.inputs["Color"].default_value = bg_col
            bg.inputs["Strength"].default_value = 0.85

        def add_area(name, loc, rot, energy, size, color):
            ld = bpy.data.lights.new(name=name, type="AREA")
            ld.energy = energy
            ld.size = size
            ld.color = color
            lo = bpy.data.objects.new(name=name, object_data=ld)
            bpy.context.collection.objects.link(lo)
            lo.location = loc
            lo.rotation_euler = rot

        add_area("Key", (-4.0, -6.5, 5.2), (math.radians(52), 0, math.radians(-30)), 1400.0, 4.5, (1.0, 0.94, 0.84))
        add_area("Fill", (4.5, -5.5, 2.5), (math.radians(70), 0, math.radians(38)), 650.0, 5.0, (0.76, 0.86, 1.0))
        add_area("Rim", (0.0, 3.2, 5.5), (math.radians(140), 0, 0), 900.0, 6.0, (1.0, 0.90, 0.72))

        cam_d = bpy.data.cameras.new("Cam")
        cam_d.type = "ORTHO"
        cam_d.ortho_scale = ortho_scale
        cam_o = bpy.data.objects.new("Cam", cam_d)
        bpy.context.collection.objects.link(cam_o)
        cam_o.location = cam_loc
        cam_o.rotation_euler = (math.radians(82), 0.0, 0.0)
        scene.camera = cam_o

    # --- Sheet 1: 7 Elden Ring Landmarks & Foliage ---
    clear_scene()
    landmarks_png = os.path.join(preview_dir, "elden_landmarks_sheet.png")
    setup_studio(landmarks_png, res_x=1920, res_y=1180, ortho_scale=8.6, cam_loc=(0.0, -9.5, 1.85))

    # Row 1 (4 grand assets: GreatTree, GoldenTree, RuinsArch, Watchtower) — full uncropped silhouettes!
    row1_slots = [(-2.95, 0.0, 0.85), (-0.98, 0.0, 0.85), (0.98, 0.0, 0.85), (2.95, 0.0, 0.85)]
    row1_rots = [
        (0, 0, math.radians(-22)),
        (0, 0, math.radians(18)),
        (0, 0, math.radians(-62)),  # Show full 11m span & pointed Gothic opening cleanly!
        (0, 0, math.radians(-28)),
    ]
    for idx in range(min(4, len(world_infos))):
        import_glb_normalized(world_infos[idx]["path"], row1_slots[idx], target_size=1.70, rot_euler=row1_rots[idx], ground_align=True)

    # Row 2 (3 props/foliage: GraceBrazier, EldenMonument, WildflowerPatch)
    row2_slots = [(-2.25, 0.0, -1.25), (0.0, 0.0, -1.25), (2.25, 0.0, -1.10)]
    row2_rots = [
        (0, 0, math.radians(-20)),
        (0, 0, math.radians(-64)),  # Show twin guardian wings & bronze sun-halo clearly!
        (math.radians(18), 0, math.radians(-15)),
    ]
    for idx in range(3):
        if 4 + idx < len(world_infos):
            import_glb_normalized(world_infos[4 + idx]["path"], row2_slots[idx], target_size=1.62, rot_euler=row2_rots[idx], ground_align=True)

    # Subtle ground plinth shelves
    mat_shelf = make_mat("ShelfMat", (0.09, 0.10, 0.12, 1.0), roughness=0.88)
    bpy.ops.mesh.primitive_cube_add(size=1.0, location=(0.0, 0.0, 0.81), scale=(8.2, 1.8, 0.06))
    assign_mat(bpy.context.active_object, mat_shelf)
    bpy.ops.mesh.primitive_cube_add(size=1.0, location=(0.0, 0.0, -1.29), scale=(8.2, 1.8, 0.06))
    assign_mat(bpy.context.active_object, mat_shelf)

    bpy.ops.render.render(write_still=True)
    print(f"[PREVIEW] Rendered {landmarks_png}")

    # --- Sheet 2: 2 Held Hero Weapons (Side Profile + Grip Gizmo & 3/4 Showcase) ---
    clear_scene()
    weapons_png = os.path.join(preview_dir, "elden_weapons_sheet.png")
    setup_studio(weapons_png, res_x=1600, res_y=1000, ortho_scale=4.2, cam_loc=(0.0, -6.0, 0.05), bg_col=(0.03, 0.036, 0.052, 1.0))
    bpy.context.scene.camera.rotation_euler = (math.pi * 0.5, 0.0, 0.0)

    mat_gizmo_p = make_mat("GizmoP", (0.2, 1.0, 0.35, 1.0), emission=(0.2, 1.0, 0.35, 1.0), emission_strength=3.5)
    mat_gizmo_x = make_mat("GizmoX", (1.0, 0.2, 0.2, 1.0), emission=(1.0, 0.2, 0.2, 1.0), emission_strength=3.5)

    def import_wep_raw(glb_path, loc, rot):
        before = set(bpy.data.objects)
        bpy.ops.import_scene.gltf(filepath=glb_path)
        new_objs = [o for o in bpy.data.objects if o not in before]
        root = bpy.data.objects.new("Wep_" + os.path.basename(glb_path), None)
        bpy.context.collection.objects.link(root)
        root.location = loc
        root.rotation_euler = rot
        for o in new_objs:
            if o.parent is None:
                o.parent = root
        return root

    x_cols = [-1.05, 1.05]
    for idx, info in enumerate(wep_infos[:2]):
        mid_x = 0.5 * (info["bounds"][0] + info["bounds"][1])
        bx = x_cols[idx] - mid_x
        # Top row: exact side profile (+X right, +Z up)
        import_wep_raw(info["path"], (bx, 0.0, 0.50), (0.0, 0.0, 0.0))
        # Green sphere at grip pivot (0,0,0) + red +X indicator
        bpy.ops.mesh.primitive_uv_sphere_add(segments=10, ring_count=6, radius=0.018, location=(bx, -0.14, 0.50))
        assign_mat(bpy.context.active_object, mat_gizmo_p)
        bpy.ops.mesh.primitive_cylinder_add(vertices=8, radius=0.005, depth=0.14, location=(bx + 0.08, -0.14, 0.50), rotation=(0, math.pi * 0.5, 0))
        assign_mat(bpy.context.active_object, mat_gizmo_x)
        # Bottom row: dramatic 3/4 showcase
        import_wep_raw(info["path"], (bx, 0.0, -0.42), (math.radians(26), math.radians(-14), math.radians(-30)))

    bpy.ops.render.render(write_still=True)
    print(f"[PREVIEW] Rendered {weapons_png}")
    return [landmarks_png, weapons_png]


# ---------------------------------------------------------------------------
# Entry Point
# ---------------------------------------------------------------------------

def run_build(preview_dir=None):
    results = [
        build_elden_great_tree(),
        build_golden_tree(),
        build_elden_ruins_arch(),
        build_elden_watchtower(),
        build_grace_brazier(),
        build_elden_monument(),
        build_wildflower_patch(),
        build_weapon_solar_staff(),
        build_weapon_grove_halberd(),
    ]

    print("\n=== ELDEN WORLD & WEAPON ASSET BUILD SUMMARY ===")
    for r in results:
        print(
            f"  - {r['name']}: {r['tris']} tris | {r['bytes']:,} B | "
            f"dims=({r['dims'][0]:.2f}x{r['dims'][1]:.2f}x{r['dims'][2]:.2f}m) | "
            f"Z=[{r['bounds'][4]:.2f}, {r['bounds'][5]:.2f}] | mats={r['materials']}"
        )

    if preview_dir:
        render_preview_sheets(results, preview_dir)
    return results


def main():
    preview_dir = None
    if "--" in sys.argv:
        extra = sys.argv[sys.argv.index("--") + 1:]
        if "--preview-dir" in extra:
            idx = extra.index("--preview-dir")
            if idx + 1 < len(extra):
                preview_dir = extra[idx + 1]
    run_build(preview_dir=preview_dir)


if __name__ == "__main__":
    main()
