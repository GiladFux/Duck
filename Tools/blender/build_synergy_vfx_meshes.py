#!/usr/bin/env python3
"""
Build stylized combat VFX meshes for Duck's Relic Synergy Rework.

Run headlessly:
  /home/gilad/.local/bin/blender -b --factory-startup -P Tools/blender/build_synergy_vfx_meshes.py

Outputs (meters, +X forward, Z-up, centered pivot at (0, 0, 0), clean UVs):
  - AssetsStaging/Meshes/SM_VfxCrescentWave.glb
      Slots: [0] M_SlashCore, [1] M_SlashEdge
  - AssetsStaging/Meshes/SM_VfxArcanePrism.glb
      Slots: [0] M_PrismCore, [1] M_PrismRim
"""

import math
import os
import sys
import bmesh
import bpy
from mathutils import Euler, Matrix, Vector

SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
PROJECT_ROOT = os.path.abspath(os.path.join(SCRIPT_DIR, "..", ".."))
OUT_DIR = os.path.join(PROJECT_ROOT, "AssetsStaging", "Meshes")
os.makedirs(OUT_DIR, exist_ok=True)


def clear_scene():
    bpy.ops.wm.read_factory_settings(use_empty=True)


def make_emissive_mat(name, base_rgba, emission_rgba, emission_strength=4.5, roughness=0.18, metallic=0.0):
    mat = bpy.data.materials.new(name=name)
    mat.use_nodes = True
    mat.diffuse_color = base_rgba
    nt = mat.node_tree
    bsdf = nt.nodes.get("Principled BSDF")
    if bsdf is not None:
        bsdf.inputs["Base Color"].default_value = base_rgba
        bsdf.inputs["Roughness"].default_value = roughness
        bsdf.inputs["Metallic"].default_value = metallic
        if "Emission Color" in bsdf.inputs:
            bsdf.inputs["Emission Color"].default_value = emission_rgba
        if "Emission Strength" in bsdf.inputs:
            bsdf.inputs["Emission Strength"].default_value = emission_strength
    return mat


def add_pointed_loft(bm, uv_layer, tip_start, rings, tip_end, mat_idx, v_min, v_max):
    """
    Build a watertight lofted tube/blade with sharp pointed tips at both ends
    and clean analytic (u, v) UVs mapped to u in [0, 1], v in [v_min, v_max].
    """
    n_rings = len(rings)
    n_pts = len(rings[0])
    assert n_rings >= 2 and n_pts >= 3

    v_start = bm.verts.new(Vector(tip_start))
    v_end = bm.verts.new(Vector(tip_end))
    bm_rings = [[bm.verts.new(Vector(p)) for p in ring] for ring in rings]

    total_steps = n_rings + 1

    # Start tip fan
    u0 = 0.0
    u1 = 1.0 / total_steps
    for j in range(n_pts):
        jn = (j + 1) % n_pts
        f = bm.faces.new((v_start, bm_rings[0][jn], bm_rings[0][j]))
        f.material_index = mat_idx
        f.smooth = True
        vj = v_min + (v_max - v_min) * (j / n_pts)
        vjn = v_min + (v_max - v_min) * ((j + 1) / n_pts)
        vmid = 0.5 * (vj + vjn)
        for loop, uv in zip(f.loops, ((u0, vmid), (u1, vjn), (u1, vj))):
            loop[uv_layer].uv = uv

    # Intermediate quad strips
    for i in range(n_rings - 1):
        ua = (i + 1) / total_steps
        ub = (i + 2) / total_steps
        ra = bm_rings[i]
        rb = bm_rings[i + 1]
        for j in range(n_pts):
            jn = (j + 1) % n_pts
            f = bm.faces.new((ra[j], ra[jn], rb[jn], rb[j]))
            f.material_index = mat_idx
            f.smooth = True
            vj = v_min + (v_max - v_min) * (j / n_pts)
            vjn = v_min + (v_max - v_min) * ((j + 1) / n_pts)
            for loop, uv in zip(f.loops, ((ua, vj), (ua, vjn), (ub, vjn), (ub, vj))):
                loop[uv_layer].uv = uv

    # End tip fan
    u_prev = n_rings / total_steps
    u_last = 1.0
    last_ring = bm_rings[-1]
    for j in range(n_pts):
        jn = (j + 1) % n_pts
        f = bm.faces.new((last_ring[j], last_ring[jn], v_end))
        f.material_index = mat_idx
        f.smooth = True
        vj = v_min + (v_max - v_min) * (j / n_pts)
        vjn = v_min + (v_max - v_min) * ((j + 1) / n_pts)
        vmid = 0.5 * (vj + vjn)
        for loop, uv in zip(f.loops, ((u_prev, vj), (u_prev, vjn), (u_last, vmid))):
            loop[uv_layer].uv = uv


