"""
Dark-Mythic Creature & Articulated Rig Asset Generator for Duck (UE 5.9).

Builds and exports 14 high-detail stylized dark-mythic .glb meshes into
AssetsStaging/Meshes/ (+X forward, Z-up, meters -> Unreal cm, Smart UV projected):

PART 1 — Articulated Hero Duck:
  1. SM_DuckHero.glb           (torso + head + armor + tail + pauldrons, NO static feet/wings, shift_min_z=False)
  2. SM_DuckHero_FootL.glb     (pivot at hip (0,0,0), extends to Z=-0.26m, +Y = Blender Left / UE -Y)
  3. SM_DuckHero_FootR.glb     (pivot at hip (0,0,0), extends to Z=-0.26m, -Y = Blender Right / UE +Y)
  4. SM_DuckHero_WingL.glb     (pivot at shoulder (0,0,0), +Y = Blender Left / UE -Y)
  5. SM_DuckHero_WingR.glb     (pivot at shoulder (0,0,0), -Y = Blender Right / UE +Y)

PART 2 — Four Dark-Mythic Fantasy Monsters (3,500-6,500 tris each) + Articulated Parts:
  6. SM_EnemySwarmer.glb       (Rift Stalker — cinder-bone oni-mantis predator)
  7. SM_Swarmer_ClawL.glb      (mantis-scythe forelimb, pivot at shoulder (0,0,0))
  8. SM_Swarmer_ClawR.glb      (mantis-scythe forelimb, pivot at shoulder (0,0,0))
  9. SM_EnemySpitter.glb       (Jade Seraph — floating celestial venom-wyrm)
 10. SM_Spitter_WingL.glb      (crescent spirit-jade wing fan, pivot at dorsal spine (0,0,0))
 11. SM_Spitter_WingR.glb      (crescent spirit-jade wing fan, pivot at dorsal spine (0,0,0))
 12. SM_EnemyCharger.glb       (Obsidian Behemoth — molten bull-demon juggernaut)
 13. SM_Charger_Halo.glb       (antique-bronze war-wheel halo, R=1.05m, YZ plane facing +X)
 14. SM_EnemyWeaver.glb        (Void Oracle — levitating celestial bell-wraith)
 15. SM_Weaver_RingOuter.glb   (carved gold & violet eclipse ring, R=1.15m, YZ plane)
 16. SM_Weaver_RingInner.glb   (counter-rotating astrolabe ring, R=0.78m, YZ plane)

PART 3 — Sculpted Elite Halo Crown:
 17. SM_EliteHaloCrown.glb     (jagged antique-gold & ember crown, R=0.55m, XY plane)
"""

import math
import os
import bpy
import bmesh
from mathutils import Vector, Euler, Matrix, noise

PROJECT_ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
OUT_DIR = os.path.join(PROJECT_ROOT, "AssetsStaging", "Meshes")
os.makedirs(OUT_DIR, exist_ok=True)

EXPORT_REPORT = []
MOUNT_OFFSETS = {}


# ---------------------------------------------------------------------------
# Core Scene, Material & Sculpting Utilities
# ---------------------------------------------------------------------------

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
    coat_roughness=0.10,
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
                ang = e.calc_face_angle(0.0)
                e.smooth = ang < thresh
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
    """Sweep an asymmetric 6-point weapon/claw/wing-blade cross-section along a 3D curve."""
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
        # Asymmetric diamond-blade: sharp cutting edge (+side), fuller spine (-side)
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


def build_feather(
    location,
    rotation,
    length=0.35,
    width=0.10,
    thickness=0.025,
    curve=0.05,
    mat=None,
    subsurf=0,
    name="Feather",
):
    rings = []
    profile = [
        (0.00, 0.30, 0.70, 0.00),
        (0.24, 0.88, 1.00, curve * 0.35),
        (0.56, 1.00, 0.82, curve * 0.75),
        (0.84, 0.68, 0.50, curve * 0.95),
        (1.00, 0.12, 0.18, curve * 1.00),
    ]
    for t, w_mul, h_mul, z_off in profile:
        x = t * length
        w = 0.5 * width * w_mul
        h = 0.5 * thickness * h_mul
        rings.append([
            (x, 0.0, z_off + h),
            (x, w * 0.65, z_off + h * 0.45),
            (x, w, z_off),
            (x, 0.0, z_off - h * 0.75),
            (x, -w, z_off),
            (x, -w * 0.65, z_off + h * 0.45),
        ])
    return build_loft(
        rings,
        name=name,
        mat=mat,
        cap_start=True,
        cap_end=True,
        subsurf=subsurf,
        location=location,
        rotation=rotation,
        sharp_angle_deg=45.0,
    )


