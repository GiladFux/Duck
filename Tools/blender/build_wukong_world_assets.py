"""
Black Myth: Wukong-Inspired Stylized Open-World Asset Generator for Duck (UE 5.9).

Generates 9 grounded, mythic dark-fantasy .glb assets (meters -> Unreal cm, +X forward, Z-up,
smart UV projected, applied transforms) into AssetsStaging/Meshes/:
  1. SM_StageTerrain.glb       — 1.8x expanded island (R_coast=220m, R_playable=188m, cliffs to -20m),
                                 8 flat-topped clearings (R=14.0m, slope < 2.8 deg), winding dirt paths,
                                 smooth meadows + crisp sharp-edged basalt cliffs, 5 exact material slots.
  2. SM_DistantIslands.glb     — 20 sculpted Zhangjiajie karst pillars & misty ridges (R=390..490m,
                                 H=85..155m, base Z=-26m, strict clearance >= 200m from Boss Arena (780,0)).
  3. SM_BossTerrain.glb        — Sunken obsidian temple arena (flat R<=22m at Z=0, engraved rune rings
                                 at R=12..14m & 19..20.5m, stepped walls & rim pillars R=22.5..32m, cliffs to -16m).
  4. SM_BossPortalArch.glb     — Monumental dark-basalt & gilded-bronze mythic temple gateway (~6.4m W x 7.6m H,
                                 min_z=0, +X forward) with 3-step dais, cloud-scroll lintels, keystone, flanking braziers.
  5. SM_PortalRuneRing.glb     — Ornate bronze & glowing rune wheel (R=2.15m, thickness 0.24m, pivot strictly (0,0,0),
                                 plane in YZ facing +X so local Roll spins cleanly in-plane).
  6. SM_LootChest_Base.glb     — Articulated dark lacquered-iron & brushed-gold chest base with hollow interior,
                                 corner brackets, claw feet (min_z=0, centered XY).
  7. SM_LootChest_Lid.glb      — Articulated domed ribbed mythic chest lid with hinge pivot strictly at (0,0,0),
                                 mounting at (-0.37m, 0.0m, 0.56m) relative to BaseMesh.
  8. SM_VfxProjectileBolt.glb  — Sleek 3-fin tapered energy spear (0.72m along +X, 0.20m max W, pivot at (0,0,0)).
  9. SM_StylizedTree.glb       — Gnarled ancient mountain pine/cypress (~6.8m tall, min_z=0, sweeping horizontal boughs).
 10. SM_IslandRock.glb         — Stratified dark basalt crag boulder with angular ledges & top moss cap (~2.8m W, min_z=0).

Run headlessly:
    /home/gilad/.local/bin/blender --background --python /home/gilad/Projects/Duck/Tools/blender/build_wukong_world_assets.py

Or execute inside live Blender via blender-mcp:
    exec(open('/home/gilad/Projects/Duck/Tools/blender/build_wukong_world_assets.py').read())
"""

import math
import os
import random
import bpy
import bmesh
from mathutils import Vector, Euler, Matrix, noise

# Resolve project root safely whether run via __file__ or exec() inside live Blender
if "__file__" in globals():
    PROJECT_ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
else:
    PROJECT_ROOT = "/home/gilad/Projects/Duck"

OUT_DIR = os.path.join(PROJECT_ROOT, "AssetsStaging", "Meshes")
PREVIEW_DIR = os.path.join(PROJECT_ROOT, "Saved", "Screenshots")
os.makedirs(OUT_DIR, exist_ok=True)
os.makedirs(PREVIEW_DIR, exist_ok=True)

EXPORT_STATS = []

# Exact articulated chest hinge mount offset relative to SM_LootChest_Base (meters)
CHEST_LID_MOUNT_OFFSET_M = (-0.37, 0.0, 0.56)


# ============================================================================
# Core Scene, Material & Geometry Helpers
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
    for cam in list(bpy.data.cameras):
        bpy.data.cameras.remove(cam, do_unlink=True)
    for light in list(bpy.data.lights):
        bpy.data.lights.remove(light, do_unlink=True)


def smoothstep(edge0, edge1, x):
    if edge1 == edge0:
        return 0.0 if x < edge0 else 1.0
    t = max(0.0, min(1.0, (x - edge0) / (edge1 - edge0)))
    return t * t * (3.0 - 2.0 * t)


def make_mat(
    name,
    rgba,
    roughness=0.65,
    metallic=0.0,
    emission=None,
    emission_strength=0.0,
    coat=0.0,
    coat_roughness=0.12,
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
    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    mod = obj.modifiers.new(name="Subsurf", type="SUBSURF")
    mod.subdivision_type = "SIMPLE" if simple else "CATMULL_CLARK"
    mod.levels = levels
    mod.render_levels = levels
    bpy.ops.object.modifier_apply(modifier=mod.name)


def apply_bevel(obj, width=0.02, segments=2, angle_limit_deg=30.0):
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
    bevel_segs=2,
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
    segments=16,
    rings=10,
    radius=1.0,
    depth=1.0,
    radius2=0.0,
    minor_segments=10,
    bevel=0.0,
    bevel_segs=2,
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
            subdivisions=segments if segments <= 4 else 2, radius=radius, location=location, rotation=rotation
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
    subsurf=0,
    bevel=0.0,
    bevel_segs=2,
    displace_fn=None,
    smooth=True,
    sharp_angle_deg=None,
):
    bm = bmesh.new()
    bm_rings = []
    for ring in rings_pts:
        bm_rings.append([bm.verts.new(Vector(p)) for p in ring])
    n_seg = len(bm_rings[0])
    for ri in range(len(bm_rings) - 1):
        r0 = bm_rings[ri]
        r1 = bm_rings[ri + 1]
        for si in range(n_seg):
            sn = (si + 1) % n_seg
            bm.faces.new((r0[si], r0[sn], r1[sn], r1[si]))
    if cap_start and len(bm_rings[0]) >= 3:
        bm.faces.new(list(reversed(bm_rings[0])))
    if cap_end and len(bm_rings[-1]) >= 3:
        bm.faces.new(bm_rings[-1])
    return create_mesh_from_bmesh(
        bm,
        name=name,
        mat=mat,
        subsurf=subsurf,
        bevel=bevel,
        bevel_segs=bevel_segs,
        displace_fn=displace_fn,
        smooth=smooth,
        sharp_angle_deg=sharp_angle_deg,
    )


def build_tube_along_spine(
    points,
    radii,
    segments=10,
    subsurf=0,
    mat=None,
    cap_start=True,
    cap_end=True,
    flute_amp=0.0,
    flute_count=6,
    twist_rate=0.0,
    sharp_angle_deg=None,
    name="Tube",
):
    pts = [Vector(p) for p in points]
    rings_pts = []
    prev_n = None
    for idx, p in enumerate(pts):
        if idx == 0:
            t = (pts[1] - pts[0]).normalized()
        elif idx == len(pts) - 1:
            t = (pts[-1] - pts[-2]).normalized()
        else:
            t = (pts[idx + 1] - pts[idx - 1]).normalized()
        if prev_n is None:
            up = Vector((0, 0, 1)) if abs(t.z) < 0.92 else Vector((1, 0, 0))
            n = t.cross(up).normalized()
        else:
            n = (prev_n - t * prev_n.dot(t))
            if n.length < 1e-5:
                up = Vector((0, 0, 1)) if abs(t.z) < 0.92 else Vector((1, 0, 0))
                n = t.cross(up).normalized()
            else:
                n.normalize()
        b = t.cross(n).normalized()
        prev_n = n

        rad = radii[idx]
        rx, ry = rad if isinstance(rad, (tuple, list)) else (rad, rad)
        twist = twist_rate * idx
        ring = []
        for s in range(segments):
            ang = 2.0 * math.pi * s / segments
            flute = 1.0 + flute_amp * math.sin(flute_count * ang + twist)
            ca = math.cos(ang + twist)
            sa = math.sin(ang + twist)
            pt = p + n * (ca * rx * flute) + b * (sa * ry * flute)
            ring.append(pt)
        rings_pts.append(ring)

    return build_loft(
        rings_pts,
        name=name,
        mat=mat,
        cap_start=cap_start,
        cap_end=cap_end,
        subsurf=subsurf,
        smooth=True,
        sharp_angle_deg=sharp_angle_deg,
    )


def join_parts(parts, name):
    bpy.ops.object.select_all(action="DESELECT")
    for p in parts:
        p.select_set(True)
    bpy.context.view_layer.objects.active = parts[0]
    if len(parts) > 1:
        bpy.ops.object.join()
    obj = bpy.context.active_object
    obj.name = name
    return obj


def export_obj(obj, asset_name, shift_min_z=True, smart_uv=True, preserve_shading=True, shade_smooth=True):
    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    obj.name = asset_name

    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)

    if shift_min_z:
        min_z = min(v.co.z for v in obj.data.vertices)
        for v in obj.data.vertices:
            v.co.z -= min_z
        obj.data.update()

    if smart_uv:
        bpy.ops.object.mode_set(mode="EDIT")
        bpy.ops.mesh.select_all(action="SELECT")
        bpy.ops.uv.smart_project(angle_limit=math.radians(66.0), island_margin=0.015)
        bpy.ops.object.mode_set(mode="OBJECT")

    if not preserve_shading:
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
        export_normals=True,
    )

    tri_count = sum(max(0, len(p.vertices) - 2) for p in obj.data.polygons)
    poly_count = len(obj.data.polygons)
    xs = [v.co.x for v in obj.data.vertices]
    ys = [v.co.y for v in obj.data.vertices]
    zs = [v.co.z for v in obj.data.vertices]
    mats = [m.name for m in obj.data.materials]
    size_kb = os.path.getsize(out_path) / 1024.0

    info = {
        "name": asset_name,
        "path": out_path,
        "size_kb": size_kb,
        "tris": tri_count,
        "polys": poly_count,
        "bounds": (min(xs), max(xs), min(ys), max(ys), min(zs), max(zs)),
        "mats": mats,
    }
    EXPORT_STATS.append(info)
    print(
        f"[WukongAssets] {asset_name}.glb ({size_kb:.1f} KB) | tris={tri_count} ({poly_count} polys) | "
        f"X=[{min(xs):.2f},{max(xs):.2f}] Y=[{min(ys):.2f},{max(ys):.2f}] Z=[{min(zs):.2f},{max(zs):.2f}] | "
        f"mats={mats}"
    )
    return info


# ============================================================================
# Polar Disc Terrain Mesh Builder
# ============================================================================