def export_glb(obj, asset_name):
    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    obj.name = asset_name
    obj.data.name = f"{asset_name}_Mesh"

    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)

    # Triangulate cleanly so exported tri counts match Unreal 1:1
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.mesh.quads_convert_to_tris(quad_method="BEAUTY", ngon_method="BEAUTY")
    bpy.ops.object.mode_set(mode="OBJECT")

    out_path = os.path.join(OUT_DIR, f"{asset_name}.glb")
    bpy.ops.export_scene.gltf(
        filepath=out_path,
        export_format="GLB",
        use_selection=True,
        export_apply=True,
        export_yup=True,
        export_texcoords=True,
        export_normals=True,
        export_materials="EXPORT",
        export_animations=False,
    )

    mesh = obj.data
    mesh.calc_loop_triangles()
    xs = [v.co.x for v in mesh.vertices]
    ys = [v.co.y for v in mesh.vertices]
    zs = [v.co.z for v in mesh.vertices]
    print(
        f"[SynergyVFX] Exported {out_path} | tris={len(mesh.loop_triangles)} | "
        f"X=[{min(xs):.3f},{max(xs):.3f}] ({(max(xs)-min(xs))*100:.1f}cm) "
        f"Y=[{min(ys):.3f},{max(ys):.3f}] ({(max(ys)-min(ys))*100:.1f}cm) "
        f"Z=[{min(zs):.3f},{max(zs):.3f}] ({(max(zs)-min(zs))*100:.1f}cm) | "
        f"uvs={len(mesh.uv_layers)} | mats={[m.name for m in mesh.materials]}"
    )


# ---------------------------------------------------------------------------
# 1. SM_VfxCrescentWave.glb
#    - Leading edge faces +X (flight direction)
#    - Y span: ~2.10 m (-1.05m to +1.05m)
#    - X span: ~0.90 m (-0.45m razor wingtips to +0.45m curved front prow)
#    - Z span: ~0.18 m (-0.09m to +0.09m) with graceful arched camber
#    - Slots: [0] M_SlashCore, [1] M_SlashEdge
#    - Polycount target: ~400-1200 tris
# ---------------------------------------------------------------------------