def build_organic_blob(
    center,
    radii,
    mat,
    subsurf=2,
    noise_scale=2.2,
    noise_amp=0.16,
    ridged=False,
    seed=(1.3, 2.7, 4.1),
    rotation=(0, 0, 0),
    sharp_angle_deg=None,
    name="OrganicBlob",
):
    seed_v = Vector(seed)
    rx, ry, rz = radii

    def disp(co, normal):
        p = Vector((co.x / max(rx, 1e-4), co.y / max(ry, 1e-4), co.z / max(rz, 1e-4)))
        sp = p * noise_scale + seed_v
        if ridged:
            n_val = 1.0 - abs(noise.noise(sp))
            val = (n_val ** 1.7) * 1.8 - 0.7 + noise.noise(sp * 2.2) * 0.30
        else:
            val = noise.fractal(sp, 0.9, 2.1, 3)
        return co + normal * (val * noise_amp * min(rx, ry, rz))

    return add_part(
        "cube",
        location=center,
        rotation=rotation,
        scale=(rx * 1.65, ry * 1.65, rz * 1.65),
        mat=mat,
        subsurf=subsurf,
        displace_fn=disp,
        smooth=True,
        sharp_angle_deg=sharp_angle_deg,
        name=name,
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


def build_carved_ring(
    radius,
    thick_normal,
    width_radial,
    segments=36,
    plane="YZ",
    notches=0,
    notch_depth=0.0,
    mat=None,
    name="CarvedRing",
):
    """Build a beveled 8-point octagonal-profile ritual ring centered at (0,0,0)."""
    bm = bmesh.new()
    rings = []
    # Stepped chamfered cross-section in (dr, dn)
    profile = [
        (-0.50, -0.30),
        (-0.32, -0.50),
        (0.32, -0.50),
        (0.50, -0.30),
        (0.50, 0.30),
        (0.32, 0.50),
        (-0.32, 0.50),
        (-0.50, 0.30),
    ]
    for s in range(segments):
        a = 2.0 * math.pi * s / segments
        ca = math.cos(a)
        sa = math.sin(a)
        r_mod = radius
        if notches > 0 and notch_depth != 0.0:
            r_mod += notch_depth * math.cos(notches * a)
        ring = []
        for pr, pn in profile:
            rr = r_mod + pr * width_radial
            nn = pn * thick_normal
            if plane == "YZ":
                pt = Vector((nn, ca * rr, sa * rr))
            else:  # XY
                pt = Vector((ca * rr, sa * rr, nn))
            ring.append(bm.verts.new(pt))
        rings.append(ring)

    p_len = len(profile)
    for s in range(segments):
        ns = (s + 1) % segments
        r0 = rings[s]
        r1 = rings[ns]
        for i in range(p_len):
            ni = (i + 1) % p_len
            bm.faces.new((r0[i], r1[i], r1[ni], r0[ni]))

    return create_mesh_from_bmesh(
        bm,
        name=name,
        mat=mat,
        smooth=True,
        sharp_angle_deg=35.0,
    )


def join_and_export(parts, asset_name, shift_min_z=True, target_min_z=None):
    """Join parts, apply transforms, optional Z-shift, Smart UV unwrap, and export .glb."""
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

    # Smart UV unwrap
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
    size_kb = os.path.getsize(out_path) / 1024.0 if os.path.exists(out_path) else 0.0

    info = {
        "name": asset_name,
        "tris": tri_count,
        "polys": poly_count,
        "bmin": bmin,
        "bmax": bmax,
        "dims": dims,
        "materials": mat_names,
        "z_delta": z_delta,
        "size_kb": size_kb,
        "path": out_path,
    }
    EXPORT_REPORT.append(info)
    print(
        f"[WukongAssets] {asset_name}.glb | {tri_count:5d} tris | {size_kb:6.1f} KB | "
        f"dims=({dims[0]:.2f}, {dims[1]:.2f}, {dims[2]:.2f})m | "
        f"Z=[{bmin[2]:.3f}, {bmax[2]:.3f}] | mats={mat_names}"
    )
    return info


def record_mount(key, blender_xyz, note=""):
    """Record mount offset in Blender (m) and Unreal Engine (UU = m*100, UE Y = -Blender Y)."""
    bx, by, bz = blender_xyz
    ue_x = round(bx * 100.0, 2)
    ue_y = round(-by * 100.0, 2)
    ue_z = round(bz * 100.0, 2)
    MOUNT_OFFSETS[key] = {
        "blender_m": (round(bx, 4), round(by, 4), round(bz, 4)),
        "ue_uu": (ue_x, ue_y, ue_z),
        "note": note,
    }


# ===========================================================================
# PART 1: ARTICULATED HERO DUCK (SM_DuckHero + FootL/R + WingL/R)
# ===========================================================================

def _hero_materials():
    return {
        "feather": make_mat("M_FeatherYellow", (0.98, 0.76, 0.14, 1.0), roughness=0.52, specular=0.35),
        "cream": make_mat("M_FeatherCream", (1.0, 0.90, 0.56, 1.0), roughness=0.56, specular=0.30),
        "beak": make_mat("M_BeakOrange", (0.96, 0.38, 0.05, 1.0), roughness=0.28, coat=0.35, coat_roughness=0.18),
        "band": make_mat(
            "M_HeroBand",
            (0.09, 0.52, 0.96, 1.0),
            roughness=0.45,
            emission=(0.06, 0.45, 0.95, 1.0),
            emission_strength=0.45,
        ),
        "rune": make_mat(
            "M_HeroRune",
            (0.22, 0.88, 1.0, 1.0),
            roughness=0.15,
            emission=(0.18, 0.85, 1.0, 1.0),
            emission_strength=3.6,
        ),
        "eye": make_mat("M_EyeDark", (0.02, 0.03, 0.05, 1.0), roughness=0.05, coat=1.0, coat_roughness=0.02),
        "catch": make_mat(
            "M_EyeCatchlight",
            (0.96, 0.98, 1.0, 1.0),
            roughness=0.10,
            emission=(0.95, 0.98, 1.0, 1.0),
            emission_strength=0.85,
        ),
        "armor": make_mat("M_HeroArmor", (0.18, 0.23, 0.32, 1.0), roughness=0.28, metallic=0.78, coat=0.20),
        "gold": make_mat("M_HeroGold", (0.94, 0.72, 0.22, 1.0), roughness=0.22, metallic=0.88),
        "leather": make_mat("M_HeroLeather", (0.22, 0.13, 0.08, 1.0), roughness=0.65),
    }


def build_duck_hero_articulated():
    # --- 1A. Main Hero Body (WITHOUT static feet & wings; min_z >= 0.24m, shift_min_z=False) ---
    clear_scene()
    M = _hero_materials()
    parts = []

    # Anatomical Torso + Curved Neck (bottom cleanly at Z=0.255m, height ~1.36m)
    body_rings = [
        make_ellipse_ring((-0.02, 0.0, 0.255), 0.16, 0.15, segments=12),
        make_ellipse_ring((-0.04, 0.0, 0.355), 0.33, 0.31, segments=12),
        make_ellipse_ring((-0.06, 0.0, 0.485), 0.42, 0.36, segments=12),
        make_ellipse_ring((-0.03, 0.0, 0.615), 0.40, 0.34, segments=12),
        make_ellipse_ring((0.06, 0.0, 0.735), 0.28, 0.26, segments=12),
        make_ellipse_ring((0.12, 0.0, 0.855), 0.20, 0.19, segments=12),
        make_ellipse_ring((0.14, 0.0, 0.975), 0.17, 0.17, segments=12),
    ]
    parts.append(build_loft(body_rings, name="HeroTorsoNeck", mat=M["feather"], subsurf=1))

    # Sculpted rump / tail base
    rump_rings = [
        make_ellipse_ring((-0.14, 0.0, 0.50), 0.22, 0.28, segments=10, tilt_y=math.radians(90)),
        make_ellipse_ring((-0.30, 0.0, 0.54), 0.17, 0.21, segments=10, tilt_y=math.radians(90)),
        make_ellipse_ring((-0.44, 0.0, 0.60), 0.08, 0.10, segments=10, tilt_y=math.radians(90)),
    ]
    parts.append(build_loft(rump_rings, name="HeroRump", mat=M["feather"], subsurf=1))

    # Head
    head_rings = [
        make_ellipse_ring((0.14, 0.0, 0.90), 0.17, 0.17, segments=12),
        make_ellipse_ring((0.16, 0.0, 1.00), 0.27, 0.26, segments=12),
        make_ellipse_ring((0.17, 0.0, 1.11), 0.28, 0.26, segments=12),
        make_ellipse_ring((0.15, 0.0, 1.22), 0.23, 0.22, segments=12),
        make_ellipse_ring((0.13, 0.0, 1.30), 0.13, 0.13, segments=12),
    ]
    parts.append(build_loft(head_rings, name="HeroHead", mat=M["feather"], subsurf=1))

    # Expressive sculpted brow ridges
    for sy in (-1, 1):
        parts.append(
            build_tube_along_spine(
                [
                    (0.31, sy * 0.055, 1.19),
                    (0.35, sy * 0.145, 1.21),
                    (0.29, sy * 0.22, 1.18),
                ],
                radii=[0.020, 0.026, 0.016],
                segments=8,
                subsurf=0,
                mat=M["feather"],
                name=f"HeroBrow_{sy}",
            )
        )

    # Crown head-crest plume (3 layered curved feathers)
    for idx, (dx, dy, dz, rot_y, rot_z, l_mul) in enumerate([
        (0.11, 0.0, 1.30, -0.55, 0.0, 1.0),
        (0.06, 0.042, 1.28, -0.78, 0.25, 0.85),
        (0.06, -0.042, 1.28, -0.78, -0.25, 0.85),
    ]):
        parts.append(
            build_feather(
                (dx, dy, dz),
                (0.0, -math.radians(105) + rot_y, rot_z),
                length=0.22 * l_mul,
                width=0.075 * l_mul,
                thickness=0.028,
                curve=0.04,
                mat=M["feather"] if idx == 0 else M["cream"],
                subsurf=0,
                name=f"HeroCrest_{idx}",
            )
        )

    # Upper & Lower Beak + Nostrils
    upper_beak_rings = []
    for x, zb, zt, hw in [
        (0.32, 1.01, 1.12, 0.125),
        (0.42, 1.01, 1.095, 0.132),
        (0.52, 1.005, 1.065, 0.140),
        (0.60, 0.998, 1.040, 0.122),
        (0.65, 0.995, 1.018, 0.072),
    ]:
        zm = 0.5 * (zb + zt)
        upper_beak_rings.append([
            (x, 0.0, zt + 0.008),
            (x, hw * 0.72, zt - 0.006),
            (x, hw, zm),
            (x, 0.0, zb),
            (x, -hw, zm),
            (x, -hw * 0.72, zt - 0.006),
        ])
    parts.append(build_loft(upper_beak_rings, name="HeroUpperBeak", mat=M["beak"], subsurf=1))

    for sy in (-1, 1):
        parts.append(
            add_part(
                "sphere",
                (0.43, sy * 0.042, 1.088),
                scale=(0.032, 0.015, 0.013),
                rotation=(0, 0.18, sy * 0.12),
                segments=8,
                rings=6,
                mat=M["beak"],
                name=f"HeroNostril_{sy}",
            )
        )

    lower_beak_rings = []
    for x, zb, zt, hw in [
        (0.33, 0.955, 1.005, 0.102),
        (0.44, 0.952, 1.002, 0.110),
        (0.54, 0.962, 0.998, 0.100),
        (0.60, 0.975, 0.996, 0.060),
    ]:
        zm = 0.5 * (zb + zt)
        lower_beak_rings.append([
            (x, 0.0, zt),
            (x, hw * 0.75, zm + 0.006),
            (x, hw, zm),
            (x, 0.0, zb),
            (x, -hw, zm),
            (x, -hw * 0.75, zm + 0.006),
        ])
    parts.append(build_loft(lower_beak_rings, name="HeroLowerBeak", mat=M["beak"], subsurf=1))

    # Glossy Dark Eyes + Specular Catchlights
    for sy in (-1, 1):
        parts.append(
            add_part(
                "sphere",
                (0.34, sy * 0.145, 1.135),
                radius=0.056,
                segments=12,
                rings=8,
                mat=M["eye"],
                name=f"HeroEye_{sy}",
            )
        )
        parts.append(
            add_part(
                "sphere",
                (0.382, sy * 0.165, 1.158),
                radius=0.014,
                segments=8,
                rings=6,
                mat=M["catch"],
                name=f"HeroEyeDot_{sy}",
            )
        )

    # Headband + Mythic Gold Brow-Crest + Trailing Ribbons
    parts.append(
        add_part(
            "torus",
            (0.155, 0.0, 1.215),
            rotation=(0.0, math.radians(-12), 0.0),
            radius=0.212,
            depth=0.032,
            segments=20,
            minor_segments=8,
            mat=M["band"],
            name="HeroHeadband",
        )
    )
    parts.append(
        add_part(
            "cube",
            (0.375, 0.0, 1.250),
            rotation=(0.0, math.radians(-12), 0.0),
            scale=(0.036, 0.100, 0.072),
            bevel=0.010,
            bevel_segs=2,
            mat=M["gold"],
            name="HeroHeadbandFrame",
        )
    )
    # Subtle horned winglet crown finials on browplate
    for sy in (-1, 1):
        parts.append(
            build_blade_sweep(
                [
                    (0.370, sy * 0.045, 1.255),
                    (0.340, sy * 0.135, 1.285),
                    (0.285, sy * 0.195, 1.320),
                ],
                widths=[0.026, 0.022, 0.008],
                thicknesses=[0.010, 0.008, 0.004],
                normal_hint=Vector((0, 0, 1)),
                mat=M["gold"],
                name=f"HeroCrownWinglet_{sy}",
            )
        )
    parts.append(
        add_part(
            "cube",
            (0.390, 0.0, 1.253),
            rotation=(math.radians(45), math.radians(-12), 0.0),
            scale=(0.022, 0.036, 0.036),
            bevel=0.004,
            mat=M["rune"],
            name="HeroHeadbandRune",
        )
    )
    parts.append(
        add_part(
            "sphere",
            (-0.062, 0.0, 1.170),
            scale=(0.050, 0.068, 0.050),
            segments=10,
            rings=8,
            mat=M["band"],
            name="HeroBandKnot",
        )
    )
    for idx, (sy, z_drop, length) in enumerate([(1, -0.04, 0.38), (-1, -0.10, 0.31)]):
        rib_rings = []
        for s in range(6):
            t = s / 5.0
            rx = -0.075 - t * length
            ry = sy * (0.035 + 0.085 * math.sin(t * math.pi * 0.85) + 0.045 * t)
            rz = 1.165 + z_drop * t + 0.04 * math.sin(t * math.pi * 1.4)
            hw = 0.028 + 0.014 * t
            ht = 0.007
            rib_rings.append([
                (rx, ry, rz + hw),
                (rx, ry + ht, rz),
                (rx, ry, rz - hw),
                (rx, ry - ht, rz),
            ])
        parts.append(build_loft(rib_rings, name=f"HeroRibbon_{idx}", mat=M["band"], subsurf=1))

    # Storm-Fantasy Chest Cuirass, Gorget, Pauldrons & Runic Belt
    cuirass_rings = []
    for z, cx, rx, ry in [
        (0.42, 0.01, 0.36, 0.32),
        (0.54, 0.02, 0.40, 0.35),
        (0.67, 0.05, 0.34, 0.31),
    ]:
        ring = []
        for i in range(8):
            a = 2.0 * math.pi * i / 8
            keel = 1.06 if i == 0 else 1.0
            ring.append((cx + math.cos(a) * rx * keel, math.sin(a) * ry, z))
        cuirass_rings.append(ring)
    parts.append(build_loft(cuirass_rings, name="HeroCuirass", mat=M["armor"], subsurf=1, sharp_angle_deg=55.0))

    parts.append(
        add_part(
            "torus",
            (0.08, 0.0, 0.72),
            rotation=(0.0, math.radians(14), 0.0),
            radius=0.265,
            depth=0.024,
            segments=18,
            minor_segments=6,
            mat=M["gold"],
            name="HeroCollarTrim",
        )
    )
    parts.append(
        add_part(
            "cube",
            (0.395, 0.0, 0.56),
            rotation=(0.0, math.radians(-10), 0.0),
            scale=(0.045, 0.13, 0.17),
            bevel=0.012,
            bevel_segs=2,
            mat=M["gold"],
            name="HeroChestCrest",
        )
    )

    # Layered Shoulder Pauldrons + Wing Socket Clasps
    for sy in (-1, 1):
        parts.append(
            add_part(
                "sphere",
                (0.02, sy * 0.34, 0.67),
                rotation=(sy * math.radians(24), math.radians(-6), 0.0),
                scale=(0.19, 0.13, 0.145),
                segments=12,
                rings=8,
                mat=M["armor"],
                name=f"HeroPauldronTop_{sy}",
            )
        )
        parts.append(
            add_part(
                "torus",
                (0.02, sy * 0.36, 0.62),
                rotation=(sy * math.radians(28), math.radians(-6), 0.0),
                radius=0.145,
                depth=0.018,
                segments=14,
                minor_segments=6,
                mat=M["gold"],
                name=f"HeroPauldronRim_{sy}",
            )
        )
        # Wing shoulder-socket bezel at (-0.04, sy*0.32, 0.56)
        parts.append(
            add_part(
                "cylinder",
                (-0.04, sy * 0.31, 0.56),
                rotation=(math.radians(90), 0.0, 0.0),
                radius=0.068,
                depth=0.055,
                segments=12,
                bevel=0.008,
                mat=M["armor"],
                name=f"HeroWingSocket_{sy}",
            )
        )

    # Leather Belt + Runic Buckle
    parts.append(
        add_part(
            "torus",
            (-0.03, 0.0, 0.42),
            rotation=(0.0, math.radians(4), 0.0),
            scale=(1.10, 0.95, 1.0),
            radius=0.332,
            depth=0.036,
            segments=20,
            minor_segments=6,
            mat=M["leather"],
            name="HeroBelt",
        )
    )
    parts.append(
        add_part(
            "cube",
            (0.345, 0.0, 0.415),
            rotation=(0.0, math.radians(6), 0.0),
            scale=(0.055, 0.145, 0.105),
            bevel=0.014,
            bevel_segs=2,
            mat=M["gold"],
            name="HeroBeltBuckle",
        )
    )
    parts.append(
        add_part(
            "cube",
            (0.370, 0.0, 0.415),
            rotation=(math.radians(45), math.radians(6), 0.0),
            scale=(0.028, 0.052, 0.052),
            bevel=0.006,
            mat=M["rune"],
            name="HeroBeltRune",
        )
    )

    # Tail Plume (3 layered upturned feathers)
    for ti, (dy, yaw, pitch, flen) in enumerate([
        (0.0, 0.0, -0.52, 0.32),
        (0.065, 0.24, -0.40, 0.26),
        (-0.065, -0.24, -0.40, 0.26),
    ]):
        parts.append(
            build_feather(
                (-0.38, dy, 0.59),
                (0.0, math.radians(180) + pitch, yaw),
                length=flen,
                width=0.11,
                thickness=0.030,
                curve=0.05,
                mat=M["feather"] if ti == 0 else M["cream"],
                subsurf=0,
                name=f"HeroTail_{ti}",
            )
        )

    # Upper Feathered Hip-Thigh Cuffs (bottom cleanly at Z >= 0.245m, NO legs/feet!)
    for sy in (-1, 1):
        parts.append(
            add_part(
                "sphere",
                (-0.02, sy * 0.15, 0.325),
                scale=(0.115, 0.098, 0.080),
                segments=10,
                rings=6,
                mat=M["feather"],
                name=f"HeroHipThigh_{sy}",
            )
        )
        parts.append(
            add_part(
                "torus",
                (-0.02, sy * 0.15, 0.268),
                radius=0.068,
                depth=0.016,
                segments=12,
                minor_segments=6,
                mat=M["gold"],
                name=f"HeroHipCuff_{sy}",
            )
        )

    # Export WITHOUT shift_min_z so torso stays floating at Z ≈ 0.25m, overall height ~1.36m!
    join_and_export(parts, "SM_DuckHero", shift_min_z=False)

    # --- 1B. Articulated Hero Feet (FootL = +Y Left, FootR = -Y Right) ---
    foot_mount_x = -0.02
    foot_mount_y = 0.15
    foot_mount_z = 0.26

    for side_tag, sy in [("L", 1), ("R", -1)]:
        clear_scene()
        M = _hero_materials()
        fparts = []

        # Upper hip ball cap centered at pivot (0, 0, 0) so stride swing never gaps
        fparts.append(
            add_part(
                "sphere",
                (0.0, 0.0, 0.0),
                scale=(0.062, 0.058, 0.062),
                segments=10,
                rings=6,
                mat=M["feather"],
                name=f"FootHipBall_{side_tag}",
            )
        )
        # Tapered orange duck leg shank from hip (0,0,0) down to ankle (0.025, 0, -0.225)
        fparts.append(
            build_tube_along_spine(
                [
                    (0.0, 0.0, 0.01),
                    (0.005, 0.0, -0.10),
                    (0.020, 0.0, -0.225),
                ],
                radii=[0.052, 0.040, 0.044],
                segments=10,
                subsurf=1,
                mat=M["beak"],
                name=f"FootShank_{side_tag}",
            )
        )
        # Sculpted armored shin-greave wrapping front & sides of shin
        greave_rings = [
            make_ellipse_ring((0.012, 0.0, -0.055), 0.064, 0.054, segments=10, keel_x=0.22),
            make_ellipse_ring((0.018, 0.0, -0.120), 0.062, 0.052, segments=10, keel_x=0.28),
            make_ellipse_ring((0.024, 0.0, -0.195), 0.056, 0.048, segments=10, keel_x=0.18),
        ]
        fparts.append(build_loft(greave_rings, name=f"FootGreave_{side_tag}", mat=M["armor"], subsurf=0, sharp_angle_deg=42.0))

        # Gold knee-plate crest + ankle-band bronze trim + leather strap
        fparts.append(
            add_part(
                "cube",
                (0.068, 0.0, -0.060),
                rotation=(0.0, math.radians(-14), 0.0),
                scale=(0.032, 0.066, 0.062),
                bevel=0.009,
                bevel_segs=2,
                mat=M["gold"],
                name=f"FootKneePlate_{side_tag}",
            )
        )
        fparts.append(
            add_part(
                "torus",
                (0.020, 0.0, -0.195),
                radius=0.052,
                depth=0.012,
                segments=14,
                minor_segments=6,
                mat=M["gold"],
                name=f"FootAnkleRing_{side_tag}",
            )
        )
        fparts.append(
            add_part(
                "torus",
                (0.014, 0.0, -0.125),
                radius=0.055,
                depth=0.010,
                segments=12,
                minor_segments=6,
                mat=M["leather"],
                name=f"FootStrap_{side_tag}",
            )
        )

        # Sculpted Webbed Duck Foot extending forward +X with slight natural outward splay
        splay_y = sy * 0.018
        fparts.append(
            build_loft(
                [
                    make_ellipse_ring((-0.025, 0.0, -0.226), 0.036, 0.054, segments=8, tilt_y=math.radians(90)),
                    make_ellipse_ring((0.085, splay_y * 0.5, -0.236), 0.028, 0.104, segments=8, tilt_y=math.radians(90)),
                    make_ellipse_ring((0.205, splay_y, -0.244), 0.016, 0.124, segments=8, tilt_y=math.radians(90)),
                ],
                name=f"FootWebPad_{side_tag}",
                mat=M["beak"],
                subsurf=1,
            )
        )
        # 3 sculpted toes + armored bronze toe-claws
        for ti, toe_ang in enumerate((-0.30, 0.0, 0.30)):
            ang = toe_ang + sy * 0.06
            tx = 0.04 + math.cos(ang) * 0.195
            ty = math.sin(ang) * 0.195
            fparts.append(
                build_tube_along_spine(
                    [
                        (0.015, 0.0, -0.222),
                        (0.5 * (0.015 + tx), 0.5 * ty, -0.232),
                        (tx, ty, -0.244),
                    ],
                    radii=[0.028, 0.022, 0.013],
                    segments=8,
                    subsurf=0,
                    mat=M["beak"],
                    name=f"FootToe_{side_tag}_{ti}",
                )
            )
            fparts.append(
                add_part(
                    "cone",
                    (tx + math.cos(ang) * 0.022, ty + math.sin(ang) * 0.022, -0.247),
                    rotation=(0.0, math.radians(102), ang),
                    radius=0.013,
                    radius2=0.002,
                    depth=0.036,
                    segments=6,
                    mat=M["gold"],
                    name=f"FootClaw_{side_tag}_{ti}",
                )
            )

        # Normalize sole so lowest vertex sits at EXACTLY Z = -0.260m (sole touches Z=0 when mounted at Z=0.26m)
        info = join_and_export(fparts, f"SM_DuckHero_Foot{side_tag}", shift_min_z=False, target_min_z=-foot_mount_z)
        record_mount(
            f"SM_DuckHero_Foot{side_tag}",
            (foot_mount_x, sy * foot_mount_y, foot_mount_z),
            f"Hip pivot at local (0,0,0); sole at local Z={info['bmin'][2]:.3f}m -> touches Z=0 at rest",
        )

    # --- 1C. Articulated Hero Wings (WingL = +Y Left, WingR = -Y Right) ---
    wing_mount_x = -0.04
    wing_mount_y = 0.32
    wing_mount_z = 0.56

    for side_tag, sy in [("L", 1), ("R", -1)]:
        clear_scene()
        M = _hero_materials()
        wparts = []

        # Sculpted feathered shoulder covert anchored at pivot (0, 0, 0)
        wparts.append(
            build_tube_along_spine(
                [
                    (0.00, 0.00, 0.00),
                    (-0.04, sy * 0.11, -0.02),
                    (-0.14, sy * 0.21, -0.05),
                    (-0.24, sy * 0.26, -0.08),
                ],
                radii=[(0.070, 0.095), (0.062, 0.088), (0.048, 0.068), (0.028, 0.040)],
                segments=10,
                subsurf=1,
                mat=M["feather"],
                name=f"WingArm_{side_tag}",
            )
        )
        # Armored wing-bracer plate hugging leading edge
        wparts.append(
            build_blade_sweep(
                [
                    (0.04, sy * 0.02, 0.04),
                    (0.01, sy * 0.13, 0.01),
                    (-0.09, sy * 0.24, -0.03),
                    (-0.20, sy * 0.30, -0.06),
                ],
                widths=[0.070, 0.082, 0.065, 0.026],
                thicknesses=[0.024, 0.022, 0.016, 0.008],
                normal_hint=Vector((0, sy, 0.5)),
                mat=M["armor"],
                sharp_angle_deg=40.0,
                name=f"WingBracer_{side_tag}",
            )
        )
        # Bronze/gold leading-edge trim & wing-spur clasp
        wparts.append(
            build_tube_along_spine(
                [
                    (0.06, sy * 0.02, 0.05),
                    (0.03, sy * 0.14, 0.02),
                    (-0.07, sy * 0.26, -0.02),
                    (-0.19, sy * 0.33, -0.05),
                ],
                radii=[0.016, 0.018, 0.015, 0.007],
                segments=8,
                subsurf=0,
                mat=M["gold"],
                name=f"WingGoldTrim_{side_tag}",
            )
        )
        wparts.append(
            add_part(
                "cube",
                (0.01, sy * 0.10, 0.02),
                rotation=(sy * math.radians(18), math.radians(-12), -sy * math.radians(24)),
                scale=(0.055, 0.032, 0.070),
                bevel=0.008,
                mat=M["gold"],
                name=f"WingClasp_{side_tag}",
            )
        )

        # 5 Fanned Sculpted Flight Feathers sweeping outward ±Y and back -X
        feather_specs = [
            # (dx, dy_mag, dz, pitch_deg, yaw_deg, flen, fw, mat_key)
            (-0.03, 0.10, 0.02, 4, -34, 0.42, 0.115, "feather"),
            (-0.07, 0.14, -0.02, 12, -40, 0.44, 0.112, "feather"),
            (-0.11, 0.17, -0.06, 20, -45, 0.40, 0.105, "feather"),
            (-0.14, 0.15, -0.09, 28, -32, 0.34, 0.096, "cream"),
            (-0.16, 0.11, -0.12, 34, -22, 0.28, 0.088, "cream"),
        ]
        for fi, (dx, dym, dz, p_deg, y_deg, flen, fw, mkey) in enumerate(feather_specs):
            wparts.append(
                build_feather(
                    (dx, sy * dym, dz),
                    (sy * math.radians(18), math.radians(180 - p_deg), sy * math.radians(y_deg)),
                    length=flen,
                    width=fw,
                    thickness=0.026,
                    curve=0.042,
                    mat=M[mkey],
                    subsurf=0,
                    name=f"WingFeather_{side_tag}_{fi}",
                )
            )

        join_and_export(wparts, f"SM_DuckHero_Wing{side_tag}", shift_min_z=False)
        record_mount(
            f"SM_DuckHero_Wing{side_tag}",
            (wing_mount_x, sy * wing_mount_y, wing_mount_z),
            f"Shoulder pivot at local (0,0,0); extends ±Y and -X",
        )


# ===========================================================================
# PART 2A: RIFT STALKER (SM_EnemySwarmer + SM_Swarmer_ClawL/R)
# Feral hunched cinder-bone oni-mantis predator (~1.45m tall, ~2.1m long)
# ===========================================================================

def _swarmer_materials():
    return {
        "obsidian": make_mat("M_SwarmerObsidian", (0.045, 0.040, 0.055, 1.0), roughness=0.24, metallic=0.22, coat=0.45),
        "bone": make_mat("M_SwarmerBone", (0.78, 0.71, 0.58, 1.0), roughness=0.60, specular=0.35),
        "ember": make_mat(
            "M_SwarmerEmber",
            (1.0, 0.35, 0.04, 1.0),
            roughness=0.20,
            emission=(1.0, 0.38, 0.04, 1.0),
            emission_strength=6.5,
        ),
        "blade": make_mat("M_SwarmerBlade", (0.14, 0.14, 0.17, 1.0), roughness=0.20, metallic=0.88, coat=0.35),
    }


def build_rift_stalker():
    clear_scene()
    M = _swarmer_materials()
    parts = []

    # --- 1. Hunched Segmented Obsidian-Chitin Torso & Glowing Magma Under-Core ---
    # Inner glowing ember spine-core peeking between obsidian carapace segments
    parts.append(
        build_tube_along_spine(
            [
                (-0.42, 0.0, 0.68),
                (-0.18, 0.0, 0.84),
                (0.08, 0.0, 1.06),
                (0.32, 0.0, 1.12),
                (0.54, 0.0, 1.04),
            ],
            radii=[(0.12, 0.11), (0.16, 0.15), (0.21, 0.20), (0.19, 0.18), (0.11, 0.11)],
            segments=10,
            subsurf=1,
            mat=M["ember"],
            name="SwarmerEmberCore",
        )
    )

    # 4 Overlapping Arched Obsidian-Chitin Dorsal Carapace Plates
    carapace_specs = [
        # (x_front, x_back, z_top, width_y, height_z, pitch_deg)
        (0.52, 0.18, 1.24, 0.31, 0.22, 16),
        (0.24, -0.10, 1.22, 0.34, 0.23, 30),
        (-0.04, -0.34, 1.04, 0.28, 0.20, 42),
        (-0.28, -0.52, 0.84, 0.22, 0.17, 46),
    ]
    for ci, (xf, xb, zt, wy, hz, pitch_deg) in enumerate(carapace_specs):
        xm = 0.5 * (xf + xb)
        lx = 0.5 * (xf - xb)
        plate_rings = [
            make_ellipse_ring((xf, 0.0, zt - 0.04), 0.04, wy * 0.78, segments=10, tilt_y=math.radians(90 - pitch_deg), flute_amp=0.08, flute_count=4),
            make_ellipse_ring((xm, 0.0, zt + 0.03), hz * 0.75, wy * 1.06, segments=10, tilt_y=math.radians(90 - pitch_deg), flute_amp=0.10, flute_count=4),
            make_ellipse_ring((xb, 0.0, zt - 0.06), hz * 0.58, wy * 0.88, segments=10, tilt_y=math.radians(90 - pitch_deg), flute_amp=0.08, flute_count=4),
        ]
        parts.append(
            build_loft(
                plate_rings,
                name=f"SwarmerCarapace_{ci}",
                mat=M["obsidian"],
                subsurf=1,
                sharp_angle_deg=44.0,
            )
        )

    # Ventral chitin sternum & curled bone rib-spurs framing chest
    for ri, (rx, rz, rw) in enumerate([(0.34, 0.90, 0.22), (0.16, 0.82, 0.25), (-0.02, 0.74, 0.21)]):
        for sy in (-1, 1):
            parts.append(
                build_tube_along_spine(
                    [
                        (rx + 0.02, sy * 0.05, rz - 0.08),
                        (rx, sy * (rw * 0.82), rz - 0.02),
                        (rx - 0.05, sy * (rw * 1.05), rz + 0.12),
                    ],
                    radii=[0.028, 0.032, 0.016],
                    segments=6,
                    subsurf=0,
                    mat=M["bone"],
                    name=f"SwarmerRib_{ri}_{sy}",
                )
            )

    # --- 2. Glowing Serrated Magma Spine Ridges Along Hunched Back ---
    spine_ridge_pts = [
        (0.46, 1.24, 0.16, 22),
        (0.32, 1.31, 0.22, 14),
        (0.16, 1.32, 0.25, 4),
        (0.00, 1.26, 0.22, -10),
        (-0.14, 1.15, 0.19, -24),
        (-0.28, 1.01, 0.16, -34),
        (-0.42, 0.88, 0.14, -40),
    ]
    for si, (sx, sz, sh, tilt) in enumerate(spine_ridge_pts):
        ang = math.radians(tilt)
        tip_x = sx - math.sin(ang) * sh * 0.75 - 0.06
        tip_z = sz + math.cos(ang) * sh
        parts.append(
            build_blade_sweep(
                [
                    (sx, 0.0, sz - 0.04),
                    (0.5 * (sx + tip_x) - 0.02, 0.0, 0.5 * (sz + tip_z)),
                    (tip_x, 0.0, tip_z),
                ],
                widths=[0.072, 0.052, 0.008],
                thicknesses=[0.022, 0.015, 0.004],
                normal_hint=Vector((0, 1, 0)),
                mat=M["ember"] if si % 2 == 0 else M["obsidian"],
                sharp_angle_deg=35.0,
                name=f"SwarmerSpine_{si}",
            )
        )

    # --- 3. Elongated Horned Bleached-Bone Oni-Skull Mask ---
    # Armored obsidian neck bridge
    parts.append(
        build_tube_along_spine(
            [(0.42, 0.0, 1.12), (0.58, 0.0, 1.08), (0.72, 0.0, 1.06)],
            radii=[(0.13, 0.12), (0.11, 0.11), (0.10, 0.10)],
            segments=8,
            subsurf=1,
            mat=M["obsidian"],
            name="SwarmerNeck",
        )
    )
    # Sculpted predator bone skull cranium + elongated snout
    skull_rings = [
        make_ellipse_ring((0.62, 0.0, 1.10), 0.14, 0.14, segments=10, tilt_y=math.radians(82), flute_amp=0.06, flute_count=4),
        make_ellipse_ring((0.76, 0.0, 1.12), 0.16, 0.17, segments=10, tilt_y=math.radians(88), flute_amp=0.08, flute_count=4),
        make_ellipse_ring((0.90, 0.0, 1.06), 0.12, 0.13, segments=10, tilt_y=math.radians(98), pinch_x=0.25),
        make_ellipse_ring((1.04, 0.0, 0.98), 0.07, 0.075, segments=10, tilt_y=math.radians(108)),
        make_ellipse_ring((1.12, 0.0, 0.93), 0.025, 0.030, segments=10, tilt_y=math.radians(115)),
    ]
    parts.append(build_loft(skull_rings, name="SwarmerSkullMask", mat=M["bone"], subsurf=1, sharp_angle_deg=42.0))

    # Fierce recessed obsidian eye-socket hood & glowing molten-amber eyes
    for sy in (-1, 1):
        # Cheekbone arch
        parts.append(
            build_tube_along_spine(
                [(0.66, sy * 0.15, 1.05), (0.82, sy * 0.165, 1.03), (0.96, sy * 0.10, 0.98)],
                radii=[0.036, 0.042, 0.026],
                segments=6,
                subsurf=0,
                mat=M["bone"],
                name=f"SwarmerCheek_{sy}",
            )
        )
        # Main glowing molten-amber predator eye
        parts.append(
            add_part(
                "sphere",
                (0.84, sy * 0.115, 1.115),
                rotation=(sy * math.radians(20), math.radians(18), sy * math.radians(-24)),
                scale=(0.060, 0.028, 0.026),
                segments=10,
                rings=6,
                mat=M["ember"],
                name=f"SwarmerEyeMain_{sy}",
            )
        )
        # Secondary smaller stalker ocellus eye
        parts.append(
            add_part(
                "sphere",
                (0.75, sy * 0.145, 1.155),
                scale=(0.032, 0.018, 0.016),
                segments=8,
                rings=6,
                mat=M["ember"],
                name=f"SwarmerEyeSub_{sy}",
            )
        )
        # Sweeping Oni-Horns curving back and upward from brow
        parts.append(
            build_tube_along_spine(
                [
                    (0.74, sy * 0.11, 1.21),
                    (0.62, sy * 0.22, 1.33),
                    (0.44, sy * 0.28, 1.43),
                    (0.24, sy * 0.25, 1.46),
                ],
                radii=[0.056, 0.044, 0.026, 0.008],
                segments=8,
                flute_count=4,
                flute_amp=0.10,
                subsurf=1,
                mat=M["bone"],
                sharp_angle_deg=45.0,
                name=f"SwarmerHornMain_{sy}",
            )
        )
        # Secondary brow-spur horn
        parts.append(
            build_tube_along_spine(
                [
                    (0.82, sy * 0.12, 1.18),
                    (0.78, sy * 0.20, 1.26),
                    (0.70, sy * 0.23, 1.32),
                ],
                radii=[0.030, 0.020, 0.006],
                segments=6,
                subsurf=0,
                mat=M["obsidian"],
                name=f"SwarmerHornSpur_{sy}",
            )
        )
        # Split mantis-oni lower mandibles + sharp fang tusks
        parts.append(
            build_blade_sweep(
                [
                    (0.74, sy * 0.09, 0.94),
                    (0.92, sy * 0.13, 0.87),
                    (1.06, sy * 0.07, 0.86),
                    (1.13, sy * 0.025, 0.90),
                ],
                widths=[0.052, 0.045, 0.032, 0.008],
                thicknesses=[0.024, 0.018, 0.012, 0.004],
                normal_hint=Vector((0, 0, 1)),
                mat=M["bone"],
                name=f"SwarmerMandible_{sy}",
            )
        )

    # --- 4. Clean Shoulder Socket Rings (for SM_Swarmer_ClawL/R) ---
    claw_mount_x = 0.34
    claw_mount_y = 0.30
    claw_mount_z = 1.04
    for sy in (-1, 1):
        parts.append(
            add_part(
                "torus",
                (claw_mount_x, sy * claw_mount_y, claw_mount_z),
                rotation=(math.radians(90), 0.0, sy * math.radians(15)),
                radius=0.105,
                depth=0.030,
                segments=14,
                minor_segments=6,
                mat=M["obsidian"],
                name=f"SwarmerShoulderSocket_{sy}",
            )
        )
        # Spiked bone shoulder collar arch above socket
        parts.append(
            build_blade_sweep(
                [
                    (claw_mount_x - 0.08, sy * 0.20, claw_mount_z + 0.14),
                    (claw_mount_x + 0.02, sy * 0.34, claw_mount_z + 0.16),
                    (claw_mount_x + 0.10, sy * 0.42, claw_mount_z + 0.10),
                ],
                widths=[0.080, 0.068, 0.014],
                thicknesses=[0.026, 0.020, 0.006],
                normal_hint=Vector((0, 0, 1)),
                mat=M["bone"],
                name=f"SwarmerShoulderCrest_{sy}",
            )
        )

    # --- 5. Muscular Digitigrade Stalking Haunches (Hind Legs) ---
    for sy in (-1, 1):
        # Powerful upper thigh
        parts.append(
            build_tube_along_spine(
                [
                    (-0.22, sy * 0.18, 0.80),
                    (-0.08, sy * 0.30, 0.66),
                    (-0.24, sy * 0.34, 0.46),
                ],
                radii=[(0.125, 0.110), (0.115, 0.095), (0.072, 0.068)],
                segments=8,
                subsurf=1,
                mat=M["obsidian"],
                name=f"SwarmerThigh_{sy}",
            )
        )
        # Bone knee-guard blade
        parts.append(
            build_blade_sweep(
                [
                    (-0.04, sy * 0.31, 0.68),
                    (0.06, sy * 0.34, 0.64),
                    (0.11, sy * 0.34, 0.56),
                ],
                widths=[0.060, 0.052, 0.012],
                thicknesses=[0.022, 0.016, 0.005],
                normal_hint=Vector((0, sy, 0)),
                mat=M["bone"],
                name=f"SwarmerKneeSpur_{sy}",
            )
        )
        # Reversed digitigrade shin -> ankle
        parts.append(
            build_tube_along_spine(
                [
                    (-0.24, sy * 0.34, 0.46),
                    (-0.34, sy * 0.32, 0.28),
                    (-0.18, sy * 0.30, 0.08),
                ],
                radii=[0.068, 0.052, 0.048],
                segments=8,
                subsurf=1,
                mat=M["obsidian"],
                name=f"SwarmerShin_{sy}",
            )
        )
        # 3-talon raptor stalking claws gripping Z=0
        for ti, (ang_deg, clen) in enumerate([(-26, 0.24), (0, 0.28), (26, 0.22)]):
            ang = math.radians(ang_deg + sy * 8)
            tx = -0.18 + math.cos(ang) * clen
            ty = sy * 0.30 + math.sin(ang) * clen
            parts.append(
                build_blade_sweep(
                    [
                        (-0.18, sy * 0.30, 0.085),
                        (0.5 * (-0.18 + tx), 0.5 * (sy * 0.30 + ty), 0.055),
                        (tx, ty, 0.012),
                    ],
                    widths=[0.042, 0.032, 0.007],
                    thicknesses=[0.022, 0.016, 0.005],
                    normal_hint=Vector((0, 1, 0)),
                    mat=M["bone"] if ti == 1 else M["blade"],
                    name=f"SwarmerFootClaw_{sy}_{ti}",
                )
            )
        # Rear dewclaw spur
        parts.append(
            build_blade_sweep(
                [(-0.20, sy * 0.30, 0.09), (-0.30, sy * 0.30, 0.05), (-0.36, sy * 0.29, 0.015)],
                widths=[0.036, 0.024, 0.006],
                thicknesses=[0.018, 0.012, 0.004],
                normal_hint=Vector((0, 1, 0)),
                mat=M["bone"],
                name=f"SwarmerDewClaw_{sy}",
            )
        )

    # --- 6. Spiked Whip-Tail Curving Behind ---
    tail_pts = [
        (-0.44, 0.0, 0.74),
        (-0.62, 0.0, 0.66),
        (-0.80, 0.0, 0.72),
        (-0.96, 0.0, 0.88),
        (-1.04, 0.0, 1.06),
        (-0.96, 0.0, 1.22),
    ]
    parts.append(
        build_tube_along_spine(
            tail_pts,
            radii=[0.105, 0.082, 0.064, 0.048, 0.034, 0.016],
            segments=8,
            subsurf=1,
            mat=M["obsidian"],
            name="SwarmerTail",
        )
    )
    # 5 Serrated bone tail barb fins + glowing ember stinger blade
    for bi in range(1, 5):
        p0 = Vector(tail_pts[bi])
        p_out = p0 + Vector((-0.07, 0.0, 0.11))
        parts.append(
            build_blade_sweep(
                [p0, 0.5 * (p0 + p_out) + Vector((-0.02, 0, 0.02)), p_out],
                widths=[0.045, 0.032, 0.006],
                thicknesses=[0.016, 0.011, 0.003],
                normal_hint=Vector((0, 1, 0)),
                mat=M["bone"] if bi < 4 else M["ember"],
                name=f"SwarmerTailBarb_{bi}",
            )
        )
    parts.append(
        build_blade_sweep(
            [(-0.96, 0.0, 1.20), (-0.88, 0.0, 1.32), (-0.76, 0.0, 1.38)],
            widths=[0.056, 0.044, 0.008],
            thicknesses=[0.018, 0.014, 0.004],
            normal_hint=Vector((0, 1, 0)),
            mat=M["ember"],
            name="SwarmerTailStinger",
        )
    )

    body_info = join_and_export(parts, "SM_EnemySwarmer", shift_min_z=True)
    z_shift = body_info["z_delta"]

    # --- 7. Articulated Mantis-Scythe Forelimbs (SM_Swarmer_ClawL/R, ~1.1m long) ---
    for side_tag, sy in [("L", 1), ("R", -1)]:
        clear_scene()
        M = _swarmer_materials()
        cparts = []

        # Obsidian shoulder ball at exact pivot (0, 0, 0)
        cparts.append(
            add_part(
                "sphere",
                (0.0, 0.0, 0.0),
                radius=0.095,
                segments=10,
                rings=8,
                mat=M["obsidian"],
                name=f"ClawShoulder_{side_tag}",
            )
        )
        # Upper humerus arm sweeping outward ±Y and down-back to sharp elbow
        elbow = (0.04, sy * 0.22, -0.28)
        wrist = (0.34, sy * 0.18, -0.44)
        cparts.append(
            build_tube_along_spine(
                [(0.0, 0.0, 0.0), (0.02, sy * 0.14, -0.14), elbow, wrist],
                radii=[0.084, 0.072, 0.068, 0.062],
                segments=8,
                subsurf=1,
                mat=M["obsidian"],
                name=f"ClawArm_{side_tag}",
            )
        )
        # Bleached-bone armored shoulder/elbow plates & jagged elbow spur
        cparts.append(
            build_blade_sweep(
                [
                    (elbow[0] - 0.02, elbow[1], elbow[2] + 0.02),
                    (elbow[0] - 0.14, elbow[1] + sy * 0.08, elbow[2] - 0.06),
                    (elbow[0] - 0.24, elbow[1] + sy * 0.12, elbow[2] - 0.12),
                ],
                widths=[0.068, 0.048, 0.008],
                thicknesses=[0.022, 0.015, 0.004],
                normal_hint=Vector((0, 0, 1)),
                mat=M["bone"],
                name=f"ClawElbowSpur_{side_tag}",
            )
        )
        # Giant Curved Forged-Iron & Obsidian Mantis-Scythe Blade (~0.85m arc forward +X, down -Z)
        scythe_spine = [
            (0.28, sy * 0.18, -0.42),
            (0.54, sy * 0.16, -0.46),
            (0.78, sy * 0.12, -0.58),
            (0.92, sy * 0.06, -0.76),
            (0.86, sy * 0.02, -0.96),
        ]
        cparts.append(
            build_blade_sweep(
                scythe_spine,
                widths=[0.115, 0.155, 0.140, 0.090, 0.012],
                thicknesses=[0.030, 0.028, 0.022, 0.014, 0.004],
                normal_hint=Vector((0, sy, 0)),
                sharp_edge_bias=0.38,
                subsurf=0,
                mat=M["blade"],
                sharp_angle_deg=34.0,
                name=f"ClawScytheBlade_{side_tag}",
            )
        )
        # Glowing Molten-Magma Cutting Edge inlaid along the inner crescent curve!
        ember_edge_spine = [
            (0.32, sy * 0.175, -0.48),
            (0.52, sy * 0.155, -0.54),
            (0.72, sy * 0.115, -0.64),
            (0.84, sy * 0.060, -0.79),
            (0.84, sy * 0.022, -0.95),
        ]
        cparts.append(
            build_blade_sweep(
                ember_edge_spine,
                widths=[0.042, 0.056, 0.050, 0.036, 0.008],
                thicknesses=[0.018, 0.018, 0.015, 0.011, 0.004],
                normal_hint=Vector((0, sy, 0)),
                sharp_edge_bias=0.40,
                mat=M["ember"],
                sharp_angle_deg=32.0,
                name=f"ClawMagmaEdge_{side_tag}",
            )
        )
        # 3 Serrated bone forearm spine-teeth along outer back of scythe
        for ti, idx_p in enumerate([1, 2, 3]):
            bp = Vector(scythe_spine[idx_p])
            cparts.append(
                add_part(
                    "cone",
                    (bp.x + 0.03, bp.y + sy * 0.01, bp.z + 0.08),
                    rotation=(0.0, math.radians(-28 - ti * 14), 0.0),
                    radius=0.024,
                    radius2=0.003,
                    depth=0.11,
                    segments=6,
                    mat=M["bone"],
                    name=f"ClawBackTooth_{side_tag}_{ti}",
                )
            )

        join_and_export(cparts, f"SM_Swarmer_Claw{side_tag}", shift_min_z=False)
        record_mount(
            f"SM_Swarmer_Claw{side_tag}",
            (claw_mount_x, sy * claw_mount_y, claw_mount_z + z_shift),
            "Shoulder pivot at local (0,0,0); curves forward +X and down -Z",
        )


# ===========================================================================
# PART 2B: JADE SERAPH (SM_EnemySpitter + SM_Spitter_WingL/R)
# Haunting sinuous floating celestial venom-wyrm / plague seraph (~2.0m tall)
# ===========================================================================

def _spitter_materials():
    return {
        "porcelain": make_mat("M_SpitterPorcelain", (0.88, 0.85, 0.78, 1.0), roughness=0.24, coat=0.65, coat_roughness=0.08),
        "jade": make_mat("M_SpitterJade", (0.06, 0.44, 0.31, 1.0), roughness=0.20, metallic=0.10, coat=0.72, coat_roughness=0.10),
        "bronze": make_mat("M_SpitterBronze", (0.38, 0.28, 0.14, 1.0), roughness=0.32, metallic=0.86),
        "venom": make_mat(
            "M_SpitterVenom",
            (0.12, 0.98, 0.46, 1.0),
            roughness=0.14,
            emission=(0.10, 1.0, 0.48, 1.0),
            emission_strength=7.0,
        ),
    }


def build_jade_seraph():
    clear_scene()
    M = _spitter_materials()
    parts = []

    # --- 1. Sinuous Coiled Armored Royal-Jade Serpent-Spirit Body (Z=0.02 -> 1.76m) ---
    coil_spine = [
        (-0.22, -0.18, 0.04),
        (0.08, -0.32, 0.16),
        (0.28, -0.14, 0.30),
        (0.16, 0.24, 0.48),
        (-0.18, 0.22, 0.68),
        (-0.20, -0.06, 0.90),
        (-0.08, 0.0, 1.12),
        (0.02, 0.0, 1.34),
        (0.08, 0.0, 1.54),
        (0.16, 0.0, 1.70),
    ]
    coil_radii = [
        (0.025, 0.015),
        (0.055, 0.042),
        (0.088, 0.075),
        (0.115, 0.102),
        (0.130, 0.118),
        (0.155, 0.140),
        (0.195, 0.175),
        (0.215, 0.195),
        (0.145, 0.138),
        (0.105, 0.105),
    ]
    parts.append(
        build_tube_along_spine(
            coil_spine,
            coil_radii,
            segments=10,
            flute_count=6,
            flute_amp=0.06,
            subsurf=1,
            mat=M["jade"],
            sharp_angle_deg=50.0,
            name="SpitterSerpentBody",
        )
    )

    # Overlapping carved bronze spine-clasps & jade scale-crests along the serpent coil
    for idx in range(1, len(coil_spine) - 1):
        p = Vector(coil_spine[idx])
        p_next = Vector(coil_spine[idx + 1])
        tang = (p_next - p).normalized()
        rx = coil_radii[idx][0]
        # Bronze segmented belly-ring clasp
        rot_q = Vector((0, 0, 1)).rotation_difference(tang).to_euler()
        parts.append(
            add_part(
                "torus",
                tuple(p),
                rotation=tuple(rot_q),
                radius=rx * 1.04,
                depth=0.018 + 0.008 * (idx / 8.0),
                segments=14,
                minor_segments=6,
                mat=M["bronze"],
                name=f"SpitterBodyBand_{idx}",
            )
        )
        # Dorsal jade fin-scale crest
        parts.append(
            build_blade_sweep(
                [p + Vector((-0.04, 0, 0)), p + Vector((-0.14 - rx * 0.5, 0, 0.04)), p + Vector((-0.20 - rx * 0.7, 0, 0.08))],
                widths=[0.060, 0.046, 0.008],
                thicknesses=[0.018, 0.012, 0.004],
                normal_hint=Vector((0, 1, 0)),
                mat=M["jade"] if idx % 2 == 0 else M["bronze"],
                name=f"SpitterDorsalScale_{idx}",
            )
        )

    # Twin floating spirit-silk tail ribbon fins tapering gracefully near Z=0
    for ti, dy in enumerate((-0.06, 0.06)):
        parts.append(
            build_blade_sweep(
                [
                    (-0.22, -0.18, 0.04),
                    (-0.40, -0.12 + dy, 0.09),
                    (-0.56, -0.04 + dy * 1.8, 0.16),
                    (-0.68, 0.04 + dy * 2.2, 0.12),
                ],
                widths=[0.045, 0.068, 0.048, 0.008],
                thicknesses=[0.010, 0.010, 0.008, 0.003],
                normal_hint=Vector((0, 0, 1)),
                mat=M["venom"] if ti == 0 else M["jade"],
                name=f"SpitterTailRibbon_{ti}",
            )
        )

    # --- 2. Exposed Luminous Glowing Emerald Venom-Sac Inside Dark-Bronze Ribs ---
    # Pulsing organic venom sac cradled inside chest
    parts.append(
        build_organic_blob(
            (0.15, 0.0, 1.26),
            (0.16, 0.15, 0.21),
            mat=M["venom"],
            subsurf=2,
            noise_scale=2.8,
            noise_amp=0.14,
            ridged=False,
            seed=(3.1, 1.4, 5.2),
            name="SpitterVenomSac",
        )
    )
    # 5 Pairs of Curved Sharp Dark-Bronze Ribs Caging the Venom Sac
    for ri, (rz, rx_out, ry_out) in enumerate([
        (1.44, 0.24, 0.24),
        (1.36, 0.28, 0.27),
        (1.27, 0.30, 0.28),
        (1.18, 0.27, 0.25),
        (1.10, 0.22, 0.21),
    ]):
        for sy in (-1, 1):
            parts.append(
                build_blade_sweep(
                    [
                        (-0.06, sy * 0.08, rz + 0.03),
                        (0.06, sy * ry_out, rz + 0.01),
                        (rx_out, sy * (ry_out * 0.72), rz - 0.03),
                        (rx_out + 0.05, sy * (ry_out * 0.22), rz - 0.06),
                    ],
                    widths=[0.034, 0.038, 0.028, 0.008],
                    thicknesses=[0.014, 0.014, 0.010, 0.004],
                    normal_hint=Vector((0, 0, 1)),
                    mat=M["bronze"],
                    name=f"SpitterRib_{ri}_{sy}",
                )
            )

    # --- 3. Sculpted Porcelain-Bone Split 3-Jawed Lotus Mask ---
    # Upper porcelain lotus mask dome (serene upper forehead + sculpted cheekbones)
    mask_rings = [
        make_ellipse_ring((0.12, 0.0, 1.72), 0.14, 0.15, segments=10, tilt_y=math.radians(82)),
        make_ellipse_ring((0.25, 0.0, 1.78), 0.15, 0.17, segments=10, tilt_y=math.radians(88), flute_amp=0.06, flute_count=4),
        make_ellipse_ring((0.36, 0.0, 1.80), 0.12, 0.14, segments=10, tilt_y=math.radians(94)),
        make_ellipse_ring((0.44, 0.0, 1.79), 0.05, 0.07, segments=10, tilt_y=math.radians(102)),
    ]
    parts.append(build_loft(mask_rings, name="SpitterMaskDome", mat=M["porcelain"], subsurf=1, sharp_angle_deg=40.0))

    # Ornate Lotus Forehead Crest Crown rising to Z=2.02m
    for li, (ang_z, h_z, w_y) in enumerate([(0.0, 0.24, 0.070), (0.36, 0.19, 0.052), (-0.36, 0.19, 0.052)]):
        sy_off = math.sin(ang_z) * 0.12
        parts.append(
            build_blade_sweep(
                [
                    (0.32, sy_off * 0.5, 1.84),
                    (0.36, sy_off, 1.84 + h_z * 0.58),
                    (0.30, sy_off * 1.15, 1.84 + h_z),
                ],
                widths=[w_y, w_y * 0.72, 0.008],
                thicknesses=[0.018, 0.014, 0.004],
                normal_hint=Vector((1, 0, 0)),
                mat=M["porcelain"] if li == 0 else M["bronze"],
                name=f"SpitterLotusCrest_{li}",
            )
        )

    # Glowing Emerald Venom Throat Core inside the split 3-jawed mask
    parts.append(
        add_part(
            "sphere",
            (0.32, 0.0, 1.68),
            scale=(0.085, 0.072, 0.072),
            segments=10,
            rings=8,
            mat=M["venom"],
            name="SpitterVenomThroat",
        )
    )

    # Split Jaw 1: Upper Central Fang-Beak
    parts.append(
        build_blade_sweep(
            [
                (0.36, 0.0, 1.76),
                (0.49, 0.0, 1.74),
                (0.57, 0.0, 1.67),
            ],
            widths=[0.075, 0.056, 0.010],
            thicknesses=[0.024, 0.018, 0.005],
            normal_hint=Vector((0, 0, 1)),
            mat=M["porcelain"],
            name="SpitterUpperJaw",
        )
    )
    # Split Jaws 2 & 3: Twin Flaring Lower-Lateral Porcelain Mandibles
    for sy in (-1, 1):
        parts.append(
            build_blade_sweep(
                [
                    (0.24, sy * 0.10, 1.66),
                    (0.40, sy * 0.16, 1.61),
                    (0.52, sy * 0.12, 1.56),
                    (0.57, sy * 0.05, 1.59),
                ],
                widths=[0.068, 0.058, 0.038, 0.008],
                thicknesses=[0.022, 0.018, 0.012, 0.004],
                normal_hint=Vector((0, sy, 0.3)),
                mat=M["porcelain"],
                name=f"SpitterSplitJaw_{sy}",
            )
        )
        # Glowing emerald spirit eyes (main + secondary celestial slit)
        parts.append(
            add_part(
                "sphere",
                (0.38, sy * 0.088, 1.81),
                rotation=(sy * math.radians(18), math.radians(10), sy * math.radians(-26)),
                scale=(0.048, 0.020, 0.016),
                segments=10,
                rings=6,
                mat=M["venom"],
                name=f"SpitterEyeMain_{sy}",
            )
        )
        parts.append(
            add_part(
                "sphere",
                (0.33, sy * 0.125, 1.845),
                rotation=(sy * math.radians(24), math.radians(12), sy * math.radians(-30)),
                scale=(0.032, 0.015, 0.012),
                segments=8,
                rings=6,
                mat=M["venom"],
                name=f"SpitterEyeSub_{sy}",
            )
        )

    # --- 4. Ornate Floating Crescent Bronze Neck-Collar Behind Head ---
    collar_pts = []
    collar_r = 0.42
    collar_center = Vector((-0.02, 0.0, 1.72))
    for i in range(13):
        t = i / 12.0
        ang = math.radians(-115 + 230 * t)  # Wide crescent behind & around head
        py = math.sin(ang) * collar_r
        pz = collar_center.z + math.cos(ang) * collar_r * 0.72
        px = collar_center.x - 0.12 * math.cos(ang * 0.5) + 0.08 * abs(math.sin(ang))
        collar_pts.append((px, py, pz))
    parts.append(
        build_blade_sweep(
            collar_pts,
            widths=[0.018 if i in (0, 12) else 0.072 - 0.025 * abs(i - 6) / 6.0 for i in range(13)],
            thicknesses=[0.008 if i in (0, 12) else 0.022 for i in range(13)],
            normal_hint=Vector((1, 0, 0)),
            mat=M["bronze"],
            sharp_angle_deg=35.0,
            name="SpitterCrescentCollar",
        )
    )
    # 5 Jade ritual beads studded along the crescent collar
    for bi in (2, 4, 6, 8, 10):
        bp = Vector(collar_pts[bi])
        parts.append(
            add_part(
                "sphere",
                tuple(bp + Vector((0.02, 0.0, 0.02))),
                radius=0.032,
                segments=8,
                rings=6,
                mat=M["jade"] if bi != 6 else M["venom"],
                name=f"SpitterCollarJewel_{bi}",
            )
        )

    # --- 5. Clean Dorsal Wing-Mount Medallions ---
    wing_mount_x = -0.14
    wing_mount_y = 0.16
    wing_mount_z = 1.48
    for sy in (-1, 1):
        parts.append(
            add_part(
                "torus",
                (wing_mount_x, sy * wing_mount_y, wing_mount_z),
                rotation=(math.radians(90), 0.0, sy * math.radians(-22)),
                radius=0.082,
                depth=0.022,
                segments=12,
                minor_segments=6,
                mat=M["bronze"],
                name=f"SpitterWingSocket_{sy}",
            )
        )

    body_info = join_and_export(parts, "SM_EnemySpitter", shift_min_z=True)
    z_shift = body_info["z_delta"]

    # --- 6. Articulated Crescent Spirit-Wings (SM_Spitter_WingL/R, ~1.35m span each) ---
    for side_tag, sy in [("L", 1), ("R", -1)]:
        clear_scene()
        M = _spitter_materials()
        wparts = []

        # Ornate curved dark-bronze wing-spar arm anchored at dorsal spine (0, 0, 0)
        spar_pts = [
            (0.00, 0.00, 0.00),
            (-0.16, sy * 0.34, 0.18),
            (-0.34, sy * 0.72, 0.38),
            (-0.48, sy * 1.08, 0.48),
            (-0.60, sy * 1.35, 0.42),
        ]
        wparts.append(
            build_tube_along_spine(
                spar_pts,
                radii=[0.044, 0.038, 0.032, 0.024, 0.008],
                segments=8,
                subsurf=0,
                mat=M["bronze"],
                sharp_angle_deg=40.0,
                name=f"SpitterWingSpar_{side_tag}",
            )
        )
        # Bronze crescent knuckle medallion at mid-wing
        wparts.append(
            add_part(
                "torus",
                (-0.34, sy * 0.72, 0.38),
                rotation=(0.0, math.radians(78), sy * math.radians(24)),
                radius=0.075,
                depth=0.018,
                segments=12,
                minor_segments=6,
                mat=M["bronze"],
                name=f"SpitterWingHub_{side_tag}",
            )
        )

        # 7 Cascading Sweeping Crescent Spirit-Silk / Jade-Blade Wing Fans
        fan_specs = [
            # (base_idx_t, length, width, sweep_x, drop_z, mat_key)
            (0.92, 0.88, 0.15, -0.34, -0.22, "jade"),
            (0.78, 0.96, 0.16, -0.30, -0.38, "venom"),
            (0.64, 0.92, 0.16, -0.24, -0.50, "jade"),
            (0.50, 0.82, 0.15, -0.18, -0.58, "jade"),
            (0.38, 0.70, 0.14, -0.14, -0.60, "venom"),
            (0.25, 0.58, 0.13, -0.10, -0.56, "jade"),
            (0.14, 0.44, 0.11, -0.06, -0.46, "porcelain"),
        ]
        for fi, (t_spar, flen, fw, sx, dz, mkey) in enumerate(fan_specs):
            # Interpolate attachment along wing spar
            idx_f = t_spar * (len(spar_pts) - 1)
            i0 = min(len(spar_pts) - 2, int(idx_f))
            frac = idx_f - i0
            p0 = Vector(spar_pts[i0]).lerp(Vector(spar_pts[i0 + 1]), frac)
            p1 = p0 + Vector((sx * 0.45, sy * (flen * 0.42), dz * 0.38))
            p2 = p0 + Vector((sx * 0.88, sy * (flen * 0.78), dz * 0.78))
            p3 = p0 + Vector((sx * 1.15, sy * flen, dz * 1.05))
            wparts.append(
                build_blade_sweep(
                    [p0, p1, p2, p3],
                    widths=[fw * 0.55, fw, fw * 0.76, 0.010],
                    thicknesses=[0.016, 0.014, 0.010, 0.004],
                    normal_hint=Vector((1, 0, 0.25)),
                    sharp_edge_bias=0.25,
                    mat=M[mkey],
                    sharp_angle_deg=35.0,
                    name=f"SpitterWingFan_{side_tag}_{fi}",
                )
            )
            # Bronze pin-hinge rivet at feather root
            wparts.append(
                add_part(
                    "sphere",
                    tuple(p0),
                    radius=0.026,
                    segments=6,
                    rings=5,
                    mat=M["bronze"],
                    name=f"SpitterWingPin_{side_tag}_{fi}",
                )
            )

        join_and_export(wparts, f"SM_Spitter_Wing{side_tag}", shift_min_z=False)
        record_mount(
            f"SM_Spitter_Wing{side_tag}",
            (wing_mount_x, sy * wing_mount_y, wing_mount_z + z_shift),
            "Dorsal spine pivot at local (0,0,0); flares ±Y (~1.35m span) and back -X",
        )


# ===========================================================================
# PART 2C: OBSIDIAN BEHEMOTH (SM_EnemyCharger + SM_Charger_Halo)
# Colossal hunched molten bull-demon juggernaut (~2.4m tall, ~2.5m wide)
# ===========================================================================

def _charger_materials():
    return {
        "basalt": make_mat("M_ChargerBasalt", (0.068, 0.062, 0.072, 1.0), roughness=0.58, metallic=0.10),
        "bronze": make_mat("M_ChargerBronze", (0.45, 0.30, 0.14, 1.0), roughness=0.30, metallic=0.88, coat=0.18),
        "magma": make_mat(
            "M_ChargerMagma",
            (1.0, 0.28, 0.03, 1.0),
            roughness=0.18,
            emission=(1.0, 0.32, 0.03, 1.0),
            emission_strength=8.0,
        ),
    }


def build_obsidian_behemoth():
    clear_scene()
    M = _charger_materials()
    parts = []

    # --- 1. Colossal Hunched Volcanic Basalt Torso & Back Hump ---
    torso_rings = [
        make_ellipse_ring((-0.06, 0.0, 0.90), 0.44, 0.50, segments=12, flute_amp=0.06, flute_count=6),
        make_ellipse_ring((-0.02, 0.0, 1.24), 0.56, 0.64, segments=12, flute_amp=0.08, flute_count=6),
        make_ellipse_ring((0.02, 0.0, 1.62), 0.68, 0.84, segments=12, flute_amp=0.08, flute_count=6),
        make_ellipse_ring((-0.06, 0.0, 2.02), 0.64, 0.80, segments=12, flute_amp=0.09, flute_count=6),
        make_ellipse_ring((-0.14, 0.0, 2.32), 0.44, 0.52, segments=12),
    ]
    parts.append(build_loft(torso_rings, name="ChargerTorso", mat=M["basalt"], subsurf=1, sharp_angle_deg=48.0))

    # Craggy basalt dorsal spine ridge plates with glowing magma seams
    for di, (dx, dz, sc) in enumerate([(-0.46, 2.24, 0.24), (-0.58, 1.94, 0.28), (-0.56, 1.56, 0.24), (-0.48, 1.22, 0.20)]):
        parts.append(
            build_organic_blob(
                (dx, 0.0, dz),
                (sc * 0.8, sc * 1.1, sc * 0.75),
                mat=M["basalt"],
                subsurf=1,
                noise_scale=2.5,
                noise_amp=0.22,
                ridged=True,
                seed=(di * 1.9, 2.3, 4.1),
                sharp_angle_deg=42.0,
                name=f"ChargerBackCrag_{di}",
            )
        )

    # --- 2. Exposed Molten-Magma Furnace Core Inside Fractured War-Bronze Ribcage ---
    parts.append(
        build_organic_blob(
            (0.46, 0.0, 1.44),
            (0.28, 0.34, 0.36),
            mat=M["magma"],
            subsurf=2,
            noise_scale=2.6,
            noise_amp=0.16,
            ridged=True,
            seed=(5.2, 1.1, 3.7),
            name="ChargerFurnaceCore",
        )
    )
    # 4 Pairs of Heavy Fractured Bronze Rib-Bars Caging the Furnace Core
    for ri, (rz, ry_w, rx_f) in enumerate([
        (1.70, 0.54, 0.72),
        (1.52, 0.58, 0.78),
        (1.34, 0.54, 0.76),
        (1.16, 0.46, 0.66),
    ]):
        for sy in (-1, 1):
            parts.append(
                build_blade_sweep(
                    [
                        (0.16, sy * (ry_w + 0.08), rz + 0.04),
                        (rx_f * 0.68, sy * ry_w, rz + 0.01),
                        (rx_f, sy * 0.18, rz - 0.04),
                        (rx_f + 0.04, sy * 0.05, rz - 0.06),
                    ],
                    widths=[0.076, 0.082, 0.066, 0.022],
                    thicknesses=[0.032, 0.030, 0.024, 0.012],
                    normal_hint=Vector((0, 0, 1)),
                    mat=M["bronze"],
                    sharp_angle_deg=35.0,
                    name=f"ChargerRibBar_{ri}_{sy}",
                )
            )
    # Heavy bronze furnace-collar gorget
    parts.append(
        add_part(
            "torus",
            (0.24, 0.0, 1.88),
            rotation=(0.0, math.radians(32), 0.0),
            radius=0.44,
            depth=0.065,
            segments=16,
            minor_segments=6,
            mat=M["bronze"],
            sharp_angle_deg=38.0,
            name="ChargerGorget",
        )
    )

    # --- 3. Hammered Ancient War-Bronze Pauldrons (~2.5m Wide Shoulders!) ---
    for sy in (-1, 1):
        # Upper colossal layered pauldron dome
        pauldron_rings = [
            make_ellipse_ring((0.02, sy * 0.68, 2.02), 0.46, 0.24, segments=10, tilt_x=sy * math.radians(52)),
            make_ellipse_ring((0.02, sy * 0.96, 2.00), 0.52, 0.28, segments=10, tilt_x=sy * math.radians(66), flute_amp=0.08, flute_count=4),
            make_ellipse_ring((0.00, sy * 1.18, 1.82), 0.42, 0.20, segments=10, tilt_x=sy * math.radians(82)),
        ]
        parts.append(build_loft(pauldron_rings, name=f"ChargerPauldron_{sy}", mat=M["bronze"], subsurf=1, sharp_angle_deg=38.0))
        # Molten magma fissure strip glowing beneath pauldron rim
        parts.append(
            add_part(
                "torus",
                (0.02, sy * 0.90, 1.84),
                rotation=(sy * math.radians(58), 0.0, 0.0),
                radius=0.38,
                depth=0.032,
                segments=14,
                minor_segments=6,
                mat=M["magma"],
                name=f"ChargerShoulderMagma_{sy}",
            )
        )
        # 3 Jagged War-Bronze Shoulder Spikes crowning each pauldron
        for sp_i, (dx, dy_m, dz, pitch, roll) in enumerate([
            (0.08, 0.96, 2.26, 0.12, 0.35),
            (-0.14, 1.04, 2.22, -0.22, 0.48),
            (0.04, 1.18, 2.04, 0.06, 0.85),
        ]):
            parts.append(
                add_part(
                    "cone",
                    (dx, sy * dy_m, dz),
                    rotation=(sy * roll, pitch, 0.0),
                    radius=0.088,
                    radius2=0.010,
                    depth=0.34,
                    segments=7,
                    mat=M["bronze"],
                    sharp_angle_deg=35.0,
                    name=f"ChargerPauldronSpike_{sy}_{sp_i}",
                )
            )

    # --- 4. Fierce Fanged Bull-Demon Head & Colossal Sweeping Bull-Horns ---
    # Heavy forward-thrust bull cranium & basalt muzzle
    head_rings = [
        make_ellipse_ring((0.36, 0.0, 1.88), 0.28, 0.30, segments=10, tilt_y=math.radians(84)),
        make_ellipse_ring((0.58, 0.0, 1.82), 0.26, 0.29, segments=10, tilt_y=math.radians(96)),
        make_ellipse_ring((0.78, 0.0, 1.72), 0.20, 0.22, segments=10, tilt_y=math.radians(104)),
        make_ellipse_ring((0.92, 0.0, 1.64), 0.14, 0.17, segments=10, tilt_y=math.radians(110)),
    ]
    parts.append(build_loft(head_rings, name="ChargerBullHead", mat=M["basalt"], subsurf=1, sharp_angle_deg=44.0))

    # Hammered bronze demon-helm brow-crown plate
    parts.append(
        build_blade_sweep(
            [(0.34, 0.0, 2.12), (0.58, 0.0, 2.10), (0.80, 0.0, 1.94)],
            widths=[0.44, 0.48, 0.28],
            thicknesses=[0.055, 0.055, 0.036],
            normal_hint=Vector((0, 0, 1)),
            mat=M["bronze"],
            sharp_angle_deg=35.0,
            name="ChargerHelmBrow",
        )
    )
    # Heavy antique-bronze bull nose-ring
    parts.append(
        add_part(
            "torus",
            (0.95, 0.0, 1.56),
            rotation=(0.0, math.radians(68), 0.0),
            radius=0.115,
            depth=0.024,
            segments=14,
            minor_segments=6,
            mat=M["bronze"],
            name="ChargerNoseRing",
        )
    )
    # Burning furnace eyes + upturned lower demon fangs + colossal sweeping bull-horns
    for sy in (-1, 1):
        # Blazing molten furnace eye
        parts.append(
            add_part(
                "sphere",
                (0.72, sy * 0.16, 1.86),
                rotation=(sy * math.radians(16), math.radians(12), sy * math.radians(-22)),
                scale=(0.068, 0.040, 0.030),
                segments=10,
                rings=6,
                mat=M["magma"],
                name=f"ChargerEye_{sy}",
            )
        )
        # Upturned lower demon tusk-fang
        parts.append(
            build_tube_along_spine(
                [
                    (0.76, sy * 0.13, 1.56),
                    (0.88, sy * 0.17, 1.62),
                    (0.93, sy * 0.15, 1.75),
                ],
                radii=[0.044, 0.032, 0.008],
                segments=6,
                subsurf=0,
                mat=M["bronze"],
                name=f"ChargerFang_{sy}",
            )
        )
        # COLOSSAL SWEEPING CURVED BULL-HORN (fluted basalt-iron + antique bronze war-rings!)
        horn_pts = [
            (0.50, sy * 0.22, 2.02),
            (0.46, sy * 0.56, 2.04),
            (0.62, sy * 0.86, 2.08),
            (0.90, sy * 0.94, 2.22),
            (1.12, sy * 0.78, 2.40),
        ]
        parts.append(
            build_tube_along_spine(
                horn_pts,
                radii=[0.130, 0.112, 0.088, 0.056, 0.014],
                segments=8,
                flute_count=4,
                flute_amp=0.10,
                subsurf=1,
                mat=M["bronze"],
                sharp_angle_deg=42.0,
                name=f"ChargerBullHorn_{sy}",
            )
        )
        # Bronze horn-band collar
        parts.append(
            add_part(
                "torus",
                (0.62, sy * 0.86, 2.08),
                rotation=(sy * math.radians(38), math.radians(52), 0.0),
                radius=0.102,
                depth=0.022,
                segments=12,
                minor_segments=6,
                mat=M["magma"],
                name=f"ChargerHornBand_{sy}",
            )
        )

    # --- 5. Colossal Armored Forearms & Knuckle-Gauntlets ---
    for sy in (-1, 1):
        # Massive basalt bicep & forearm
        parts.append(
            build_tube_along_spine(
                [
                    (0.02, sy * 0.96, 1.76),
                    (0.06, sy * 1.06, 1.32),
                    (0.28, sy * 0.98, 0.86),
                    (0.42, sy * 0.90, 0.52),
                ],
                radii=[(0.26, 0.24), (0.24, 0.22), (0.27, 0.25), (0.24, 0.22)],
                segments=10,
                subsurf=1,
                mat=M["basalt"],
                name=f"ChargerArm_{sy}",
            )
        )
        # Massive Hammered Bronze Forearm Vambrace & Knuckle-Gauntlet
        gauntlet_rings = [
            make_ellipse_ring((0.24, sy * 1.00, 0.98), 0.30, 0.28, segments=8, flute_amp=0.08, flute_count=4),
            make_ellipse_ring((0.36, sy * 0.94, 0.70), 0.32, 0.30, segments=8, flute_amp=0.10, flute_count=4),
            make_ellipse_ring((0.46, sy * 0.88, 0.40), 0.28, 0.26, segments=8),
        ]
        parts.append(build_loft(gauntlet_rings, name=f"ChargerGauntlet_{sy}", mat=M["bronze"], subsurf=0, sharp_angle_deg=35.0))
        # Glowing molten magma knuckle-fissure studs + spiked fist guard
        for ki in range(3):
            parts.append(
                add_part(
                    "cone",
                    (0.66 - ki * 0.06, sy * (0.80 + ki * 0.08), 0.44),
                    rotation=(0.0, math.radians(82), sy * math.radians(-12)),
                    radius=0.058,
                    radius2=0.010,
                    depth=0.16,
                    segments=6,
                    mat=M["magma"] if ki == 1 else M["bronze"],
                    name=f"ChargerKnuckleSpike_{sy}_{ki}",
                )
            )

    # --- 6. Heavy Armored Belt, Loin-Tasset & Pillar-Like Stomping Legs ---
    parts.append(
        add_part(
            "torus",
            (-0.04, 0.0, 0.92),
            radius=0.52,
            depth=0.082,
            segments=16,
            minor_segments=6,
            mat=M["bronze"],
            sharp_angle_deg=36.0,
            name="ChargerWarBelt",
        )
    )
    # Front bronze demon-tasset armor apron
    parts.append(
        add_part(
            "cube",
            (0.46, 0.0, 0.66),
            rotation=(0.0, math.radians(-12), 0.0),
            scale=(0.09, 0.38, 0.48),
            bevel=0.020,
            bevel_segs=1,
            mat=M["bronze"],
            sharp_angle_deg=35.0,
            name="ChargerTasset",
        )
    )
    for sy in (-1, 1):
        # Pillar basalt leg
        parts.append(
            build_tube_along_spine(
                [
                    (-0.06, sy * 0.40, 0.90),
                    (-0.04, sy * 0.48, 0.52),
                    (-0.02, sy * 0.48, 0.14),
                ],
                radii=[(0.25, 0.24), (0.24, 0.23), (0.26, 0.25)],
                segments=10,
                subsurf=1,
                mat=M["basalt"],
                name=f"ChargerLeg_{sy}",
            )
        )
        # Bronze shin-greave & spiked knee-guard
        parts.append(
            add_part(
                "cylinder",
                (0.02, sy * 0.49, 0.38),
                radius=0.27,
                depth=0.42,
                segments=8,
                bevel=0.018,
                mat=M["bronze"],
                sharp_angle_deg=35.0,
                name=f"ChargerGreave_{sy}",
            )
        )
        parts.append(
            add_part(
                "cone",
                (0.28, sy * 0.50, 0.60),
                rotation=(0.0, math.radians(78), 0.0),
                radius=0.095,
                radius2=0.014,
                depth=0.22,
                segments=6,
                mat=M["bronze"],
                name=f"ChargerKneeSpike_{sy}",
            )
        )
        # Heavy cloven iron-shod hooves grounded firmly at Z=0
        for h_off in (-0.11, 0.11):
            parts.append(
                add_part(
                    "cube",
                    (0.10, sy * 0.48 + h_off, 0.08),
                    scale=(0.34, 0.16, 0.16),
                    bevel=0.024,
                    bevel_segs=1,
                    mat=M["bronze"],
                    sharp_angle_deg=35.0,
                    name=f"ChargerHoof_{sy}_{h_off:.2f}",
                )
            )

    # Heavy bronze back-axle boss for SM_Charger_Halo
    halo_mount_x = -0.58
    halo_mount_y = 0.0
    halo_mount_z = 1.88
    parts.append(
        add_part(
            "cylinder",
            (halo_mount_x + 0.06, halo_mount_y, halo_mount_z),
            rotation=(0.0, math.radians(90), 0.0),
            radius=0.18,
            depth=0.18,
            segments=12,
            bevel=0.018,
            mat=M["bronze"],
            sharp_angle_deg=35.0,
            name="ChargerHaloBoss",
        )
    )

    body_info = join_and_export(parts, "SM_EnemyCharger", shift_min_z=True)
    z_shift = body_info["z_delta"]

    # --- 7. Articulated Back War-Wheel Halo (SM_Charger_Halo.glb, R=1.05m, YZ plane facing +X) ---
    clear_scene()
    M = _charger_materials()
    hparts = []

    # Outer heavy antique-bronze war-wheel rim (R=0.88m, notched battle-scarred silhouette)
    hparts.append(
        build_carved_ring(
            radius=0.86,
            thick_normal=0.11,
            width_radial=0.13,
            segments=36,
            plane="YZ",
            notches=12,
            notch_depth=0.025,
            mat=M["bronze"],
            name="ChargerHaloOuterRim",
        )
    )
    # Inner concentric iron-bronze ring (R=0.52m)
    hparts.append(
        build_carved_ring(
            radius=0.52,
            thick_normal=0.09,
            width_radial=0.08,
            segments=28,
            plane="YZ",
            mat=M["bronze"],
            name="ChargerHaloInnerRim",
        )
    )
    # Central axle hub + molten ember core
    hparts.append(
        add_part(
            "cylinder",
            (0.0, 0.0, 0.0),
            rotation=(0.0, math.radians(90), 0.0),
            radius=0.18,
            depth=0.14,
            segments=12,
            bevel=0.015,
            mat=M["bronze"],
            sharp_angle_deg=35.0,
            name="ChargerHaloHub",
        )
    )
    hparts.append(
        add_part(
            "sphere",
            (0.0, 0.0, 0.0),
            scale=(0.10, 0.11, 0.11),
            segments=10,
            rings=8,
            mat=M["magma"],
            name="ChargerHaloHubCore",
        )
    )
    # 8 Heavy Beveled Spokes
    for si in range(8):
        a = 2.0 * math.pi * si / 8.0
        sy_dir = math.cos(a)
        sz_dir = math.sin(a)
        hparts.append(
            add_part(
                "cube",
                (0.0, sy_dir * 0.50, sz_dir * 0.50),
                rotation=(a, 0.0, 0.0),
                scale=(0.065, 0.72, 0.072),
                bevel=0.010,
                mat=M["bronze"],
                sharp_angle_deg=35.0,
                name=f"ChargerHaloSpoke_{si}",
            )
        )
    # 12 Jagged Radiating War-Sun Spikes reaching exact R = 1.05m + 12 Molten Magma Rune Studs
    for pi in range(12):
        a = 2.0 * math.pi * pi / 12.0
        ca = math.cos(a)
        sa = math.sin(a)
        # Alternating curved flame-hook spikes and jagged broad blades
        r_tip = 1.05 if pi % 2 == 0 else 0.99
        p0 = Vector((0.0, ca * 0.88, sa * 0.88))
        p1 = Vector((0.0, ca * 0.97 - sa * 0.03, sa * 0.97 + ca * 0.03))
        p2 = Vector((0.0, ca * r_tip - sa * 0.05, sa * r_tip + ca * 0.05))
        hparts.append(
            build_blade_sweep(
                [p0, p1, p2],
                widths=[0.115, 0.075, 0.010],
                thicknesses=[0.044, 0.028, 0.008],
                normal_hint=Vector((1, 0, 0)),
                mat=M["bronze"],
                sharp_angle_deg=34.0,
                name=f"ChargerHaloSpike_{pi}",
            )
        )
        if pi % 2 == 0:
            # Molten magma rune crystal inlaid in outer rim
            hparts.append(
                add_part(
                    "cube",
                    (0.0, ca * 0.86, sa * 0.86),
                    rotation=(a + math.radians(45), 0.0, 0.0),
                    scale=(0.135, 0.068, 0.068),
                    bevel=0.008,
                    mat=M["magma"],
                    name=f"ChargerHaloRune_{pi}",
                )
            )

    join_and_export(hparts, "SM_Charger_Halo", shift_min_z=False)
    record_mount(
        "SM_Charger_Halo",
        (halo_mount_x, halo_mount_y, halo_mount_z + z_shift),
        "Centered at (0,0,0) in YZ plane facing +X (R=1.05m); rotate around local X",
    )


# ===========================================================================
# PART 2D: VOID ORACLE (SM_EnemyWeaver + SM_Weaver_RingOuter + SM_Weaver_RingInner)
# Towering levitating celestial bell-wraith / six-talisman astral lich (~2.35m)
# ===========================================================================

def _weaver_materials():
    return {
        "robe": make_mat("M_WeaverRobe", (0.045, 0.038, 0.105, 1.0), roughness=0.68, specular=0.28),
        "gold": make_mat("M_WeaverGold", (0.86, 0.66, 0.22, 1.0), roughness=0.24, metallic=0.90, coat=0.20),
        "void": make_mat(
            "M_WeaverVoid",
            (0.62, 0.18, 1.0, 1.0),
            roughness=0.14,
            emission=(0.68, 0.22, 1.0, 1.0),
            emission_strength=7.5,
        ),
    }


def build_void_oracle():
    clear_scene()
    M = _weaver_materials()
    parts = []

    # --- 1. Sculpted Flowing Tattered Midnight-Obsidian Ritual Robes (Legless Levitating Bell Silhouette) ---
    robe_rings = [
        make_ellipse_ring((-0.04, 0.0, 0.28), 0.42, 0.44, segments=14, flute_amp=0.12, flute_count=7),
        make_ellipse_ring((-0.03, 0.0, 0.60), 0.36, 0.38, segments=14, flute_amp=0.10, flute_count=7),
        make_ellipse_ring((-0.01, 0.0, 0.94), 0.25, 0.28, segments=14, flute_amp=0.06, flute_count=7),
        make_ellipse_ring((0.00, 0.0, 1.14), 0.21, 0.24, segments=14),
        make_ellipse_ring((0.02, 0.0, 1.44), 0.28, 0.34, segments=14, flute_amp=0.05, flute_count=6),
        make_ellipse_ring((0.02, 0.0, 1.66), 0.24, 0.38, segments=14),
        make_ellipse_ring((0.02, 0.0, 1.76), 0.14, 0.16, segments=14),
    ]
    parts.append(build_loft(robe_rings, name="WeaverMainRobe", mat=M["robe"], subsurf=1, sharp_angle_deg=55.0))

    # 7 Floating Tattered Spirit-Wisp Cloth Tails tapering cleanly down to Z=0.0 (legless spectral hover!)
    for wi in range(7):
        a = 2.0 * math.pi * wi / 7.0
        ca = math.cos(a)
        sa = math.sin(a)
        r0 = 0.36
        z_tip = 0.02 if wi % 2 == 0 else 0.10
        parts.append(
            build_blade_sweep(
                [
                    (-0.04 + ca * r0, sa * r0, 0.38),
                    (-0.06 + ca * (r0 + 0.06), sa * (r0 + 0.06), 0.22),
                    (-0.10 + ca * (r0 + 0.02), sa * (r0 + 0.02), z_tip),
                ],
                widths=[0.16, 0.10, 0.012],
                thicknesses=[0.024, 0.016, 0.004],
                normal_hint=Vector((ca, sa, 0.0)),
                mat=M["robe"],
                name=f"WeaverTatter_{wi}",
            )
        )
        # Subtle glowing violet spirit wisp tip under alternate tatters
        if wi % 2 == 0:
            parts.append(
                add_part(
                    "cone",
                    (-0.10 + ca * (r0 + 0.02), sa * (r0 + 0.02), 0.06),
                    rotation=(math.radians(180), 0.0, 0.0),
                    radius=0.026,
                    radius2=0.003,
                    depth=0.12,
                    segments=6,
                    mat=M["void"],
                    name=f"WeaverWispTip_{wi}",
                )
            )

    # --- 2. Layered Gilded Bronze Shoulder Mantle, Waist Sash & Six Talisman Prayer-Stoles ---
    mantle_rings = [
        make_ellipse_ring((0.02, 0.0, 1.50), 0.36, 0.50, segments=12, flute_amp=0.08, flute_count=6),
        make_ellipse_ring((0.02, 0.0, 1.66), 0.32, 0.46, segments=12, flute_amp=0.06, flute_count=6),
        make_ellipse_ring((0.03, 0.0, 1.78), 0.19, 0.22, segments=12),
    ]
    parts.append(build_loft(mantle_rings, name="WeaverGoldMantle", mat=M["gold"], subsurf=1, sharp_angle_deg=38.0))

    # Ornate upturned gilded shoulder-wings / pagoda eaves
    for sy in (-1, 1):
        parts.append(
            build_blade_sweep(
                [
                    (0.02, sy * 0.34, 1.64),
                    (0.00, sy * 0.54, 1.70),
                    (-0.04, sy * 0.68, 1.82),
                ],
                widths=[0.20, 0.16, 0.022],
                thicknesses=[0.030, 0.024, 0.006],
                normal_hint=Vector((0, 0, 1)),
                mat=M["gold"],
                sharp_angle_deg=34.0,
                name=f"WeaverShoulderEave_{sy}",
            )
        )

    # Cinched Gilded Waist Sash + 6 Hanging Talisman Prayer-Stoles
    parts.append(
        add_part(
            "torus",
            (0.0, 0.0, 1.12),
            radius=0.25,
            depth=0.038,
            segments=18,
            minor_segments=6,
            mat=M["gold"],
            sharp_angle_deg=35.0,
            name="WeaverWaistSash",
        )
    )
    for ti in range(6):
        a = math.radians(30 + ti * 60)
        ca = math.cos(a)
        sa = math.sin(a)
        parts.append(
            add_part(
                "cube",
                (ca * 0.34, sa * 0.36, 0.84),
                rotation=(sa * math.radians(-10), ca * math.radians(10), a),
                scale=(0.018, 0.085, 0.44),
                bevel=0.005,
                mat=M["gold"],
                sharp_angle_deg=35.0,
                name=f"WeaverTalisman_{ti}",
            )
        )
        parts.append(
            add_part(
                "cube",
                (ca * 0.355, sa * 0.375, 0.84),
                rotation=(sa * math.radians(-10), ca * math.radians(10), a),
                scale=(0.012, 0.032, 0.26),
                bevel=0.003,
                mat=M["void"],
                name=f"WeaverTalismanRune_{ti}",
            )
        )

    # --- 3. Eerie Gilded Bronze Blindfolded Celestial Mask & Tall Crescent Eclipse-Crown ---
    # Tall ceremonial hood / back-cranium
    hood_rings = [
        make_ellipse_ring((0.02, 0.0, 1.74), 0.16, 0.17, segments=10),
        make_ellipse_ring((0.03, 0.0, 1.92), 0.18, 0.19, segments=10),
        make_ellipse_ring((0.00, 0.0, 2.08), 0.14, 0.15, segments=10),
        make_ellipse_ring((-0.03, 0.0, 2.18), 0.06, 0.07, segments=10),
    ]
    parts.append(build_loft(hood_rings, name="WeaverHood", mat=M["robe"], subsurf=1))

    # Elongated serene gilded-bronze featureless celestial face-mask
    face_rings = [
        make_ellipse_ring((0.14, 0.0, 1.76), 0.07, 0.06, segments=10, tilt_y=math.radians(82)),
        make_ellipse_ring((0.18, 0.0, 1.88), 0.11, 0.12, segments=10, tilt_y=math.radians(88)),
        make_ellipse_ring((0.18, 0.0, 2.00), 0.11, 0.13, segments=10, tilt_y=math.radians(92)),
        make_ellipse_ring((0.14, 0.0, 2.11), 0.07, 0.09, segments=10, tilt_y=math.radians(100)),
    ]
    parts.append(build_loft(face_rings, name="WeaverGoldMask", mat=M["gold"], subsurf=1, sharp_angle_deg=42.0))

    # Ceremonial blindfold band wrapped tightly across eye-line
    parts.append(
        add_part(
            "torus",
            (0.08, 0.0, 1.94),
            rotation=(0.0, math.radians(-5), 0.0),
            scale=(1.12, 0.96, 1.45),
            radius=0.175,
            depth=0.024,
            segments=18,
            minor_segments=6,
            mat=M["robe"],
            name="WeaverBlindfold",
        )
    )
    # Vertical glowing violet third-eye slit carved down forehead
    parts.append(
        add_part(
            "sphere",
            (0.245, 0.0, 2.025),
            scale=(0.024, 0.018, 0.068),
            segments=8,
            rings=6,
            mat=M["void"],
            name="WeaverThirdEyeSlit",
        )
    )

    # Tall Crescent Eclipse-Crown rising to Z = 2.35m!
    for sy in (-1, 1):
        parts.append(
            build_blade_sweep(
                [
                    (0.11, sy * 0.07, 2.06),
                    (0.12, sy * 0.20, 2.16),
                    (0.10, sy * 0.24, 2.28),
                    (0.08, sy * 0.15, 2.36),
                ],
                widths=[0.062, 0.056, 0.042, 0.008],
                thicknesses=[0.020, 0.018, 0.014, 0.005],
                normal_hint=Vector((1, 0, 0)),
                mat=M["gold"],
                sharp_angle_deg=34.0,
                name=f"WeaverEclipseCrownHorn_{sy}",
            )
        )
    # Floating violet eclipse-orb suspended inside crescent crown
    parts.append(
        add_part(
            "sphere",
            (0.10, 0.0, 2.26),
            radius=0.058,
            segments=12,
            rings=8,
            mat=M["void"],
            name="WeaverCrownEclipseOrb",
        )
    )

    # --- 4. Draped Sleeves Cradling Gnarled Floating Censer-Orb in Front of Chest ---
    for sy in (-1, 1):
        # Sweeping bell-sleeve from shoulder forward to gesturing hand
        parts.append(
            build_tube_along_spine(
                [
                    (0.02, sy * 0.34, 1.56),
                    (0.16, sy * 0.38, 1.38),
                    (0.32, sy * 0.28, 1.24),
                    (0.40, sy * 0.16, 1.24),
                ],
                radii=[(0.11, 0.11), (0.14, 0.12), (0.12, 0.10), (0.06, 0.06)],
                segments=8,
                subsurf=1,
                mat=M["robe"],
                name=f"WeaverSleeve_{sy}",
            )
        )
        # Gilded cuff + elongated spectral claw-fingers cradling censer
        parts.append(
            add_part(
                "torus",
                (0.38, sy * 0.18, 1.24),
                rotation=(0.0, math.radians(78), sy * math.radians(-32)),
                radius=0.065,
                depth=0.014,
                segments=10,
                minor_segments=6,
                mat=M["gold"],
                name=f"WeaverCuff_{sy}",
            )
        )
        for fi, dz in enumerate((-0.025, 0.0, 0.025)):
            parts.append(
                add_part(
                    "cone",
                    (0.44, sy * 0.13, 1.24 + dz),
                    rotation=(0.0, math.radians(86), sy * math.radians(-42)),
                    radius=0.014,
                    radius2=0.003,
                    depth=0.095,
                    segments=5,
                    mat=M["gold"],
                    name=f"WeaverFinger_{sy}_{fi}",
                )
            )

    # Gnarled Floating Censer-Orb (0.50, 0.0, 1.24)
    censer_c = (0.52, 0.0, 1.24)
    parts.append(
        build_organic_blob(
            censer_c,
            (0.095, 0.095, 0.095),
            mat=M["void"],
            subsurf=2,
            noise_scale=3.0,
            noise_amp=0.14,
            seed=(7.2, 1.9, 2.5),
            name="WeaverCenserCore",
        )
    )
    for ci, rot in enumerate([
        (0.0, 0.0, 0.0),
        (math.radians(90), math.radians(30), 0.0),
        (math.radians(90), math.radians(-30), math.radians(60)),
    ]):
        parts.append(
            add_part(
                "torus",
                censer_c,
                rotation=rot,
                radius=0.135,
                depth=0.014,
                segments=16,
                minor_segments=6,
                mat=M["gold"],
                name=f"WeaverCenserCage_{ci}",
            )
        )

    # --- 5. Four Floating Void-Crystal Shards Orbiting Waist ---
    for qi in range(4):
        ang = math.radians(45 + qi * 90)
        cx = math.cos(ang) * 0.56
        cy = math.sin(ang) * 0.56
        cz = 0.96 + (0.09 if qi % 2 == 0 else -0.06)
        parts.append(
            build_crystal_shard(
                (cx, cy, cz),
                (math.radians(10 * math.sin(ang)), math.radians(-10 * math.cos(ang)), ang),
                radius=0.062,
                height_top=0.22,
                height_bot=0.14,
                sides=6,
                mat=M["void"],
                bevel=0.005,
                name=f"WeaverOrbitCrystal_{qi}",
            )
        )
        parts.append(
            add_part(
                "torus",
                (cx, cy, cz),
                rotation=(math.radians(15), math.radians(15), ang),
                radius=0.088,
                depth=0.012,
                segments=12,
                minor_segments=5,
                mat=M["gold"],
                name=f"WeaverOrbitClasp_{qi}",
            )
        )

    body_info = join_and_export(parts, "SM_EnemyWeaver", shift_min_z=True)
    z_shift = body_info["z_delta"]

    # Gyroscopic Ring Center behind Weaver torso
    ring_mount = (-0.10, 0.0, 1.48 + z_shift)

    # --- 6. Articulated Outer Eclipse Ring (SM_Weaver_RingOuter.glb, R=1.15m, YZ plane) ---
    clear_scene()
    M = _weaver_materials()
    oparts = []

    oparts.append(
        build_carved_ring(
            radius=1.04,
            thick_normal=0.055,
            width_radial=0.075,
            segments=42,
            plane="YZ",
            notches=16,
            notch_depth=0.014,
            mat=M["gold"],
            name="WeaverOuterRingBand",
        )
    )
    # Thin glowing violet energy filament inlay along inner rim
    oparts.append(
        build_carved_ring(
            radius=0.985,
            thick_normal=0.022,
            width_radial=0.022,
            segments=36,
            plane="YZ",
            mat=M["void"],
            name="WeaverOuterRingFilament",
        )
    )
    # 8 Radial Carved Gilded Eclipse-Crests reaching R=1.15m + 8 Amethyst Eye Crystals
    for i in range(8):
        a = 2.0 * math.pi * i / 8.0
        ca = math.cos(a)
        sa = math.sin(a)
        # Carved outer spire crest reaching exact R = 1.15m
        p0 = Vector((0.0, ca * 1.05, sa * 1.05))
        p1 = Vector((0.0, ca * 1.11, sa * 1.11))
        p2 = Vector((0.0, ca * 1.15, sa * 1.15))
        oparts.append(
            build_blade_sweep(
                [p0, p1, p2],
                widths=[0.095, 0.062, 0.010],
                thicknesses=[0.032, 0.022, 0.006],
                normal_hint=Vector((1, 0, 0)),
                mat=M["gold"],
                sharp_angle_deg=34.0,
                name=f"WeaverOuterCrest_{i}",
            )
        )
        # Amethyst-gold eye crystal bezel mounted on ring face
        oparts.append(
            add_part(
                "sphere",
                (0.0, ca * 1.04, sa * 1.04),
                rotation=(a, 0.0, 0.0),
                scale=(0.044, 0.036, 0.068),
                segments=8,
                rings=6,
                mat=M["void"],
                name=f"WeaverOuterEye_{i}",
            )
        )

    join_and_export(oparts, "SM_Weaver_RingOuter", shift_min_z=False)
    record_mount(
        "SM_Weaver_RingOuter",
        ring_mount,
        "Centered at (0,0,0) in YZ plane (R=1.15m); counter-rotate on tilted gyroscopic axis",
    )

    # --- 7. Articulated Inner Astrolabe Ring (SM_Weaver_RingInner.glb, R=0.78m, YZ plane) ---
    clear_scene()
    M = _weaver_materials()
    iparts = []

    iparts.append(
        build_carved_ring(
            radius=0.69,
            thick_normal=0.045,
            width_radial=0.062,
            segments=36,
            plane="YZ",
            notches=12,
            notch_depth=0.012,
            mat=M["gold"],
            name="WeaverInnerRingBand",
        )
    )
    iparts.append(
        build_carved_ring(
            radius=0.645,
            thick_normal=0.018,
            width_radial=0.018,
            segments=30,
            plane="YZ",
            mat=M["void"],
            name="WeaverInnerRingFilament",
        )
    )
    # 6 Crescent Talisman Spurs reaching R = 0.78m + 6 Glowing Amethyst Eye Crystals
    for i in range(6):
        a = 2.0 * math.pi * i / 6.0
        ca = math.cos(a)
        sa = math.sin(a)
        p0 = Vector((0.0, ca * 0.70, sa * 0.70))
        p1 = Vector((0.0, ca * 0.75 - sa * 0.02, sa * 0.75 + ca * 0.02))
        p2 = Vector((0.0, ca * 0.78 - sa * 0.035, sa * 0.78 + ca * 0.035))
        iparts.append(
            build_blade_sweep(
                [p0, p1, p2],
                widths=[0.075, 0.048, 0.008],
                thicknesses=[0.026, 0.018, 0.005],
                normal_hint=Vector((1, 0, 0)),
                mat=M["gold"],
                sharp_angle_deg=34.0,
                name=f"WeaverInnerSpur_{i}",
            )
        )
        # Inward-pointing astrolabe needle
        iparts.append(
            build_blade_sweep(
                [
                    Vector((0.0, ca * 0.66, sa * 0.66)),
                    Vector((0.0, ca * 0.56, sa * 0.56)),
                ],
                widths=[0.045, 0.006],
                thicknesses=[0.018, 0.004],
                normal_hint=Vector((1, 0, 0)),
                mat=M["gold"],
                name=f"WeaverInnerNeedle_{i}",
            )
        )
        # Amethyst eye crystal
        iparts.append(
            add_part(
                "sphere",
                (0.0, ca * 0.69, sa * 0.69),
                rotation=(a, 0.0, 0.0),
                scale=(0.036, 0.030, 0.056),
                segments=8,
                rings=6,
                mat=M["void"],
                name=f"WeaverInnerEye_{i}",
            )
        )

    join_and_export(iparts, "SM_Weaver_RingInner", shift_min_z=False)
    record_mount(
        "SM_Weaver_RingInner",
        ring_mount,
        "Centered at (0,0,0) in YZ plane (R=0.78m); counter-rotate opposite RingOuter",
    )


# ===========================================================================
# PART 3: SCULPTED ELITE HALO CROWN (SM_EliteHaloCrown.glb)
# Jagged antique-gold & ember mythic eclipse crown/halo (R=0.55m, XY plane)
# ===========================================================================

def build_elite_halo_crown():
    clear_scene()
    m_halo = make_mat(
        "M_EliteHalo",
        (0.95, 0.72, 0.20, 1.0),
        roughness=0.22,
        metallic=0.90,
        emission=(1.0, 0.56, 0.12, 1.0),
        emission_strength=3.8,
        coat=0.35,
    )
    parts = []

    # Primary carved eclipse-crown ring in XY plane (R=0.40m)
    parts.append(
        build_carved_ring(
            radius=0.40,
            thick_normal=0.048,
            width_radial=0.056,
            segments=36,
            plane="XY",
            notches=8,
            notch_depth=0.015,
            mat=m_halo,
            name="EliteCrownMainRing",
        )
    )
    # Secondary floating upper delicate halo ring (R=0.32m, Z=+0.08m)
    upper_ring = build_carved_ring(
        radius=0.32,
        thick_normal=0.024,
        width_radial=0.028,
        segments=32,
        plane="XY",
        mat=m_halo,
        name="EliteCrownUpperRing",
    )
    upper_ring.location.z = 0.085
    parts.append(upper_ring)

    # 8 Tall Curved Jagged Sun-Eclipse Crown Spires (reaching R=0.55m outward & Z=+0.22m upward)
    for i in range(8):
        a = 2.0 * math.pi * i / 8.0
        ca = math.cos(a)
        sa = math.sin(a)
        is_major = (i % 2 == 0)
        r_tip = 0.55 if is_major else 0.49
        z_tip = 0.23 if is_major else 0.15
        p0 = Vector((ca * 0.40, sa * 0.40, 0.00))
        p1 = Vector((ca * 0.47, sa * 0.47, z_tip * 0.52))
        p2 = Vector((ca * r_tip, sa * r_tip, z_tip))
        parts.append(
            build_blade_sweep(
                [p0, p1, p2],
                widths=[0.082 if is_major else 0.058, 0.052 if is_major else 0.036, 0.008],
                thicknesses=[0.026, 0.018, 0.005],
                normal_hint=Vector((-sa, ca, 0.0)),
                mat=m_halo,
                sharp_angle_deg=34.0,
                name=f"EliteCrownSpire_{i}",
            )
        )
        # Alternating floating diamond crown-shards hovering just beyond the minor rays
        if not is_major:
            parts.append(
                build_crystal_shard(
                    (ca * 0.51, sa * 0.51, 0.03),
                    (0.0, 0.0, a),
                    radius=0.032,
                    height_top=0.095,
                    height_bot=0.065,
                    sides=4,
                    mat=m_halo,
                    bevel=0.004,
                    name=f"EliteCrownShard_{i}",
                )
            )

    join_and_export(parts, "SM_EliteHaloCrown", shift_min_z=False)


# ===========================================================================
# Main Entry & Verification Report
# ===========================================================================

def build_all():
    EXPORT_REPORT.clear()
    MOUNT_OFFSETS.clear()

    print("=" * 88)
    print("[WukongAssets] Building Articulated Hero + 4 Dark-Mythic Monsters + Elite Halo Crown...")
    print("=" * 88)

    build_duck_hero_articulated()
    build_rift_stalker()
    build_jade_seraph()
    build_obsidian_behemoth()
    build_void_oracle()
    build_elite_halo_crown()

    print("\n" + "=" * 88)
    print(f"VERIFICATION SUMMARY — {len(EXPORT_REPORT)} GLB ASSETS EXPORTED TO {OUT_DIR}")
    print("=" * 88)
    for r in EXPORT_REPORT:
        exists = os.path.isfile(r["path"])
        bmin = r["bmin"]
        bmax = r["bmax"]
        dims = r["dims"]
        print(
            f"  [{'OK' if exists else 'MISSING'}] {r['name']:24s} | "
            f"tris={r['tris']:5d} | {r['size_kb']:6.1f} KB | "
            f"X=[{bmin[0]:+.3f},{bmax[0]:+.3f}] Y=[{bmin[1]:+.3f},{bmax[1]:+.3f}] Z=[{bmin[2]:+.3f},{bmax[2]:+.3f}] | "
            f"dims=({dims[0]:.2f},{dims[1]:.2f},{dims[2]:.2f})m | mats={r['materials']}"
        )

    print("\n" + "=" * 88)
    print("EXACT C++ MOUNT OFFSETS (Blender meters -> Unreal Engine UU = cm, UE Y = -Blender Y)")
    print("=" * 88)
    for k, v in MOUNT_OFFSETS.items():
        bx, by, bz = v["blender_m"]
        ux, uy, uz = v["ue_uu"]
        print(
            f"  {k:24s} | Blender=({bx:+.3f}, {by:+.3f}, {bz:+.3f})m | "
            f"UE FVector({ux:+.1f}f, {uy:+.1f}f, {uz:+.1f}f) | {v['note']}"
        )
    print("=" * 88)


if __name__ == "__main__":
    build_all()