def build_polar_island_bmesh(
    ring_radii,
    target_seg_len,
    coast_fn,
    height_fn,
    coast_blend_r0=18.0,
    coast_blend_r1=95.0,
    jitter_fn=None,
    bottom_z=-16.5,
    rng_seed=101,
):
    rng = random.Random(rng_seed)
    bm = bmesh.new()

    center_v = bm.verts.new((0.0, 0.0, height_fn(0.0, 0.0, 0.0, 0.0)))
    rings = []

    for ri, r_nom in enumerate(ring_radii):
        segs = max(12, int(round((2.0 * math.pi * r_nom) / target_seg_len)))
        segs = max(12, (segs // 3) * 3)
        ring_verts = []
        phase = (math.pi / segs) if (ri % 2 == 1) else 0.0
        for si in range(segs):
            ang = (2.0 * math.pi * si) / segs + phase
            coast_scale = coast_fn(ang)
            r_eff = r_nom * (1.0 + (coast_scale - 1.0) * smoothstep(coast_blend_r0, coast_blend_r1, r_nom))
            if jitter_fn is not None:
                jr, jang = jitter_fn(r_nom, ang, rng)
                r_eff += jr
                ang += jang
            x = r_eff * math.cos(ang)
            y = r_eff * math.sin(ang)
            z = height_fn(x, y, r_eff, ang)
            v = bm.verts.new((x, y, z))
            ring_verts.append((v, ang % (2.0 * math.pi)))
        rings.append(ring_verts)

    # Connect center to ring 0
    r0 = rings[0]
    for i in range(len(r0)):
        bm.faces.new((center_v, r0[i][0], r0[(i + 1) % len(r0)][0]))

    # Stitch adjacent rings
    for ri in range(len(rings) - 1):
        inner_sorted = sorted(rings[ri], key=lambda t: t[1])
        outer_sorted = sorted(rings[ri + 1], key=lambda t: t[1])
        ni = len(inner_sorted)
        no = len(outer_sorted)
        i_idx = 0
        o_idx = 0
        while i_idx < ni or o_idx < no:
            vi_curr = inner_sorted[i_idx % ni][0]
            vo_curr = outer_sorted[o_idx % no][0]
            vi_next = inner_sorted[(i_idx + 1) % ni][0]
            vo_next = outer_sorted[(o_idx + 1) % no][0]
            if i_idx == ni:
                bm.faces.new((vi_curr, vo_curr, vo_next))
                o_idx += 1
            elif o_idx == no:
                bm.faces.new((vi_curr, vo_curr, vi_next))
                i_idx += 1
            else:
                if (o_idx + 1) / no <= (i_idx + 1) / ni:
                    bm.faces.new((vi_curr, vo_curr, vo_next))
                    o_idx += 1
                else:
                    bm.faces.new((vi_curr, vo_curr, vi_next))
                    i_idx += 1

    # Underwater skirt + bottom cap
    outer_ring = sorted(rings[-1], key=lambda t: t[1])
    skirt_verts = []
    for v_top, ang in outer_ring:
        r_top = math.hypot(v_top.co.x, v_top.co.y)
        r_bot = r_top * 0.88
        skirt_verts.append(bm.verts.new((r_bot * math.cos(ang), r_bot * math.sin(ang), bottom_z)))

    n_out = len(outer_ring)
    for i in range(n_out):
        vt0 = outer_ring[i][0]
        vt1 = outer_ring[(i + 1) % n_out][0]
        vb0 = skirt_verts[i]
        vb1 = skirt_verts[(i + 1) % n_out]
        bm.faces.new((vt0, vb0, vb1))
        bm.faces.new((vt0, vb1, vt1))

    v_bot_center = bm.verts.new((0.0, 0.0, bottom_z - 1.5))
    for i in range(n_out):
        bm.faces.new((v_bot_center, skirt_verts[(i + 1) % n_out], skirt_verts[i]))

    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    return bm


# ============================================================================
# 1. SM_StageTerrain.glb — 1.8x Expanded Mythic Highland Island (R_coast = 220m)
# ============================================================================

STAGE_CLEARINGS = [
    (-104.4,  -86.4, 2.2, "Bamboo Hollow"),
    ( -28.8,   18.0, 0.0, "Sunken Temple Courtyard"),
    (  14.4,  133.2, 6.4, "Mist-Crag Overlook"),
    ( 115.2,   90.0, 5.2, "Broken Pagoda Terrace"),
    ( 140.4,  -28.8, 4.4, "Obsidian Ridge"),
    ( -25.2, -136.8, 3.4, "Weeping Cliff Shrine"),
    (-122.4,   82.8, 5.6, "Highland Sanctuary"),
    (  90.0, -118.8, 2.0, "Basalt Cove Flats"),
]


def _build_stage_path_polylines():
    """Precompute organic curved mountain paths connecting all 8 clearings + center."""
    edges = [
        # Central spokes from Sunken Temple Courtyard (1)
        (1, 0,  8.6, 0.3),
        (1, 2, -9.2, 0.7),
        (1, 4,  6.4, 0.0),   # Passes close to origin (0, 0)
        (1, 5, -7.8, 0.4),
        # Outer scenic highland loop connecting all 7 perimeter landmarks
        (0, 6,  9.8, 0.2),
        (6, 2,  8.4, 0.6),
        (2, 3, -9.0, 0.1),
        (3, 4,  8.6, 0.8),
        (4, 7, -8.2, 0.3),
        (7, 5,  9.4, 0.5),
        (5, 0, -7.6, 0.9),
    ]
    polylines = []
    for i_a, i_b, curve_amp, phase in edges:
        ax, ay, az, _ = STAGE_CLEARINGS[i_a]
        bx, by, bz, _ = STAGE_CLEARINGS[i_b]
        dx, dy = bx - ax, by - ay
        seg_len = math.hypot(dx, dy)
        nx, ny = -dy / seg_len, dx / seg_len
        pts = []
        steps = 24
        for s in range(steps + 1):
            t = s / steps
            # Organic S-curve that smoothly vanishes at clearing centers
            envelope = math.sin(math.pi * t)
            offset = curve_amp * envelope * (
                0.70 * math.sin(math.pi * t * 1.0 + phase)
                + 0.30 * math.sin(math.pi * t * 2.0 - phase)
            )
            px = ax + dx * t + nx * offset
            py = ay + dy * t + ny * offset
            pz = az + (bz - az) * smoothstep(0.0, 1.0, t)
            pts.append((px, py, pz))
        polylines.append(pts)
    return polylines


def _query_path_network(x, y, polylines):
    """Return (min_dist_m, nearest_path_z) to the mountain dirt path network."""
    best_d2 = 1e12
    best_z = 0.0
    for pts in polylines:
        for i in range(len(pts) - 1):
            x0, y0, z0 = pts[i]
            x1, y1, z1 = pts[i + 1]
            vx, vy = x1 - x0, y1 - y0
            l2 = vx * vx + vy * vy
            if l2 < 1e-6:
                continue
            t = max(0.0, min(1.0, ((x - x0) * vx + (y - y0) * vy) / l2))
            qx = x0 + t * vx
            qy = y0 + t * vy
            d2 = (x - qx) ** 2 + (y - qy) ** 2
            if d2 < best_d2:
                best_d2 = d2
                best_z = z0 + t * (z1 - z0)
    return math.sqrt(best_d2), best_z


def build_stage_terrain():
    clear_scene()

    # Exact 5 material slots in mandated order 0..4
    m_plaza = make_mat("M_TerrainPlazaStone", (0.34, 0.33, 0.30, 1.0), roughness=0.80)
    m_path = make_mat("M_TerrainDirtPath", (0.36, 0.27, 0.18, 1.0), roughness=0.90)
    m_grass = make_mat("M_TerrainGrass", (0.16, 0.30, 0.14, 1.0), roughness=0.84)
    m_cliff = make_mat("M_TerrainCliffRock", (0.16, 0.17, 0.20, 1.0), roughness=0.90)
    m_moss_stone = make_mat("M_TerrainMossStone", (0.20, 0.28, 0.19, 1.0), roughness=0.86)

    polylines = _build_stage_path_polylines()

    # Organic volcanic coastline variation (±4.2% around R=220m)
    def coast_fn(ang):
        return (
            1.0
            + 0.026 * math.sin(3.0 * ang + 0.5)
            + 0.018 * math.cos(5.0 * ang - 0.7)
            + 0.012 * math.sin(7.0 * ang + 1.2)
            + 0.008 * math.cos(11.0 * ang - 0.4)
        )

    def nearest_clearing(x, y):
        best_d = 1e9
        best_c = None
        for c in STAGE_CLEARINGS:
            d = math.hypot(x - c[0], y - c[1])
            if d < best_d:
                best_d = d
                best_c = c
        return best_d, best_c

    def height_fn(x, y, r, ang):
        c_scale = coast_fn(ang)
        r_playable = 188.0 * c_scale
        r_coast = 220.0 * c_scale

        # 1. Macro highland elevation smoothly interpolated from clearings + origin (0,0,0)
        w_sum = 0.0
        z_macro = 0.0
        anchors = list(STAGE_CLEARINGS) + [(0.0, 0.0, 0.0, "Origin")]
        for ax, ay, az, _ in anchors:
            d2 = (x - ax) ** 2 + (y - ay) ** 2 + 420.0
            w = 1.0 / (d2 * d2)
            w_sum += w
            z_macro += w * az
        z_macro /= w_sum

        # 2. Organic rolling highland hills, secondary ridges & subtle terraced steps (natural wavelengths)
        p_dist, p_z = _query_path_network(x, y, polylines)
        hill_macro = (
            1.65 * math.sin(x * 0.032 + 0.5) * math.cos(y * 0.030 - 0.4)
            + 1.15 * math.sin((x * 0.024 - y * 0.028) + 1.2)
        )
        # Secondary rolling ridges & undulating highland knolls
        ridge_secondary = (
            0.72 * math.cos((x * 0.048 + y * 0.044) - 0.6)
            + 0.46 * math.sin((x * 0.062 - y * 0.056) + 2.1)
            + 0.58 * noise.noise(Vector((x * 0.020 + 3.1, y * 0.020 - 1.7, 0.5)))
        )
        # Subtle highland terrace shelf modulation in mid-highland elevations
        terrace_wave = 0.34 * math.sin((z_macro + hill_macro) * 1.15)
        hill_raw = hill_macro + ridge_secondary + terrace_wave

        # Scenic highland bluffs near outer rim (r ~ 140..190m) away from clearings/paths
        bluff_w = smoothstep(140.0, 174.0, r) * (1.0 - smoothstep(182.0, 190.0, r))
        bluff_h = bluff_w * (
            2.15
            + 1.25 * math.sin(4.0 * ang - 0.6)
            + 0.85 * math.cos(7.0 * ang + 0.9)
            + 0.45 * math.sin(11.0 * ang + 0.4)
        )

        z = z_macro + hill_raw + bluff_h

        # 3. Grade winding mountain dirt paths gently so traversal is smooth and walkable
        path_w = 1.0 - smoothstep(3.4, 10.5, p_dist)
        if path_w > 0.0:
            z = z * (1.0 - 0.76 * path_w) + (p_z + 0.06) * (0.76 * path_w)

        # 4. Keep center origin (0, 0) cleanly at Z ≈ 0.0m (gentle apron R <= 8.5m)
        d_orig = math.hypot(x, y)
        w_orig = 1.0 - smoothstep(8.5, 19.5, d_orig)
        if w_orig > 0.0:
            z = z * (1.0 - w_orig) + 0.0 * w_orig

        # 5. Enforce 8 MANDATORY flat-topped landmark clearings (R_clear=14.0m, strictly flat < 2.8 deg!)
        d_clr, clr = nearest_clearing(x, y)
        # Flat plateau extends to 16.5m so every triangle overlapping R <= 14.0m is dead flat
        w_clr = 1.0 - smoothstep(16.5, 29.0, d_clr)
        if w_clr > 0.0:
            z = z * (1.0 - w_clr) + clr[2] * w_clr

        # 6. Steep striated basalt coastal cliffs plunging to Z = -20.0m beyond R_playable
        if r > r_playable:
            t_cliff = smoothstep(r_playable, r_coast, r)
            # Stratified volcanic basalt shelves + angular rock ribs
            strata = 0.85 * math.sin(t_cliff * math.pi * 3.5) * math.sin(math.pi * t_cliff)
            crag = (
                0.95 * math.sin(15.0 * ang + r * 0.16)
                + 0.55 * math.cos(25.0 * ang - r * 0.26)
            ) * math.sin(math.pi * t_cliff)
            z = z * (1.0 - t_cliff) + (-20.0) * t_cliff + strata + crag

        return z

    def jitter_fn(r_nom, ang, rng):
        # Keep cliff strata crisp & subtle natural triangulation organic jitter on hills
        if r_nom >= 186.0:
            return rng.uniform(-0.45, 0.45), rng.uniform(-0.003, 0.003)
        return rng.uniform(-0.28, 0.28), rng.uniform(-0.0035, 0.0035)

    # 72 concentric rings from center to R_coast = 220m (60 inner + 12 coastal basalt cliff rings)
    ring_radii = []
    # Inner & plateau rings: 0 -> 188m (60 rings, ~3.13m spacing)
    for i in range(1, 61):
        ring_radii.append(188.0 * i / 60.0)
    # Steep basalt cliff rings: 188 -> 220m (12 rings, ~2.67m spacing for crisp stratified cliffs)
    for i in range(1, 13):
        ring_radii.append(188.0 + 32.0 * i / 12.0)

    bm = build_polar_island_bmesh(
        ring_radii=ring_radii,
        target_seg_len=3.25,
        coast_fn=coast_fn,
        height_fn=height_fn,
        coast_blend_r0=40.0,
        coast_blend_r1=180.0,
        jitter_fn=jitter_fn,
        bottom_z=-21.0,
        rng_seed=2026,
    )

    mesh = bpy.data.meshes.new("SM_StageTerrain_Mesh")
    bm.to_mesh(mesh)
    bm.free()

    obj = bpy.data.objects.new("SM_StageTerrain", mesh)
    bpy.context.collection.objects.link(obj)

    for m in (m_plaza, m_path, m_grass, m_cliff, m_moss_stone):
        obj.data.materials.append(m)

    # Assign 5 exact material slots & hybrid shading (smooth meadows/paths/plaza, sharp basalt cliffs >34 deg)
    mat_counts = [0, 0, 0, 0, 0]
    clearing_max_slopes = [0.0] * len(STAGE_CLEARINGS)
    cliff_face_flags = []

    for poly in obj.data.polygons:
        c = poly.center
        r = math.hypot(c.x, c.y)
        n = poly.normal
        nz = max(-1.0, min(1.0, n.z))
        slope_deg = math.degrees(math.acos(max(0.0, nz)))

        # Track max slope inside each clearing R <= 14.0m
        d_clr = 1e9
        for ci, (cx, cy, cz, _) in enumerate(STAGE_CLEARINGS):
            dc = math.hypot(c.x - cx, c.y - cy)
            if dc < d_clr:
                d_clr = dc
            if dc <= 14.0 and n.z > 0.0:
                if slope_deg > clearing_max_slopes[ci]:
                    clearing_max_slopes[ci] = slope_deg

        p_dist, _ = _query_path_network(c.x, c.y, polylines)
        is_cliff_geo = (n.z <= 0.18) or (c.z < -0.95) or (r > 186.0) or (slope_deg > 32.0)

        if is_cliff_geo:
            idx = 3  # M_TerrainCliffRock
        elif d_clr <= 14.0 or math.hypot(c.x, c.y) <= 8.0:
            idx = 0  # M_TerrainPlazaStone
        elif p_dist <= 3.5:
            idx = 1  # M_TerrainDirtPath
        elif (
            slope_deg >= 18.5
            or r > 176.0
            or (14.0 < d_clr <= 17.2)
        ):
            idx = 4  # M_TerrainMossStone
        else:
            idx = 2  # M_TerrainGrass

        poly.material_index = idx
        mat_counts[idx] += 1

        # Smooth shading on meadows/dirt/plaza; sharp faceted normals on steep basalt cliffs (>34 deg)
        is_sharp_cliff = (slope_deg > 34.0) or (r > 186.5) or (n.z <= 0.18)
        poly.use_smooth = not is_sharp_cliff
        cliff_face_flags.append(is_sharp_cliff)

    # Mark edges sharp on steep basalt cliff transitions & cliff dihedral > 34 deg
    bm_shade = bmesh.new()
    bm_shade.from_mesh(obj.data)
    bm_shade.faces.ensure_lookup_table()
    bm_shade.edges.ensure_lookup_table()
    sharp_thresh = math.radians(34.0)
    for e in bm_shade.edges:
        if len(e.link_faces) == 2:
            f0, f1 = e.link_faces[0], e.link_faces[1]
            c0 = cliff_face_flags[f0.index]
            c1 = cliff_face_flags[f1.index]
            if c0 or c1:
                e.smooth = (not c0 and not c1) and (e.calc_face_angle(0.0) < sharp_thresh)
            else:
                e.smooth = e.calc_face_angle(0.0) < sharp_thresh
        else:
            e.smooth = False
    bm_shade.to_mesh(obj.data)
    bm_shade.free()
    obj.data.update()

    # Verify center height and all 8 clearings!
    center_z = height_fn(0.0, 0.0, 0.0, 0.0)
    print(f"[StageTerrain] Center (0,0) Z={center_z:.3f}m | Mat faces (Plaza,Dirt,Grass,Cliff,MossStone)={mat_counts}")
    for ci, (cx, cy, cz, label) in enumerate(STAGE_CLEARINGS):
        actual_z = height_fn(cx, cy, math.hypot(cx, cy), math.atan2(cy, cx))
        print(
            f"  Clearing {ci} ({label}): pos=({cx:.1f},{cy:.1f}) targetZ={cz:.2f}m actualZ={actual_z:.2f}m "
            f"maxSlope(R<=14.0m)={clearing_max_slopes[ci]:.2f} deg"
        )
        assert clearing_max_slopes[ci] < 2.8, f"Clearing {ci} slope too steep: {clearing_max_slopes[ci]}"

    # CRITICAL: Do NOT shift_min_z! Playable center stays at Z = 0.0m so cliffs sink to Z = -20m.
    export_obj(obj, "SM_StageTerrain", shift_min_z=False, smart_uv=True, preserve_shading=True)


# ============================================================================
# 2. SM_DistantIslands.glb — Majestic Zhangjiajie / Wukong Karst Monoliths
# ============================================================================

def _build_karst_monolith(
    cx, cy, base_z, top_z, rx, ry, yaw, rng,
    m_cliff, m_foliage, m_snow,
    kind="karst_pillar",
    name_prefix="Karst",
):
    """
    Build an organic Zhangjiajie / Black Myth: Wukong stratified karst stone pillar or misty ridge.
    ZERO sharp cones or flat triangles — sculpted multi-strata vertical cliffs with clinging moss ledges.
    """
    parts = []
    n_rings = 11
    n_seg = 14
    h_span = top_z - base_z
    seed_off = Vector((rng.uniform(0, 50), rng.uniform(0, 50), rng.uniform(0, 50)))

    # Vertical profile curve depending on monolith archetype
    rings_pts = []
    top_center_xy = (cx, cy)
    for ri in range(n_rings):
        t = ri / (n_rings - 1)
        z = base_z + h_span * t

        if kind == "karst_pillar":
            # Iconic Zhangjiajie tall sheer sandstone/basalt column: wide talus base, vertical fluted waist,
            # slight weathered overhang shoulder near top, craggy stepped plateau summit!
            base_flare = 1.0 + 0.42 * ((1.0 - t) ** 2.6)
            top_shelf = 1.0 - 0.14 * smoothstep(0.75, 1.0, t) + 0.08 * math.sin(t * math.pi * 4.5)
            rad_mul = base_flare * top_shelf
            if ri == n_rings - 1:
                rad_mul *= 0.68  # Flat-ish craggy plateau top, NOT a pointed cone!
            drift_x = math.sin(t * 2.4 + yaw) * rx * 0.14
            drift_y = math.cos(t * 2.1 - yaw) * ry * 0.14
        elif kind == "terraced_spire":
            # Stepped mythic mountain spire with layered horizontal strata shelves
            rad_mul = (1.32 - 0.72 * (t ** 0.85)) + 0.10 * math.sin(t * math.pi * 6.0)
            if ri == n_rings - 1:
                rad_mul = 0.28  # Rounded craggy summit crest, never needle cone
            drift_x = math.cos(t * 2.0 + yaw) * rx * 0.18
            drift_y = math.sin(t * 1.8 + yaw) * ry * 0.18
        else:  # "mist_ridge"
            # Sweeping asymmetrical dark-fantasy ridge crest
            rad_mul = (1.38 - 0.78 * smoothstep(0.0, 1.0, t)) + 0.08 * math.cos(t * math.pi * 5.0)
            if ri == n_rings - 1:
                rad_mul = 0.34
            drift_x = math.sin(t * 1.6 + yaw) * rx * 0.22
            drift_y = math.cos(t * 1.9 + yaw) * ry * 0.12

        if ri == n_rings - 1:
            top_center_xy = (cx + drift_x, cy + drift_y)

        ring = []
        for si in range(n_seg):
            ang = 2.0 * math.pi * si / n_seg + yaw
            # Vertical karst fissures & stratified overhang ledges
            fissure = (
                1.0
                + 0.16 * math.sin(3.0 * ang + 0.5)
                + 0.12 * math.cos(5.0 * ang - 1.1)
                + 0.07 * math.sin(7.0 * ang + t * 1.8)
            )
            n_val = noise.noise(
                Vector((math.cos(ang) * 1.6, math.sin(ang) * 1.6, t * 3.4)) + seed_off
            )
            r_local_x = rx * rad_mul * fissure * (1.0 + 0.16 * n_val)
            r_local_y = ry * rad_mul * fissure * (1.0 + 0.16 * n_val)
            # Rotate local ellipse by yaw
            lx = r_local_x * math.cos(ang - yaw)
            ly = r_local_y * math.sin(ang - yaw)
            wx = cx + drift_x + lx * math.cos(yaw) - ly * math.sin(yaw)
            wy = cy + drift_y + lx * math.sin(yaw) + ly * math.cos(yaw)
            # Craggy uneven summit plateau
            wz = z + (2.6 * n_val if ri >= n_rings - 2 else 0.9 * n_val)
            ring.append((wx, wy, wz))
        rings_pts.append(ring)

    # Build cliff monolith mesh and assign semantic upper-terrace foliage / mist-frost snowcap by height & normal!
    bm = bmesh.new()
    bm_rings = [[bm.verts.new(Vector(p)) for p in ring] for ring in rings_pts]
    for ri in range(len(bm_rings) - 1):
        r0, r1 = bm_rings[ri], bm_rings[ri + 1]
        for si in range(n_seg):
            sn = (si + 1) % n_seg
            bm.faces.new((r0[si], r0[sn], r1[sn], r1[si]))
    bm.faces.new(list(reversed(bm_rings[0])))
    # Sculpted craggy top cap with central summit vertex
    top_avg_z = sum(v.co.z for v in bm_rings[-1]) / n_seg + rng.uniform(2.5, 5.5)
    v_top = bm.verts.new(Vector((top_center_xy[0], top_center_xy[1], top_avg_z)))
    for si in range(n_seg):
        sn = (si + 1) % n_seg
        bm.faces.new((bm_rings[-1][si], bm_rings[-1][sn], v_top))

    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    mesh = bpy.data.meshes.new(f"{name_prefix}_Mesh")
    bm.to_mesh(mesh)
    bm.free()

    obj = bpy.data.objects.new(name_prefix, mesh)
    bpy.context.collection.objects.link(obj)
    for m in (m_cliff, m_foliage, m_snow):
        obj.data.materials.append(m)

    # Assign material slots per face: sheer faces -> Cliff, gentle mid ledges -> Foliage, high crowns (>120m) -> misty slate haze
    for poly in obj.data.polygons:
        c = poly.center
        nz = poly.normal.z
        if top_z >= 118.0 and c.z > top_z - 20.0 and nz > 0.25:
            poly.material_index = 2  # M_DistantSnowCap (soft misty slate-granite summit haze)
        elif c.z > 12.0 and nz > 0.34:
            poly.material_index = 1  # M_DistantFoliage (clinging highland moss & pine canopy shelves)
        else:
            poly.material_index = 0  # M_DistantCliff

    set_shading(obj, smooth=True, sharp_angle_deg=38.0)
    parts.append(obj)

    # Sculpted organic mossy canopy crown/terrace shelf on karst pillar summit (rounded organic pillow, ZERO cones!)
    if kind in ("karst_pillar", "terraced_spire") and top_z < 130.0:
        cap_rx = rx * (0.58 if kind == "karst_pillar" else 0.34)
        cap_ry = ry * (0.54 if kind == "karst_pillar" else 0.32)
        cap_h = rng.uniform(5.8, 10.5)

        def foliage_disp(co, normal):
            n = noise.fractal(co * 0.14 + seed_off, 0.9, 2.0, 2)
            # Flatten underside, billow upper canopy gently
            if co.z < 0.0:
                co.z *= 0.35
            return co + normal * (n * 2.2)

        crown = add_part(
            "ico",
            location=(top_center_xy[0], top_center_xy[1], top_avg_z - 1.2),
            rotation=(0.0, 0.0, yaw),
            scale=(cap_rx, cap_ry, cap_h),
            segments=2,
            mat=m_foliage,
            displace_fn=foliage_disp,
            smooth=True,
            name=f"{name_prefix}_CrownCanopy",
        )
        parts.append(crown)

    return parts


def build_distant_islands():
    clear_scene()

    m_cliff = make_mat("M_DistantCliff", (0.16, 0.19, 0.23, 1.0), roughness=0.90)
    m_foliage = make_mat("M_DistantFoliage", (0.12, 0.25, 0.16, 1.0), roughness=0.84)
    # Softened misty slate-granite summit haze (avoids stark snow contrast)
    m_snow = make_mat("M_DistantSnowCap", (0.46, 0.51, 0.57, 1.0), roughness=0.78)

    rng = random.Random(777)
    parts = []
    base_z = -26.0

    # 20 majestic Zhangjiajie karst pillars, terraced spires & misty ridges in R = 390..480m
    # (flared bases stay strictly < 545m from origin, and dist to Boss Arena (780, 0) >= 200m!)
    peak_specs = [
        # (ang_deg, dist_m, height_m, rx, ry, kind)  -- wider bases (rx/ry * 1.35) & H = 85..155m
        ( 20, 410.0, 108.0, 20.5, 16.5, "karst_pillar"),
        ( 36, 462.0, 138.0, 32.0, 23.0, "mist_ridge"),
        ( 54, 398.0,  94.0, 18.0, 15.0, "karst_pillar"),
        ( 72, 476.0, 152.0, 29.5, 24.0, "terraced_spire"),
        ( 90, 418.0, 106.0, 20.5, 17.5, "karst_pillar"),
        (108, 468.0, 142.0, 33.0, 23.0, "mist_ridge"),
        (126, 404.0,  98.0, 19.0, 16.0, "karst_pillar"),
        (144, 478.0, 154.0, 30.0, 25.0, "terraced_spire"),
        (162, 424.0, 118.0, 23.0, 19.0, "karst_pillar"),
        (180, 472.0, 146.0, 33.5, 24.0, "mist_ridge"),
        (198, 408.0,  92.0, 19.0, 15.0, "karst_pillar"),
        (216, 475.0, 155.0, 29.5, 24.0, "terraced_spire"),
        (234, 416.0, 108.0, 20.5, 17.5, "karst_pillar"),
        (252, 464.0, 136.0, 32.0, 23.0, "mist_ridge"),
        (270, 396.0,  88.0, 18.0, 15.0, "karst_pillar"),
        (288, 466.0, 134.0, 28.5, 23.0, "terraced_spire"),
        (306, 412.0, 102.0, 20.5, 16.5, "karst_pillar"),
        (322, 452.0, 126.0, 27.0, 21.0, "mist_ridge"),
        (334, 394.0,  86.0, 18.0, 15.0, "karst_pillar"),
        (344, 428.0, 114.0, 21.5, 17.0, "terraced_spire"),
    ]

    for idx, (ang_deg, dist, h, rx, ry, kind) in enumerate(peak_specs):
        ang = math.radians(ang_deg)
        cx = dist * math.cos(ang)
        cy = dist * math.sin(ang)
        yaw = ang + rng.uniform(-0.4, 0.4)
        parts.extend(
            _build_karst_monolith(
                cx, cy, base_z, h, rx, ry, yaw, rng,
                m_cliff, m_foliage, m_snow,
                kind=kind,
                name_prefix=f"KarstPeak_{idx:02d}",
            )
        )
        # Companion flanking karst needle/shoulder (keeps Zhangjiajie cluster silhouette!)
        if idx % 2 == 0:
            s_ang = ang + rng.choice((-1.0, 1.0)) * 0.048
            s_dist = dist - rng.uniform(14.0, 26.0)
            sx = s_dist * math.cos(s_ang)
            sy = s_dist * math.sin(s_ang)
            parts.extend(
                _build_karst_monolith(
                    sx, sy, base_z, h * rng.uniform(0.58, 0.78),
                    rx * 0.62, ry * 0.58, yaw + 0.7, rng,
                    m_cliff, m_foliage, m_snow,
                    kind="karst_pillar",
                    name_prefix=f"KarstSub_{idx:02d}",
                )
            )

    final_obj = join_parts(parts, "SM_DistantIslands")

    # Enforce strict Boss Arena clearance check against BossArenaCenter = (780.0, 0.0)!
    max_r = max(math.hypot(v.co.x, v.co.y) for v in final_obj.data.vertices)
    min_boss_dist = min(math.hypot(v.co.x - 780.0, v.co.y - 0.0) for v in final_obj.data.vertices)
    print(f"[DistantIslands] max_R={max_r:.1f}m (limit <545m) | min_dist_to_BossArena(780,0)={min_boss_dist:.1f}m (limit >=200m)")
    assert max_r < 545.0, f"DistantIslands exceeded 545m radius: {max_r:.1f}m"
    assert min_boss_dist >= 200.0, f"DistantIslands clipped Boss Arena clearance: {min_boss_dist:.1f}m"

    export_obj(final_obj, "SM_DistantIslands", shift_min_z=False, smart_uv=True, preserve_shading=True)


# ============================================================================
# 3. SM_BossTerrain.glb — Dramatic Sunken Obsidian Temple Arena
# ============================================================================

def build_boss_terrain():
    clear_scene()

    m_rune = make_mat(
        "M_BossRuneFloor",
        (0.24, 0.16, 0.14, 1.0),
        roughness=0.45,
        metallic=0.35,
        emission=(0.85, 0.36, 0.10, 1.0),
        emission_strength=0.65,
    )
    m_stone = make_mat("M_BossStone", (0.13, 0.13, 0.16, 1.0), roughness=0.72, metallic=0.14)
    m_cliff = make_mat("M_BossCliff", (0.08, 0.08, 0.10, 1.0), roughness=0.90)

    def coast_fn(ang):
        return (
            1.0
            + 0.036 * math.sin(4.0 * ang + 0.3)
            + 0.025 * math.cos(7.0 * ang - 0.5)
        )

    def height_fn(x, y, r, ang):
        c_scale = coast_fn(ang)
        r_wall_outer = 27.6 * c_scale
        r_coast = 32.5 * c_scale

        # Playable flat volcanic sanctuary floor (R <= 22.0m at Z = 0.0m)
        if r <= 22.0:
            # Subtle engraved concentric rune channels at R = 12..14m and R = 19..20.5m
            ch1 = -0.045 * math.exp(-((r - 13.0) ** 2) / 0.45)
            ch2 = -0.045 * math.exp(-((r - 19.75) ** 2) / 0.28)
            return ch1 + ch2

        # Gateway entrance notch at -X (ang ~ pi) so boss portal approach & camera stay unobstructed
        da_gate = abs(math.atan2(math.sin(ang - math.pi), math.cos(ang - math.pi)))
        gate_dip = 1.0 - 0.65 * (1.0 - smoothstep(0.20, 0.52, da_gate))

        # Sculpted stepped obsidian perimeter wall (22.0..r_wall_outer, rising +2.5..+4.2m)
        if r <= r_wall_outer:
            t = smoothstep(22.0, r_wall_outer, r)
            # Two crisp temple parapet steps
            step_profile = 0.55 * smoothstep(0.0, 0.35, t) + 0.45 * smoothstep(0.45, 0.90, t)
            crag = 3.25 + 0.65 * math.sin(6.0 * ang + 0.3) + 0.38 * math.cos(10.0 * ang - 0.7)
            return step_profile * crag * gate_dip

        # Steep jagged volcanic outer cliff plunging to Z = -16.0m
        t_cliff = smoothstep(r_wall_outer, r_coast, r)
        crag_peak = (3.25 + 0.65 * math.sin(6.0 * ang + 0.3) + 0.38 * math.cos(10.0 * ang - 0.7)) * gate_dip
        jagged = 0.65 * math.sin(14.0 * ang + r * 0.65) * math.sin(math.pi * t_cliff)
        return crag_peak * (1.0 - t_cliff) + (-16.0) * t_cliff + jagged

    def jitter_fn(r_nom, ang, rng):
        if r_nom <= 22.0:
            return 0.0, 0.0
        return rng.uniform(-0.22, 0.22), rng.uniform(-0.010, 0.010)

    ring_radii = [
        2.2, 4.6, 7.2, 9.8, 11.8, 12.6, 13.4, 14.2,
        16.5, 18.8, 19.5, 20.2, 20.8, 22.0,
        23.4, 24.8, 26.2, 27.6, 29.2, 30.8, 32.5,
    ]

    bm = build_polar_island_bmesh(
        ring_radii=ring_radii,
        target_seg_len=1.85,
        coast_fn=coast_fn,
        height_fn=height_fn,
        coast_blend_r0=22.0,
        coast_blend_r1=31.0,
        jitter_fn=jitter_fn,
        bottom_z=-16.5,
        rng_seed=88,
    )

    mesh = bpy.data.meshes.new("SM_BossTerrain_Mesh")
    bm.to_mesh(mesh)
    bm.free()

    obj = bpy.data.objects.new("SM_BossTerrain", mesh)
    bpy.context.collection.objects.link(obj)
    for m in (m_rune, m_stone, m_cliff):
        obj.data.materials.append(m)

    for poly in obj.data.polygons:
        c = poly.center
        r = math.hypot(c.x, c.y)
        ang = math.atan2(c.y, c.x)
        n = poly.normal
        if n.z <= 0.18 or r >= 22.4 or c.z > 0.35 or c.z < -0.5:
            poly.material_index = 2  # M_BossCliff
            poly.use_smooth = False
        else:
            # Engraved concentric rune channels at R=12..14m & R=19..20.5m + 8 radial ceremonial lines
            in_ring1 = 12.0 <= r <= 14.0
            in_ring2 = 19.0 <= r <= 20.5
            in_center = r <= 3.6
            spoke = (r > 3.6 and r < 20.2) and (abs(math.sin(4.0 * ang)) * r < 0.75)
            if in_ring1 or in_ring2 or in_center or spoke:
                poly.material_index = 0  # M_BossRuneFloor
            else:
                poly.material_index = 1  # M_BossStone
            poly.use_smooth = True

    parts = [obj]

    # Sculpted jagged obsidian rim monolith columns & ruined parapet walls (R = 24.5..28.5m, rising 3.2..6.5m)
    rng = random.Random(309)
    n_pillars = 12
    for i in range(n_pillars):
        ang = (2.0 * math.pi * i) / n_pillars + 0.16
        # Leave -X entrance clear for camera & portal approach
        da_gate = abs(math.atan2(math.sin(ang - math.pi), math.cos(ang - math.pi)))
        if da_gate < 0.44:
            continue

        r_p = 25.4 * coast_fn(ang)
        px = r_p * math.cos(ang)
        py = r_p * math.sin(ang)
        h_pillar = 4.2 + (i % 3) * 1.15  # 4.2m .. 6.5m max height

        # Fractured hexagonal basalt temple column (NOT a cone!)
        col_rings = []
        n_s = 6
        for k, (zf, rf) in enumerate([(0.0, 1.15), (0.35, 1.02), (0.72, 0.92), (1.0, 0.78)]):
            ring = []
            for s in range(n_s):
                sa = 2.0 * math.pi * s / n_s + ang
                rr = 1.45 * rf * (0.88 + 0.22 * math.sin(s * 2.3 + i))
                z_val = 0.8 + h_pillar * zf
                if k == 3:
                    # Jagged broken top bevel
                    z_val += 0.55 * math.sin(sa - ang + 0.6)
                ring.append((px + rr * math.cos(sa), py + rr * math.sin(sa), z_val))
            col_rings.append(ring)

        parts.append(
            build_loft(
                col_rings,
                name=f"BossBasaltPillar_{i}",
                mat=m_cliff,
                bevel=0.06,
                bevel_segs=1,
                smooth=True,
                sharp_angle_deg=36.0,
            )
        )

        # Stepped obsidian parapet slab flanking each column
        par_ang = ang + 0.22
        da_par = abs(math.atan2(math.sin(par_ang - math.pi), math.cos(par_ang - math.pi)))
        if da_par > 0.48:
            pr = 24.4 * coast_fn(par_ang)
            parts.append(
                add_part(
                    "cube",
                    location=(pr * math.cos(par_ang), pr * math.sin(par_ang), 2.1),
                    rotation=(0.0, 0.0, par_ang),
                    scale=(1.6, 3.6, 2.2),
                    bevel=0.08,
                    bevel_segs=1,
                    mat=m_stone,
                    sharp_angle_deg=38.0,
                    name=f"BossParapet_{i}",
                )
            )

    final_obj = join_parts(parts, "SM_BossTerrain")
    export_obj(final_obj, "SM_BossTerrain", shift_min_z=False, smart_uv=True, preserve_shading=True)


# ============================================================================
# 4. SM_BossPortalArch.glb — Monumental Mythic Wukong Ancient Temple Gateway
#    (~6.4m W along Y x 7.6m H along Z, min_z = 0, facing +X)
# ============================================================================

def build_boss_portal_arch():
    clear_scene()

    m_stone = make_mat("M_PortalStone", (0.15, 0.15, 0.18, 1.0), roughness=0.74, metallic=0.12)
    m_gold = make_mat("M_PortalGold", (0.76, 0.56, 0.18, 1.0), roughness=0.28, metallic=0.88)
    m_glow = make_mat(
        "M_PortalRuneGlow",
        (0.98, 0.62, 0.16, 1.0),
        roughness=0.15,
        emission=(1.0, 0.56, 0.14, 1.0),
        emission_strength=4.5,
    )

    parts = []

    # 1. Wide weathered 3-step stone dais base (Z = 0.00 .. 0.55m, Y = -3.15 .. +3.15m)
    dais_steps = [
        (0.09, 2.60, 6.25, 0.18),
        (0.27, 2.15, 5.75, 0.18),
        (0.455, 1.75, 5.30, 0.19),
    ]
    for si, (cz, sx, sy, sz) in enumerate(dais_steps):
        parts.append(
            add_part(
                "cube",
                location=(0.0, 0.0, cz),
                scale=(sx, sy, sz),
                bevel=0.04,
                bevel_segs=2,
                mat=m_stone,
                sharp_angle_deg=42.0,
                name=f"DaisStep_{si}",
            )
        )

    # Recessed bronze-framed threshold rune line on top dais step (Z = 0.55m)
    parts.append(add_part("cube", (0.0, 0.0, 0.555), scale=(0.34, 4.30, 0.03), bevel=0.008, mat=m_gold, name="ThresholdBronze"))
    parts.append(add_part("cube", (0.0, 0.0, 0.572), scale=(0.14, 4.00, 0.025), bevel=0.005, mat=m_glow, name="ThresholdRune"))

    # 2. Twin carved square-chamfered guardian pillars (Y = +-2.40m -> inner clear opening ~4.1m; Z = 0.55 .. 5.55m)
    pillar_y = 2.40
    for side in (-1.0, 1.0):
        py = side * pillar_y
        # Heavy carved stone plinth drum & collar
        parts.append(add_part("cube", (0.0, py, 0.78), scale=(1.12, 1.04, 0.46), bevel=0.06, bevel_segs=2, mat=m_stone, sharp_angle_deg=40.0, name=f"PillarPlinth_{side}"))
        parts.append(add_part("cube", (0.0, py, 1.06), scale=(0.94, 0.88, 0.16), bevel=0.035, bevel_segs=2, mat=m_gold, sharp_angle_deg=40.0, name=f"PillarPlinthGold_{side}"))

        # Main tapered chamfered guardian shaft (lofted octagonal-chamfered square)
        shaft_rings = []
        for z, w in [(1.12, 0.36), (2.40, 0.345), (3.90, 0.325), (5.35, 0.31)]:
            c = w * 0.72
            shaft_rings.append([
                ( w,  c + py, z), ( c,  w + py, z),
                (-c,  w + py, z), (-w,  c + py, z),
                (-w, -c + py, z), (-c, -w + py, z),
                ( c, -w + py, z), ( w, -c + py, z),
            ])
        parts.append(build_loft(shaft_rings, name=f"GuardianPillar_{side}", mat=m_stone, bevel=0.02, bevel_segs=1, sharp_angle_deg=38.0))

        # 3 Ornate bronze collar bands with studs wrapping each pillar
        for bz, bw in [(1.95, 0.76), (3.35, 0.73), (4.75, 0.70)]:
            parts.append(
                add_part(
                    "cube",
                    location=(0.0, py, bz),
                    scale=(bw, bw, 0.16),
                    bevel=0.025,
                    bevel_segs=2,
                    mat=m_gold,
                    sharp_angle_deg=42.0,
                    name=f"BronzeBand_{side}_{bz:.2f}",
                )
            )
            # Raised bronze rivet bosses on +X/-X faces
            for fx in (-1.0, 1.0):
                for oy in (-0.18, 0.0, 0.18):
                    parts.append(
                        add_part(
                            "sphere",
                            location=(fx * (bw * 0.50), py + oy, bz),
                            radius=0.032,
                            segments=8,
                            rings=6,
                            mat=m_gold,
                            name=f"BandBoss_{side}_{bz:.2f}_{fx}_{oy:.2f}",
                        )
                    )

        # Glowing vertical rune inlays recessed on +X and -X pillar faces
        for fx in (-1.0, 1.0):
            for rz in (1.52, 2.65, 4.05):
                parts.append(
                    add_part(
                        "cube",
                        location=(fx * 0.345, py, rz),
                        scale=(0.05, 0.11, 0.62),
                        bevel=0.01,
                        mat=m_glow,
                        name=f"PillarRune_{side}_{fx}_{rz:.2f}",
                    )
                )

        # Carved dougong-style stepped capital bracket crowning pillar top (Z = 5.25 .. 5.65m)
        parts.append(add_part("cube", (0.0, py, 5.42), scale=(0.92, 0.88, 0.22), bevel=0.03, bevel_segs=2, mat=m_stone, sharp_angle_deg=40.0, name=f"PillarCap1_{side}"))
        parts.append(add_part("cube", (0.0, py, 5.62), scale=(1.10, 1.06, 0.18), bevel=0.03, bevel_segs=2, mat=m_gold, sharp_angle_deg=40.0, name=f"PillarCap2_{side}"))

    # 3. Double-tier Eastern Mythic Cloud-Scroll Lintel Beams (span Y = -3.20 .. +3.20m -> 6.40m wide!)
    # Lower structural tie-beam (Z = 5.38m)
    parts.append(
        add_part(
            "cube",
            location=(0.0, 0.0, 5.38),
            scale=(0.56, 5.65, 0.34),
            bevel=0.035,
            bevel_segs=2,
            mat=m_stone,
            sharp_angle_deg=40.0,
            name="LowerLintelBeam",
        )
    )
    # Bronze decorative brackets between lower & upper lintel (dougong rhythm)
    for by in (-1.65, -0.85, 0.0, 0.85, 1.65):
        parts.append(
            add_part(
                "cube",
                location=(0.0, by, 5.72),
                scale=(0.68, 0.24, 0.34),
                bevel=0.025,
                bevel_segs=2,
                mat=m_gold,
                sharp_angle_deg=42.0,
                name=f"DougongBracket_{by:.2f}",
            )
        )

    # Upper sweeping mythic roof-lintel beam with graceful upturned cloud-scroll eaves (lofted along Y!)
    lintel_stations = [
        # (y, z_bot, z_top, half_x)
        (-3.20, 6.22, 6.56, 0.44),
        (-2.85, 5.96, 6.42, 0.56),
        (-2.25, 5.84, 6.38, 0.64),
        (-1.20, 5.82, 6.42, 0.66),
        ( 0.00, 5.84, 6.48, 0.68),
        ( 1.20, 5.82, 6.42, 0.66),
        ( 2.25, 5.84, 6.38, 0.64),
        ( 2.85, 5.96, 6.42, 0.56),
        ( 3.20, 6.22, 6.56, 0.44),
    ]
    lintel_rings = []
    for ly, zb, zt, hx in lintel_stations:
        zm = 0.5 * (zb + zt)
        lintel_rings.append([
            (-hx,        ly, zb),
            ( hx,        ly, zb),
            ( hx * 1.12, ly, zm + 0.04),
            ( hx * 0.78, ly, zt),
            (-hx * 0.78, ly, zt),
            (-hx * 1.12, ly, zm + 0.04),
        ])
    parts.append(build_loft(lintel_rings, name="UpperCloudLintel", mat=m_stone, bevel=0.025, bevel_segs=2, sharp_angle_deg=38.0))

    # Gilded bronze eave trim & upturned cloud-scroll finials at Y = +-3.18m
    for side in (-1.0, 1.0):
        parts.append(
            build_tube_along_spine(
                [
                    (0.0, side * 2.65, 6.42),
                    (0.0, side * 3.05, 6.62),
                    (0.0, side * 3.20, 6.92),
                    (0.0, side * 3.04, 7.06),
                ],
                radii=[0.11, 0.095, 0.075, 0.032],
                segments=8,
                subsurf=1,
                mat=m_gold,
                name=f"CloudScrollEave_{side}",
            )
        )

    # Central glowing bronze inscription plaque under upper lintel
    parts.append(add_part("cube", (0.0, 0.0, 5.90), scale=(0.82, 1.48, 0.56), bevel=0.03, bevel_segs=2, mat=m_gold, sharp_angle_deg=42.0, name="CentralPlaqueFrame"))
    parts.append(add_part("cube", (0.0, 0.0, 5.90), scale=(0.87, 1.12, 0.24), bevel=0.012, mat=m_glow, name="CentralPlaqueRune"))

    # 4. Carved Top Finial Keystone crowning gateway (reaching Z = 7.60m!)
    parts.append(add_part("cube", (0.0, 0.0, 6.68), scale=(0.94, 1.56, 0.36), bevel=0.04, bevel_segs=2, mat=m_stone, sharp_angle_deg=40.0, name="KeystoneBase"))
    parts.append(add_part("cube", (0.0, 0.0, 6.98), scale=(0.72, 1.04, 0.32), bevel=0.035, bevel_segs=2, mat=m_gold, sharp_angle_deg=40.0, name="KeystoneTier"))
    # Sculpted bronze flame/cloud finial peak reaching Z = 7.60m
    finial_rings = [
        [(-0.24, -0.34, 7.10), (0.24, -0.34, 7.10), (0.24, 0.34, 7.10), (-0.24, 0.34, 7.10)],
        [(-0.18, -0.24, 7.36), (0.18, -0.24, 7.36), (0.18, 0.24, 7.36), (-0.18, 0.24, 7.36)],
        [(-0.06, -0.08, 7.60), (0.06, -0.08, 7.60), (0.06, 0.08, 7.60), (-0.06, 0.08, 7.60)],
    ]
    parts.append(build_loft(finial_rings, name="KeystoneCrest", mat=m_stone, bevel=0.02, bevel_segs=1, sharp_angle_deg=38.0))
    # Glowing runic jewel inlaid in keystone
    parts.append(
        add_part(
            "cube",
            location=(0.0, 0.0, 7.06),
            rotation=(math.radians(45), 0.0, 0.0),
            scale=(0.82, 0.28, 0.28),
            bevel=0.015,
            mat=m_glow,
            name="KeystoneRuneGem",
        )
    )

    # 5. Twin Flanking Carved Stone Brazier Bowls on Pedestals at Y = +-2.80m (X = +1.05m flanking steps)
    for side in (-1.0, 1.0):
        bx = 1.05
        by = side * 2.80
        # Stepped stone pedestal base
        parts.append(add_part("cylinder", (bx, by, 0.14), radius=0.46, depth=0.28, segments=8, bevel=0.025, bevel_segs=2, mat=m_stone, sharp_angle_deg=42.0, name=f"BrazierFoot_{side}"))
        parts.append(add_part("cone", (bx, by, 0.56), radius=0.34, radius2=0.24, depth=0.58, segments=8, bevel=0.02, bevel_segs=1, mat=m_stone, sharp_angle_deg=42.0, name=f"BrazierShaft_{side}"))
        parts.append(add_part("torus", (bx, by, 0.86), radius=0.28, depth=0.045, segments=16, minor_segments=8, mat=m_gold, name=f"BrazierCollar_{side}"))
        # Sculpted bronze-rimmed cauldron brazier bowl
        bowl_rings = []
        for z, r in [(0.88, 0.26), (1.02, 0.44), (1.20, 0.50), (1.30, 0.46), (1.26, 0.36), (1.06, 0.24)]:
            ring = []
            for s in range(12):
                a = 2.0 * math.pi * s / 12
                ring.append((bx + math.cos(a) * r, by + math.sin(a) * r, z))
            bowl_rings.append(ring)
        parts.append(build_loft(bowl_rings, name=f"BrazierBowl_{side}", mat=m_stone, sharp_angle_deg=40.0))
        parts.append(add_part("torus", (bx, by, 1.28), radius=0.47, depth=0.045, segments=16, minor_segments=8, mat=m_gold, name=f"BrazierRim_{side}"))
        # Glowing mythic ember coal bed inside bowl
        parts.append(
            add_part(
                "ico",
                location=(bx, by, 1.24),
                scale=(0.33, 0.33, 0.14),
                segments=2,
                mat=m_glow,
                name=f"BrazierEmbers_{side}",
            )
        )

    final_obj = join_parts(parts, "SM_BossPortalArch")
    export_obj(final_obj, "SM_BossPortalArch", shift_min_z=True, smart_uv=True, preserve_shading=True)


# ============================================================================
# 5. SM_PortalRuneRing.glb — Floating Animated Runic Wheel (R = 2.15m)
#    CRITICAL: Centered strictly at (0,0,0), ring plane in YZ facing +X!
# ============================================================================

def build_portal_rune_ring():
    clear_scene()

    m_gold = make_mat("M_PortalGold", (0.80, 0.58, 0.18, 1.0), roughness=0.25, metallic=0.90)
    m_glow = make_mat(
        "M_PortalRuneGlow",
        (0.98, 0.64, 0.18, 1.0),
        roughness=0.12,
        emission=(1.0, 0.58, 0.14, 1.0),
        emission_strength=5.2,
    )

    parts = []
    R_outer = 2.15
    thickness_x = 0.24  # Total thickness along +X axis

    # 1. Sculpted chamfered main bronze wheel ring in YZ plane (normal along +X)
    # Build as swept closed tube with octagonal beveled cross-section
    n_major = 48
    # Cross-section (dx along X, dr along radial outward from R_outer - 0.10)
    profile = [
        (-thickness_x * 0.50, -0.08),
        (-thickness_x * 0.34, -0.14),
        ( thickness_x * 0.34, -0.14),
        ( thickness_x * 0.50, -0.08),
        ( thickness_x * 0.50,  0.08),
        ( thickness_x * 0.34,  0.14),
        (-thickness_x * 0.34,  0.14),
        (-thickness_x * 0.50,  0.08),
    ]
    bm = bmesh.new()
    rings = []
    for i in range(n_major):
        ang = 2.0 * math.pi * i / n_major
        ca, sa = math.cos(ang), math.sin(ang)
        ring = []
        for dx, dr in profile:
            r = (R_outer - 0.10) + dr
            ring.append(bm.verts.new(Vector((dx, r * ca, r * sa))))
        rings.append(ring)
    n_p = len(profile)
    for i in range(n_major):
        r0 = rings[i]
        r1 = rings[(i + 1) % n_major]
        for j in range(n_p):
            jn = (j + 1) % n_p
            bm.faces.new((r0[j], r1[j], r1[jn], r0[jn]))
    parts.append(create_mesh_from_bmesh(bm, name="BronzeMainRing", mat=m_gold, smooth=True, sharp_angle_deg=38.0))

    # 2. Inner recessed bronze rim frame (R = 1.84m)
    parts.append(
        add_part(
            "torus",
            location=(0.0, 0.0, 0.0),
            rotation=(0.0, math.radians(90), 0.0),  # Rotates XY torus into YZ plane!
            radius=1.84,
            depth=0.055,
            segments=40,
            minor_segments=8,
            mat=m_gold,
            sharp_angle_deg=42.0,
            name="BronzeInnerRim",
        )
    )

    # 3. 8 Radial Carved Bronze Talisman Notches & Outer Mythic Fin Crests + Inner Glowing Energy Arcs
    n_notches = 8
    for i in range(n_notches):
        ang = 2.0 * math.pi * i / n_notches
        ca, sa = math.cos(ang), math.sin(ang)

        # Bronze talisman notch clasp straddling the ring
        parts.append(
            add_part(
                "cube",
                location=(0.0, ca * 2.04, sa * 2.04),
                rotation=(ang, 0.0, 0.0),
                scale=(thickness_x + 0.06, 0.36, 0.24),
                bevel=0.025,
                bevel_segs=2,
                mat=m_gold,
                sharp_angle_deg=40.0,
                name=f"TalismanNotch_{i}",
            )
        )
        # Outward sculpted bronze crest tooth (keeps max R ~ 2.26m)
        parts.append(
            add_part(
                "cube",
                location=(0.0, ca * 2.20, sa * 2.20),
                rotation=(ang + math.radians(45), 0.0, 0.0),
                scale=(0.14, 0.14, 0.14),
                bevel=0.015,
                mat=m_gold,
                name=f"TalismanCrest_{i}",
            )
        )
        # Glowing diamond rune core inlaid on both +X and -X faces of each notch
        for fx in (-1.0, 1.0):
            parts.append(
                add_part(
                    "cube",
                    location=(fx * (thickness_x * 0.50 + 0.035), ca * 2.04, sa * 2.04),
                    rotation=(ang + math.radians(45), 0.0, 0.0),
                    scale=(0.035, 0.11, 0.11),
                    bevel=0.006,
                    mat=m_glow,
                    name=f"NotchRune_{i}_{fx}",
                )
            )

        # Inner glowing energy rim arc segment spanning between notches (R = 1.91m)
        a_start = ang + math.radians(10.0)
        a_end = ang + math.radians(35.0)
        arc_pts = []
        for k in range(6):
            aa = a_start + (a_end - a_start) * (k / 5.0)
            arc_pts.append((0.0, math.cos(aa) * 1.91, math.sin(aa) * 1.91))
        parts.append(
            build_tube_along_spine(
                arc_pts,
                radii=[0.042, 0.052, 0.056, 0.056, 0.052, 0.042],
                segments=8,
                mat=m_glow,
                name=f"EnergyRimArc_{i}",
            )
        )

    final_obj = join_parts(parts, "SM_PortalRuneRing")
    # CRITICAL: Keep pivot strictly at (0,0,0)!
    export_obj(final_obj, "SM_PortalRuneRing", shift_min_z=False, smart_uv=True, preserve_shading=True)


# ============================================================================
# 6. SM_LootChest_Base.glb & SM_LootChest_Lid.glb — Articulated Mythic Coffer
#    Dimensions: ~1.05m W (along Y) x 0.78m D (along X) x 0.85m H (along Z)
#    Front clasp faces +X; rear hinge sits at (-0.37m, 0.0m, 0.56m)!
# ============================================================================

def _make_chest_mats():
    m_wood = make_mat("M_ChestWood", (0.14, 0.09, 0.07, 1.0), roughness=0.46, metallic=0.22, coat=0.35, coat_roughness=0.22)
    m_gold = make_mat("M_ChestGold", (0.84, 0.62, 0.18, 1.0), roughness=0.24, metallic=0.90)
    m_glow = make_mat(
        "M_ChestGlow",
        (1.0, 0.72, 0.20, 1.0),
        roughness=0.12,
        emission=(1.0, 0.68, 0.18, 1.0),
        emission_strength=4.2,
    )
    return m_wood, m_gold, m_glow


def build_loot_chest_base():
    clear_scene()
    m_wood, m_gold, m_glow = _make_chest_mats()

    parts = []
    # Outer coffer footprint: X in [-0.37, +0.37] (0.74m body, 0.78m with brackets), Y in [-0.50, +0.50] (1.05m with brackets)
    # Height of base rim: Z = 0.56m, feet from Z = 0.00 .. 0.09m.

    # 1. Hollow coffer walls + floor (recessed interior cavity from Z = 0.15m to Z = 0.56m!)
    # Floor slab
    parts.append(add_part("cube", (0.0, 0.0, 0.12), scale=(0.72, 0.98, 0.10), bevel=0.015, mat=m_wood, sharp_angle_deg=45.0, name="CofferFloor"))
    # Gilded velvet/glowing relic cushion bed at bottom of cavity
    parts.append(add_part("cube", (0.0, 0.0, 0.18), scale=(0.56, 0.80, 0.04), bevel=0.01, mat=m_glow, name="CofferInnerGlowBed"))
    # 4 perimeter walls (front +X, back -X, left -Y, right +Y), wall thickness = 0.08m
    wall_z = 0.355
    wall_h = 0.41  # spans Z = 0.15 .. 0.56m
    parts.append(add_part("cube", ( 0.33, 0.0, wall_z), scale=(0.08, 0.98, wall_h), bevel=0.014, bevel_segs=2, mat=m_wood, sharp_angle_deg=45.0, name="WallFront"))
    parts.append(add_part("cube", (-0.33, 0.0, wall_z), scale=(0.08, 0.98, wall_h), bevel=0.014, bevel_segs=2, mat=m_wood, sharp_angle_deg=45.0, name="WallBack"))
    parts.append(add_part("cube", (0.0,  0.45, wall_z), scale=(0.64, 0.08, wall_h), bevel=0.014, bevel_segs=2, mat=m_wood, sharp_angle_deg=45.0, name="WallRight"))
    parts.append(add_part("cube", (0.0, -0.45, wall_z), scale=(0.64, 0.08, wall_h), bevel=0.014, bevel_segs=2, mat=m_wood, sharp_angle_deg=45.0, name="WallLeft"))

    # 2. Sculpted gilded bronze rim molding framing top opening (Z = 0.545m)
    parts.append(add_part("cube", ( 0.35, 0.0, 0.545), scale=(0.09, 1.03, 0.036), bevel=0.008, mat=m_gold, name="RimFront"))
    parts.append(add_part("cube", (-0.35, 0.0, 0.545), scale=(0.09, 1.03, 0.036), bevel=0.008, mat=m_gold, name="RimBack"))
    parts.append(add_part("cube", (0.0,  0.47, 0.545), scale=(0.68, 0.09, 0.036), bevel=0.008, mat=m_gold, name="RimRight"))
    parts.append(add_part("cube", (0.0, -0.47, 0.545), scale=(0.68, 0.09, 0.036), bevel=0.008, mat=m_gold, name="RimLeft"))

    # 3. 4 Carved Mythic Claw Feet + Corner Brushed-Gold Brackets (min_z = 0.0)
    for sx in (-1.0, 1.0):
        for sy in (-1.0, 1.0):
            # Flared claw foot pad touching Z = 0
            parts.append(
                add_part(
                    "cube",
                    location=(sx * 0.33, sy * 0.45, 0.045),
                    scale=(0.15, 0.16, 0.09),
                    bevel=0.025,
                    bevel_segs=2,
                    mat=m_gold,
                    sharp_angle_deg=45.0,
                    name=f"ClawFoot_{sx}_{sy}",
                )
            )
            # Corner L-bracket armor plate
            parts.append(
                add_part(
                    "cube",
                    location=(sx * 0.355, sy * 0.475, 0.33),
                    scale=(0.075, 0.095, 0.44),
                    bevel=0.015,
                    bevel_segs=2,
                    mat=m_gold,
                    sharp_angle_deg=45.0,
                    name=f"CornerBracket_{sx}_{sy}",
                )
            )

    # 4. Vertical Brushed-Gold Rib Straps & Studs along front & back
    for sy in (-0.28, 0.28):
        for sx in (-1.0, 1.0):
            parts.append(
                add_part(
                    "cube",
                    location=(sx * 0.375, sy, 0.34),
                    scale=(0.035, 0.085, 0.42),
                    bevel=0.008,
                    mat=m_gold,
                    name=f"BaseStrap_{sx}_{sy:.2f}",
                )
            )
            for rz in (0.20, 0.44):
                parts.append(add_part("sphere", (sx * 0.392, sy, rz), radius=0.018, segments=8, rings=6, mat=m_gold, name=f"BaseStud_{sx}_{sy:.2f}_{rz:.2f}"))

    # 5. Side bronze carry rings (Y = +-0.515m -> total width ~1.05m)
    for sy in (-1.0, 1.0):
        parts.append(add_part("cube", (0.0, sy * 0.50, 0.36), scale=(0.16, 0.04, 0.14), bevel=0.01, mat=m_gold, name=f"HandlePlate_{sy}"))
        parts.append(
            add_part(
                "torus",
                location=(0.0, sy * 0.515, 0.31),
                rotation=(math.radians(90), 0.0, 0.0),
                radius=0.085,
                depth=0.018,
                segments=16,
                minor_segments=8,
                mat=m_gold,
                name=f"HandleRing_{sy}",
            )
        )

    # 6. Lower Front Lock Escutcheon Plate + Glowing Seal Recess (X = +0.39m)
    parts.append(add_part("cube", (0.382, 0.0, 0.43), scale=(0.04, 0.22, 0.20), bevel=0.012, bevel_segs=2, mat=m_gold, name="LockPlateBase"))
    parts.append(
        add_part(
            "cube",
            location=(0.402, 0.0, 0.43),
            rotation=(math.radians(45), 0.0, 0.0),
            scale=(0.025, 0.075, 0.075),
            bevel=0.005,
            mat=m_glow,
            name="LockSealGlow",
        )
    )

    # 7. Rear Hinge Knuckles seated exactly at X = -0.37m, Z = 0.56m!
    hx, hy, hz = CHEST_LID_MOUNT_OFFSET_M
    for sy in (-0.28, 0.28):
        parts.append(
            add_part(
                "cylinder",
                location=(hx, sy, hz),
                rotation=(math.radians(90), 0.0, 0.0),
                radius=0.032,
                depth=0.095,
                segments=12,
                bevel=0.006,
                mat=m_gold,
                name=f"BaseHingeKnuckle_{sy:.2f}",
            )
        )

    final_obj = join_parts(parts, "SM_LootChest_Base")
    export_obj(final_obj, "SM_LootChest_Base", shift_min_z=True, smart_uv=True, preserve_shading=True)


def build_loot_chest_lid():
    clear_scene()
    m_wood, m_gold, m_glow = _make_chest_mats()

    # Local origin (0, 0, 0) IS the rear hinge axis!
    # In assembled world space, LidMesh mounts at CHEST_LID_MOUNT_OFFSET_M = (-0.37, 0.0, 0.56).
    # Therefore:
    #   - Rear edge of lid sits at local X = 0.0m, Z = 0.0m
    #   - Center of lid sits at local X = +0.37m
    #   - Front edge of lid sits at local X = +0.74m (clasp reaches +0.77m)
    #   - Height of domed lid reaches Z = +0.29m (assembled total height = 0.56 + 0.29 = 0.85m!)
    #   - Width runs along Y in [-0.51, +0.51] (~1.02..1.05m)

    parts = []
    cx = 0.37  # Center X in hinge-local coordinates

    # 1. Domed Mythic Ribbed Vault Shell (lofted along Y from -0.495 to +0.495 with hollowed underside!)
    # Cross-section arch in XZ plane: 7-point smooth mythic camelback dome
    arch_profile = [
        (0.01,  0.005),  # Rear bottom lip (tiny 1cm clearance behind hinge so 108 deg swing never clips!)
        (0.02,  0.14),   # Rear haunch
        (0.16,  0.245),  # Rear upper slope
        (0.37,  0.285),  # Crown ridge
        (0.58,  0.245),  # Front upper slope
        (0.72,  0.14),   # Front haunch
        (0.73,  0.005),  # Front bottom lip
    ]
    lid_rings = []
    for y in (-0.495, -0.46, -0.25, 0.0, 0.25, 0.46, 0.495):
        # Slight chamfer taper at extreme Y ends
        s_z = 0.96 if abs(y) > 0.48 else 1.0
        ring = [(px, y, pz * s_z) for (px, pz) in arch_profile]
        lid_rings.append(ring)
    parts.append(build_loft(lid_rings, name="LidVaultBody", mat=m_wood, bevel=0.015, bevel_segs=2, sharp_angle_deg=42.0))

    # 2. Gold Lower Rim Lip Framing Lid Perimeter (Z = +0.018m)
    parts.append(add_part("cube", (cx, 0.0, 0.018), scale=(0.76, 1.03, 0.036), bevel=0.008, mat=m_gold, name="LidRimFrame"))

    # 3. 4 Curved Sculpted Brushed-Gold Arch Straps wrapping over the dome (Y = -0.48, -0.28, +0.28, +0.48)
    for sy, sw in [(-0.48, 0.065), (-0.28, 0.088), (0.28, 0.088), (0.48, 0.065)]:
        strap_rings = []
        for dy in (-sw * 0.5, sw * 0.5):
            ring = []
            for px, pz in arch_profile:
                # Offset slightly proud of wood dome along outward normal
                dx = (px - cx) * 1.045 + cx
                dz = pz + 0.016
                ring.append((dx, sy + dy, dz))
            strap_rings.append(ring)
        parts.append(build_loft(strap_rings, name=f"LidGoldStrap_{sy:.2f}", mat=m_gold, bevel=0.006, bevel_segs=1, sharp_angle_deg=42.0))

    # 4. Central Raised Mythic Crown Spine Crest & Glowing Runic Finial Strip along top of lid
    parts.append(add_part("cube", (cx, 0.0, 0.295), scale=(0.12, 0.98, 0.038), bevel=0.010, bevel_segs=2, mat=m_gold, name="LidCrownSpine"))
    parts.append(add_part("cube", (cx, 0.0, 0.312), scale=(0.045, 0.52, 0.018), bevel=0.004, mat=m_glow, name="LidCrownGlow"))

    # 5. Ornate Front Clasp Hasp & Glowing Relic Seal hanging at front (+X = +0.755m)
    parts.append(add_part("cube", (0.755, 0.0, 0.055), scale=(0.048, 0.16, 0.18), bevel=0.012, bevel_segs=2, mat=m_gold, name="LidFrontClasp"))
    parts.append(
        add_part(
            "cube",
            location=(0.780, 0.0, 0.075),
            rotation=(math.radians(45), 0.0, 0.0),
            scale=(0.028, 0.068, 0.068),
            bevel=0.005,
            mat=m_glow,
            name="LidClaspGem",
        )
    )

    # 6. Rear Hinge Pin & Brackets centered strictly at local (X = 0.0, Z = 0.0)!
    for sy in (-0.28, 0.28):
        parts.append(
            add_part(
                "cylinder",
                location=(0.0, sy, 0.0),
                rotation=(math.radians(90), 0.0, 0.0),
                radius=0.028,
                depth=0.145,
                segments=12,
                mat=m_gold,
                name=f"LidHingePin_{sy:.2f}",
            )
        )

    final_obj = join_parts(parts, "SM_LootChest_Lid")
    # CRITICAL: Do NOT shift_min_z! Local (0,0,0) MUST stay strictly on the rear hinge axis!
    export_obj(final_obj, "SM_LootChest_Lid", shift_min_z=False, smart_uv=True, preserve_shading=True)


# ============================================================================
# 7. SM_VfxProjectileBolt.glb — Sleek 3-Fin Tapered Energy Spear
#    0.72m long along +X, 0.20m max width, pivot centered strictly at (0,0,0)
# ============================================================================

def build_vfx_projectile_bolt():
    clear_scene()

    m_core = make_mat(
        "M_ProjectileCore",
        (1.0, 0.92, 0.65, 1.0),
        roughness=0.10,
        emission=(1.0, 0.88, 0.45, 1.0),
        emission_strength=6.5,
    )
    m_trail = make_mat(
        "M_ProjectileTrail",
        (1.0, 0.50, 0.12, 1.0),
        roughness=0.18,
        emission=(1.0, 0.44, 0.08, 1.0),
        emission_strength=4.2,
    )

    parts = []

    # 1. Aerodynamic tapered needle spear core along X from -0.36m to +0.36m (exact 0.72m length!)
    core_stations = [
        (-0.36, 0.006),
        (-0.22, 0.026),
        (-0.04, 0.050),
        ( 0.14, 0.058),
        ( 0.26, 0.036),
        ( 0.36, 0.004),
    ]
    core_rings = []
    n_seg = 12
    for x, r in core_stations:
        ring = [(x, math.cos(2.0 * math.pi * s / n_seg) * r, math.sin(2.0 * math.pi * s / n_seg) * r) for s in range(n_seg)]
        core_rings.append(ring)
    parts.append(build_loft(core_rings, name="SpearCore", mat=m_core, smooth=True))

    # 2. 3 Swept Aerodynamic Energy Fins spaced 120 deg around +X (outer fin radius = 0.10m -> max width = 0.20m!)
    for i in range(3):
        ang = (2.0 * math.pi * i) / 3.0 + math.radians(30.0)
        ca, sa = math.cos(ang), math.sin(ang)
        # Tangent vector perpendicular to radial fin direction
        tx, ty = -sa, ca

        bm = bmesh.new()
        # Swept dart blade fin profile in (x, radial_r, half_thickness)
        # Spans x = -0.35m (tail tip) to +0.20m (swept leading edge), radial peak = 0.100m at x = -0.14m
        fin_pts = [
            ( 0.20, 0.030, 0.004),  # Leading root
            ( 0.02, 0.072, 0.008),  # Mid leading edge
            (-0.14, 0.100, 0.005),  # Swept outer fin tip (radius 0.10m -> diameter 0.20m!)
            (-0.34, 0.032, 0.003),  # Trailing wake tip
            (-0.26, 0.018, 0.010),  # Trailing root
            ( 0.00, 0.044, 0.012),  # Mid root
        ]
        front_v = []
        back_v = []
        for fx, fr, ft in fin_pts:
            # Left & right blade faces meeting at sharp outer fin edge
            edge_t = ft if fr < 0.06 else ft * 0.25
            v_l = bm.verts.new(Vector((fx, fr * ca + tx * edge_t, fr * sa + ty * edge_t)))
            v_r = bm.verts.new(Vector((fx, fr * ca - tx * edge_t, fr * sa - ty * edge_t)))
            front_v.append(v_l)
            back_v.append(v_r)
        bm.faces.new(front_v)
        bm.faces.new(list(reversed(back_v)))
        nf = len(fin_pts)
        for k in range(nf):
            kn = (k + 1) % nf
            bm.faces.new((front_v[k], back_v[k], back_v[kn], front_v[kn]))

        parts.append(create_mesh_from_bmesh(bm, name=f"EnergyFin_{i}", mat=m_trail, smooth=True, sharp_angle_deg=42.0))

    final_obj = join_parts(parts, "SM_VfxProjectileBolt")
    # CRITICAL: Keep pivot strictly centered at (0,0,0)!
    export_obj(final_obj, "SM_VfxProjectileBolt", shift_min_z=False, smart_uv=True, preserve_shading=True)


# ============================================================================
# 8a. SM_StylizedTree.glb — Gnarled Ancient Mountain Pine / Cypress (~6.8m tall)
# ============================================================================

def _build_pine_bough_pad(center, scale_xyz, yaw, tilt_xy, mat_dark, mat_light, seed_vec, name_prefix):
    """
    Build a sweeping layered horizontal mountain-pine needle canopy pad (two-tone dark underside
    + sun-catching upper foliage terrace, serrated organic bough silhouette — ZERO round cartoon balls!).
    """
    parts = []
    cx, cy, cz = center
    sx, sy, sz = scale_xyz

    def pad_disp_fn(is_upper):
        def _fn(co, normal):
            # Flatten bottom, create terraced horizontal layered pine frond silhouette
            ang = math.atan2(co.y, co.x)
            r_xy = math.hypot(co.x, co.y)
            lobe = 1.0 + 0.26 * math.sin(5.0 * ang + seed_vec.x) + 0.16 * math.cos(8.0 * ang - seed_vec.y)
            n = noise.fractal(co * 1.4 + seed_vec, 0.85, 2.1, 2)
            out = Vector((co.x * lobe, co.y * lobe, co.z))
            if out.z < 0.0:
                out.z *= 0.35  # Crisp flat horizontal pine bough underside
            else:
                out.z *= (0.85 + 0.35 * (1.0 - min(1.0, r_xy)))
            out += normal * (n * (0.14 if is_upper else 0.12))
            return out
        return _fn

    # Dark lower needle skirt
    parts.append(
        add_part(
            "ico",
            location=(cx, cy, cz - sz * 0.18),
            rotation=(tilt_xy[0], tilt_xy[1], yaw),
            scale=(sx * 1.06, sy * 1.04, sz * 0.62),
            segments=2,
            mat=mat_dark,
            displace_fn=pad_disp_fn(False),
            smooth=True,
            sharp_angle_deg=50.0,
            name=f"{name_prefix}_Dark",
        )
    )
    # Brighter sun-catching upper horizontal needle crown
    parts.append(
        add_part(
            "ico",
            location=(cx, cy, cz + sz * 0.14),
            rotation=(tilt_xy[0], tilt_xy[1], yaw + 0.35),
            scale=(sx * 0.86, sy * 0.84, sz * 0.52),
            segments=2,
            mat=mat_light,
            displace_fn=pad_disp_fn(True),
            smooth=True,
            sharp_angle_deg=50.0,
            name=f"{name_prefix}_Light",
        )
    )
    return parts


def build_stylized_tree():
    clear_scene()

    m_bark = make_mat("M_TreeBark", (0.18, 0.13, 0.10, 1.0), roughness=0.90)
    m_fol_dark = make_mat("M_TreeFoliageDark", (0.08, 0.19, 0.11, 1.0), roughness=0.82)
    m_fol_light = make_mat("M_TreeFoliageLight", (0.17, 0.33, 0.16, 1.0), roughness=0.76)

    parts = []

    # 1. Gnarled twisted tapered mountain pine trunk with bark flutes (reaches Z ~ 6.1m)
    trunk_spine = [
        ( 0.00,  0.00, 0.00),
        ( 0.10, -0.06, 0.95),
        ( 0.24,  0.08, 2.05),
        ( 0.05,  0.22, 3.20),
        (-0.14,  0.10, 4.30),
        (-0.04, -0.06, 5.25),
        ( 0.08, -0.02, 6.05),
    ]
    trunk_radii = [0.46, 0.34, 0.27, 0.22, 0.16, 0.11, 0.055]
    parts.append(
        build_tube_along_spine(
            trunk_spine,
            trunk_radii,
            segments=10,
            subsurf=1,
            mat=m_bark,
            flute_amp=0.11,
            flute_count=5,
            twist_rate=0.28,
            sharp_angle_deg=48.0,
            name="PineTrunk",
        )
    )

    # 2. 4 Gnarled Buttress Surface Roots gripping the ground at Z = 0
    root_angles = [0.2, 1.85, 3.45, 5.05]
    for ri, ra in enumerate(root_angles):
        ca, sa = math.cos(ra), math.sin(ra)
        r_len = 1.05 + (ri % 2) * 0.28
        parts.append(
            build_tube_along_spine(
                [
                    (ca * 0.20, sa * 0.20, 0.72),
                    (ca * 0.56, sa * 0.56, 0.28),
                    (ca * (r_len * 0.85), sa * (r_len * 0.85), 0.10),
                    (ca * r_len, sa * r_len, 0.02),
                ],
                radii=[0.18, 0.14, 0.09, 0.035],
                segments=7,
                subsurf=1,
                mat=m_bark,
                sharp_angle_deg=50.0,
                name=f"PineRoot_{ri}",
            )
        )

    # 3. 4 Sweeping Crooked Mountain Pine Boughs + Horizontal Layered Needle Canopy Pads
    bough_specs = [
        # (start_pt, mid_pt, end_pt, pad_scale, yaw, tilt_xy, seed)
        (
            (0.18, 0.12, 2.75),
            (1.15, 0.65, 3.05),
            (2.05, 0.92, 3.22),
            (1.65, 1.25, 0.44),
            0.38, (0.04, -0.06), Vector((1.2, 3.4, 0.8)),
        ),
        (
            (-0.02, 0.16, 3.65),
            (-1.05, 0.82, 3.92),
            (-1.92, 1.18, 4.10),
            (1.58, 1.18, 0.42),
            2.45, (-0.05, 0.05), Vector((4.8, 1.9, 2.2)),
        ),
        (
            (-0.10, 0.02, 4.45),
            (0.42, -1.05, 4.76),
            (0.85, -1.78, 4.92),
            (1.52, 1.15, 0.40),
            -1.15, (0.06, 0.04), Vector((7.1, 5.3, 1.4)),
        ),
        (
            (-0.04, -0.04, 5.20),
            (-0.78, -0.68, 5.48),
            (-1.32, -0.95, 5.65),
            (1.38, 1.08, 0.38),
            -2.40, (-0.04, -0.05), Vector((2.9, 8.2, 3.7)),
        ),
    ]

    for bi, (p0, p1, p2, pad_s, yaw, tilt, seed) in enumerate(bough_specs):
        parts.append(
            build_tube_along_spine(
                [p0, p1, p2],
                radii=[0.13, 0.09, 0.045],
                segments=7,
                subsurf=1,
                mat=m_bark,
                sharp_angle_deg=50.0,
                name=f"PineBough_{bi}",
            )
        )
        # Main outer sweeping needle pad
        parts.extend(
            _build_pine_bough_pad(
                center=(p2[0], p2[1], p2[2] + 0.14),
                scale_xyz=pad_s,
                yaw=yaw,
                tilt_xy=tilt,
                mat_dark=m_fol_dark,
                mat_light=m_fol_light,
                seed_vec=seed,
                name_prefix=f"PinePadMain_{bi}",
            )
        )
        # Secondary stepped inner pad along the bough for lush overlapping pine depth
        parts.extend(
            _build_pine_bough_pad(
                center=(p1[0] * 0.92, p1[1] * 0.92, p1[2] + 0.24),
                scale_xyz=(pad_s[0] * 0.72, pad_s[1] * 0.70, pad_s[2] * 0.85),
                yaw=yaw + 0.7,
                tilt_xy=(-tilt[0], tilt[1]),
                mat_dark=m_fol_dark,
                mat_light=m_fol_light,
                seed_vec=seed + Vector((3.1, 1.7, 0.5)),
                name_prefix=f"PinePadMid_{bi}",
            )
        )

    # 4. Sculpted Sweeping Crown Apex Canopy reaching Z ~ 6.80m!
    parts.extend(
        _build_pine_bough_pad(
            center=(0.12, -0.04, 6.26),
            scale_xyz=(1.55, 1.32, 0.56),
            yaw=0.25,
            tilt_xy=(0.03, -0.04),
            mat_dark=m_fol_dark,
            mat_light=m_fol_light,
            seed_vec=Vector((9.3, 2.7, 4.1)),
            name_prefix="PineCrownUpper",
        )
    )
    parts.extend(
        _build_pine_bough_pad(
            center=(0.24, 0.06, 6.62),
            scale_xyz=(0.95, 0.82, 0.36),
            yaw=1.05,
            tilt_xy=(-0.03, 0.03),
            mat_dark=m_fol_dark,
            mat_light=m_fol_light,
            seed_vec=Vector((6.4, 7.1, 2.9)),
            name_prefix="PineCrownTip",
        )
    )

    final_obj = join_parts(parts, "SM_StylizedTree")
    export_obj(final_obj, "SM_StylizedTree", shift_min_z=True, smart_uv=True, preserve_shading=True)


# ============================================================================
# 8b. SM_IslandRock.glb — Stratified Dark Basalt Crag Boulder + Top Moss Cap
#     (~2.8m wide, min_z = 0, Material slots: M_RockBase, M_RockMoss)
# ============================================================================

def _build_basalt_slab(loc, scale_xyz, rot, seed_vec, mat, subsurf=2, name="BasaltSlab"):
    def basalt_disp(co, normal):
        # Angular fractured basalt ledges + stepped horizontal strata shelves
        p = co * 1.65 + seed_vec
        n1 = noise.fractal(p, 0.85, 2.2, 2)
        ridged = 1.0 - abs(n1)
        strata = math.sin(co.z * 7.5 + seed_vec.z) * 0.085
        # Quantize slightly for crisp fractured dark-fantasy basalt faces
        disp = (ridged * 0.24 - 0.08) + strata
        out = co + normal * disp
        if out.z < -0.52:
            out.z = -0.52 + (out.z + 0.52) * 0.15
        return out

    return add_part(
        "cube",
        location=loc,
        rotation=rot,
        scale=scale_xyz,
        mat=mat,
        subsurf=subsurf,
        displace_fn=basalt_disp,
        smooth=True,
        sharp_angle_deg=34.0,
        name=name,
    )


def build_island_rock():
    clear_scene()

    m_rock = make_mat("M_RockBase", (0.16, 0.17, 0.20, 1.0), roughness=0.88)
    m_moss = make_mat("M_RockMoss", (0.15, 0.30, 0.15, 1.0), roughness=0.82)

    parts = [
        # Primary fractured dark basalt crag monolith (~2.8m total width with flanking outcrops)
        _build_basalt_slab(
            loc=(0.0, 0.0, 0.72),
            scale_xyz=(1.95, 1.62, 1.48),
            rot=(0.06, -0.09, 0.28),
            seed_vec=Vector((2.4, 5.1, 1.7)),
            mat=m_rock,
            subsurf=3,
            name="BasaltCragMain",
        ),
        # Stepped flanking crag buttress (+X / +Y)
        _build_basalt_slab(
            loc=(0.94, 0.42, 0.46),
            scale_xyz=(1.12, 0.96, 0.94),
            rot=(-0.08, 0.12, -0.42),
            seed_vec=Vector((7.8, 2.1, 4.9)),
            mat=m_rock,
            subsurf=2,
            name="BasaltCragRight",
        ),
        # Low fractured scree shoulder (-X / -Y)
        _build_basalt_slab(
            loc=(-0.86, -0.34, 0.34),
            scale_xyz=(0.98, 0.88, 0.68),
            rot=(0.08, -0.07, 0.65),
            seed_vec=Vector((4.1, 8.6, 2.8)),
            mat=m_rock,
            subsurf=2,
            name="BasaltCragLeft",
        ),
    ]

    # Natural draping moss cap clinging to the upper weathered basalt shelves
    def moss_disp(seed_v):
        def _fn(co, normal):
            n = noise.fractal(co * 2.4 + seed_v, 0.9, 2.0, 2)
            out = co.copy()
            if out.z < 0.0:
                out.z *= 0.35
            return out + normal * (n * 0.14)
        return _fn

    parts.append(
        add_part(
            "ico",
            location=(-0.08, 0.04, 1.38),
            rotation=(0.08, -0.14, 0.25),
            scale=(0.82, 0.68, 0.19),
            segments=2,
            mat=m_moss,
            displace_fn=moss_disp(Vector((3.2, 6.4, 1.1))),
            smooth=True,
            name="BasaltMossCapMain",
        )
    )
    parts.append(
        add_part(
            "ico",
            location=(0.90, 0.38, 0.90),
            rotation=(-0.06, 0.14, -0.35),
            scale=(0.50, 0.42, 0.14),
            segments=2,
            mat=m_moss,
            displace_fn=moss_disp(Vector((8.5, 1.9, 5.3))),
            smooth=True,
            name="BasaltMossCapSide",
        )
    )

    final_obj = join_parts(parts, "SM_IslandRock")
    export_obj(final_obj, "SM_IslandRock", shift_min_z=True, smart_uv=True, preserve_shading=True)


# ============================================================================
# Visual Verification Preview Renderer (Saves Saved/Screenshots/Blender_Wukong_Preview.png)
# ============================================================================

def render_wukong_preview():
    """Import all freshly exported Wukong meshes into a crisp 2-panel studio + world preview collage."""
    clear_scene()
    scene = bpy.context.scene
    scene.render.engine = "BLENDER_EEVEE_NEXT" if "BLENDER_EEVEE_NEXT" in bpy.types.RenderSettings.bl_rna.properties["engine"].enum_items.keys() else "CYCLES"
    if scene.render.engine == "CYCLES":
        scene.cycles.samples = 24
        scene.cycles.use_denoising = True
    scene.render.resolution_x = 1280
    scene.render.resolution_y = 720
    scene.render.image_settings.file_format = "PNG"

    # Atmospheric moody dusk sky lighting
    world = bpy.data.worlds.new("WukongPreviewWorld")
    scene.world = world
    world.use_nodes = True
    bg = world.node_tree.nodes.get("Background")
    if bg:
        bg.inputs["Color"].default_value = (0.09, 0.11, 0.15, 1.0)
        bg.inputs["Strength"].default_value = 0.85

    def add_sun(name, rot_deg, energy, color):
        ld = bpy.data.lights.new(name=name, type="SUN")
        ld.energy = energy
        ld.color = color
        lo = bpy.data.objects.new(name, ld)
        bpy.context.collection.objects.link(lo)
        lo.rotation_euler = tuple(math.radians(a) for a in rot_deg)
        return lo

    add_sun("KeySun", (48, 12, -38), 3.6, (1.0, 0.86, 0.68))
    add_sun("RimSun", (35, -20, 140), 1.4, (0.55, 0.72, 1.0))

    def import_glb(fname, loc=(0, 0, 0), rot_deg=(0, 0, 0), scale=(1, 1, 1)):
        before = set(bpy.data.objects)
        bpy.ops.import_scene.gltf(filepath=os.path.join(OUT_DIR, fname))
        added = [o for o in bpy.data.objects if o not in before]
        # Create parent empty so we position cleanly
        root = bpy.data.objects.new(fname + "_Root", None)
        bpy.context.collection.objects.link(root)
        for o in added:
            if o.parent is None:
                o.parent = root
        root.location = loc
        root.rotation_euler = tuple(math.radians(a) for a in rot_deg)
        root.scale = scale
        return root

    # --- Showcase 1: Hero Props Lineup (Portal Arch + Rune Ring, Closed & Open Chest, Pine, Rock, Bolt) ---
    # Ground matte stage
    m_ground = make_mat("M_StageFloor", (0.14, 0.15, 0.17, 1.0), roughness=0.88)
    add_part("cube", (0.0, 0.0, -0.15), scale=(26.0, 26.0, 0.30), mat=m_ground, name="ShowcaseFloor")

    # Mythic Portal Arch + Rune Ring mounted cleanly inside opening at Z = 3.0m
    import_glb("SM_BossPortalArch.glb", loc=(0.0, 0.0, 0.0))
    import_glb("SM_PortalRuneRing.glb", loc=(0.0, 0.0, 3.05))

    # Closed Chest (front left)
    hx, hy, hz = CHEST_LID_MOUNT_OFFSET_M
    import_glb("SM_LootChest_Base.glb", loc=(3.8, -2.0, 0.0))
    import_glb("SM_LootChest_Lid.glb", loc=(3.8 + hx, -2.0 + hy, hz))

    # Open Chest rotated 108 deg backward! (In Blender right-handed Y rotation, -108 deg lifts +X up!)
    import_glb("SM_LootChest_Base.glb", loc=(3.8, -0.3, 0.0))
    import_glb("SM_LootChest_Lid.glb", loc=(3.8 + hx, -0.3 + hy, hz), rot_deg=(0.0, -108.0, 0.0))

    # Projectile Bolt floating prominently (2.2x preview scale so fins read clearly)
    import_glb("SM_VfxProjectileBolt.glb", loc=(4.2, 1.4, 1.55), rot_deg=(0.0, -12.0, 22.0), scale=(2.2, 2.2, 2.2))

    # Gnarled Ancient Mountain Pine + Basalt Crag Boulder flanking right
    import_glb("SM_StylizedTree.glb", loc=(-1.2, 6.2, 0.0))
    import_glb("SM_IslandRock.glb", loc=(2.4, 4.6, 0.0))

    # Camera framed on hero lineup
    cam_data = bpy.data.cameras.new("PreviewCam")
    cam_data.lens = 36.0
    cam_obj = bpy.data.objects.new("PreviewCam", cam_data)
    bpy.context.collection.objects.link(cam_obj)
    cam_obj.location = Vector((12.8, -5.8, 5.2))
    direction = Vector((0.8, 1.2, 2.8)) - cam_obj.location
    cam_obj.rotation_euler = direction.to_track_quat("-Z", "Y").to_euler()
    scene.camera = cam_obj

    props_preview_path = os.path.join(PREVIEW_DIR, "Blender_Wukong_Preview.png")
    scene.render.filepath = props_preview_path
    bpy.ops.render.render(write_still=True)
    print(f"[WukongAssets] Rendered props hero preview -> {props_preview_path}")

    # --- Showcase 2: World Terrain + Distant Karst Peaks + Boss Arena Overview ---
    clear_scene()
    scene = bpy.context.scene
    scene.render.engine = "BLENDER_EEVEE_NEXT" if "BLENDER_EEVEE_NEXT" in bpy.types.RenderSettings.bl_rna.properties["engine"].enum_items.keys() else "CYCLES"
    if scene.render.engine == "CYCLES":
        scene.cycles.samples = 16
        scene.cycles.use_denoising = True
    scene.render.resolution_x = 1280
    scene.render.resolution_y = 720
    scene.render.image_settings.file_format = "PNG"

    world = bpy.data.worlds.new("WukongWorldOverview")
    scene.world = world
    world.use_nodes = True
    bg = world.node_tree.nodes.get("Background")
    if bg:
        bg.inputs["Color"].default_value = (0.14, 0.18, 0.24, 1.0)
        bg.inputs["Strength"].default_value = 0.95

    add_sun("WorldSun", (42, 18, -52), 3.8, (1.0, 0.88, 0.72))

    # Ocean plane at Z = -5.5m so cliffs plunge into water
    m_ocean = make_mat("M_PreviewOcean", (0.04, 0.11, 0.16, 1.0), roughness=0.22, metallic=0.1)
    add_part("cube", (100.0, 0.0, -6.0), scale=(1200.0, 1200.0, 1.0), mat=m_ocean, name="OceanPlane")

    import_glb("SM_StageTerrain.glb", loc=(0.0, 0.0, 0.0))
    import_glb("SM_DistantIslands.glb", loc=(0.0, 0.0, 0.0))
    import_glb("SM_BossTerrain.glb", loc=(780.0, 0.0, 0.0))

    cam_data2 = bpy.data.cameras.new("WorldCam")
    cam_data2.lens = 28.0
    cam_data2.clip_end = 2500.0
    cam_obj2 = bpy.data.objects.new("WorldCam", cam_data2)
    bpy.context.collection.objects.link(cam_obj2)
    cam_obj2.location = Vector((-185.0, -210.0, 145.0))
    dir2 = Vector((45.0, 5.0, 4.0)) - cam_obj2.location
    cam_obj2.rotation_euler = dir2.to_track_quat("-Z", "Y").to_euler()
    scene.camera = cam_obj2

    world_preview_path = os.path.join(PREVIEW_DIR, "Blender_Wukong_WorldOverview.png")
    scene.render.filepath = world_preview_path
    bpy.ops.render.render(write_still=True)
    print(f"[WukongAssets] Rendered world terrain overview -> {world_preview_path}")


# ============================================================================
# Main Entrypoint
# ============================================================================

def build_all(render_previews=True):
    EXPORT_STATS.clear()
    build_stage_terrain()
    build_distant_islands()
    build_boss_terrain()
    build_boss_portal_arch()
    build_portal_rune_ring()
    build_loot_chest_base()
    build_loot_chest_lid()
    build_vfx_projectile_bolt()
    build_stylized_tree()
    build_island_rock()

    print("\n================ WUKONG ASSET EXPORT SUMMARY ================")
    for st in EXPORT_STATS:
        b = st["bounds"]
        print(
            f"  {st['name']:24s} | {st['size_kb']:6.1f} KB | {st['tris']:6d} tris | "
            f"X=[{b[0]:6.2f},{b[1]:6.2f}] Y=[{b[2]:6.2f},{b[3]:6.2f}] Z=[{b[4]:6.2f},{b[5]:6.2f}] | "
            f"{st['mats']}"
        )
    print(
        f"\n  [CHEST HINGE CONTRACT] Mount SM_LootChest_Lid relative to SM_LootChest_Base at:\n"
        f"    Meters : ({CHEST_LID_MOUNT_OFFSET_M[0]:.2f}m, {CHEST_LID_MOUNT_OFFSET_M[1]:.2f}m, {CHEST_LID_MOUNT_OFFSET_M[2]:.2f}m)\n"
        f"    UE5 UU : FVector({CHEST_LID_MOUNT_OFFSET_M[0]*100:.1f}f, {CHEST_LID_MOUNT_OFFSET_M[1]*100:.1f}f, {CHEST_LID_MOUNT_OFFSET_M[2]*100:.1f}f)\n"
        f"    Lid front faces +X; hinge runs along Y at local (0,0,0)."
    )
    print("=============================================================\n")

    if render_previews:
        render_wukong_preview()


if __name__ == "__main__":
    build_all(render_previews=False)