def build_crescent_wave():
    clear_scene()

    m_core = make_emissive_mat(
        "M_SlashCore",
        base_rgba=(1.0, 0.97, 0.85, 1.0),
        emission_rgba=(1.0, 0.95, 0.72, 1.0),
        emission_strength=7.0,
        roughness=0.10,
    )
    m_edge = make_emissive_mat(
        "M_SlashEdge",
        base_rgba=(0.22, 0.80, 1.0, 1.0),
        emission_rgba=(0.18, 0.76, 1.0, 1.0),
        emission_strength=4.5,
        roughness=0.18,
    )

    bm = bmesh.new()
    uv_layer = bm.loops.layers.uv.new("UVMap")

    def arc_point(s):
        """Return (x_lead, y, z_camber, taper) for normalized span parameter s in [-1, 1]."""
        taper = max(0.0, math.cos(0.5 * math.pi * s))
        y = 1.05 * math.sin(0.5 * math.pi * s)
        x_lead = 0.45 - 0.90 * (abs(s) ** 1.65)
        # Graceful arched bow: +0.054m at center dipping smoothly to -0.090m at wingtips
        z_camber = 0.144 * (taper ** 1.25) - 0.090
        return x_lead, y, z_camber, taper

    # --- Part 0: Hot Inner Blade Crest (M_SlashCore, mat_idx = 0) ---
    n_core_seg = 28
    core_rings = []
    for i in range(1, n_core_seg):
        u = i / n_core_seg
        s = 2.0 * u - 1.0
        x_lead, y, zc, taper = arc_point(s)
        w = taper ** 0.74
        h = taper ** 0.88

        # 6-point razor airfoil cross-section (centered smoothly along the arched spine)
        # Max top at s=0: zc(+0.054) + 0.036 = +0.090m
        ring = [
            (x_lead,                y, zc + 0.002 * h),          # 0: Razor leading edge (+X)
            (x_lead - 0.095 * w,    y, zc + 0.036 * h),          # 1: Upper forward bevel crest
            (x_lead - 0.225 * w,    y, zc + 0.020 * h),          # 2: Upper core taper
            (x_lead - 0.285 * w,    y, zc - 0.002 * h),          # 3: Core trailing spine
            (x_lead - 0.225 * w,    y, zc - 0.020 * h),          # 4: Lower core taper
            (x_lead - 0.095 * w,    y, zc - 0.032 * h),          # 5: Lower forward bevel crest
        ]
        core_rings.append(ring)

    tip_r = (-0.45, -1.05, -0.090)
    tip_l = (-0.45, +1.05, -0.090)
    add_pointed_loft(bm, uv_layer, tip_r, core_rings, tip_l, mat_idx=0, v_min=0.54, v_max=0.98)

    # --- Part 1: Swept Outer Energy Wake Fin (M_SlashEdge, mat_idx = 1) ---
    n_wake_seg = 28
    wake_rings = []
    for i in range(1, n_wake_seg):
        u = i / n_wake_seg
        s = 2.0 * u - 1.0
        x_lead, y, zc, taper = arc_point(s)
        w_core = taper ** 0.74
        # Dynamic scalloped wake chord while staying strictly within X >= -0.45m
        scallop = 1.0 + 0.065 * math.cos(5.0 * math.pi * s)
        chord = 0.56 * (taper ** 0.86) * scallop
        x_trail = max(-0.448, x_lead - chord)
        x_front = x_lead - 0.145 * w_core
        x_mid1 = x_front + (x_trail - x_front) * 0.40
        x_mid2 = x_front + (x_trail - x_front) * 0.76
        h = taper ** 0.90

        # Subtle sculpted wake camber behind the core spine
        z_wake_lift = -0.006 * h
        ring = [
            (x_front, y, zc + 0.002 * h),                                    # 0: Embedded front seam
            (x_mid1,  y, min(0.088, zc + 0.027 * h + z_wake_lift)),          # 1: Upper wake ridge
            (x_mid2,  y, zc + 0.012 * h + z_wake_lift * 1.4),                # 2: Upper wake feather
            (x_trail, y, max(-0.089, zc + z_wake_lift * 1.8)),               # 3: Sharp trailing energy edge
            (x_mid2,  y, max(-0.089, zc - 0.012 * h + z_wake_lift * 1.4)),   # 4: Lower wake feather
            (x_mid1,  y, max(-0.089, zc - 0.025 * h + z_wake_lift)),         # 5: Lower wake ridge
        ]
        wake_rings.append(ring)

    wake_tip_r = (-0.448, -1.046, -0.089)
    wake_tip_l = (-0.448, +1.046, -0.089)
    add_pointed_loft(bm, uv_layer, wake_tip_r, wake_rings, wake_tip_l, mat_idx=1, v_min=0.14, v_max=0.50)

    # --- Part 2: Two Sleek Kinetic Wingtip Energy Wisps (M_SlashEdge, mat_idx = 1) ---
    for side_idx, sign in enumerate((-1.0, 1.0)):
        n_wisp_seg = 12
        s_a = sign * 0.22
        s_b = sign * 0.90
        wisp_rings = []
        pts = []
        for k in range(n_wisp_seg + 1):
            t = k / n_wisp_seg
            s = s_a + (s_b - s_a) * t
            x_lead, y, zc, taper = arc_point(s)
            env = math.sin(math.pi * t)
            # Sweeps cleanly just above and behind the wake flanks for dynamic silhouette depth
            wx = max(-0.448, x_lead - (0.34 + 0.16 * t) * (taper ** 0.72) - 0.03 * env)
            wy = y + sign * 0.018 * env
            wz = min(0.086, max(-0.086, zc + 0.024 * env + 0.010 * taper))
            pts.append((wx, wy, wz, env))

        for k in range(1, n_wisp_seg):
            wx, wy, wz, env = pts[k]
            rx = 0.045 * env
            rz = 0.013 * env
            # Keep inside exact Z bounds
            z_top = min(0.089, wz + rz)
            z_bot = max(-0.089, wz - rz)
            ring = [
                (wx + rx, wy, wz),
                (wx,      wy, z_top),
                (max(-0.449, wx - rx * 1.25), wy, wz),
                (wx,      wy, z_bot),
            ]
            wisp_rings.append(ring)

        v0 = 0.02 + side_idx * 0.055
        add_pointed_loft(
            bm, uv_layer,
            pts[0][:3], wisp_rings, pts[-1][:3],
            mat_idx=1, v_min=v0, v_max=v0 + 0.045,
        )

    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)

    mesh = bpy.data.meshes.new("SM_VfxCrescentWave_Mesh")
    bm.to_mesh(mesh)
    bm.free()

    obj = bpy.data.objects.new("SM_VfxCrescentWave", mesh)
    bpy.context.collection.objects.link(obj)
    # Exact slot order: 0 = M_SlashCore, 1 = M_SlashEdge
    obj.data.materials.append(m_core)
    obj.data.materials.append(m_edge)

    bpy.context.view_layer.objects.active = obj
    obj.select_set(True)
    bpy.ops.object.shade_smooth()

    export_glb(obj, "SM_VfxCrescentWave")


