"""
High-Resolution Semi-Realistic Stylized Asset Pack Generator for Duck (UE 5.9).

Run headlessly:
    /home/gilad/.local/bin/blender --background --python Tools/blender/build_duck_assets.py

Outputs Unreal-ready .glb meshes (meters -> Unreal cm, +X forward, Z-up, pivot at base)
into AssetsStaging/Meshes/.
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


# ---------------------------------------------------------------------------
# Core Scene, Material & Mesh Utilities
# ---------------------------------------------------------------------------

def clear_scene():
    bpy.ops.wm.read_factory_settings(use_empty=True)


def make_mat(
    name,
    rgba,
    roughness=0.55,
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


def apply_subsurf(obj, levels=2, simple=False):
    if levels <= 0:
        return
    bpy.context.view_layer.objects.active = obj
    mod = obj.modifiers.new(name="Subsurf", type="SUBSURF")
    mod.subdivision_type = "SIMPLE" if simple else "CATMULL_CLARK"
    mod.levels = levels
    mod.render_levels = levels
    bpy.ops.object.modifier_apply(modifier=mod.name)


def apply_bevel(obj, width=0.02, segments=2, angle_limit_deg=30.0):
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
    """Apply a deterministic procedural vertex displacement callback(co, normal) -> new_co."""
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
    subsurf=2,
    bevel=0.0,
    bevel_segs=2,
    displace_fn=None,
    smooth=True,
    sharp_angle_deg=None,
    location=(0, 0, 0),
    rotation=(0, 0, 0),
):
    """Build a watertight lofted mesh from a list of rings (each ring = list of Vector/tuple)."""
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


def make_ellipse_ring(center, rx, ry, segments=8, tilt_y=0.0, tilt_x=0.0, rot_z=0.0, flute_amp=0.0, flute_count=0, phase=0.0, pinch_x=0.0, flat_bottom=0.0):
    """Generate a 3D ring of points centered at `center` with optional orientation, flutes, and shaping."""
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
            y *= max(0.25, 1.0 - pinch_x * ca)
        if flat_bottom > 0.0 and sa < 0.0:
            pass
        p = Vector((x, y, 0.0))
        pts.append(c + (rot_m @ p))
    return pts


def build_tube_along_spine(
    spine_pts,
    radii,
    segments=8,
    name="Tube",
    mat=None,
    cap_start=True,
    cap_end=True,
    subsurf=1,
    aspect_y=1.0,
    displace_fn=None,
    smooth=True,
    sharp_angle_deg=None,
):
    """Sweep a circular/elliptical profile cleanly along a 3D curve of points."""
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

        if abs(tangent.dot(prev_up)) > 0.96:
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
            offset = side * (math.cos(a) * rx) + up * (math.sin(a) * ry)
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


def build_feather(
    location,
    rotation,
    length=0.35,
    width=0.10,
    thickness=0.025,
    curve=0.05,
    mat=None,
    subsurf=1,
    name="Feather",
):
    """Sculpted curved aerodynamic feather blade (local +X along feather length)."""
    rings = []
    profile = [
        (0.00, 0.30, 0.70, 0.00),
        (0.22, 0.85, 1.00, curve * 0.35),
        (0.55, 1.00, 0.85, curve * 0.75),
        (0.82, 0.72, 0.55, curve * 0.95),
        (1.00, 0.14, 0.20, curve * 1.00),
    ]
    for t, w_mul, h_mul, z_off in profile:
        x = t * length
        w = 0.5 * width * w_mul
        h = 0.5 * thickness * h_mul
        # 6-point diamond-oval cross section with crisp feather edges & raised central rachis
        ring = [
            (x, 0.0, z_off + h),
            (x, w * 0.65, z_off + h * 0.45),
            (x, w, z_off),
            (x, 0.0, z_off - h * 0.75),
            (x, -w, z_off),
            (x, -w * 0.65, z_off + h * 0.45),
        ]
        rings.append(ring)
    return build_loft(
        rings,
        name=name,
        mat=mat,
        cap_start=True,
        cap_end=True,
        subsurf=subsurf,
        location=location,
        rotation=rotation,
    )


def build_organic_blob(
    center,
    radii,
    mat,
    subsurf=2,
    noise_scale=2.0,
    noise_amp=0.18,
    ridged=False,
    strata_freq=0.0,
    strata_amp=0.0,
    seed=(1.3, 2.7, 4.1),
    flatten_bottom=None,
    rotation=(0, 0, 0),
    smooth=True,
    sharp_angle_deg=None,
    name="OrganicBlob",
):
    """Create a smooth subdivided quad-sphere displaced with deterministic procedural noise."""
    seed_v = Vector(seed)
    rx, ry, rz = radii

    def disp(co, normal):
        p = Vector((co.x / max(rx, 1e-4), co.y / max(ry, 1e-4), co.z / max(rz, 1e-4)))
        sp = p * noise_scale + seed_v
        if ridged:
            n_val = 1.0 - abs(noise.noise(sp))
            n_val = (n_val ** 1.6) * 2.0 - 0.8
            n2 = noise.noise(sp * 2.3 + Vector((5.1, 1.7, 3.3))) * 0.35
            val = n_val + n2
        else:
            val = noise.fractal(sp, 0.9, 2.1, 3)

        out = co + normal * (val * noise_amp * min(rx, ry, rz))
        if strata_amp > 0.0 and strata_freq > 0.0:
            sw = math.sin(out.z * strata_freq + noise.noise(sp * 0.8) * 1.4)
            out.x += normal.x * sw * strata_amp
            out.y += normal.y * sw * strata_amp
        if flatten_bottom is not None and out.z < flatten_bottom:
            out.z = flatten_bottom + (out.z - flatten_bottom) * 0.18
        return out

    # Start from a cube with Catmull-Clark subsurf => ultra-clean uniform quad sphere!
    obj = add_part(
        "cube",
        location=center,
        rotation=rotation,
        scale=(rx * 1.65, ry * 1.65, rz * 1.65),
        mat=mat,
        subsurf=subsurf,
        displace_fn=disp,
        smooth=smooth,
        sharp_angle_deg=sharp_angle_deg,
        name=name,
    )
    return obj


def build_crystal_shard(
    location,
    rotation,
    radius=0.20,
    height_top=0.75,
    height_bot=0.35,
    sides=6,
    mat=None,
    bevel=0.012,
    name="Crystal",
):
    """Double-terminated sculpted crystal with crisp beveled facets."""
    bm = bmesh.new()
    top_v = bm.verts.new(Vector((0, 0, height_top)))
    bot_v = bm.verts.new(Vector((0, 0, -height_bot)))
    mid_top = []
    mid_bot = []
    for i in range(sides):
        a = 2.0 * math.pi * i / sides
        r_var = radius * (0.92 + 0.16 * math.sin(i * 2.1))
        mid_top.append(bm.verts.new(Vector((math.cos(a) * r_var, math.sin(a) * r_var, height_top * 0.35))))
        mid_bot.append(bm.verts.new(Vector((math.cos(a) * r_var * 0.96, math.sin(a) * r_var * 0.96, -height_bot * 0.25))))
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


def join_and_export(parts, asset_name):
    bpy.ops.object.select_all(action="DESELECT")
    for p in parts:
        p.select_set(True)
    bpy.context.view_layer.objects.active = parts[0]
    if len(parts) > 1:
        bpy.ops.object.join()
    obj = bpy.context.active_object
    obj.name = asset_name

    # Apply transforms cleanly and shift vertices so lowest point sits at Z = 0.0
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    min_z = min(v.co.z for v in obj.data.vertices)
    for v in obj.data.vertices:
        v.co.z -= min_z
    obj.data.update()

    # Clean Smart UV unwrap for lightmaps & UE materials
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.uv.smart_project(angle_limit=math.radians(66.0), island_margin=0.015)
    bpy.ops.object.mode_set(mode="OBJECT")

    # Count exact triangulated triangle count and bounds
    tri_count = sum(max(0, len(p.vertices) - 2) for p in obj.data.polygons)
    poly_count = len(obj.data.polygons)
    xs = [v.co.x for v in obj.data.vertices]
    ys = [v.co.y for v in obj.data.vertices]
    zs = [v.co.z for v in obj.data.vertices]
    dims = (max(xs) - min(xs), max(ys) - min(ys), max(zs) - min(zs))

    out_path = os.path.join(OUT_DIR, f"{asset_name}.glb")
    bpy.ops.export_scene.gltf(
        filepath=out_path,
        export_format="GLB",
        use_selection=True,
        export_apply=True,
        export_yup=True,
        export_normals=True,
    )
    EXPORT_REPORT.append((asset_name, tri_count, poly_count, dims, len(obj.data.materials)))
    print(
        f"[DuckAssets] Exported {asset_name}.glb | {tri_count} tris ({poly_count} polys) "
        f"| {len(obj.data.materials)} mats | dims=({dims[0]:.2f}m, {dims[1]:.2f}m, {dims[2]:.2f}m)"
    )


# ---------------------------------------------------------------------------
# 1. Hero Duck (SM_DuckHero) — Sleek Sculpted Anatomical Duck + Storm Armor
# ---------------------------------------------------------------------------

def build_duck_hero():
    clear_scene()
    m_feather = make_mat("M_FeatherYellow", (0.98, 0.76, 0.14, 1.0), roughness=0.52, specular=0.35)
    m_cream = make_mat("M_FeatherCream", (1.0, 0.90, 0.56, 1.0), roughness=0.56, specular=0.30)
    m_beak = make_mat("M_BeakOrange", (0.96, 0.38, 0.05, 1.0), roughness=0.28, coat=0.35, coat_roughness=0.18)
    m_band = make_mat(
        "M_HeroBand",
        (0.09, 0.52, 0.96, 1.0),
        roughness=0.45,
        emission=(0.06, 0.45, 0.95, 1.0),
        emission_strength=0.45,
    )
    m_rune = make_mat(
        "M_HeroRune",
        (0.22, 0.88, 1.0, 1.0),
        roughness=0.15,
        emission=(0.18, 0.85, 1.0, 1.0),
        emission_strength=3.6,
    )
    m_eye = make_mat("M_EyeDark", (0.02, 0.03, 0.05, 1.0), roughness=0.05, coat=1.0, coat_roughness=0.02)
    m_catch = make_mat(
        "M_EyeCatchlight",
        (0.96, 0.98, 1.0, 1.0),
        roughness=0.10,
        emission=(0.95, 0.98, 1.0, 1.0),
        emission_strength=0.85,
    )
    m_armor = make_mat("M_HeroArmor", (0.18, 0.23, 0.32, 1.0), roughness=0.28, metallic=0.78, coat=0.2)
    m_gold = make_mat("M_HeroGold", (0.94, 0.72, 0.22, 1.0), roughness=0.22, metallic=0.88)
    m_leather = make_mat("M_HeroLeather", (0.22, 0.13, 0.08, 1.0), roughness=0.65)

    parts = []

    # --- Sculpted Anatomical Torso + Curved Neck (Full Plump Belly -> Neck, 12-seg + Subsurf=1 = 24 smooth radial segs) ---
    body_rings = [
        make_ellipse_ring((-0.02, 0.0, 0.27), 0.16, 0.15, segments=12),
        make_ellipse_ring((-0.04, 0.0, 0.36), 0.33, 0.31, segments=12),
        make_ellipse_ring((-0.06, 0.0, 0.49), 0.42, 0.36, segments=12),
        make_ellipse_ring((-0.03, 0.0, 0.62), 0.40, 0.34, segments=12),
        make_ellipse_ring((0.06, 0.0, 0.74), 0.28, 0.26, segments=12),
        make_ellipse_ring((0.12, 0.0, 0.86), 0.20, 0.19, segments=12),
        make_ellipse_ring((0.14, 0.0, 0.98), 0.17, 0.17, segments=12),
    ]
    parts.append(build_loft(body_rings, name="HeroTorsoNeck", mat=m_feather, subsurf=1))

    # Sculpted plump duck rump / tail base extending cleanly behind torso
    rump_rings = [
        make_ellipse_ring((-0.14, 0.0, 0.50), 0.22, 0.28, segments=10, tilt_y=math.radians(90)),
        make_ellipse_ring((-0.30, 0.0, 0.54), 0.17, 0.21, segments=10, tilt_y=math.radians(90)),
        make_ellipse_ring((-0.44, 0.0, 0.60), 0.08, 0.10, segments=10, tilt_y=math.radians(90)),
    ]
    parts.append(build_loft(rump_rings, name="HeroRump", mat=m_feather, subsurf=1))

    # --- Sculpted Head with Expressive Cheek & Brow Contour (12-seg + Subsurf=1) ---
    head_rings = [
        make_ellipse_ring((0.14, 0.0, 0.90), 0.17, 0.17, segments=12),
        make_ellipse_ring((0.16, 0.0, 1.00), 0.27, 0.26, segments=12),
        make_ellipse_ring((0.17, 0.0, 1.11), 0.28, 0.26, segments=12),
        make_ellipse_ring((0.15, 0.0, 1.22), 0.23, 0.22, segments=12),
        make_ellipse_ring((0.13, 0.0, 1.30), 0.13, 0.13, segments=12),
    ]
    parts.append(build_loft(head_rings, name="HeroHead", mat=m_feather, subsurf=1))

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
                mat=m_feather,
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
                mat=m_feather if idx == 0 else m_cream,
                subsurf=0,
                name=f"HeroCrest_{idx}",
            )
        )

    # --- Sculpted Upper & Lower Duck Beak with Subtle Nostril Ridge (Subsurf=1) ---
    upper_beak_rings = []
    beak_specs = [
        # (x, z_bot, z_top, half_w)
        (0.32, 1.01, 1.12, 0.125),
        (0.42, 1.01, 1.095, 0.132),
        (0.52, 1.005, 1.065, 0.140),
        (0.60, 0.998, 1.040, 0.122),
        (0.65, 0.995, 1.018, 0.072),
    ]
    for x, zb, zt, hw in beak_specs:
        zm = 0.5 * (zb + zt)
        upper_beak_rings.append([
            (x, 0.0, zt + 0.008),
            (x, hw * 0.72, zt - 0.006),
            (x, hw, zm),
            (x, 0.0, zb),
            (x, -hw, zm),
            (x, -hw * 0.72, zt - 0.006),
        ])
    parts.append(build_loft(upper_beak_rings, name="HeroUpperBeak", mat=m_beak, subsurf=1))

    # Subtle sculpted nostril ridges on upper bill
    for sy in (-1, 1):
        parts.append(
            add_part(
                "sphere",
                (0.43, sy * 0.042, 1.088),
                scale=(0.032, 0.015, 0.013),
                rotation=(0, 0.18, sy * 0.12),
                segments=8,
                rings=6,
                mat=m_beak,
                name=f"HeroNostril_{sy}",
            )
        )

    # Lower mandible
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
    parts.append(build_loft(lower_beak_rings, name="HeroLowerBeak", mat=m_beak, subsurf=1))

    # --- Glossy Dark Eyes with Crisp Pixar-Style Specular Catchlight ---
    for sy in (-1, 1):
        parts.append(
            add_part(
                "sphere",
                (0.34, sy * 0.145, 1.135),
                radius=0.056,
                segments=12,
                rings=8,
                mat=m_eye,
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
                mat=m_catch,
                name=f"HeroEyeDot_{sy}",
            )
        )

    # --- Snug Heroic Headband with Knot & Trailing Ribbons ---
    parts.append(
        add_part(
            "torus",
            (0.155, 0.0, 1.215),
            rotation=(0.0, math.radians(-12), 0.0),
            radius=0.212,
            depth=0.032,
            segments=20,
            minor_segments=8,
            mat=m_band,
            name="HeroHeadband",
        )
    )
    # Glowing storm-crest emblem snug on forehead
    parts.append(
        add_part(
            "cube",
            (0.375, 0.0, 1.250),
            rotation=(0.0, math.radians(-12), 0.0),
            scale=(0.036, 0.095, 0.068),
            bevel=0.010,
            bevel_segs=2,
            mat=m_gold,
            name="HeroHeadbandFrame",
        )
    )
    parts.append(
        add_part(
            "cube",
            (0.390, 0.0, 1.253),
            rotation=(math.radians(45), math.radians(-12), 0.0),
            scale=(0.022, 0.036, 0.036),
            bevel=0.004,
            mat=m_rune,
            name="HeroHeadbandRune",
        )
    )
    # Back knot hugging rear skull
    parts.append(
        add_part(
            "sphere",
            (-0.062, 0.0, 1.170),
            scale=(0.050, 0.068, 0.050),
            segments=10,
            rings=8,
            mat=m_band,
            name="HeroBandKnot",
        )
    )
    # 2 gracefully flowing trailing ribbons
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
        parts.append(build_loft(rib_rings, name=f"HeroRibbon_{idx}", mat=m_band, subsurf=1))

    # --- Snug Storm-Fantasy Chest Cuirass, Pauldrons & Runic Belt ---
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
    parts.append(build_loft(cuirass_rings, name="HeroCuirass", mat=m_armor, subsurf=1, sharp_angle_deg=55.0))

    # Gold gorget collar trim snug around neck/chest transition
    parts.append(
        add_part(
            "torus",
            (0.08, 0.0, 0.72),
            rotation=(0.0, math.radians(14), 0.0),
            radius=0.265,
            depth=0.024,
            segments=18,
            minor_segments=6,
            mat=m_gold,
            name="HeroCollarTrim",
        )
    )
    # Central chest crest plate flush on front cuirass
    parts.append(
        add_part(
            "cube",
            (0.395, 0.0, 0.56),
            rotation=(0.0, math.radians(-10), 0.0),
            scale=(0.045, 0.13, 0.17),
            bevel=0.012,
            bevel_segs=2,
            mat=m_gold,
            name="HeroChestCrest",
        )
    )

    # Beveled Layered Shoulder Pauldrons snug on flanks
    for sy in (-1, 1):
        parts.append(
            add_part(
                "sphere",
                (0.02, sy * 0.34, 0.67),
                rotation=(sy * math.radians(24), math.radians(-6), 0.0),
                scale=(0.19, 0.13, 0.145),
                segments=12,
                rings=8,
                mat=m_armor,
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
                mat=m_gold,
                name=f"HeroPauldronRim_{sy}",
            )
        )

    # Snug Leather Belt hugging lower waist + Glowing Runic Belt Buckle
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
            mat=m_leather,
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
            mat=m_gold,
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
            mat=m_rune,
            name="HeroBeltRune",
        )
    )

    # --- Sculpted Layered Wings tucked cleanly along flanks (Left & Right) ---
    for sy in (-1, 1):
        # Sculpted wing arm / covert hugging body side
        parts.append(
            add_part(
                "sphere",
                (-0.08, sy * 0.34, 0.54),
                rotation=(sy * math.radians(14), math.radians(-14), -sy * math.radians(16)),
                scale=(0.24, 0.095, 0.15),
                segments=10,
                rings=8,
                mat=m_feather,
                name=f"HeroWingBase_{sy}",
            )
        )
        # 3 overlapping fanned flight feathers sweeping cleanly backward along flanks
        for fi, (dx, dy, dz, pitch, yaw, flen, fw) in enumerate([
            (-0.08, 0.36, 0.56, 0.08, -0.14, 0.38, 0.105),
            (-0.12, 0.35, 0.50, 0.20, -0.10, 0.35, 0.100),
            (-0.15, 0.33, 0.44, 0.32, -0.06, 0.30, 0.090),
        ]):
            parts.append(
                build_feather(
                    (dx, sy * dy, dz),
                    (sy * math.radians(12), math.radians(180) - pitch, sy * yaw),
                    length=flen,
                    width=fw,
                    thickness=0.026,
                    curve=0.035,
                    mat=m_feather if fi < 2 else m_cream,
                    subsurf=0,
                    name=f"HeroWingFeather_{sy}_{fi}",
                )
            )

    # --- Sculpted Tail Plume (3 layered upturned tail feathers) ---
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
                mat=m_feather if ti == 0 else m_cream,
                subsurf=0,
                name=f"HeroTail_{ti}",
            )
        )

    # --- Anatomical Legs & Sculpted Webbed Feet (Zero Gaps, Solid Pelvis -> Ankle) ---
    for sy in (-1, 1):
        # Feathered drumstick / upper thigh bridging belly to leg cleanly
        parts.append(
            add_part(
                "sphere",
                (-0.02, sy * 0.15, 0.32),
                scale=(0.12, 0.10, 0.11),
                segments=10,
                rings=6,
                mat=m_feather,
                name=f"HeroThigh_{sy}",
            )
        )
        # Continuous tapered leg shank extending from inside thigh deep into foot ankle
        parts.append(
            build_tube_along_spine(
                [
                    (-0.02, sy * 0.15, 0.35),
                    (-0.02, sy * 0.15, 0.18),
                    (0.01, sy * 0.15, 0.03),
                ],
                radii=[0.062, 0.044, 0.048],
                segments=8,
                subsurf=1,
                mat=m_beak,
                name=f"HeroLeg_{sy}",
            )
        )
        # Sculpted webbed foot pad anchored directly around ankle
        parts.append(
            build_loft(
                [
                    make_ellipse_ring((-0.03, sy * 0.15, 0.042), 0.052, 0.055, segments=6, tilt_y=math.radians(90)),
                    make_ellipse_ring((0.08, sy * 0.15, 0.034), 0.038, 0.100, segments=6, tilt_y=math.radians(90)),
                    make_ellipse_ring((0.20, sy * 0.15, 0.024), 0.022, 0.120, segments=6, tilt_y=math.radians(90)),
                ],
                name=f"HeroWebFoot_{sy}",
                mat=m_beak,
                subsurf=1,
            )
        )
        for toe_ang in (-0.30, 0.0, 0.30):
            tx = 0.04 + math.cos(toe_ang) * 0.18
            ty = sy * 0.15 + math.sin(toe_ang) * 0.18
            parts.append(
                build_tube_along_spine(
                    [
                        (0.01, sy * 0.15, 0.045),
                        (0.5 * (0.01 + tx), 0.5 * (sy * 0.15 + ty), 0.036),
                        (tx, ty, 0.022),
                    ],
                    radii=[0.028, 0.022, 0.013],
                    segments=8,
                    subsurf=0,
                    mat=m_beak,
                    name=f"HeroToe_{sy}_{toe_ang:.1f}",
                )
            )

    join_and_export(parts, "SM_DuckHero")


# ---------------------------------------------------------------------------
# 2. Enemy Swarmer (SM_EnemySwarmer) — Sculpted Chitinous Beetle Ravager
# ---------------------------------------------------------------------------

def build_enemy_swarmer():
    clear_scene()
    m_shell = make_mat("M_SwarmerShell", (0.82, 0.14, 0.22, 1.0), roughness=0.26, coat=0.65, coat_roughness=0.12)
    m_dark = make_mat("M_SwarmerDark", (0.14, 0.07, 0.13, 1.0), roughness=0.42, metallic=0.2)
    m_glow = make_mat("M_SwarmerEye", (1.0, 0.84, 0.14, 1.0), roughness=0.15, emission=(1.0, 0.8, 0.1, 1.0), emission_strength=3.2)

    parts = []

    # Sculpted chitinous abdomen + thorax (Subsurf=2)
    body_rings = [
        make_ellipse_ring((-0.44, 0.0, 0.34), 0.08, 0.09, segments=8, tilt_y=math.radians(90)),
        make_ellipse_ring((-0.26, 0.0, 0.40), 0.20, 0.29, segments=8, tilt_y=math.radians(90)),
        make_ellipse_ring((-0.02, 0.0, 0.42), 0.25, 0.34, segments=8, tilt_y=math.radians(90)),
        make_ellipse_ring((0.22, 0.0, 0.40), 0.21, 0.27, segments=8, tilt_y=math.radians(90)),
        make_ellipse_ring((0.40, 0.0, 0.37), 0.14, 0.18, segments=8, tilt_y=math.radians(90)),
    ]
    parts.append(build_loft(body_rings, name="SwarmerCarapace", mat=m_shell, subsurf=2))

    # Armored dark underbelly + segmented dorsal carapace plates
    for idx, (dx, sx, sy_s, sz) in enumerate([
        (-0.22, 0.22, 0.32, 0.09),
        (0.02, 0.24, 0.36, 0.10),
        (0.24, 0.18, 0.28, 0.08),
    ]):
        parts.append(
            add_part(
                "sphere",
                (dx, 0.0, 0.56 - idx * 0.015),
                rotation=(0.0, math.radians(-10), 0.0),
                scale=(sx, sy_s, sz),
                segments=10,
                rings=6,
                mat=m_dark,
                name=f"SwarmerPlate_{idx}",
            )
        )

    # Swept curved dorsal chitin spikes
    for idx, (base, tip) in enumerate([
        ((-0.26, 0.0, 0.54), (-0.48, 0.0, 0.80)),
        ((0.02, 0.20, 0.52), (-0.12, 0.34, 0.72)),
        ((0.02, -0.20, 0.52), (-0.12, -0.34, 0.72)),
    ]):
        mid = (0.5 * (base[0] + tip[0]) + 0.03, 0.5 * (base[1] + tip[1]), 0.5 * (base[2] + tip[2]) + 0.04)
        parts.append(
            build_tube_along_spine(
                [base, mid, tip],
                radii=[0.08, 0.048, 0.010],
                segments=6,
                subsurf=1,
                mat=m_dark,
                name=f"SwarmerSpike_{idx}",
            )
        )

    # Curved serrated mandibles
    for sy in (-1, 1):
        parts.append(
            build_tube_along_spine(
                [
                    (0.36, sy * 0.12, 0.33),
                    (0.54, sy * 0.19, 0.30),
                    (0.66, sy * 0.07, 0.28),
                ],
                radii=[0.055, 0.040, 0.010],
                segments=6,
                subsurf=1,
                mat=m_dark,
                name=f"SwarmerMandible_{sy}",
            )
        )

    # Glowing compound eye clusters
    for sy in (-1, 1):
        parts.append(add_part("sphere", (0.37, sy * 0.13, 0.44), radius=0.058, segments=10, rings=8, mat=m_glow, name=f"SwarmerEyeA_{sy}"))
        parts.append(add_part("sphere", (0.30, sy * 0.19, 0.45), radius=0.034, segments=8, rings=6, mat=m_glow, name=f"SwarmerEyeB_{sy}"))

    # Glowing rear vent stripes
    parts.append(add_part("sphere", (-0.32, 0.0, 0.44), scale=(0.08, 0.18, 0.06), segments=8, rings=6, mat=m_glow, name="SwarmerVent"))

    # 6 Articulated 2-segment chitin legs
    for li, (bx, fx) in enumerate([(-0.22, -0.34), (0.02, 0.04), (0.24, 0.36)]):
        for sy in (-1, 1):
            parts.append(
                build_tube_along_spine(
                    [
                        (bx, sy * 0.24, 0.32),
                        (0.5 * (bx + fx), sy * 0.46, 0.38),
                        (fx, sy * 0.56, 0.03),
                    ],
                    radii=[0.042, 0.034, 0.016],
                    segments=6,
                    subsurf=1,
                    mat=m_dark,
                    name=f"SwarmerLeg_{li}_{sy}",
                )
            )

    join_and_export(parts, "SM_EnemySwarmer")


# ---------------------------------------------------------------------------
# 3. Enemy Spitter (SM_EnemySpitter) — Organic Acid-Sac Artillery Beast
# ---------------------------------------------------------------------------

def build_enemy_spitter():
    clear_scene()
    m_body = make_mat("M_SpitterBody", (0.16, 0.52, 0.25, 1.0), roughness=0.40, coat=0.35, coat_roughness=0.22)
    m_dark = make_mat("M_SpitterDark", (0.09, 0.26, 0.14, 1.0), roughness=0.55)
    m_sac = make_mat(
        "M_SpitterAcid",
        (0.45, 1.0, 0.14, 1.0),
        roughness=0.14,
        coat=0.85,
        emission=(0.38, 1.0, 0.10, 1.0),
        emission_strength=2.6,
    )

    parts = []

    # Sculpted organic crouched body + arched spitting neck (Subsurf=2)
    spine = [
        (-0.36, 0.0, 0.26),
        (-0.14, 0.0, 0.38),
        (0.06, 0.0, 0.58),
        (0.18, 0.0, 0.84),
        (0.40, 0.0, 0.94),
        (0.60, 0.0, 0.92),
    ]
    radii = [
        (0.14, 0.16),
        (0.28, 0.26),
        (0.25, 0.24),
        (0.21, 0.20),
        (0.23, 0.22),
        (0.16, 0.16),
    ]
    parts.append(build_tube_along_spine(spine, radii, segments=8, subsurf=2, mat=m_body, name="SpitterBody"))

    # Flared lip rim & glowing venom throat
    parts.append(
        add_part(
            "torus",
            (0.61, 0.0, 0.92),
            rotation=(0.0, math.radians(82), 0.0),
            radius=0.165,
            depth=0.048,
            segments=16,
            minor_segments=8,
            mat=m_dark,
            name="SpitterMawRim",
        )
    )
    parts.append(add_part("sphere", (0.58, 0.0, 0.92), radius=0.13, segments=12, rings=8, mat=m_sac, name="SpitterVenomOrb"))

    # Bulging organic bioluminescent dorsal acid sac (Subsurf=2 + organic noise)
    parts.append(
        build_organic_blob(
            (-0.22, 0.0, 0.78),
            (0.42, 0.36, 0.36),
            mat=m_sac,
            subsurf=2,
            noise_scale=2.2,
            noise_amp=0.12,
            seed=(3.1, 1.4, 2.7),
            name="SpitterAcidSac",
        )
    )

    # Organic rib straps hugging the glowing acid sac (smooth 24-seg)
    for rx_off in (-0.28, -0.10):
        parts.append(
            add_part(
                "torus",
                (rx_off, 0.0, 0.76),
                rotation=(0.0, math.radians(78), 0.0),
                radius=0.345,
                depth=0.034,
                segments=24,
                minor_segments=8,
                mat=m_dark,
                name=f"SpitterSacRib_{rx_off:.2f}",
            )
        )

    # Glowing eyes along neck/head
    for sy in (-1, 1):
        parts.append(add_part("sphere", (0.42, sy * 0.19, 1.04), radius=0.048, segments=10, rings=6, mat=m_sac, name=f"SpitterEye_{sy}"))

    # 4 Muscular splayed amphibian/insectoid legs anchored solidly INSIDE the torso
    for lx, lz, fx, sy_mul in [(-0.18, 0.38, -0.34, 1.0), (0.06, 0.52, 0.24, 0.96)]:
        for sy in (-1, 1):
            parts.append(
                build_tube_along_spine(
                    [
                        (lx, sy * 0.10, lz),
                        (lx + 0.02, sy * 0.26, lz - 0.06),
                        (0.5 * (lx + fx), sy * 0.40, 0.26),
                        (fx, sy * 0.38 * sy_mul, 0.05),
                    ],
                    radii=[0.105, 0.088, 0.068, 0.062],
                    segments=8,
                    subsurf=1,
                    mat=m_dark,
                    name=f"SpitterLeg_{lx:.1f}_{sy}",
                )
            )
            parts.append(
                add_part(
                    "sphere",
                    (fx + 0.05, sy * 0.38 * sy_mul, 0.052),
                    scale=(0.145, 0.11, 0.055),
                    segments=8,
                    rings=6,
                    mat=m_body,
                    name=f"SpitterFoot_{lx:.1f}_{sy}",
                )
            )

    join_and_export(parts, "SM_EnemySpitter")


# ---------------------------------------------------------------------------
# 4. Enemy Charger (SM_EnemyCharger) — Armored Battering-Ram Juggernaut
# ---------------------------------------------------------------------------

def build_enemy_charger():
    clear_scene()
    m_plate = make_mat("M_ChargerArmor", (0.34, 0.21, 0.17, 1.0), roughness=0.34, metallic=0.58)
    m_hide = make_mat("M_ChargerHide", (0.20, 0.14, 0.12, 1.0), roughness=0.68)
    m_horn = make_mat("M_ChargerHorn", (0.90, 0.84, 0.68, 1.0), roughness=0.32, coat=0.2)
    m_core = make_mat("M_ChargerCore", (1.0, 0.34, 0.07, 1.0), roughness=0.2, emission=(1.0, 0.30, 0.05, 1.0), emission_strength=3.2)

    parts = []

    # Hulking sculpted quadruped torso (Subsurf=2)
    torso_rings = [
        make_ellipse_ring((-0.62, 0.0, 0.72), 0.22, 0.26, segments=8, tilt_y=math.radians(90)),
        make_ellipse_ring((-0.34, 0.0, 0.76), 0.34, 0.38, segments=8, tilt_y=math.radians(90)),
        make_ellipse_ring((0.04, 0.0, 0.82), 0.42, 0.44, segments=8, tilt_y=math.radians(90)),
        make_ellipse_ring((0.40, 0.0, 0.86), 0.45, 0.44, segments=8, tilt_y=math.radians(90)),
        make_ellipse_ring((0.68, 0.0, 0.80), 0.30, 0.32, segments=8, tilt_y=math.radians(90)),
    ]
    parts.append(build_loft(torso_rings, name="ChargerTorso", mat=m_hide, subsurf=2))

    # Segmented beveled dorsal armor plates
    for idx, (px, pz, sx, sy_s, sz, pitch) in enumerate([
        (-0.36, 1.02, 0.38, 0.72, 0.24, -0.15),
        (0.06, 1.12, 0.44, 0.84, 0.28, -0.05),
        (0.46, 1.15, 0.40, 0.82, 0.28, 0.14),
    ]):
        parts.append(
            add_part(
                "cube",
                (px, 0.0, pz),
                rotation=(0.0, pitch, 0.0),
                scale=(sx, sy_s, sz),
                bevel=0.045,
                bevel_segs=2,
                mat=m_plate,
                sharp_angle_deg=55.0,
                name=f"ChargerBackPlate_{idx}",
            )
        )

    # Heavy Armored Battering-Ram Head
    parts.append(
        add_part(
            "cube",
            (0.78, 0.0, 0.82),
            rotation=(0.0, math.radians(12), 0.0),
            scale=(0.46, 0.62, 0.50),
            bevel=0.065,
            bevel_segs=2,
            mat=m_plate,
            sharp_angle_deg=55.0,
            name="ChargerHeadArmor",
        )
    )
    # Recessed molten furnace visor slit
    parts.append(
        add_part(
            "cube",
            (1.01, 0.0, 0.84),
            rotation=(0.0, math.radians(12), 0.0),
            scale=(0.06, 0.46, 0.11),
            bevel=0.015,
            mat=m_core,
            name="ChargerFurnaceVisor",
        )
    )
    # Glowing furnace exhaust vents on flanks
    for sy in (-1, 1):
        parts.append(
            add_part(
                "cube",
                (0.28, sy * 0.45, 0.90),
                rotation=(0.0, math.radians(-18), 0.0),
                scale=(0.24, 0.05, 0.09),
                bevel=0.012,
                mat=m_core,
                name=f"ChargerVent_{sy}",
            )
        )

    # Twin Sweeping Curved Ram Horns (Subsurf=1 smooth curved taper)
    for sy in (-1, 1):
        parts.append(
            build_tube_along_spine(
                [
                    (0.74, sy * 0.28, 0.96),
                    (0.96, sy * 0.44, 0.98),
                    (1.22, sy * 0.40, 1.06),
                    (1.42, sy * 0.24, 1.24),
                ],
                radii=[0.135, 0.105, 0.065, 0.014],
                segments=8,
                subsurf=1,
                mat=m_horn,
                name=f"ChargerHorn_{sy}",
            )
        )

    # 4 Muscular Armored Hoofed Legs anchored deeply into torso shoulders/hips
    for lx, lz in [(0.36, 0.80), (-0.34, 0.74)]:
        for sy in (-1, 1):
            # Rounded armored shoulder/hip boss bridging torso and upper leg
            parts.append(
                add_part(
                    "sphere",
                    (lx, sy * 0.34, lz - 0.08),
                    scale=(0.24, 0.19, 0.22),
                    segments=10,
                    rings=8,
                    mat=m_plate,
                    name=f"ChargerHip_{lx:.1f}_{sy}",
                )
            )
            parts.append(
                build_tube_along_spine(
                    [
                        (lx, sy * 0.24, lz),
                        (lx, sy * 0.35, 0.56),
                        (lx + 0.02, sy * 0.36, 0.32),
                        (lx + 0.04, sy * 0.36, 0.05),
                    ],
                    radii=[0.18, 0.16, 0.13, 0.145],
                    segments=8,
                    subsurf=1,
                    mat=m_hide,
                    name=f"ChargerLeg_{lx:.1f}_{sy}",
                )
            )
            # Sculpted shin armor greave hugging leg front
            parts.append(
                add_part(
                    "cube",
                    (lx + 0.07, sy * 0.36, 0.34),
                    scale=(0.19, 0.23, 0.32),
                    bevel=0.036,
                    bevel_segs=2,
                    mat=m_plate,
                    name=f"ChargerGreave_{lx:.1f}_{sy}",
                )
            )

    join_and_export(parts, "SM_EnemyCharger")


# ---------------------------------------------------------------------------
# 5. Enemy Weaver (SM_EnemyWeaver) — Draped Arcane Robed Sorcerer
# ---------------------------------------------------------------------------

def build_enemy_weaver():
    clear_scene()
    m_robe = make_mat("M_WeaverRobe", (0.24, 0.10, 0.44, 1.0), roughness=0.62)
    m_trim = make_mat("M_WeaverTrim", (0.86, 0.68, 0.26, 1.0), roughness=0.26, metallic=0.84)
    m_rune = make_mat(
        "M_WeaverArcane",
        (0.74, 0.26, 1.0, 1.0),
        roughness=0.14,
        coat=0.9,
        emission=(0.72, 0.22, 1.0, 1.0),
        emission_strength=3.4,
    )

    parts = []

    # Draped Fluted Arcane Robe (Subsurf=2 with cloth drapery flutes)
    robe_rings = [
        make_ellipse_ring((0.0, 0.0, 0.08), 0.48, 0.44, segments=12, flute_amp=0.11, flute_count=6),
        make_ellipse_ring((0.0, 0.0, 0.45), 0.38, 0.35, segments=12, flute_amp=0.08, flute_count=6),
        make_ellipse_ring((0.0, 0.0, 0.90), 0.25, 0.24, segments=12, flute_amp=0.04, flute_count=6),
        make_ellipse_ring((0.0, 0.0, 1.24), 0.34, 0.30, segments=12, flute_amp=0.03, flute_count=6),
        make_ellipse_ring((0.0, 0.0, 1.38), 0.16, 0.16, segments=12),
    ]
    parts.append(build_loft(robe_rings, name="WeaverRobe", mat=m_robe, subsurf=1))

    # Gilded arcane sash / waist belt & shoulder collar
    parts.append(add_part("torus", (0.0, 0.0, 0.90), radius=0.26, depth=0.032, segments=20, minor_segments=8, mat=m_trim, name="WeaverBelt"))
    parts.append(add_part("torus", (0.0, 0.0, 1.28), radius=0.31, depth=0.042, segments=20, minor_segments=8, mat=m_trim, name="WeaverMantleTrim"))

    # High draped crescent arcane collar cleanly BEHIND the floating crystal head
    collar_rings = [
        make_ellipse_ring((-0.18, 0.0, 1.28), 0.12, 0.32, segments=10, tilt_y=-0.22),
        make_ellipse_ring((-0.26, 0.0, 1.56), 0.10, 0.34, segments=10, tilt_y=-0.32),
        make_ellipse_ring((-0.30, 0.0, 1.80), 0.05, 0.16, segments=10, tilt_y=-0.45),
    ]
    parts.append(build_loft(collar_rings, name="WeaverHoodCrest", mat=m_robe, subsurf=1))

    # Floating Faceted Arcane Core Head + Twin Orbiting Astrolabe Rings (cleanly framed in front of collar)
    parts.append(build_crystal_shard((0.04, 0.0, 1.58), (0, 0, 0), radius=0.18, height_top=0.28, height_bot=0.22, sides=8, mat=m_rune, bevel=0.015, name="WeaverCoreHead"))
    parts.append(
        add_part(
            "torus",
            (0.0, 0.0, 1.58),
            rotation=(math.radians(65), math.radians(15), 0.0),
            radius=0.44,
            depth=0.028,
            segments=24,
            minor_segments=8,
            mat=m_trim,
            name="WeaverHaloA",
        )
    )
    parts.append(
        add_part(
            "torus",
            (0.0, 0.0, 1.58),
            rotation=(math.radians(-58), math.radians(32), 0.0),
            radius=0.36,
            depth=0.020,
            segments=24,
            minor_segments=8,
            mat=m_rune,
            name="WeaverHaloB",
        )
    )

    # 3 Orbiting Sculpted Arcane Crystal Shards
    for i in range(3):
        ang = i * (2 * math.pi / 3)
        parts.append(
            build_crystal_shard(
                (math.cos(ang) * 0.56, math.sin(ang) * 0.56, 1.12 + 0.08 * (i % 2)),
                (math.radians(12), math.radians(-10), ang),
                radius=0.085,
                height_top=0.26,
                height_bot=0.16,
                sides=6,
                mat=m_rune,
                bevel=0.010,
                name=f"WeaverShard_{i}",
            )
        )

    join_and_export(parts, "SM_EnemyWeaver")


# ---------------------------------------------------------------------------
# 6. Boss Duck (SM_BossDuck) — Sovereign Obsidian-Gold War Duck
# ---------------------------------------------------------------------------

def build_boss_duck():
    clear_scene()
    m_dark = make_mat("M_BossObsidian", (0.11, 0.09, 0.16, 1.0), roughness=0.28, metallic=0.72, coat=0.25)
    m_plumage = make_mat("M_BossPlumage", (0.17, 0.14, 0.24, 1.0), roughness=0.52)
    m_gold = make_mat("M_BossGold", (0.95, 0.72, 0.18, 1.0), roughness=0.22, metallic=0.90)
    m_core = make_mat(
        "M_BossCore",
        (1.0, 0.16, 0.26, 1.0),
        roughness=0.12,
        coat=0.9,
        emission=(1.0, 0.14, 0.24, 1.0),
        emission_strength=4.2,
    )

    parts = []

    # Massive Sculpted War-Duck Torso + Muscular Armored Neck (12-seg + Subsurf=1 = 24 smooth radial segs)
    torso_rings = [
        make_ellipse_ring((0.02, 0.0, 0.72), 0.42, 0.44, segments=12),
        make_ellipse_ring((0.00, 0.0, 0.98), 0.86, 0.82, segments=12),
        make_ellipse_ring((0.04, 0.0, 1.32), 1.06, 0.96, segments=12),
        make_ellipse_ring((0.18, 0.0, 1.68), 0.88, 0.84, segments=12),
        make_ellipse_ring((0.34, 0.0, 2.02), 0.54, 0.54, segments=12),
        make_ellipse_ring((0.40, 0.0, 2.34), 0.46, 0.45, segments=12),
    ]
    parts.append(build_loft(torso_rings, name="BossTorso", mat=m_dark, subsurf=1))

    # Massive armored duck rump/tail-base bridging into tail plume
    boss_rump_rings = [
        make_ellipse_ring((-0.26, 0.0, 1.32), 0.56, 0.68, segments=8, tilt_y=math.radians(90)),
        make_ellipse_ring((-0.64, 0.0, 1.38), 0.40, 0.48, segments=8, tilt_y=math.radians(90)),
        make_ellipse_ring((-0.96, 0.0, 1.46), 0.18, 0.22, segments=8, tilt_y=math.radians(90)),
    ]
    parts.append(build_loft(boss_rump_rings, name="BossRump", mat=m_dark, subsurf=1))

    # Gilded imperial gorget collar framing the muscular neck
    parts.append(
        add_part(
            "torus",
            (0.32, 0.0, 2.04),
            rotation=(0.0, math.radians(16), 0.0),
            radius=0.56,
            depth=0.068,
            segments=18,
            minor_segments=6,
            mat=m_gold,
            name="BossGorget",
        )
    )

    # Recessed Crimson Chest Reactor Core + Gilded Octagonal Collar Frame
    parts.append(
        add_part(
            "torus",
            (1.00, 0.0, 1.42),
            rotation=(0.0, math.radians(78), 0.0),
            radius=0.40,
            depth=0.085,
            segments=16,
            minor_segments=8,
            mat=m_gold,
            name="BossCoreFrame",
        )
    )
    parts.append(
        build_crystal_shard(
            (1.02, 0.0, 1.42),
            (0.0, math.radians(82), 0.0),
            radius=0.33,
            height_top=0.30,
            height_bot=0.20,
            sides=8,
            mat=m_core,
            bevel=0.018,
            name="BossCoreCrystal",
        )
    )
    # Glowing rib vents embedded flush along the upper chest sides
    for sy in (-1, 1):
        for ri in range(2):
            parts.append(
                add_part(
                    "cube",
                    (0.72 - ri * 0.10, sy * (0.62 + ri * 0.08), 1.54 - ri * 0.24),
                    rotation=(0.0, math.radians(10), sy * math.radians(48)),
                    scale=(0.08, 0.26, 0.075),
                    bevel=0.014,
                    mat=m_core,
                    name=f"BossChestVent_{sy}_{ri}",
                )
            )

    # Layered Imperial Gold & Obsidian Shoulder Pauldrons
    for sy in (-1, 1):
        parts.append(
            add_part(
                "sphere",
                (0.16, sy * 1.06, 1.90),
                rotation=(sy * math.radians(24), 0.0, 0.0),
                scale=(0.56, 0.34, 0.42),
                segments=12,
                rings=8,
                mat=m_gold,
                name=f"BossPauldronTop_{sy}",
            )
        )
        parts.append(
            add_part(
                "sphere",
                (0.16, sy * 1.14, 1.66),
                rotation=(sy * math.radians(18), 0.0, 0.0),
                scale=(0.48, 0.26, 0.28),
                segments=10,
                rings=6,
                mat=m_dark,
                name=f"BossPauldronLower_{sy}",
            )
        )
        # Pauldron war spike
        parts.append(
            build_tube_along_spine(
                [
                    (0.16, sy * 1.16, 2.10),
                    (0.10, sy * 1.32, 2.38),
                    (0.02, sy * 1.44, 2.60),
                ],
                radii=[0.11, 0.065, 0.014],
                segments=6,
                subsurf=1,
                mat=m_gold,
                name=f"BossPauldronSpike_{sy}",
            )
        )

    # Swept Armored War Wings (4 layered obsidian blades per side)
    for sy in (-1, 1):
        for fi, (dx, dy, dz, pitch, flen) in enumerate([
            (-0.10, 1.02, 1.56, 0.14, 1.12),
            (-0.22, 0.96, 1.36, 0.30, 1.02),
            (-0.34, 0.88, 1.16, 0.46, 0.88),
        ]):
            parts.append(
                build_feather(
                    (dx, sy * dy, dz),
                    (sy * math.radians(18), math.radians(180) - pitch, -sy * math.radians(14)),
                    length=flen,
                    width=0.28,
                    thickness=0.075,
                    curve=0.14,
                    mat=m_plumage if fi % 2 == 0 else m_dark,
                    subsurf=1,
                    name=f"BossWing_{sy}_{fi}",
                )
            )

    # Sculpted Tail Plume
    for ti, (dy, yaw) in enumerate([(0.0, 0.0), (0.24, 0.28), (-0.24, -0.28)]):
        parts.append(
            build_feather(
                (-0.85, dy, 1.42),
                (0.0, math.radians(150), yaw),
                length=0.85 if ti == 0 else 0.68,
                width=0.28,
                thickness=0.08,
                curve=0.15,
                mat=m_plumage,
                subsurf=1,
                name=f"BossTail_{ti}",
            )
        )

    # Fierce Sculpted Boss Head fused seamlessly onto muscular neck (12-seg + Subsurf=1)
    head_rings = [
        make_ellipse_ring((0.40, 0.0, 2.02), 0.46, 0.44, segments=12),
        make_ellipse_ring((0.44, 0.0, 2.38), 0.62, 0.58, segments=12),
        make_ellipse_ring((0.44, 0.0, 2.72), 0.58, 0.54, segments=12),
        make_ellipse_ring((0.42, 0.0, 2.98), 0.40, 0.38, segments=12),
    ]
    parts.append(build_loft(head_rings, name="BossHead", mat=m_dark, subsurf=1))

    # Scowling Armored Brow Plate + Blazing Crimson Eyes
    for sy in (-1, 1):
        parts.append(
            add_part(
                "cube",
                (0.86, sy * 0.28, 2.84),
                rotation=(sy * math.radians(-22), math.radians(12), sy * math.radians(18)),
                scale=(0.30, 0.30, 0.11),
                bevel=0.025,
                bevel_segs=2,
                mat=m_gold,
                name=f"BossBrow_{sy}",
            )
        )
        parts.append(add_part("sphere", (0.86, sy * 0.30, 2.70), radius=0.115, segments=10, rings=8, mat=m_core, name=f"BossEye_{sy}"))

    # Sculpted Armored Gilded War Beak (Upper + Lower, Subsurf=1)
    boss_beak_rings = []
    for x, zb, zt, hw in [
        (0.76, 2.34, 2.62, 0.28),
        (1.04, 2.32, 2.58, 0.30),
        (1.30, 2.28, 2.50, 0.28),
        (1.48, 2.22, 2.38, 0.16),
    ]:
        zm = 0.5 * (zb + zt)
        boss_beak_rings.append([
            (x, 0.0, zt + 0.03),
            (x, hw * 0.72, zt - 0.02),
            (x, hw, zm),
            (x, 0.0, zb),
            (x, -hw, zm),
            (x, -hw * 0.72, zt - 0.02),
        ])
    parts.append(build_loft(boss_beak_rings, name="BossUpperBeak", mat=m_gold, subsurf=1))
    parts.append(
        add_part(
            "cube",
            (1.06, 0.0, 2.24),
            rotation=(0.0, math.radians(6), 0.0),
            scale=(0.56, 0.42, 0.14),
            bevel=0.035,
            bevel_segs=2,
            mat=m_gold,
            name="BossLowerBeak",
        )
    )

    # Ornate Royal Spiked Crown + Central Crimson Jewel
    parts.append(
        add_part(
            "cylinder",
            (0.42, 0.0, 3.08),
            radius=0.46,
            depth=0.22,
            segments=16,
            bevel=0.025,
            bevel_segs=2,
            mat=m_gold,
            sharp_angle_deg=50.0,
            name="BossCrownBand",
        )
    )
    parts.append(add_part("torus", (0.42, 0.0, 3.00), radius=0.47, depth=0.045, segments=18, minor_segments=6, mat=m_gold, name="BossCrownRim"))
    parts.append(
        build_crystal_shard(
            (0.88, 0.0, 3.12),
            (0.0, math.radians(90), 0.0),
            radius=0.09,
            height_top=0.14,
            height_bot=0.06,
            sides=6,
            mat=m_core,
            bevel=0.008,
            name="BossCrownJewel",
        )
    )
    for i in range(5):
        ang = i * (2 * math.pi / 5)
        bx = 0.42 + math.cos(ang) * 0.39
        by = math.sin(ang) * 0.39
        tx = 0.42 + math.cos(ang) * 0.48
        ty = math.sin(ang) * 0.48
        parts.append(
            build_tube_along_spine(
                [(bx, by, 3.16), (0.5 * (bx + tx), 0.5 * (by + ty), 3.42), (tx, ty, 3.68)],
                radii=[0.095, 0.055, 0.014],
                segments=6,
                subsurf=1,
                mat=m_gold,
                name=f"BossCrownSpire_{i}",
            )
        )

    # Massive Armored Legs & Sculpted Clawed War-Boots (Solid Belly -> Ankle -> Boot)
    for sy in (-1, 1):
        # Armored hip thigh boss bridging lower belly to leg
        parts.append(
            add_part(
                "sphere",
                (0.08, sy * 0.44, 0.92),
                scale=(0.34, 0.28, 0.30),
                segments=10,
                rings=6,
                mat=m_dark,
                name=f"BossThigh_{sy}",
            )
        )
        # Heavy leg pillar anchored deep inside thigh down into foot
        parts.append(
            build_tube_along_spine(
                [(0.08, sy * 0.45, 1.02), (0.10, sy * 0.46, 0.54), (0.14, sy * 0.46, 0.14)],
                radii=[0.26, 0.20, 0.23],
                segments=8,
                subsurf=1,
                mat=m_dark,
                name=f"BossLeg_{sy}",
            )
        )
        # Gilded knee greave plate
        parts.append(
            add_part(
                "sphere",
                (0.28, sy * 0.46, 0.56),
                scale=(0.14, 0.18, 0.22),
                segments=8,
                rings=6,
                mat=m_gold,
                name=f"BossKneePlate_{sy}",
            )
        )
        # Sculpted tapered armored webbed war-boot (replaces boxy cube!)
        parts.append(
            build_loft(
                [
                    make_ellipse_ring((-0.14, sy * 0.46, 0.16), 0.16, 0.20, segments=6, tilt_y=math.radians(90)),
                    make_ellipse_ring((0.20, sy * 0.46, 0.15), 0.16, 0.28, segments=6, tilt_y=math.radians(90)),
                    make_ellipse_ring((0.64, sy * 0.46, 0.11), 0.10, 0.34, segments=6, tilt_y=math.radians(90)),
                ],
                name=f"BossFoot_{sy}",
                mat=m_dark,
                subsurf=1,
            )
        )
        # 3 gilded curved armored talons anchored solidly into the boot front
        for ta in (-0.34, 0.0, 0.34):
            parts.append(
                build_tube_along_spine(
                    [
                        (0.54, sy * 0.46 + math.sin(ta) * 0.22, 0.13),
                        (0.76, sy * 0.46 + math.sin(ta) * 0.30, 0.12),
                        (0.92, sy * 0.46 + math.sin(ta) * 0.34, 0.05),
                    ],
                    radii=[0.085, 0.058, 0.018],
                    segments=8,
                    subsurf=0,
                    mat=m_gold,
                    name=f"BossClaw_{sy}_{ta:.1f}",
                )
            )

    join_and_export(parts, "SM_BossDuck")


# ---------------------------------------------------------------------------
# 7. Boss Pylon (SM_BossPylon) — Runic Arcane Containment Obelisk
# ---------------------------------------------------------------------------

def build_boss_pylon():
    clear_scene()
    m_stone = make_mat("M_PylonStone", (0.20, 0.22, 0.28, 1.0), roughness=0.72)
    m_metal = make_mat("M_PylonMetal", (0.48, 0.38, 0.24, 1.0), roughness=0.28, metallic=0.84)
    m_crystal = make_mat(
        "M_PylonCrystal",
        (0.18, 0.86, 1.0, 1.0),
        roughness=0.10,
        coat=0.95,
        emission=(0.14, 0.84, 1.0, 1.0),
        emission_strength=3.6,
    )

    parts = []

    # Stepped octagonal carved stone plinth
    parts.append(add_part("cylinder", (0, 0, 0.18), radius=0.92, depth=0.36, segments=8, bevel=0.035, bevel_segs=2, mat=m_stone, sharp_angle_deg=48.0, name="PylonBase1"))
    parts.append(add_part("cylinder", (0, 0, 0.48), radius=0.68, depth=0.28, segments=8, bevel=0.03, bevel_segs=2, mat=m_stone, sharp_angle_deg=48.0, name="PylonBase2"))
    parts.append(add_part("torus", (0, 0, 0.62), radius=0.58, depth=0.055, segments=16, minor_segments=8, mat=m_metal, name="PylonBaseRing"))

    # 4 Arched Stone Buttress Claws cradling the floating crystal
    for i in range(4):
        ang = i * (math.pi / 2) + math.pi / 4
        ca, sa = math.cos(ang), math.sin(ang)
        parts.append(
            build_tube_along_spine(
                [
                    (ca * 0.72, sa * 0.72, 0.32),
                    (ca * 0.86, sa * 0.86, 1.05),
                    (ca * 0.64, sa * 0.64, 1.80),
                ],
                radii=[0.13, 0.10, 0.045],
                segments=6,
                subsurf=1,
                mat=m_stone,
                sharp_angle_deg=55.0,
                name=f"PylonClaw_{i}",
            )
        )

    # Central sculpted double-terminated arcane crystal + 3 satellite shards
    parts.append(build_crystal_shard((0, 0, 1.88), (0, 0, 0), radius=0.38, height_top=1.32, height_bot=0.82, sides=6, mat=m_crystal, bevel=0.02, name="PylonMainCrystal"))
    for i in range(3):
        ang = i * (2 * math.pi / 3)
        parts.append(
            build_crystal_shard(
                (math.cos(ang) * 0.40, math.sin(ang) * 0.40, 1.65 + 0.12 * i),
                (math.radians(14), math.radians(-10), ang),
                radius=0.14,
                height_top=0.58,
                height_bot=0.30,
                sides=6,
                mat=m_crystal,
                bevel=0.012,
                name=f"PylonShard_{i}",
            )
        )

    # Twin tilted concentric containment rings
    parts.append(add_part("torus", (0, 0, 1.82), rotation=(math.radians(18), math.radians(-12), 0), radius=0.76, depth=0.048, segments=24, minor_segments=8, mat=m_metal, name="PylonRingOuter"))
    parts.append(add_part("torus", (0, 0, 1.82), rotation=(math.radians(-22), math.radians(16), 0), radius=0.60, depth=0.032, segments=22, minor_segments=8, mat=m_crystal, name="PylonRingInner"))

    join_and_export(parts, "SM_BossPylon")


# ---------------------------------------------------------------------------
# 8. Loot Chest (SM_LootChest) — Reinforced Oak & Gold Fantasy Chest
# ---------------------------------------------------------------------------

def build_loot_chest():
    clear_scene()
    m_wood = make_mat("M_ChestWood", (0.38, 0.21, 0.09, 1.0), roughness=0.62)
    m_wood_dark = make_mat("M_ChestWoodDark", (0.24, 0.13, 0.06, 1.0), roughness=0.68)
    m_gold = make_mat("M_ChestGold", (0.95, 0.74, 0.20, 1.0), roughness=0.22, metallic=0.88)
    m_iron = make_mat("M_ChestIron", (0.22, 0.24, 0.28, 1.0), roughness=0.36, metallic=0.80)
    m_gem = make_mat("M_ChestGem", (0.18, 0.92, 1.0, 1.0), roughness=0.08, coat=1.0, emission=(0.16, 0.90, 1.0, 1.0), emission_strength=2.8)

    parts = []

    # Carved base feet & main oak chest body
    parts.append(add_part("cube", (0.0, 0.0, 0.34), scale=(0.74, 1.14, 0.56), bevel=0.035, bevel_segs=2, mat=m_wood, sharp_angle_deg=50.0, name="ChestBody"))
    parts.append(add_part("cube", (0.0, 0.0, 0.06), scale=(0.80, 1.20, 0.12), bevel=0.025, bevel_segs=2, mat=m_wood_dark, sharp_angle_deg=50.0, name="ChestPlinth"))

    # Smooth arched barrel-vault lid
    parts.append(
        add_part(
            "cylinder",
            (0.0, 0.0, 0.62),
            rotation=(math.radians(90), 0, 0),
            radius=0.38,
            depth=1.16,
            segments=20,
            bevel=0.02,
            bevel_segs=2,
            mat=m_wood,
            sharp_angle_deg=50.0,
            name="ChestLid",
        )
    )
    # Recessed horizontal wooden plank trim lines (proud of body, zero coplanar overlap)
    for pz in (0.24, 0.44):
        parts.append(add_part("cube", (0.0, 0.0, pz), scale=(0.765, 1.165, 0.026), bevel=0.008, mat=m_wood_dark, name=f"ChestSeam_{pz:.2f}"))

    # Ornate Gold Straps wrapping body & arched lid (sits cleanly above plinth, proud of x=+-0.40)
    for sy in (-0.42, 0.42):
        parts.append(add_part("cube", (0.0, sy, 0.37), scale=(0.82, 0.11, 0.54), bevel=0.018, bevel_segs=2, mat=m_gold, sharp_angle_deg=50.0, name=f"ChestStrapBody_{sy:.2f}"))
        parts.append(
            add_part(
                "cylinder",
                (0.0, sy, 0.62),
                rotation=(math.radians(90), 0, 0),
                radius=0.405,
                depth=0.11,
                segments=20,
                bevel=0.015,
                bevel_segs=2,
                mat=m_gold,
                sharp_angle_deg=50.0,
                name=f"ChestStrapLid_{sy:.2f}",
            )
        )
        # Decorative rivets on front strap
        for rz in (0.22, 0.46):
            parts.append(add_part("sphere", (0.405, sy, rz), radius=0.024, segments=8, rings=6, mat=m_gold, name=f"ChestRivet_{sy:.2f}_{rz:.2f}"))

    # Gold rim trim along lid split
    parts.append(add_part("cube", (0.0, 0.0, 0.62), scale=(0.81, 1.21, 0.06), bevel=0.015, bevel_segs=2, mat=m_gold, name="ChestRimTrim"))

    # Side iron carry handles
    for sy in (-1, 1):
        parts.append(
            add_part(
                "torus",
                (0.0, sy * 0.60, 0.38),
                rotation=(math.radians(90), 0, 0),
                radius=0.11,
                depth=0.022,
                segments=14,
                minor_segments=6,
                mat=m_iron,
                name=f"ChestHandle_{sy}",
            )
        )

    # Ornate Escutcheon Lockplate + Faceted Glowing Gem
    parts.append(add_part("cube", (0.41, 0.0, 0.58), scale=(0.08, 0.24, 0.28), bevel=0.022, bevel_segs=2, mat=m_gold, name="ChestLockPlate"))
    parts.append(
        build_crystal_shard(
            (0.455, 0.0, 0.59),
            (0.0, math.radians(90), 0.0),
            radius=0.085,
            height_top=0.08,
            height_bot=0.04,
            sides=8,
            mat=m_gem,
            bevel=0.008,
            name="ChestLockGem",
        )
    )

    join_and_export(parts, "SM_LootChest")


# ---------------------------------------------------------------------------
# 9. Risk Shrine (SM_RiskShrine) — Horned Obsidian Blood Altar
# ---------------------------------------------------------------------------

def build_risk_shrine():
    clear_scene()
    m_stone = make_mat("M_ShrineStone", (0.18, 0.16, 0.22, 1.0), roughness=0.78)
    m_metal = make_mat("M_ShrineMetal", (0.28, 0.24, 0.28, 1.0), roughness=0.32, metallic=0.80)
    m_blood = make_mat(
        "M_ShrineBlood",
        (1.0, 0.10, 0.16, 1.0),
        roughness=0.10,
        coat=0.95,
        emission=(1.0, 0.08, 0.14, 1.0),
        emission_strength=3.8,
    )

    parts = []

    # Tiered octagonal altar steps
    parts.append(add_part("cylinder", (0, 0, 0.12), radius=1.02, depth=0.24, segments=8, bevel=0.03, bevel_segs=2, mat=m_stone, sharp_angle_deg=48.0, name="ShrineStep1"))
    parts.append(add_part("cylinder", (0, 0, 0.32), radius=0.82, depth=0.18, segments=8, bevel=0.025, bevel_segs=2, mat=m_stone, sharp_angle_deg=48.0, name="ShrineStep2"))

    # Fluted sacrificial pedestal body
    ped_rings = [
        make_ellipse_ring((0, 0, 0.40), 0.42, 0.58, segments=12, flute_amp=0.04, flute_count=8),
        make_ellipse_ring((0, 0, 0.72), 0.34, 0.46, segments=12, flute_amp=0.05, flute_count=8),
        make_ellipse_ring((0, 0, 1.06), 0.44, 0.62, segments=12, flute_amp=0.03, flute_count=8),
    ]
    parts.append(build_loft(ped_rings, name="ShrinePedestal", mat=m_stone, subsurf=1, sharp_angle_deg=50.0))

    # Carved sacrificial basin & recessed glowing blood rune strips
    parts.append(add_part("torus", (0, 0, 1.12), radius=0.42, depth=0.065, segments=18, minor_segments=8, mat=m_metal, name="ShrineBasinRim"))
    parts.append(add_part("cylinder", (0, 0, 1.10), radius=0.38, depth=0.05, segments=14, mat=m_blood, name="ShrineBloodPool"))
    for sx in (-0.37, 0.37):
        parts.append(add_part("cube", (sx, 0, 0.74), scale=(0.04, 0.14, 0.46), bevel=0.01, mat=m_blood, name=f"ShrineRune_{sx:.2f}"))

    # Twin Sweeping Curved Obsidian Altar Horns
    for sy in (-1, 1):
        parts.append(
            build_tube_along_spine(
                [
                    (0.0, sy * 0.48, 0.96),
                    (0.0, sy * 0.74, 1.38),
                    (0.0, sy * 0.66, 1.88),
                    (0.0, sy * 0.38, 2.26),
                ],
                radii=[0.17, 0.13, 0.085, 0.018],
                segments=8,
                subsurf=1,
                mat=m_stone,
                name=f"ShrineHorn_{sy}",
            )
        )

    # Floating Faceted Blood-Ruby Heart + Iron Thorn Ring
    parts.append(build_crystal_shard((0, 0, 1.72), (0, 0, 0), radius=0.25, height_top=0.40, height_bot=0.34, sides=8, mat=m_blood, bevel=0.015, name="ShrineBloodCrystal"))
    parts.append(add_part("torus", (0, 0, 1.72), rotation=(math.radians(72), 0, 0), radius=0.42, depth=0.026, segments=20, minor_segments=8, mat=m_metal, name="ShrineThornRing"))

    join_and_export(parts, "SM_RiskShrine")


# ---------------------------------------------------------------------------
# 10. Revive Totem (SM_ReviveTotem) — Sanctuary Marble & Emerald Halo Obelisk
# ---------------------------------------------------------------------------

def build_revive_totem():
    clear_scene()
    m_stone = make_mat("M_TotemStone", (0.80, 0.78, 0.73, 1.0), roughness=0.58)
    m_gold = make_mat("M_TotemGold", (0.92, 0.74, 0.24, 1.0), roughness=0.24, metallic=0.86)
    m_heal = make_mat(
        "M_TotemHeal",
        (0.20, 1.0, 0.56, 1.0),
        roughness=0.10,
        coat=0.95,
        emission=(0.16, 1.0, 0.52, 1.0),
        emission_strength=3.2,
    )

    parts = []

    # Stepped circular sanctuary plinth
    parts.append(add_part("cylinder", (0, 0, 0.12), radius=0.78, depth=0.24, segments=16, bevel=0.028, bevel_segs=2, mat=m_stone, sharp_angle_deg=50.0, name="TotemBase1"))
    parts.append(add_part("cylinder", (0, 0, 0.30), radius=0.58, depth=0.16, segments=16, bevel=0.022, bevel_segs=2, mat=m_stone, sharp_angle_deg=50.0, name="TotemBase2"))
    parts.append(add_part("torus", (0, 0, 0.38), radius=0.46, depth=0.042, segments=20, minor_segments=8, mat=m_gold, name="TotemBaseGold"))

    # Fluted tapered marble obelisk shaft
    shaft_rings = [
        make_ellipse_ring((0, 0, 0.38), 0.34, 0.34, segments=12, flute_amp=0.04, flute_count=6),
        make_ellipse_ring((0, 0, 1.00), 0.28, 0.28, segments=12, flute_amp=0.04, flute_count=6),
        make_ellipse_ring((0, 0, 1.58), 0.24, 0.24, segments=12, flute_amp=0.03, flute_count=6),
    ]
    parts.append(build_loft(shaft_rings, name="TotemShaft", mat=m_stone, subsurf=1, sharp_angle_deg=50.0))

    # Gilded collar bands
    parts.append(add_part("torus", (0, 0, 1.08), radius=0.31, depth=0.038, segments=18, minor_segments=8, mat=m_gold, name="TotemMidGold"))
    parts.append(add_part("torus", (0, 0, 1.56), radius=0.26, depth=0.035, segments=18, minor_segments=8, mat=m_gold, name="TotemTopGold"))

    # Sculpted guardian wing arms sweeping gracefully upward
    for sy in (-1, 1):
        parts.append(
            build_tube_along_spine(
                [
                    (0.0, sy * 0.24, 1.12),
                    (0.0, sy * 0.56, 1.24),
                    (0.0, sy * 0.68, 1.58),
                    (0.0, sy * 0.56, 1.88),
                ],
                radii=[0.11, 0.095, 0.075, 0.030],
                segments=8,
                subsurf=1,
                mat=m_stone,
                name=f"TotemWingArm_{sy}",
            )
        )

    # Floating Radiant Sanctuary Halo + Emerald Heart Crystal
    parts.append(add_part("torus", (0, 0, 2.02), rotation=(0, math.radians(90), 0), radius=0.40, depth=0.052, segments=26, minor_segments=10, mat=m_heal, name="TotemHalo"))
    parts.append(build_crystal_shard((0, 0, 2.02), (0, 0, 0), radius=0.17, height_top=0.28, height_bot=0.24, sides=8, mat=m_heal, bevel=0.012, name="TotemHeart"))

    join_and_export(parts, "SM_ReviveTotem")


# ---------------------------------------------------------------------------
# 11. Crafting Station (SM_CraftingStation) — Banded Stump, Classic Anvil & Ember
# ---------------------------------------------------------------------------

def build_crafting_station():
    clear_scene()
    m_wood = make_mat("M_ForgeWood", (0.34, 0.20, 0.11, 1.0), roughness=0.78)
    m_iron = make_mat("M_ForgeIron", (0.20, 0.22, 0.27, 1.0), roughness=0.30, metallic=0.85)
    m_handle = make_mat("M_ForgeHandle", (0.48, 0.29, 0.14, 1.0), roughness=0.65)
    m_ember = make_mat(
        "M_ForgeEmber",
        (1.0, 0.50, 0.08, 1.0),
        roughness=0.20,
        emission=(1.0, 0.44, 0.05, 1.0),
        emission_strength=3.5,
    )

    parts = []

    # Organic flared-root tree stump anvil block with bark flutes
    stump_rings = [
        make_ellipse_ring((0, 0, 0.00), 0.66, 0.64, segments=14, flute_amp=0.10, flute_count=7),
        make_ellipse_ring((0, 0, 0.22), 0.56, 0.55, segments=14, flute_amp=0.06, flute_count=7),
        make_ellipse_ring((0, 0, 0.54), 0.54, 0.53, segments=14, flute_amp=0.04, flute_count=7),
        make_ellipse_ring((0, 0, 0.68), 0.55, 0.54, segments=14, flute_amp=0.03, flute_count=7),
    ]
    parts.append(build_loft(stump_rings, name="ForgeStump", mat=m_wood, subsurf=1, sharp_angle_deg=55.0))

    # Iron reinforcement hoops cinched snugly around the stump bark
    for hz, hr in ((0.24, 0.558), (0.54, 0.525)):
        parts.append(add_part("torus", (0, 0, hz), radius=hr, depth=0.032, segments=22, minor_segments=8, mat=m_iron, name=f"ForgeHoop_{hz:.2f}"))

    # Classic Sculpted Blacksmith Anvil (wide base, pinched waist, flat face, tapering horn)
    anvil_rings = [
        # Base foot
        [(-0.28, -0.44, 0.68), (0.28, -0.44, 0.68), (0.28, 0.44, 0.68), (-0.28, 0.44, 0.68)],
        [(-0.22, -0.34, 0.78), (0.22, -0.34, 0.78), (0.22, 0.34, 0.78), (-0.22, 0.34, 0.78)],
        # Pinched waist
        [(-0.16, -0.26, 0.88), (0.16, -0.26, 0.88), (0.16, 0.26, 0.88), (-0.16, 0.26, 0.88)],
        # Wide working face & heel
        [(-0.25, -0.52, 1.00), (0.25, -0.52, 1.00), (0.25, 0.48, 1.00), (-0.25, 0.48, 1.00)],
        [(-0.25, -0.52, 1.10), (0.25, -0.52, 1.10), (0.25, 0.48, 1.10), (-0.25, 0.48, 1.10)],
    ]
    parts.append(build_loft(anvil_rings, name="ForgeAnvilBody", mat=m_iron, subsurf=0, bevel=0.025, bevel_segs=2, sharp_angle_deg=48.0))

    # Tapering sculpted conical anvil bick/horn pointing +Y
    parts.append(
        build_tube_along_spine(
            [(0.0, 0.44, 1.02), (0.0, 0.72, 1.04), (0.0, 0.98, 1.05)],
            radii=[(0.19, 0.14), (0.12, 0.10), (0.022, 0.022)],
            segments=10,
            subsurf=1,
            mat=m_iron,
            name="ForgeAnvilHorn",
        )
    )

    # Blacksmith Hammer resting angled on the anvil
    parts.append(
        add_part(
            "cylinder",
            (0.05, -0.18, 1.14),
            rotation=(math.radians(78), math.radians(15), math.radians(40)),
            radius=0.028,
            depth=0.52,
            segments=10,
            mat=m_handle,
            name="ForgeHammerHandle",
        )
    )
    parts.append(
        add_part(
            "cube",
            (-0.11, -0.04, 1.19),
            rotation=(0.0, math.radians(12), math.radians(40)),
            scale=(0.11, 0.22, 0.11),
            bevel=0.018,
            bevel_segs=2,
            mat=m_iron,
            name="ForgeHammerHead",
        )
    )

    # Floating Glowing Molten Forge Ember Crystal above anvil
    parts.append(
        build_crystal_shard(
            (0.0, 0.05, 1.44),
            (math.radians(8), math.radians(-6), 0.0),
            radius=0.14,
            height_top=0.24,
            height_bot=0.18,
            sides=6,
            mat=m_ember,
            bevel=0.012,
            name="ForgeEmberCrystal",
        )
    )

    join_and_export(parts, "SM_CraftingStation")


# ---------------------------------------------------------------------------
# 12–14. Environment Props (Rocks, Ruin Pillars, Stylized Trees)
# ---------------------------------------------------------------------------

def build_env_props():
    # =========================================================================
    # 12. SM_IslandRock — Multi-Layered Stratified Cliff Boulder + Moss Shelf
    # =========================================================================
    clear_scene()
    m_rock = make_mat("M_IslandRock", (0.40, 0.43, 0.47, 1.0), roughness=0.86)
    m_rock_dark = make_mat("M_RockDark", (0.26, 0.29, 0.33, 1.0), roughness=0.90)
    m_moss = make_mat("M_RockMoss", (0.20, 0.46, 0.22, 1.0), roughness=0.78)

    rock_parts = [
        # Primary stratified monolith boulder (Subsurf=3 quad-sphere = 768 tris)
        build_organic_blob(
            (0.0, 0.0, 0.56),
            (1.18, 0.92, 0.74),
            mat=m_rock,
            subsurf=3,
            noise_scale=1.75,
            noise_amp=0.22,
            ridged=True,
            strata_freq=8.5,
            strata_amp=0.065,
            seed=(2.1, 4.7, 1.3),
            flatten_bottom=-0.46,
            rotation=(0.06, -0.08, 0.22),
            sharp_angle_deg=42.0,
            name="RockMain",
        ),
        # Flanking buttress cliff stone (Subsurf=2 = 192 tris)
        build_organic_blob(
            (0.78, 0.44, 0.34),
            (0.68, 0.56, 0.46),
            mat=m_rock_dark,
            subsurf=2,
            noise_scale=1.9,
            noise_amp=0.24,
            ridged=True,
            strata_freq=9.5,
            strata_amp=0.05,
            seed=(7.4, 1.2, 5.8),
            flatten_bottom=-0.26,
            rotation=(-0.08, 0.10, -0.45),
            sharp_angle_deg=42.0,
            name="RockSecondary",
        ),
        # Low grounding scree stone (Subsurf=2 = 192 tris)
        build_organic_blob(
            (-0.74, -0.36, 0.24),
            (0.56, 0.48, 0.34),
            mat=m_rock_dark,
            subsurf=2,
            noise_scale=2.1,
            noise_amp=0.22,
            ridged=True,
            strata_freq=10.0,
            strata_amp=0.04,
            seed=(4.3, 8.9, 2.2),
            flatten_bottom=-0.18,
            sharp_angle_deg=42.0,
            name="RockScree",
        ),
        # Organic moss cushions nestled naturally along the upper rock shelves
        build_organic_blob(
            (-0.18, 0.10, 1.14),
            (0.56, 0.44, 0.16),
            mat=m_moss,
            subsurf=2,
            noise_scale=2.8,
            noise_amp=0.28,
            ridged=False,
            seed=(9.1, 3.3, 6.2),
            rotation=(0.08, -0.14, 0.25),
            name="RockMossPatch1",
        ),
        build_organic_blob(
            (0.30, -0.12, 1.08),
            (0.42, 0.34, 0.15),
            mat=m_moss,
            subsurf=2,
            noise_scale=3.0,
            noise_amp=0.26,
            ridged=False,
            seed=(3.7, 7.2, 1.8),
            rotation=(-0.10, 0.16, -0.35),
            name="RockMossPatch2",
        ),
        build_organic_blob(
            (0.76, 0.42, 0.72),
            (0.36, 0.28, 0.13),
            mat=m_moss,
            subsurf=2,
            noise_scale=3.2,
            noise_amp=0.25,
            ridged=False,
            seed=(5.4, 2.8, 9.1),
            rotation=(-0.06, 0.12, 0.40),
            name="RockMossPatch3",
        ),
    ]
    join_and_export(rock_parts, "SM_IslandRock")

    # =========================================================================
    # 13. SM_RuinPillar — Fluted Temple Column, Carved Pedestal & Chipped Capital
    # =========================================================================
    clear_scene()
    m_ruin = make_mat("M_RuinStone", (0.68, 0.64, 0.56, 1.0), roughness=0.80)
    m_ruin_dark = make_mat("M_RuinTrim", (0.44, 0.42, 0.38, 1.0), roughness=0.72)
    m_moss = make_mat("M_RuinMoss", (0.22, 0.48, 0.22, 1.0), roughness=0.78)

    def stone_chip_noise(co, normal):
        # Subtle weathered stone chisel/erosion pitting
        n = noise.fractal(co * 2.8 + Vector((1.7, 3.1, 0.9)), 1.0, 2.0, 2)
        return co + normal * (n * 0.014)

    ruin_parts = []

    # Stepped carved pedestal (2 tiers + Attic torus/scotia base molding)
    ruin_parts.append(
        add_part(
            "cube",
            (0, 0, 0.14),
            scale=(1.22, 1.22, 0.28),
            bevel=0.035,
            bevel_segs=2,
            mat=m_ruin,
            displace_fn=stone_chip_noise,
            sharp_angle_deg=48.0,
            name="RuinPlinth1",
        )
    )
    ruin_parts.append(
        add_part(
            "cube",
            (0, 0, 0.36),
            scale=(1.02, 1.02, 0.18),
            bevel=0.030,
            bevel_segs=2,
            mat=m_ruin_dark,
            displace_fn=stone_chip_noise,
            sharp_angle_deg=48.0,
            name="RuinPlinth2",
        )
    )
    # Classic Attic base torus rings
    ruin_parts.append(add_part("torus", (0, 0, 0.49), radius=0.47, depth=0.065, segments=20, minor_segments=8, mat=m_ruin, displace_fn=stone_chip_noise, name="RuinBaseTorus1"))
    ruin_parts.append(add_part("torus", (0, 0, 0.61), radius=0.43, depth=0.045, segments=20, minor_segments=8, mat=m_ruin, displace_fn=stone_chip_noise, name="RuinBaseTorus2"))

    # Fluted Ancient Temple Column Shaft (14 classical flutes + entasis swell + weathered chipping)
    shaft_rings = []
    n_flute_verts = 28  # 14 crisp concave flutes
    for z, r_base in [
        (0.62, 0.415),
        (0.95, 0.410),
        (1.35, 0.402),
        (1.75, 0.392),
        (2.15, 0.382),
        (2.54, 0.372),
    ]:
        ring = []
        for i in range(n_flute_verts):
            a = 2.0 * math.pi * i / n_flute_verts
            # Alternating sharp arris ridge & concave flute channel
            flute = 0.0 if (i % 2 == 0) else -0.032
            r = r_base + flute
            # Subtle weathered fracture chip on one upper side
            if z > 2.0 and math.cos(a - 0.8) > 0.72:
                r -= 0.038 * ((z - 2.0) / 0.55)
            ring.append((math.cos(a) * r, math.sin(a) * r, z))
        shaft_rings.append(ring)
    ruin_parts.append(
        build_loft(
            shaft_rings,
            name="RuinFlutedShaft",
            mat=m_ruin,
            subsurf=0,
            displace_fn=stone_chip_noise,
            sharp_angle_deg=42.0,
        )
    )

    # Carved masonry drum seam bands
    for sz in (1.35, 2.15):
        ruin_parts.append(add_part("torus", (0, 0, sz), radius=0.405, depth=0.022, segments=20, minor_segments=6, mat=m_ruin_dark, name=f"RuinSeam_{sz:.2f}"))

    # Carved Corinthian / Runic Capital (flared echinus, phase-aligned so zero twist!)
    cap_rings = [
        make_ellipse_ring((0, 0, 2.54), 0.38, 0.38, segments=16),
        make_ellipse_ring((0, 0, 2.68), 0.46, 0.46, segments=16, flute_amp=0.04, flute_count=8),
        make_ellipse_ring((0, 0, 2.82), 0.54, 0.54, segments=16, flute_amp=0.05, flute_count=4),
    ]
    ruin_parts.append(build_loft(cap_rings, name="RuinCapitalBell", mat=m_ruin, subsurf=0, displace_fn=stone_chip_noise, sharp_angle_deg=48.0))

    # 4 Carved corner scroll volutes
    for i in range(4):
        ang = i * (math.pi / 2) + math.pi / 4
        ruin_parts.append(
            add_part(
                "torus",
                (math.cos(ang) * 0.49, math.sin(ang) * 0.49, 2.79),
                rotation=(math.radians(90), 0, ang + math.pi / 2),
                radius=0.10,
                depth=0.042,
                segments=12,
                minor_segments=6,
                mat=m_ruin_dark,
                name=f"RuinVolute_{i}",
            )
        )

    # Slightly weathered canted abacus capstone
    ruin_parts.append(
        add_part(
            "cube",
            (0.02, -0.01, 2.96),
            rotation=(math.radians(5), math.radians(-3.5), math.radians(2)),
            scale=(1.12, 1.12, 0.24),
            bevel=0.036,
            bevel_segs=2,
            mat=m_ruin,
            displace_fn=stone_chip_noise,
            sharp_angle_deg=48.0,
            name="RuinAbacus",
        )
    )
    # Moss patch creeping across pedestal corner
    ruin_parts.append(
        build_organic_blob(
            (0.42, 0.38, 0.34),
            (0.28, 0.24, 0.10),
            mat=m_moss,
            subsurf=1,
            noise_scale=2.5,
            noise_amp=0.18,
            seed=(5.5, 2.1, 8.3),
            name="RuinMoss",
        )
    )
    join_and_export(ruin_parts, "SM_RuinPillar")

    # =========================================================================
    # 14. SM_StylizedTree — Gnarled Flared-Root Trunk, Limbs & Organic Leafy Boughs
    # =========================================================================
    clear_scene()
    m_trunk = make_mat("M_TreeTrunk", (0.32, 0.20, 0.11, 1.0), roughness=0.88)
    m_leaf_mid = make_mat("M_TreeFoliage", (0.16, 0.54, 0.23, 1.0), roughness=0.62)
    m_leaf_deep = make_mat("M_TreeFoliageDeep", (0.09, 0.36, 0.16, 1.0), roughness=0.68)
    m_leaf_tip = make_mat("M_TreeFoliageTip", (0.28, 0.66, 0.28, 1.0), roughness=0.58)

    tree_parts = []

    def bark_displace(co, normal):
        # Vertical bark flutes + organic twist grain
        ang = math.atan2(co.y, co.x)
        flute = math.sin(ang * 7.0 + co.z * 1.4) * 0.022
        n = noise.fractal(Vector((co.x * 2.2, co.y * 2.2, co.z * 0.8)) + Vector((3.2, 1.1, 5.4)), 1.0, 2.0, 2)
        scale_t = max(0.35, 1.0 - co.z * 0.22)
        return co + normal * ((flute + n * 0.028) * scale_t)

    # Gnarled Curved Trunk with Flared Buttress Roots (Subsurf=1 + Bark Displacement)
    trunk_rings = [
        make_ellipse_ring((0.00, 0.00, 0.00), 0.56, 0.54, segments=10, flute_amp=0.24, flute_count=5, phase=0.2),
        make_ellipse_ring((0.02, -0.01, 0.32), 0.34, 0.33, segments=10, flute_amp=0.14, flute_count=5, phase=0.35),
        make_ellipse_ring((0.07, 0.02, 0.85), 0.26, 0.25, segments=10, flute_amp=0.07, flute_count=5, phase=0.55),
        make_ellipse_ring((0.04, 0.06, 1.50), 0.22, 0.21, segments=10, flute_amp=0.05, flute_count=5, phase=0.75),
        make_ellipse_ring((-0.03, 0.03, 2.25), 0.17, 0.16, segments=10, flute_amp=0.04, flute_count=5, phase=0.95),
        make_ellipse_ring((-0.02, 0.00, 3.05), 0.11, 0.11, segments=10),
        make_ellipse_ring((0.00, 0.00, 3.65), 0.05, 0.05, segments=10),
    ]
    tree_parts.append(build_loft(trunk_rings, name="TreeTrunk", mat=m_trunk, subsurf=1, displace_fn=bark_displace))

    # 4 Sculpted Organic Branching Limbs radiating into the foliage canopy
    limbs = [
        [(0.04, 0.05, 1.62), (0.58, 0.38, 1.92), (1.06, 0.62, 2.08)],
        [(0.02, 0.04, 1.80), (-0.54, 0.44, 2.12), (-0.98, 0.72, 2.26)],
        [(0.00, 0.03, 1.98), (-0.18, -0.62, 2.30), (-0.30, -1.08, 2.42)],
        [(-0.02, 0.02, 2.42), (0.48, -0.42, 2.82), (0.82, -0.68, 3.04)],
    ]
    for idx, sp in enumerate(limbs):
        tree_parts.append(
            build_tube_along_spine(
                sp,
                radii=[0.115, 0.072, 0.032],
                segments=6,
                subsurf=1,
                mat=m_trunk,
                name=f"TreeLimb_{idx}",
            )
        )

    # Organic Multi-Cluster Layered Leafy Foliage Canopy (NOT cones, lush cohesive clusters!)
    bough_specs = [
        # Lower broad overhanging bough ring (deep + midtone lush overlapping clusters)
        ((0.92, 0.48, 2.20), (0.90, 0.80, 0.52), m_leaf_deep, (1.1, 2.3, 3.5)),
        ((-0.88, 0.54, 2.32), (0.88, 0.80, 0.54), m_leaf_deep, (4.2, 1.5, 2.8)),
        ((-0.20, -0.92, 2.38), (0.88, 0.82, 0.52), m_leaf_deep, (7.3, 5.1, 1.9)),
        ((0.68, -0.60, 2.36), (0.82, 0.74, 0.50), m_leaf_mid, (2.7, 8.4, 4.1)),
        ((-0.74, -0.40, 2.46), (0.78, 0.72, 0.48), m_leaf_mid, (5.8, 3.9, 6.2)),
        ((0.18, 0.84, 2.48), (0.84, 0.76, 0.52), m_leaf_mid, (8.1, 2.2, 7.5)),
        # Central inner crown core bridging all lower/mid boughs seamlessly
        ((0.0, 0.0, 2.88), (0.96, 0.92, 0.68), m_leaf_deep, (3.1, 4.4, 7.9)),
        # Mid canopy billowing clusters
        ((0.60, 0.22, 3.04), (0.84, 0.76, 0.54), m_leaf_mid, (3.4, 6.7, 2.1)),
        ((-0.56, 0.26, 3.12), (0.82, 0.74, 0.54), m_leaf_mid, (6.5, 1.8, 5.3)),
        ((-0.06, -0.56, 3.16), (0.80, 0.74, 0.52), m_leaf_mid, (9.2, 4.6, 3.7)),
        ((0.46, -0.36, 3.24), (0.74, 0.68, 0.50), m_leaf_tip, (1.9, 7.3, 8.4)),
        # Upper sunlit crown boughs
        ((0.24, 0.26, 3.72), (0.72, 0.66, 0.50), m_leaf_tip, (4.8, 9.1, 1.6)),
        ((-0.30, -0.16, 3.80), (0.68, 0.64, 0.50), m_leaf_tip, (7.6, 3.4, 9.2)),
        ((0.02, 0.04, 4.22), (0.58, 0.54, 0.46), m_leaf_tip, (2.3, 5.9, 6.8)),
    ]
    for bi, (pos, rad, mat, seed) in enumerate(bough_specs):
        tree_parts.append(
            build_organic_blob(
                pos,
                rad,
                mat=mat,
                subsurf=2,
                noise_scale=2.5,
                noise_amp=0.24,
                ridged=False,
                seed=seed,
                flatten_bottom=-rad[2] * 0.45,
                name=f"TreeBough_{bi}",
            )
        )

    join_and_export(tree_parts, "SM_StylizedTree")


# ---------------------------------------------------------------------------
# Main Entry Point
# ---------------------------------------------------------------------------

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

    print("\n" + "=" * 78)
    print(f"[DuckAssets] High-Resolution Asset Export Summary ({len(EXPORT_REPORT)} meshes)")
    print("=" * 78)
    for name, tris, polys, dims, mats in EXPORT_REPORT:
        print(
            f"  {name:<22} | {tris:5d} tris | {polys:5d} polys | {mats:2d} mats "
            f"| {dims[0]:.2f}x{dims[1]:.2f}x{dims[2]:.2f}m"
        )
    print("=" * 78)


if __name__ == "__main__":
    main()