# ---------------------------------------------------------------------------
# 2. SM_VfxArcanePrism.glb
#    - Faceted double-pyramid crystal core + delicate angled floating ring & shards
#    - Height: ~0.34 m (Z in [-0.17, +0.17])
#    - Width:  ~0.22 m (X, Y in [-0.11, +0.11])
#    - Centered pivot at (0, 0, 0), clean UVs, ~250-600 tris
#    - Slots: [0] M_PrismCore, [1] M_PrismRim
# ---------------------------------------------------------------------------

def add_bipyramid(bm, center, radius, half_height, girdle_half_h, sides, mat_idx, rot_mat=None):
    """Add a crisp faceted bipyramid (with optional equatorial girdle band) to bmesh."""
    if rot_mat is None:
        rot_mat = Matrix.Identity(3)
    c = Vector(center)

    def xform(pt):
        return c + (rot_mat @ Vector(pt))

    v_top = bm.verts.new(xform((0.0, 0.0, half_height)))
    v_bot = bm.verts.new(xform((0.0, 0.0, -half_height)))

    if girdle_half_h > 0.0:
        ring_hi = []
        ring_lo = []
        for i in range(sides):
            ang = (2.0 * math.pi * i) / sides
            x = radius * math.cos(ang)
            y = radius * math.sin(ang)
            ring_hi.append(bm.verts.new(xform((x, y, girdle_half_h))))
            ring_lo.append(bm.verts.new(xform((x, y, -girdle_half_h))))

        faces = []
        for i in range(sides):
            inext = (i + 1) % sides
            faces.append(bm.faces.new((v_top, ring_hi[i], ring_hi[inext])))
            faces.append(bm.faces.new((ring_hi[i], ring_lo[i], ring_lo[inext], ring_hi[inext])))
            faces.append(bm.faces.new((v_bot, ring_lo[inext], ring_lo[i])))
    else:
        ring = []
        for i in range(sides):
            ang = (2.0 * math.pi * i) / sides
            ring.append(bm.verts.new(xform((radius * math.cos(ang), radius * math.sin(ang), 0.0))))
        faces = []
        for i in range(sides):
            inext = (i + 1) % sides
            faces.append(bm.faces.new((v_top, ring[i], ring[inext])))
            faces.append(bm.faces.new((v_bot, ring[inext], ring[i])))

    for f in faces:
        f.material_index = mat_idx
    return faces


def add_faceted_ring(bm, major_r, tube_r_rad, tube_r_z, segs, mat_idx, rot_mat):
    """Add a crisp 4-sided diamond-profile faceted halo ring."""
    profile = [
        ( tube_r_rad, 0.0),
        ( 0.0,        tube_r_z),
        (-tube_r_rad, 0.0),
        ( 0.0,       -tube_r_z),
    ]
    rings = []
    for i in range(segs):
        ang = (2.0 * math.pi * i) / segs
        ca, sa = math.cos(ang), math.sin(ang)
        rverts = []
        for pr, pz in profile:
            r = major_r + pr
            p = rot_mat @ Vector((r * ca, r * sa, pz))
            rverts.append(bm.verts.new(p))
        rings.append(rverts)

    faces = []
    for i in range(segs):
        inext = (i + 1) % segs
        for j in range(4):
            jnext = (j + 1) % 4
            f = bm.faces.new((rings[i][j], rings[inext][j], rings[inext][jnext], rings[i][jnext]))
            f.material_index = mat_idx
            faces.append(f)
    return faces


def build_arcane_prism():
    clear_scene()

    m_core = make_emissive_mat(
        "M_PrismCore",
        base_rgba=(0.55, 0.92, 1.0, 1.0),
        emission_rgba=(0.45, 0.88, 1.0, 1.0),
        emission_strength=6.0,
        roughness=0.10,
    )
    m_rim = make_emissive_mat(
        "M_PrismRim",
        base_rgba=(0.98, 0.82, 0.36, 1.0),
        emission_rgba=(1.0, 0.78, 0.28, 1.0),
        emission_strength=3.6,
        roughness=0.22,
        metallic=0.35,
    )

    # --- Part 0: Faceted Double-Pyramid Crystal Core (M_PrismCore, slot 0) ---
    bm_core = bmesh.new()
    # Crisp 8-sided faceted diamond double-pyramid with sleek equatorial girdle & razor apices
    # Exact Z in [-0.170, +0.170] (0.34m tall), girdle radius 0.064m for generous air gap inside halo
    sides = 8
    stations = [
        (-0.105, 0.036),
        (-0.020, 0.064),
        (+0.020, 0.064),
        (+0.105, 0.036),
    ]
    v_bot = bm_core.verts.new(Vector((0.0, 0.0, -0.170)))
    v_top = bm_core.verts.new(Vector((0.0, 0.0, +0.170)))
    ring_verts = []
    for z, r in stations:
        ring = []
        for i in range(sides):
            ang = (2.0 * math.pi * i) / sides  # Vertex 0 aligns cleanly along +X
            ring.append(bm_core.verts.new(Vector((r * math.cos(ang), r * math.sin(ang), z))))
        ring_verts.append(ring)

    for i in range(sides):
        inext = (i + 1) % sides
        f_bot = bm_core.faces.new((v_bot, ring_verts[0][inext], ring_verts[0][i]))
        f_bot.material_index = 0
        for r_idx in range(len(ring_verts) - 1):
            f_mid = bm_core.faces.new((
                ring_verts[r_idx][i],
                ring_verts[r_idx][inext],
                ring_verts[r_idx + 1][inext],
                ring_verts[r_idx + 1][i],
            ))
            f_mid.material_index = 0
        f_top = bm_core.faces.new((v_top, ring_verts[-1][i], ring_verts[-1][inext]))
        f_top.material_index = 0

    bmesh.ops.recalc_face_normals(bm_core, faces=bm_core.faces)
    # Bevel ONLY non-apex edges so top & bottom crystal points stay razor-sharp!
    bevel_edges = [e for e in bm_core.edges if v_top not in e.verts and v_bot not in e.verts]
    bmesh.ops.bevel(
        bm_core,
        geom=bevel_edges,
        offset=0.0028,
        segments=1,
        affect="EDGES",
        clamp_overlap=True,
    )
    for f in bm_core.faces:
        f.material_index = 0

    # --- Part 1: Delicate Angled Floating Halo Ring + Orbiting Equatorial Shards (M_PrismRim, slot 1) ---
    bm_rim = bmesh.new()

    # Primary angled faceted equatorial halo ring (clear air gap around 0.064m core!)
    tilt_rot = Euler((math.radians(16.0), math.radians(-22.0), 0.0), "XYZ").to_matrix()
    add_faceted_ring(
        bm_rim,
        major_r=0.095,
        tube_r_rad=0.0068,
        tube_r_z=0.0095,
        segs=16,
        mat_idx=1,
        rot_mat=tilt_rot,
    )

    # 4 crisp floating diamond crystal shards orbiting cleanly outside the halo at 0, 90, 180, 270 deg
    for k in range(4):
        ang = 0.5 * math.pi * k
        ca, sa = math.cos(ang), math.sin(ang)
        # Positioned slightly above/below the halo plane with clean air gap (no clipping!)
        local_pos = Vector((0.102 * ca, 0.102 * sa, 0.032 * (1 if k % 2 == 0 else -1)))
        world_pos = tilt_rot @ local_pos
        shard_rot = (
            tilt_rot
            @ Euler((0.0, 0.0, ang), "XYZ").to_matrix()
            @ Euler((0.0, math.radians(16.0), 0.0), "XYZ").to_matrix()
        )
        add_bipyramid(
            bm_rim,
            center=world_pos,
            radius=0.011,
            half_height=0.032,
            girdle_half_h=0.005,
            sides=4,
            mat_idx=1,
            rot_mat=shard_rot,
        )

    # 4 tiny delicate inner star-node facets nestled cleanly along the halo ring at 45, 135, 225, 315 deg
    for k in range(4):
        ang = math.radians(45.0 + 90.0 * k)
        ca, sa = math.cos(ang), math.sin(ang)
        node_pos = tilt_rot @ Vector((0.095 * ca, 0.095 * sa, 0.0))
        node_rot = tilt_rot @ Euler((0.0, 0.0, ang), "XYZ").to_matrix()
        add_bipyramid(
            bm_rim,
            center=node_pos,
            radius=0.0125,
            half_height=0.020,
            girdle_half_h=0.0,
            sides=4,
            mat_idx=1,
            rot_mat=node_rot,
        )

    bmesh.ops.recalc_face_normals(bm_rim, faces=bm_rim.faces)

    # Merge both bmeshes into one clean object with exact material slots [M_PrismCore, M_PrismRim]
    mesh_core = bpy.data.meshes.new("PrismCore_Tmp")
    bm_core.to_mesh(mesh_core)
    bm_core.free()
    obj_core = bpy.data.objects.new("PrismCore_Tmp", mesh_core)
    bpy.context.collection.objects.link(obj_core)
    obj_core.data.materials.append(m_core)
    obj_core.data.materials.append(m_rim)

    mesh_rim = bpy.data.meshes.new("PrismRim_Tmp")
    bm_rim.to_mesh(mesh_rim)
    bm_rim.free()
    obj_rim = bpy.data.objects.new("PrismRim_Tmp", mesh_rim)
    bpy.context.collection.objects.link(obj_rim)
    obj_rim.data.materials.append(m_core)
    obj_rim.data.materials.append(m_rim)

    bpy.ops.object.select_all(action="DESELECT")
    obj_core.select_set(True)
    obj_rim.select_set(True)
    bpy.context.view_layer.objects.active = obj_core
    bpy.ops.object.join()
    obj = bpy.context.active_object
    obj.name = "SM_VfxArcanePrism"

    # Normalize gently to exact target bounds (~0.34m Z tall, ~0.22m X/Y wide) centered strictly at (0,0,0)
    mesh = obj.data
    xs = [v.co.x for v in mesh.vertices]
    ys = [v.co.y for v in mesh.vertices]
    zs = [v.co.z for v in mesh.vertices]
    cx = 0.5 * (min(xs) + max(xs))
    cy = 0.5 * (min(ys) + max(ys))
    cz = 0.5 * (min(zs) + max(zs))
    span_xy = max(max(xs) - min(xs), max(ys) - min(ys))
    span_z = max(zs) - min(zs)
    sx = 0.220 / span_xy if span_xy > 1e-6 else 1.0
    sz = 0.340 / span_z if span_z > 1e-6 else 1.0
    for v in mesh.vertices:
        v.co.x = (v.co.x - cx) * sx
        v.co.y = (v.co.y - cy) * sx
        v.co.z = (v.co.z - cz) * sz
    mesh.update()

    # Clean non-overlapping UVs
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.uv.smart_project(angle_limit=math.radians(66.0), island_margin=0.02)
    bpy.ops.object.mode_set(mode="OBJECT")

    # Smooth normals with crisp facet angle threshold so bevels glow and crystal planes stay jewel-sharp
    bpy.ops.object.shade_smooth_by_angle(angle=math.radians(38.0))

    export_glb(obj, "SM_VfxArcanePrism")


def verify_exports():
    """Re-import both exported GLBs into fresh empty scenes and verify every metric."""
    specs = [
        ("SM_VfxCrescentWave.glb", ["M_SlashCore", "M_SlashEdge"], 400, 1200),
        ("SM_VfxArcanePrism.glb", ["M_PrismCore", "M_PrismRim"], 250, 600),
    ]
    print("\n=== FRESH HEADLESS GLB VERIFICATION ===")
    for filename, expected_mats, tri_min, tri_max in specs:
        clear_scene()
        path = os.path.join(OUT_DIR, filename)
        assert os.path.isfile(path), f"Missing GLB: {path}"
        bpy.ops.import_scene.gltf(filepath=path)
        mesh_objs = [o for o in bpy.context.scene.objects if o.type == "MESH"]
        assert len(mesh_objs) == 1, f"{filename}: expected 1 mesh object, got {len(mesh_objs)}"
        obj = mesh_objs[0]
        mesh = obj.data
        mesh.calc_loop_triangles()

        world_pts = [obj.matrix_world @ v.co for v in mesh.vertices]
        xs = [p.x for p in world_pts]
        ys = [p.y for p in world_pts]
        zs = [p.z for p in world_pts]
        size_cm = ((max(xs) - min(xs)) * 100.0, (max(ys) - min(ys)) * 100.0, (max(zs) - min(zs)) * 100.0)
        center_cm = (
            0.5 * (min(xs) + max(xs)) * 100.0,
            0.5 * (min(ys) + max(ys)) * 100.0,
            0.5 * (min(zs) + max(zs)) * 100.0,
        )
        tris = len(mesh.loop_triangles)
        uv_count = len(mesh.uv_layers)
        mat_names = [m.name for m in mesh.materials]
        slot_tri_counts = {}
        for tri in mesh.loop_triangles:
            slot_tri_counts[tri.material_index] = slot_tri_counts.get(tri.material_index, 0) + 1

        print(
            f"[VERIFY] {filename}\n"
            f"  File size : {os.path.getsize(path)} bytes\n"
            f"  Bounds (m): X=[{min(xs):.4f}, {max(xs):.4f}], Y=[{min(ys):.4f}, {max(ys):.4f}], Z=[{min(zs):.4f}, {max(zs):.4f}]\n"
            f"  Size (cm) : {size_cm[0]:.1f} x {size_cm[1]:.1f} x {size_cm[2]:.1f} cm\n"
            f"  Center(cm): ({center_cm[0]:.2f}, {center_cm[1]:.2f}, {center_cm[2]:.2f}) cm\n"
            f"  Triangles : {tris} (budget {tri_min}..{tri_max}) | per-slot={slot_tri_counts}\n"
            f"  UV layers : {uv_count} ({[u.name for u in mesh.uv_layers]})\n"
            f"  Materials : {mat_names} (expected {expected_mats})"
        )

        assert tri_min <= tris <= tri_max, f"{filename}: tris {tris} outside [{tri_min}, {tri_max}]"
        assert uv_count >= 1, f"{filename}: missing UV layers"
        assert mat_names == expected_mats, f"{filename}: materials {mat_names} != {expected_mats}"
        assert all(slot_tri_counts.get(idx, 0) > 0 for idx in range(len(expected_mats))), (
            f"{filename}: unused material slot detected: {slot_tri_counts}"
        )
    print("=== ALL GLB VERIFICATION CHECKS PASSED ===")


def main():
    if "--verify-only" in sys.argv:
        verify_exports()
        return
    build_crescent_wave()
    build_arcane_prism()
    verify_exports()


if __name__ == "__main__":
    main()
