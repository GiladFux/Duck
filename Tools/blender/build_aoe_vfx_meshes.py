#!/usr/bin/env python3
"""
Build 7 stylized low-poly 3D AoE VFX meshes for Project Duck (UE 5.9).

Run headlessly:
  /home/gilad/.local/bin/blender --background --factory-startup --python-exit-code 1 \
      --python Tools/blender/build_aoe_vfx_meshes.py

Conventions:
  - Units: Blender meters (UE imports 1 m = 100 UU / cm)
  - Orientation: +X forward, Z-up
  - Aesthetic: Flat/faceted stylized low-poly with crisp bevels, clean non-overlapping UVs
  - Outputs:
      1. AssetsStaging/Meshes/SM_VfxSingularity.glb      [M_VfxDarkCore, M_VfxGlowPrimary, M_VfxGlowSecondary]
      2. AssetsStaging/Meshes/SM_VfxMushroomCluster.glb  [M_VfxMushroomCap, M_VfxMushroomGlow, M_VfxMushroomStem]
      3. AssetsStaging/Meshes/SM_VfxMeteorRock.glb       [M_VfxMeteorRock, M_VfxGlowPrimary]
      4. AssetsStaging/Meshes/SM_VfxEarthSpikes.glb      [M_VfxStoneBody, M_VfxGlowPrimary]
      5. AssetsStaging/Meshes/SM_VfxIceSpikes.glb        [M_VfxIceCore, M_VfxGlowPrimary]
      6. AssetsStaging/Meshes/SM_VfxVoidSpire.glb        [M_VfxDarkCore, M_VfxGlowPrimary]
      7. AssetsStaging/Meshes/SM_VfxLightningSpear.glb   [M_VfxGlowPrimary, M_VfxGlowSecondary]
  - Studio preview:
      Saved/DuckQA/vfx_meshes_preview.png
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
QA_DIR = os.path.join(PROJECT_ROOT, "Saved", "DuckQA")
os.makedirs(OUT_DIR, exist_ok=True)
os.makedirs(QA_DIR, exist_ok=True)


# ---------------------------------------------------------------------------
# Core Scene, Material & Export Helpers
# ---------------------------------------------------------------------------

def clear_scene():
    bpy.ops.wm.read_factory_settings(use_empty=True)


def make_mat(name, base_rgba, emission_rgba=(0.0, 0.0, 0.0, 1.0),
             emission_strength=0.0, roughness=0.35, metallic=0.0):
    mat = bpy.data.materials.new(name=name)
    mat.use_nodes = True
    mat.diffuse_color = base_rgba
    bsdf = mat.node_tree.nodes.get("Principled BSDF")
    if bsdf is not None:
        bsdf.inputs["Base Color"].default_value = base_rgba
        bsdf.inputs["Roughness"].default_value = roughness
        bsdf.inputs["Metallic"].default_value = metallic
        if "Emission Color" in bsdf.inputs:
            bsdf.inputs["Emission Color"].default_value = emission_rgba
        if "Emission Strength" in bsdf.inputs:
            bsdf.inputs["Emission Strength"].default_value = emission_strength
    return mat


def copy_bm_into(dst_bm, src_bm):
    """Append all vertices and faces (with material_index) from src_bm into dst_bm."""
    bmesh.ops.recalc_face_normals(src_bm, faces=src_bm.faces)
    vmap = {}
    for v in src_bm.verts:
        vmap[v] = dst_bm.verts.new(v.co)
    for f in src_bm.faces:
        nf = dst_bm.faces.new([vmap[v] for v in f.verts])
        nf.material_index = f.material_index
        nf.smooth = False
    src_bm.free()


def finalize_and_export(bm, asset_name, materials, ground_min_z=None, center_xy=True):
    """
    Create mesh object from bmesh, optionally center XY and snap lowest Z,
    unwrap UVs, flat-shade, triangulate, and export GLB.
    """
    mesh = bpy.data.meshes.new(f"{asset_name}_Mesh")
    bm.to_mesh(mesh)
    bm.free()

    if center_xy or ground_min_z is not None:
        xs = [v.co.x for v in mesh.vertices]
        ys = [v.co.y for v in mesh.vertices]
        zs = [v.co.z for v in mesh.vertices]
        dx = -0.5 * (min(xs) + max(xs)) if center_xy else 0.0
        dy = -0.5 * (min(ys) + max(ys)) if center_xy else 0.0
        dz = (ground_min_z - min(zs)) if ground_min_z is not None else 0.0
        for v in mesh.vertices:
            v.co.x += dx
            v.co.y += dy
            v.co.z += dz
        mesh.update()

    obj = bpy.data.objects.new(asset_name, mesh)
    bpy.context.collection.objects.link(obj)
    for m in materials:
        obj.data.materials.append(m)

    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj

    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)

    # Create explicit UVMap and Smart UV Project for clean non-overlapping UVs
    if not obj.data.uv_layers:
        obj.data.uv_layers.new(name="UVMap")
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.uv.smart_project(angle_limit=math.radians(66.0), island_margin=0.02)
    bpy.ops.mesh.quads_convert_to_tris(quad_method="BEAUTY", ngon_method="BEAUTY")
    bpy.ops.object.mode_set(mode="OBJECT")

    # Crisp flat/faceted low-poly shading (beveled edges catch specular highlights cleanly)
    bpy.ops.object.shade_flat()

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

    obj.data.calc_loop_triangles()
    xs = [v.co.x for v in obj.data.vertices]
    ys = [v.co.y for v in obj.data.vertices]
    zs = [v.co.z for v in obj.data.vertices]
    print(
        f"[AoE-VFX] Exported {asset_name}.glb | tris={len(obj.data.loop_triangles)} | "
        f"X=[{min(xs):.3f},{max(xs):.3f}] Y=[{min(ys):.3f},{max(ys):.3f}] Z=[{min(zs):.3f},{max(zs):.3f}] | "
        f"mats={[m.name for m in obj.data.materials]}"
    )
    return out_path


# ---------------------------------------------------------------------------
# Reusable Procedural Low-Poly Geometry Builders
# ---------------------------------------------------------------------------

def add_bipyramid(dst_bm, center, rx, ry, half_h_top, half_h_bot, sides, mat_idx,
                  rot_mat=None, girdle_h=0.0):
    """Add a closed faceted bipyramid (diamond shard / jewel crystal) to dst_bm."""
    bm = bmesh.new()
    rm = rot_mat if rot_mat is not None else Matrix.Identity(3)
    c = Vector(center)

    def xf(pt):
        return c + (rm @ Vector(pt))

    v_top = bm.verts.new(xf((0.0, 0.0, half_h_top)))
    v_bot = bm.verts.new(xf((0.0, 0.0, -half_h_bot)))

    if girdle_h > 0.0:
        r_hi = []
        r_lo = []
        for i in range(sides):
            ang = 2.0 * math.pi * i / sides
            x = rx * math.cos(ang)
            y = ry * math.sin(ang)
            r_hi.append(bm.verts.new(xf((x, y, girdle_h))))
            r_lo.append(bm.verts.new(xf((x, y, -girdle_h))))
        for i in range(sides):
            inext = (i + 1) % sides
            bm.faces.new((v_top, r_hi[i], r_hi[inext])).material_index = mat_idx
            bm.faces.new((r_hi[i], r_lo[i], r_lo[inext], r_hi[inext])).material_index = mat_idx
            bm.faces.new((v_bot, r_lo[inext], r_lo[i])).material_index = mat_idx
    else:
        ring = []
        for i in range(sides):
            ang = 2.0 * math.pi * i / sides
            ring.append(bm.verts.new(xf((rx * math.cos(ang), ry * math.sin(ang), 0.0))))
        for i in range(sides):
            inext = (i + 1) % sides
            bm.faces.new((v_top, ring[i], ring[inext])).material_index = mat_idx
            bm.faces.new((v_bot, ring[inext], ring[i])).material_index = mat_idx

    copy_bm_into(dst_bm, bm)


def add_beveled_flat_ring(dst_bm, center, inner_r, outer_r, half_h, bevel_w, segs,
                          mat_idx, rot_mat=None):
    """Add a flat 6-sided chamfered/beveled accretion ring centered at `center`."""
    bm = bmesh.new()
    rm = rot_mat if rot_mat is not None else Matrix.Identity(3)
    c = Vector(center)
    bw = min(bevel_w, 0.35 * (outer_r - inner_r))

    profile = [
        (outer_r, 0.0),
        (outer_r - bw, half_h),
        (inner_r + bw, half_h),
        (inner_r, 0.0),
        (inner_r + bw, -half_h),
        (outer_r - bw, -half_h),
    ]
    rings = []
    for i in range(segs):
        ang = 2.0 * math.pi * i / segs
        ca, sa = math.cos(ang), math.sin(ang)
        rv = []
        for r, z in profile:
            p = c + (rm @ Vector((r * ca, r * sa, z)))
            rv.append(bm.verts.new(p))
        rings.append(rv)

    n_p = len(profile)
    for i in range(segs):
        inext = (i + 1) % segs
        for j in range(n_p):
            jnext = (j + 1) % n_p
            f = bm.faces.new((rings[i][j], rings[inext][j], rings[inext][jnext], rings[i][jnext]))
            f.material_index = mat_idx

    copy_bm_into(dst_bm, bm)


def add_swept_pointed_tube(dst_bm, pts_and_radii, sides, mat_idx,
                           angle_offset=0.0, cap_start_flat=False,
                           flatten_start_z=None, tip_end=True, squash_xy=(1.0, 1.0)):
    """
    Sweep an N-sided polygon along a 3D polyline [(Vector, r), ...].
    - If cap_start_flat=False, starts at a sharp point at pts_and_radii[0][0].
    - If tip_end=True, ends at a sharp point at pts_and_radii[-1][0].
    """
    bm = bmesh.new()
    n = len(pts_and_radii)
    assert n >= 3

    pts = [Vector(p) for p, _ in pts_and_radii]
    radii = [r for _, r in pts_and_radii]

    def frame_at(idx):
        if idx == 0:
            t = (pts[1] - pts[0]).normalized()
        elif idx == n - 1:
            t = (pts[-1] - pts[-2]).normalized()
        else:
            t = (pts[idx + 1] - pts[idx - 1]).normalized()
        if t.length < 1e-6:
            t = Vector((0.0, 0.0, 1.0))
        ref = Vector((0.0, 0.0, 1.0)) if abs(t.z) < 0.92 else Vector((1.0, 0.0, 0.0))
        u = ref.cross(t).normalized()
        v = t.cross(u).normalized()
        return u, v, t

    start_idx = 0 if cap_start_flat else 1
    end_idx = n if not tip_end else n - 1

    ring_verts = []
    for idx in range(start_idx, end_idx):
        u, v, _ = frame_at(idx)
        c = pts[idx]
        r = max(radii[idx], 1e-4)
        rv = []
        for s in range(sides):
            ang = angle_offset + 2.0 * math.pi * s / sides
            p = c + u * (r * squash_xy[0] * math.cos(ang)) + v * (r * squash_xy[1] * math.sin(ang))
            if idx == 0 and flatten_start_z is not None:
                p.z = flatten_start_z
            rv.append(bm.verts.new(p))
        ring_verts.append(rv)

    if not cap_start_flat:
        v_start = bm.verts.new(pts[0])
        for s in range(sides):
            sn = (s + 1) % sides
            bm.faces.new((v_start, ring_verts[0][sn], ring_verts[0][s])).material_index = mat_idx
    else:
        bm.faces.new(list(reversed(ring_verts[0]))).material_index = mat_idx

    for i in range(len(ring_verts) - 1):
        ra = ring_verts[i]
        rb = ring_verts[i + 1]
        for s in range(sides):
            sn = (s + 1) % sides
            bm.faces.new((ra[s], ra[sn], rb[sn], rb[s])).material_index = mat_idx

    if tip_end:
        v_end = bm.verts.new(pts[-1])
        last = ring_verts[-1]
        for s in range(sides):
            sn = (s + 1) % sides
            bm.faces.new((last[s], last[sn], v_end)).material_index = mat_idx
    else:
        bm.faces.new(ring_verts[-1]).material_index = mat_idx

    copy_bm_into(dst_bm, bm)


def add_grounded_spike(dst_bm, base_xy, base_r, height, splay_deg, azimuth_deg,
                       sides, mat_body, mat_tip=None, phase=0.0,
                       crag_kink=0.0, bevel_shoulder=0.0, bevel_ribs=0.0,
                       tip_ratio=0.28):
    """
    Build a stylized faceted stone/crystal spike rooted cleanly on Z = 0.0 and
    splaying outward along `azimuth_deg` by `splay_deg`.
    """
    bm = bmesh.new()
    az = math.radians(azimuth_deg)
    sp = math.radians(splay_deg)
    dir_xy = Vector((math.cos(az), math.sin(az), 0.0))
    perp_xy = Vector((-math.sin(az), math.cos(az), 0.0))
    tan_sp = math.tan(sp)

    # Ring stations along height: (t, radius_scale, crag_side_offset)
    # Station 0 is strictly flat on Z=0.0!
    stations = [
        (0.00, 1.00, 0.0),
        (0.36, 0.78, crag_kink * 0.65),
        (1.0 - tip_ratio, 0.50, -crag_kink * 0.55),
    ]

    rings = []
    for st_idx, (t, r_sc, kink) in enumerate(stations):
        z = height * t
        center = Vector((base_xy[0], base_xy[1], z)) + dir_xy * (z * tan_sp) + perp_xy * kink
        r = base_r * r_sc
        # Slight local tilt on upper rings so spike cross-section follows splay naturally
        ring_tilt = sp * min(1.0, t / 0.45) if st_idx > 0 else 0.0
        tilt_axis = Vector((-math.sin(az), math.cos(az), 0.0))
        rot_tilt = Matrix.Rotation(ring_tilt, 3, tilt_axis)
        rv = []
        for s in range(sides):
            ang = phase + 2.0 * math.pi * s / sides
            # Subtle angular rock asymmetry when crag_kink != 0
            asym = 1.0 + (0.12 * math.sin(3.0 * ang + phase) if crag_kink != 0.0 else 0.0)
            local = Vector((r * asym * math.cos(ang), r * asym * math.sin(ang), 0.0))
            p = center + (rot_tilt @ local)
            if st_idx == 0:
                p.z = 0.0
            else:
                p.z = max(0.02, p.z)
            rv.append(bm.verts.new(p))
        rings.append(rv)

    apex_pos = Vector((base_xy[0], base_xy[1], height)) + dir_xy * (height * tan_sp)
    v_apex = bm.verts.new(apex_pos)

    # Base cap on Z=0
    f_base = bm.faces.new(list(reversed(rings[0])))
    f_base.material_index = mat_body

    # Shaft quads
    for i in range(len(rings) - 1):
        ra, rb = rings[i], rings[i + 1]
        for s in range(sides):
            sn = (s + 1) % sides
            f = bm.faces.new((ra[s], ra[sn], rb[sn], rb[s]))
            f.material_index = mat_body

    # Tip pyramid
    tip_mat = mat_tip if mat_tip is not None else mat_body
    top_ring = rings[-1]
    for s in range(sides):
        sn = (s + 1) % sides
        f = bm.faces.new((top_ring[s], top_ring[sn], v_apex))
        f.material_index = tip_mat

    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)

    # Optional crisp bevel on crown shoulder ring (keeps apex needle-sharp and Z=0 intact!)
    if bevel_shoulder > 0.0:
        top_set = set(top_ring)
        shoulder_edges = [e for e in bm.edges if e.verts[0] in top_set and e.verts[1] in top_set]
        if shoulder_edges:
            res = bmesh.ops.bevel(
                bm, geom=shoulder_edges, offset=bevel_shoulder,
                segments=1, affect="EDGES", clamp_overlap=True,
            )
            for f in res.get("faces", []):
                f.material_index = tip_mat

    if bevel_ribs > 0.0:
        rib_edges = [
            e for e in bm.edges
            if v_apex not in e.verts
            and not (abs(e.verts[0].co.z) < 1e-4 and abs(e.verts[1].co.z) < 1e-4)
            and abs(e.verts[0].co.z - e.verts[1].co.z) > 0.08
        ]
        if rib_edges:
            bmesh.ops.bevel(
                bm, geom=rib_edges, offset=bevel_ribs,
                segments=1, affect="EDGES", clamp_overlap=True,
            )
            for v in bm.verts:
                if v.co.z < 0.002:
                    v.co.z = 0.0

    copy_bm_into(dst_bm, bm)


# ---------------------------------------------------------------------------
# 1. SM_VfxSingularity.glb — Solaris Gravity Well
#    - Core geodesic sphere at Z = 0.85 m, radius 0.36 m [0: M_VfxDarkCore]
#    - Outer flat beveled accretion ring R = 0.95 m tilted 24 deg [1: M_VfxGlowPrimary]
#    - Inner hot photon ring R = 0.72 m tilted -32 deg [2: M_VfxGlowSecondary]
#    - 8 small diamond star-debris shards orbiting R = 0.85..1.10 m [1: M_VfxGlowPrimary]
#    - Budget: 350..900 tris
# ---------------------------------------------------------------------------

def build_singularity():
    clear_scene()
    mats = [
        make_mat("M_VfxDarkCore", (0.022, 0.016, 0.048, 1.0),
                 emission_rgba=(0.08, 0.02, 0.18, 1.0), emission_strength=0.40,
                 roughness=0.16, metallic=0.72),
        make_mat("M_VfxGlowPrimary", (0.64, 0.14, 1.0, 1.0),
                 emission_rgba=(0.62, 0.12, 1.0, 1.0), emission_strength=2.4,
                 roughness=0.18, metallic=0.12),
        make_mat("M_VfxGlowSecondary", (1.0, 0.72, 0.18, 1.0),
                 emission_rgba=(1.0, 0.66, 0.14, 1.0), emission_strength=3.4,
                 roughness=0.14, metallic=0.08),
    ]

    bm = bmesh.new()
    core_center = Vector((0.0, 0.0, 0.85))

    # Core: crisp geodesic icosphere (subdivisions=2 -> 80 faceted tris), radius 0.36 m
    bm_core = bmesh.new()
    bmesh.ops.create_icosphere(bm_core, subdivisions=2, radius=0.36)
    for v in bm_core.verts:
        v.co += core_center
    for f in bm_core.faces:
        f.material_index = 0
    copy_bm_into(bm, bm_core)

    # Outer flat beveled accretion ring: outer_r = 0.95 m, inner_r = 0.77 m, tilted 24 deg
    outer_rot = Euler((math.radians(24.0), math.radians(12.0), math.radians(15.0)), "XYZ").to_matrix()
    add_beveled_flat_ring(
        bm, center=core_center,
        inner_r=0.77, outer_r=0.95, half_h=0.032, bevel_w=0.036,
        segs=20, mat_idx=1, rot_mat=outer_rot,
    )

    # Inner hot photon ring: outer_r = 0.72 m, inner_r = 0.56 m, tilted -32 deg (cross-gyro angle!)
    # Clean 5 cm radial air gap from outer ring (0.72 vs 0.77) and 20 cm gap from core (0.56 vs 0.36)
    inner_rot = Euler((math.radians(-32.0), math.radians(-22.0), math.radians(32.0)), "XYZ").to_matrix()
    add_beveled_flat_ring(
        bm, center=core_center,
        inner_r=0.56, outer_r=0.72, half_h=0.026, bevel_w=0.028,
        segs=18, mat_idx=2, rot_mat=inner_rot,
    )

    # 8 bold diamond star-debris shards orbiting cleanly around R = 0.85..1.10 m
    shard_specs = [
        # (angle_deg, radius, local_z_offset, rx, half_h)
        (  5.0, 1.06,  0.10, 0.056, 0.145),
        ( 50.0, 0.92, -0.18, 0.046, 0.118),
        ( 95.0, 1.07,  0.13, 0.058, 0.148),
        (140.0, 0.88, -0.17, 0.045, 0.115),
        (185.0, 1.05,  0.11, 0.054, 0.140),
        (230.0, 0.94, -0.19, 0.048, 0.122),
        (275.0, 1.07,  0.12, 0.058, 0.146),
        (320.0, 0.87, -0.17, 0.044, 0.114),
    ]
    for idx, (ang_deg, rad, dz, rx, hh) in enumerate(shard_specs):
        ang = math.radians(ang_deg)
        local_pos = Vector((rad * math.cos(ang), rad * math.sin(ang), dz))
        world_pos = core_center + (outer_rot @ local_pos)
        shard_rot = (
            outer_rot
            @ Euler((0.0, 0.0, ang), "XYZ").to_matrix()
            @ Euler((math.radians(52.0 if idx % 2 == 0 else -48.0), math.radians(22.0), 0.0), "XYZ").to_matrix()
        )
        add_bipyramid(
            bm, center=world_pos, rx=rx, ry=rx * 0.72,
            half_h_top=hh, half_h_bot=hh * 0.78,
            sides=4, mat_idx=1, rot_mat=shard_rot, girdle_h=0.0,
        )

    return finalize_and_export(bm, "SM_VfxSingularity", mats, ground_min_z=None, center_xy=True)


# ---------------------------------------------------------------------------
# 2. SM_VfxMushroomCluster.glb — Bramble Caustic / Healing Pool
#    - Centered XY=(0,0), lowest vertices strictly at Z = 0.0
#    - Ring of 7 varied stylized bioluminescent mushrooms at R = 0.82..0.96 m
#      (middle open!), heights 0.42..0.85 m, tilted outward, chunky faceted dome
#      caps with protruding glowing spore spots & gills, curved stems
#    - 4 gnarled curled vine/tendril shoots hugging outer edge
#    - Slots: [0] M_VfxMushroomCap, [1] M_VfxMushroomGlow, [2] M_VfxMushroomStem
#    - Budget: 500..1200 tris
# ---------------------------------------------------------------------------

def add_stylized_mushroom(dst_bm, radius_pos, azimuth_deg, height, cap_r, lean_deg, seed_idx):
    az = math.radians(azimuth_deg)
    dir_xy = Vector((math.cos(az), math.sin(az), 0.0))
    perp_xy = Vector((-math.sin(az), math.cos(az), 0.0))
    base_pt = dir_xy * radius_pos

    # Curved organic stem (mat 2): 5-sided prism, 4 rings from Z=0 up into cap underside
    lean_rad = math.radians(lean_deg)
    stem_h = height * 0.68
    bend_out = stem_h * math.tan(lean_rad)
    sway = 0.032 * (1.0 if seed_idx % 2 == 0 else -1.0)
    stem_r_base = cap_r * 0.42
    stem_r_mid = cap_r * 0.25
    stem_r_top = cap_r * 0.28

    p0 = Vector((base_pt.x, base_pt.y, 0.0))
    p1 = p0 + dir_xy * (bend_out * 0.22) + perp_xy * (sway * 0.6) + Vector((0.0, 0.0, stem_h * 0.30))
    p2 = p0 + dir_xy * (bend_out * 0.66) + perp_xy * sway + Vector((0.0, 0.0, stem_h * 0.68))
    p3 = p0 + dir_xy * bend_out + perp_xy * (sway * 0.4) + Vector((0.0, 0.0, stem_h))

    add_swept_pointed_tube(
        dst_bm,
        [(p0, stem_r_base), (p1, stem_r_mid * 1.12), (p2, stem_r_mid), (p3, stem_r_top)],
        sides=5, mat_idx=2, angle_offset=az,
        cap_start_flat=True, flatten_start_z=0.0, tip_end=False,
    )

    # Chunky faceted dome cap (mat 0) + recessed glowing underside gills (mat 1)
    bm_cap = bmesh.new()
    cap_h = height - stem_h
    tilt_axis = Vector((-math.sin(az), math.cos(az), 0.0))
    cap_rot = Matrix.Rotation(lean_rad * 1.05, 3, tilt_axis) @ Matrix.Rotation(az + seed_idx * 0.5, 3, "Z")
    cap_origin = p3 - (cap_rot @ Vector((0.0, 0.0, cap_h * 0.14)))

    sides = 7
    ring_defs = [
        (-cap_h * 0.04, stem_r_top * 0.85),  # 0: gill inner socket
        (-cap_h * 0.02, cap_r * 0.94),       # 1: gill outer rim / underside lip
        ( cap_h * 0.18, cap_r * 1.04),       # 2: chunky faceted outer rim crest
        ( cap_h * 0.66, cap_r * 0.74),       # 3: plump upper dome shoulder
        ( cap_h * 0.96, cap_r * 0.30),       # 4: dome crown ring
    ]
    rings = []
    for r_idx, (zl, rl) in enumerate(ring_defs):
        rv = []
        for s in range(sides):
            ang = 2.0 * math.pi * s / sides
            wob = 1.0 + 0.05 * math.sin(2.0 * ang + seed_idx)
            p = cap_origin + (cap_rot @ Vector((rl * wob * math.cos(ang), rl * wob * math.sin(ang), zl)))
            rv.append(bm_cap.verts.new(p))
        rings.append(rv)

    v_crown = bm_cap.verts.new(cap_origin + (cap_rot @ Vector((0.0, 0.0, cap_h * 1.10))))

    for s in range(sides):
        sn = (s + 1) % sides
        bm_cap.faces.new((rings[0][s], rings[0][sn], rings[1][sn], rings[1][s])).material_index = 1

    for r_i in (1, 2, 3):
        ra, rb = rings[r_i], rings[r_i + 1]
        for s in range(sides):
            sn = (s + 1) % sides
            bm_cap.faces.new((ra[s], ra[sn], rb[sn], rb[s])).material_index = 0
    for s in range(sides):
        sn = (s + 1) % sides
        bm_cap.faces.new((rings[4][s], rings[4][sn], v_crown)).material_index = 0

    bm_cap.faces.new(list(reversed(rings[0]))).material_index = 1
    copy_bm_into(dst_bm, bm_cap)

    # Bold protruding glowing bioluminescent spore spots (mat 1) on cap dome!
    n_spots = 3 if height >= 0.56 else 2
    for sp_i in range(n_spots):
        ang = (2.0 * math.pi * sp_i / n_spots) + 0.55 * seed_idx
        elev = 0.62 if sp_i % 2 == 0 else 0.40
        r_surf = cap_r * (0.62 if elev > 0.5 else 0.86)
        z_surf = cap_h * (0.72 if elev > 0.5 else 0.42)
        local_pos = Vector((r_surf * math.cos(ang), r_surf * math.sin(ang), z_surf))
        nrm_local = Vector((math.cos(ang) * 0.68, math.sin(ang) * 0.68, 0.74)).normalized()
        world_pos = cap_origin + (cap_rot @ local_pos)
        world_nrm = (cap_rot @ nrm_local).normalized()
        spot_rot = world_nrm.to_track_quat("Z", "X").to_matrix()
        spot_r = cap_r * (0.24 if sp_i == 0 else 0.19)
        add_bipyramid(
            dst_bm, center=world_pos,
            rx=spot_r, ry=spot_r * 0.92,
            half_h_top=spot_r * 0.85, half_h_bot=spot_r * 0.50,
            sides=4, mat_idx=1, rot_mat=spot_rot, girdle_h=0.0,
        )


def add_curled_tendril(dst_bm, radius_start, azimuth_deg, arc_deg, max_h, curl_dir=1.0):
    """Add a gnarled stylized curling vine/tendril shoot grounded at Z=0 hugging outer rim cleanly."""
    pts = []
    n_steps = 7
    base_r_tube = 0.056
    for i in range(n_steps + 1):
        t = i / n_steps
        # Spiral arc along outer perimeter, hooking gracefully inward & down at tip (fiddlehead curl!)
        ang = math.radians(azimuth_deg + curl_dir * arc_deg * (t ** 0.85))
        rad = radius_start + 0.06 * math.sin(math.pi * t) - 0.10 * (t ** 2.4)
        if i == 0:
            z = 0.0
        else:
            # Rise briskly then hook into a tight organic curl near tip
            z = max_h * math.sin(0.76 * math.pi * t)
            if t > 0.75:
                z -= 0.08 * ((t - 0.75) / 0.25)
            z = max(0.06, z)
        r_tube = base_r_tube * (1.0 - 0.84 * t)
        pts.append((Vector((rad * math.cos(ang), rad * math.sin(ang), z)), r_tube))

    add_swept_pointed_tube(
        dst_bm, pts, sides=4, mat_idx=2,
        angle_offset=math.radians(45.0),
        cap_start_flat=True, flatten_start_z=0.0, tip_end=True,
    )


def build_mushroom_cluster():
    clear_scene()
    mats = [
        make_mat("M_VfxMushroomCap", (0.018, 0.22, 0.14, 1.0),
                 emission_rgba=(0.01, 0.14, 0.09, 1.0), emission_strength=0.30,
                 roughness=0.36, metallic=0.06),
        make_mat("M_VfxMushroomGlow", (0.58, 1.0, 0.22, 1.0),
                 emission_rgba=(0.52, 1.0, 0.18, 1.0), emission_strength=2.8,
                 roughness=0.14, metallic=0.0),
        make_mat("M_VfxMushroomStem", (0.44, 0.52, 0.32, 1.0),
                 emission_rgba=(0.08, 0.14, 0.05, 1.0), emission_strength=0.12,
                 roughness=0.58, metallic=0.0),
    ]

    bm = bmesh.new()

    # 7 varied stylized bioluminescent mushrooms placed around R = 0.82..0.96 m (center wide open!)
    mushroom_specs = [
        (0.88,   8.0, 0.85, 0.27, 12.0),
        (0.94,  58.0, 0.46, 0.19, 16.0),
        (0.84, 110.0, 0.75, 0.25, 12.0),
        (0.95, 162.0, 0.56, 0.21, 14.0),
        (0.83, 214.0, 0.80, 0.26, 11.0),
        (0.92, 266.0, 0.44, 0.18, 16.0),
        (0.86, 316.0, 0.68, 0.23, 13.0),
    ]
    for idx, (rad, az, h, cr, lean) in enumerate(mushroom_specs):
        add_stylized_mushroom(bm, rad, az, h, cr, lean, idx)

    # 4 gnarled curled vine/tendril shoots positioned cleanly in the gaps BETWEEN mushrooms on the outer rim!
    tendril_specs = [
        (1.02,  26.0, 26.0, 0.40,  1.0),
        (1.02, 130.0, 26.0, 0.44,  1.0),
        (1.02, 232.0, 26.0, 0.42,  1.0),
        (1.02, 286.0, 24.0, 0.36,  1.0),
    ]
    for rad, az, arc, mh, cdir in tendril_specs:
        add_curled_tendril(bm, rad, az, arc, mh, cdir)

    return finalize_and_export(bm, "SM_VfxMushroomCluster", mats, ground_min_z=0.0, center_xy=True)


# ---------------------------------------------------------------------------
# 3. SM_VfxMeteorRock.glb — Solaris Starfall & Sky Meteor Strike
#    - Centered at (0, 0, 0) for clean tumble/spin while falling
#    - Radius ~0.62 m across XY, elongated ~0.95 m along +Z (beveled craggy
#      obsidian nose at -Z, swept glowing flame-fin tail plumes along +Z)
#    - Glowing recessed magma core seams/veins + 4 swept sharp energy wake fins
#    - Slots: [0] M_VfxMeteorRock, [1] M_VfxGlowPrimary
#    - Budget: 300..850 tris
# ---------------------------------------------------------------------------

def build_meteor_rock():
    clear_scene()
    mats = [
        make_mat("M_VfxMeteorRock", (0.065, 0.052, 0.050, 1.0),
                 emission_rgba=(0.06, 0.015, 0.008, 1.0), emission_strength=0.06,
                 roughness=0.58, metallic=0.22),
        make_mat("M_VfxGlowPrimary", (1.0, 0.34, 0.04, 1.0),
                 emission_rgba=(1.0, 0.28, 0.02, 1.0), emission_strength=2.8,
                 roughness=0.18, metallic=0.05),
    ]

    bm = bmesh.new()

    # --- Part A: Craggy Faceted Obsidian Meteoroid with Recessed Glowing Magma Veins ---
    bm_rock = bmesh.new()
    bmesh.ops.create_icosphere(bm_rock, subdivisions=2, radius=0.52)

    for idx, v in enumerate(bm_rock.verts):
        p = v.co.copy()
        nrm = p.normalized()
        ang = math.atan2(nrm.y, nrm.x)
        crag = (
            1.0
            + 0.11 * math.sin(3.0 * ang + 2.3 * nrm.z)
            + 0.07 * math.cos(5.0 * ang - 3.1 * nrm.z)
        )
        if p.z < 0.0:
            p.x *= 1.04 * crag
            p.y *= 1.04 * crag
            p.z *= 1.20 * (0.94 + 0.08 * math.cos(3.0 * ang))
        else:
            taper = 1.0 - 0.18 * (nrm.z ** 1.3)
            p.x *= taper * crag
            p.y *= taper * crag
            p.z *= 0.94
        v.co = p

    fissure_faces = []
    for f in bm_rock.faces:
        f.material_index = 0
        c = f.calc_center_median()
        ang = math.atan2(c.y, c.x)
        vein1 = abs(math.sin(1.5 * ang + 2.2 * c.z)) < 0.27
        vein2 = abs(c.z + 0.14 * math.sin(3.0 * ang)) < 0.10
        nose_glow = c.z < -0.44
        if vein1 or vein2 or nose_glow:
            fissure_faces.append(f)

    if fissure_faces:
        res = bmesh.ops.inset_individual(
            bm_rock,
            faces=fissure_faces,
            thickness=0.040,
            depth=-0.050,
            use_even_offset=True,
            use_relative_offset=False,
        )
        for wf in res.get("faces", []):
            wf.material_index = 0
        for ff in fissure_faces:
            if ff.is_valid:
                ff.material_index = 1

    copy_bm_into(bm, bm_rock)

    # --- Part B: 5 Protruding Beveled Craggy Obsidian Rock Spurs around Front/Mid Hull ---
    spur_specs = [
        ( 22.0, -0.24, 0.44, 0.16, 0.13, 0.22, 68.0),
        (108.0, -0.08, 0.46, 0.18, 0.14, 0.24, 78.0),
        (196.0, -0.20, 0.45, 0.15, 0.12, 0.21, 70.0),
        (284.0, -0.06, 0.46, 0.17, 0.13, 0.23, 80.0),
        ( 60.0, -0.44, 0.22, 0.14, 0.12, 0.18, 145.0),
    ]
    for az_deg, zp, ro, rx, ry, hh, tilt_deg in spur_specs:
        az = math.radians(az_deg)
        pos = Vector((ro * math.cos(az), ro * math.sin(az), zp))
        rot = (
            Euler((0.0, 0.0, az), "XYZ").to_matrix()
            @ Euler((0.0, math.radians(tilt_deg), math.radians(18.0)), "XYZ").to_matrix()
        )
        add_bipyramid(
            bm, center=pos, rx=rx, ry=ry,
            half_h_top=hh, half_h_bot=hh * 0.72,
            sides=5, mat_idx=0, rot_mat=rot, girdle_h=0.045,
        )

    # --- Part C: 4 Sleek Swept Sharp Stylized Energy Wake Fins Trailing Upward (+Z) ---
    for k in range(4):
        base_az = math.radians(45.0 + 90.0 * k)
        fin_pts = []
        n_seg = 5
        for i in range(n_seg + 1):
            t = i / n_seg
            az = base_az + math.radians(28.0 * t)
            rad = 0.42 + 0.20 * math.sin(math.pi * (t ** 0.70)) - 0.26 * (t ** 1.45)
            z = -0.20 + 1.15 * t
            w = 0.072 * (math.sin(math.pi * max(0.05, min(0.98, t))) ** 0.78) if 0 < i < n_seg else 0.0
            fin_pts.append((Vector((rad * math.cos(az), rad * math.sin(az), z)), w))

        add_swept_pointed_tube(
            bm, fin_pts, sides=4, mat_idx=1,
            angle_offset=base_az, cap_start_flat=False, tip_end=True,
            squash_xy=(1.55, 0.44),
        )

    # --- Part D: Sleek Central Tapered Comet Tail Plume along +Z + 4 Shorter Wake Darts ---
    tail_pts = [
        (Vector((0.00,  0.00, 0.16)), 0.0),
        (Vector((0.03, -0.02, 0.36)), 0.17),
        (Vector((-0.02, 0.03, 0.60)), 0.11),
        (Vector((0.02,  0.01, 0.78)), 0.055),
        (Vector((0.00,  0.00, 0.95)), 0.0),
    ]
    add_swept_pointed_tube(
        bm, tail_pts, sides=5, mat_idx=1,
        angle_offset=0.0, cap_start_flat=False, tip_end=True,
    )

    for k in range(4):
        az = math.radians(90.0 * k)
        sub_pts = [
            (Vector((0.40 * math.cos(az), 0.40 * math.sin(az), 0.04)), 0.0),
            (Vector((0.48 * math.cos(az + 0.12), 0.48 * math.sin(az + 0.12), 0.26)), 0.048),
            (Vector((0.36 * math.cos(az + 0.26), 0.36 * math.sin(az + 0.26), 0.48)), 0.032),
            (Vector((0.18 * math.cos(az + 0.38), 0.18 * math.sin(az + 0.38), 0.66)), 0.0),
        ]
        add_swept_pointed_tube(
            bm, sub_pts, sides=4, mat_idx=1,
            angle_offset=az, cap_start_flat=False, tip_end=True,
            squash_xy=(1.40, 0.48),
        )

    return finalize_and_export(bm, "SM_VfxMeteorRock", mats, ground_min_z=None, center_xy=True)


# ---------------------------------------------------------------------------
# 4. SM_VfxEarthSpikes.glb — StoneSentinel Slam / RiftBorer / Seismic Quake
#    - Centered XY=(0,0), lowest vertices strictly at Z = 0.0
#    - Radial crown of 8 jagged beveled volcanic/earth spikes around R = 0.55..0.88 m,
#      splaying outward at 18..32 deg, varied heights 0.75..1.45 m
#    - 1 central jagged eruption fang (0.95 m) + glowing magma-vein base wedges
#    - Slots: [0] M_VfxStoneBody, [1] M_VfxGlowPrimary
#    - Budget: 300..850 tris
# ---------------------------------------------------------------------------

def add_magma_wedge(dst_bm, azimuth_deg, r_inner, r_outer, width, peak_h, mat_idx):
    """Add a sharp grounded glowing seismic magma fissure wedge radiating along `azimuth_deg`."""
    bm = bmesh.new()
    az = math.radians(azimuth_deg)
    d = Vector((math.cos(az), math.sin(az), 0.0))
    p = Vector((-math.sin(az), math.cos(az), 0.0))
    r_mid = r_inner + 0.42 * (r_outer - r_inner)

    # Ground footprint at Z=0
    v_in = bm.verts.new(d * r_inner)
    v_out = bm.verts.new(d * r_outer)
    v_l = bm.verts.new(d * r_mid + p * (0.5 * width))
    v_r = bm.verts.new(d * r_mid - p * (0.5 * width))
    # Raised jagged magma ridge crest
    v_crest_in = bm.verts.new(d * (r_inner + 0.25 * (r_outer - r_inner)) + Vector((0.0, 0.0, peak_h * 0.78)))
    v_crest_out = bm.verts.new(d * (r_inner + 0.68 * (r_outer - r_inner)) + Vector((0.0, 0.0, peak_h)))

    faces = [
        (v_in, v_l, v_crest_in),
        (v_in, v_crest_in, v_r),
        (v_l, v_crest_out, v_crest_in),
        (v_r, v_crest_in, v_crest_out),
        (v_l, v_out, v_crest_out),
        (v_out, v_r, v_crest_out),
        (v_in, v_r, v_out, v_l),  # bottom cap at Z=0
    ]
    for fv in faces:
        bm.faces.new(fv).material_index = mat_idx
    copy_bm_into(dst_bm, bm)


def build_earth_spikes():
    clear_scene()
    mats = [
        make_mat("M_VfxStoneBody", (0.10, 0.090, 0.088, 1.0),
                 emission_rgba=(0.04, 0.012, 0.005, 1.0), emission_strength=0.04,
                 roughness=0.68, metallic=0.14),
        make_mat("M_VfxGlowPrimary", (1.0, 0.28, 0.03, 1.0),
                 emission_rgba=(1.0, 0.26, 0.02, 1.0), emission_strength=3.0,
                 roughness=0.16, metallic=0.0),
    ]

    bm = bmesh.new()

    # 8 radial jagged beveled volcanic/earth spikes around R = 0.55..0.88 m,
    # splaying outward 18..32 deg, heights 0.75..1.45 m
    spike_specs = [
        # (az_deg, base_r_pos, base_radius, height, splay_deg, crag_kink)
        (  0.0, 0.44, 0.22, 1.44, 24.0,  0.068),
        ( 46.0, 0.52, 0.18, 0.88, 30.0, -0.055),
        ( 92.0, 0.46, 0.21, 1.32, 22.0,  0.062),
        (138.0, 0.54, 0.17, 0.78, 32.0, -0.050),
        (182.0, 0.45, 0.22, 1.40, 25.0,  0.068),
        (228.0, 0.51, 0.18, 0.94, 28.0, -0.055),
        (272.0, 0.47, 0.20, 1.24, 20.0,  0.058),
        (316.0, 0.53, 0.17, 0.82, 31.0, -0.052),
    ]
    for idx, (az, r_pos, br, h, sp, kink) in enumerate(spike_specs):
        ang = math.radians(az)
        bxy = (r_pos * math.cos(ang), r_pos * math.sin(ang))
        add_grounded_spike(
            bm, base_xy=bxy, base_r=br, height=h, splay_deg=sp, azimuth_deg=az,
            sides=5, mat_body=0, mat_tip=0, phase=idx * 0.65,
            crag_kink=kink, bevel_shoulder=0.032, bevel_ribs=0.016, tip_ratio=0.32,
        )

    # 1 central jagged eruption fang (height = 0.95 m)
    add_grounded_spike(
        bm, base_xy=(0.0, 0.0), base_r=0.23, height=0.95, splay_deg=6.0, azimuth_deg=35.0,
        sides=5, mat_body=0, mat_tip=0, phase=0.4,
        crag_kink=0.055, bevel_shoulder=0.032, bevel_ribs=0.018, tip_ratio=0.34,
    )

    # 8 glowing magma-vein base wedges nestled cleanly between the 8 radial spikes!
    for idx in range(8):
        az = 23.0 + 45.0 * idx
        h_w = 0.34 if idx % 2 == 0 else 0.25
        add_magma_wedge(bm, azimuth_deg=az, r_inner=0.16, r_outer=0.88, width=0.17, peak_h=h_w, mat_idx=1)

    # Central glowing seismic core crust hub around the central fang base (Z = 0..0.16 m)
    bm_hub = bmesh.new()
    sides_h = 8
    r_out_ring = []
    r_top_ring = []
    for i in range(sides_h):
        ang = math.radians(22.5 + 45.0 * i)
        r_var = 0.46 if i % 2 == 0 else 0.36
        r_out_ring.append(bm_hub.verts.new(Vector((r_var * math.cos(ang), r_var * math.sin(ang), 0.0))))
        r_top_ring.append(bm_hub.verts.new(Vector((r_var * 0.65 * math.cos(ang), r_var * 0.65 * math.sin(ang), 0.16))))
    for i in range(sides_h):
        inext = (i + 1) % sides_h
        bm_hub.faces.new((r_out_ring[i], r_out_ring[inext], r_top_ring[inext], r_top_ring[i])).material_index = 1
    bm_hub.faces.new(r_top_ring).material_index = 1
    bm_hub.faces.new(list(reversed(r_out_ring))).material_index = 1
    copy_bm_into(bm, bm_hub)

    return finalize_and_export(bm, "SM_VfxEarthSpikes", mats, ground_min_z=0.0, center_xy=True)


# ---------------------------------------------------------------------------
# 5. SM_VfxIceSpikes.glb — Glacier Rook / Glacial Frost Bomb / Ice Hazards
#    - Centered XY=(0,0), lowest vertices strictly at Z = 0.0
#    - Razor-sharp 6-fold hexagonal crystal crown of 6 tall angled crystal spires
#      (R = 0.62..0.88 m, heights 0.90..1.60 m, angled outward 22 deg)
#    - 6 smaller secondary shards nestled at their bases + central crystalline prism shard
#    - Crisp faceted jewel bevels
#    - Slots: [0] M_VfxIceCore, [1] M_VfxGlowPrimary
#    - Budget: 300..850 tris
# ---------------------------------------------------------------------------

def build_ice_spikes():
    clear_scene()
    mats = [
        make_mat("M_VfxIceCore", (0.04, 0.30, 0.72, 1.0),
                 emission_rgba=(0.04, 0.24, 0.64, 1.0), emission_strength=0.55,
                 roughness=0.12, metallic=0.28),
        make_mat("M_VfxGlowPrimary", (0.36, 0.92, 1.0, 1.0),
                 emission_rgba=(0.28, 0.88, 1.0, 1.0), emission_strength=2.8,
                 roughness=0.08, metallic=0.14),
    ]

    bm = bmesh.new()

    # 6 tall angled hexagonal glacial crystal spires (alternating 1.56..1.60 m and 1.02..1.18 m,
    # angled outward 22 deg, bases at R=0.34..0.44 so mid/upper crystal crown sits at R=0.62..0.88 m!)
    tall_specs = [
        # (az_deg, base_r_pos, shaft_r, height, splay_deg)
        (  0.0, 0.36, 0.165, 1.58, 22.0),
        ( 60.0, 0.44, 0.140, 1.04, 22.0),
        (120.0, 0.37, 0.160, 1.48, 22.0),
        (180.0, 0.45, 0.138, 0.96, 22.0),
        (240.0, 0.36, 0.162, 1.54, 22.0),
        (300.0, 0.43, 0.142, 1.12, 22.0),
    ]
    for idx, (az, r_pos, sr, h, sp) in enumerate(tall_specs):
        ang = math.radians(az)
        bxy = (r_pos * math.cos(ang), r_pos * math.sin(ang))
        # Crisp jewel shoulder bevel with glowing icy-cyan beveled tips & ridges!
        add_grounded_spike(
            bm, base_xy=bxy, base_r=sr, height=h, splay_deg=sp, azimuth_deg=az,
            sides=6, mat_body=0, mat_tip=1, phase=math.radians(az),
            crag_kink=0.0, bevel_shoulder=0.026, bevel_ribs=0.0, tip_ratio=0.30,
        )

    # 6 smaller secondary shards nestled at bases (offset by 30 deg, R = 0.44..0.78 m)
    for idx in range(6):
        az = 30.0 + 60.0 * idx
        ang = math.radians(az)
        r_pos = 0.46 if idx % 2 == 0 else 0.50
        h = 0.62 if idx % 2 == 0 else 0.48
        bxy = (r_pos * math.cos(ang), r_pos * math.sin(ang))
        add_grounded_spike(
            bm, base_xy=bxy, base_r=0.105, height=h, splay_deg=34.0, azimuth_deg=az,
            sides=6, mat_body=0, mat_tip=1, phase=math.radians(az),
            crag_kink=0.0, bevel_shoulder=0.016, bevel_ribs=0.0, tip_ratio=0.34,
        )

    # 1 central upright crystalline prism shard (crisp hexagonal jewel obelisk)
    add_grounded_spike(
        bm, base_xy=(0.0, 0.0), base_r=0.19, height=1.18, splay_deg=0.0, azimuth_deg=0.0,
        sides=6, mat_body=0, mat_tip=1, phase=math.radians(30.0),
        crag_kink=0.0, bevel_shoulder=0.032, bevel_ribs=0.0, tip_ratio=0.32,
    )

    # 6 bright icy-cyan inner frost ridge blades radiating cleanly from center between main spires
    for idx in range(6):
        az = 30.0 + 60.0 * idx
        add_magma_wedge(bm, azimuth_deg=az, r_inner=0.14, r_outer=0.66, width=0.085, peak_h=0.26, mat_idx=1)

    return finalize_and_export(bm, "SM_VfxIceSpikes", mats, ground_min_z=0.0, center_xy=True)


# ---------------------------------------------------------------------------
# 6. SM_VfxVoidSpire.glb — Eclipse Boss Star Seals / HexWeaver / MoonMoth
#    - Centered XY=(0,0), hovering Z in [0.25, 2.20] m
#    - Sleek inverted tapered obsidian Void Obelisk (Z = 0.35..1.85 m)
#    - Sharp tilted hexagram / crescent arcane halo + 4 sharp floating blade-shards at R = 0.72 m
#    - Slots: [0] M_VfxDarkCore, [1] M_VfxGlowPrimary
#    - Budget: 300..850 tris
# ---------------------------------------------------------------------------

def add_triangle_frame(dst_bm, center, radius, bar_w, bar_h, mat_idx, rot_mat, phase_deg=0.0):
    """Add a crisp beveled 3-bar equilateral triangle rune frame (2 of these = hexagram!)."""
    bm = bmesh.new()
    c = Vector(center)
    corners_outer = []
    corners_inner = []
    r_in = radius - bar_w
    for k in range(3):
        ang = math.radians(phase_deg + 120.0 * k)
        ca, sa = math.cos(ang), math.sin(ang)
        corners_outer.append(Vector((radius * ca, radius * sa, 0.0)))
        corners_inner.append(Vector((r_in * ca, r_in * sa, 0.0)))

    # 4-ring beveled flat-ribbon triangle loop: outer_mid, top, inner_mid, bottom
    profile_rings = []
    for k in range(3):
        po = corners_outer[k]
        pi = corners_inner[k]
        pm = 0.5 * (po + pi)
        ring = [
            bm.verts.new(c + (rot_mat @ po)),
            bm.verts.new(c + (rot_mat @ (pm + Vector((0.0, 0.0, bar_h))))),
            bm.verts.new(c + (rot_mat @ pi)),
            bm.verts.new(c + (rot_mat @ (pm + Vector((0.0, 0.0, -bar_h))))),
        ]
        profile_rings.append(ring)

    for k in range(3):
        kn = (k + 1) % 3
        for j in range(4):
            jn = (j + 1) % 4
            bm.faces.new((
                profile_rings[k][j],
                profile_rings[kn][j],
                profile_rings[kn][jn],
                profile_rings[k][jn],
            )).material_index = mat_idx

    copy_bm_into(dst_bm, bm)


def build_void_spire():
    clear_scene()
    mats = [
        make_mat("M_VfxDarkCore", (0.032, 0.018, 0.068, 1.0),
                 emission_rgba=(0.12, 0.02, 0.24, 1.0), emission_strength=0.45,
                 roughness=0.15, metallic=0.72),
        make_mat("M_VfxGlowPrimary", (0.78, 0.20, 1.0, 1.0),
                 emission_rgba=(0.74, 0.16, 1.0, 1.0), emission_strength=2.6,
                 roughness=0.14, metallic=0.16),
    ]

    bm = bmesh.new()

    # --- Part A: Sleek Inverted Tapered Obsidian Void Obelisk (Z = 0.35..1.85 m, mat 0) ---
    bm_ob = bmesh.new()
    v_bot = bm_ob.verts.new(Vector((0.0, 0.0, 0.35)))
    v_top = bm_ob.verts.new(Vector((0.0, 0.0, 1.85)))

    ob_stations = [
        (0.68, 0.12, 0.12),
        (1.12, 0.22, 0.19),
        (1.22, 0.15, 0.13),  # recessed arcane waist collar
        (1.32, 0.23, 0.20),
        (1.56, 0.25, 0.21),  # broad inverted crown shoulder
    ]
    ob_rings = []
    for z, rx, ry in ob_stations:
        rv = []
        for s in range(4):
            ang = math.radians(45.0 + 90.0 * s)
            rv.append(bm_ob.verts.new(Vector((rx * math.cos(ang), ry * math.sin(ang), z))))
        ob_rings.append(rv)

    for s in range(4):
        sn = (s + 1) % 4
        bm_ob.faces.new((v_bot, ob_rings[0][sn], ob_rings[0][s])).material_index = 0
    for i in range(len(ob_rings) - 1):
        ra, rb = ob_rings[i], ob_rings[i + 1]
        for s in range(4):
            sn = (s + 1) % 4
            bm_ob.faces.new((ra[s], ra[sn], rb[sn], rb[s])).material_index = 0
    for s in range(4):
        sn = (s + 1) % 4
        bm_ob.faces.new((ob_rings[-1][s], ob_rings[-1][sn], v_top)).material_index = 0

    bmesh.ops.recalc_face_normals(bm_ob, faces=bm_ob.faces)
    bevel_edges = [e for e in bm_ob.edges if v_bot not in e.verts and v_top not in e.verts]
    bmesh.ops.bevel(
        bm_ob, geom=bevel_edges, offset=0.020,
        segments=1, affect="EDGES", clamp_overlap=True,
    )
    for f in bm_ob.faces:
        f.material_index = 0
    copy_bm_into(bm, bm_ob)

    # Subtle glowing arcane rune collar band tucked inside the obelisk waist notch (Z = 1.22 m, mat 1)
    add_beveled_flat_ring(
        bm, center=(0.0, 0.0, 1.22),
        inner_r=0.14, outer_r=0.22, half_h=0.026, bevel_w=0.022,
        segs=8, mat_idx=1,
    )

    # --- Part B: Bold Horned Crescent Lunar Halo Arch framing Upper Obelisk (Z up to ~2.16 m, mat 1) ---
    crescent_center = Vector((0.0, 0.0, 1.54))
    crescent_rot = Euler((math.radians(82.0), math.radians(-12.0), math.radians(18.0)), "XYZ").to_matrix()
    n_arc = 14
    arc_pts = []
    for i in range(n_arc + 1):
        t = i / n_arc
        # Sweep symmetrically around top crown (+90 deg local Y) for iconic horned crescent moon!
        ang = math.radians(-22.0 + 224.0 * t)
        env = math.sin(math.pi * t)
        rad = 0.54 + 0.06 * env
        local_p = Vector((rad * math.cos(ang), rad * math.sin(ang), 0.0))
        wp = crescent_center + (crescent_rot @ local_p)
        thick = 0.082 * (env ** 0.72) if 0 < i < n_arc else 0.0
        arc_pts.append((wp, thick))
    add_swept_pointed_tube(
        bm, arc_pts, sides=4, mat_idx=1,
        angle_offset=0.0, cap_start_flat=False, tip_end=True,
        squash_xy=(1.50, 0.42),
    )

    # --- Part C: Sharp Tilted 6-Pointed Hexagram Star Seal Ring around Obelisk Waist (mat 1) ---
    # Tilted +32 deg in X so all 6 points read crisply from BOTH 3/4 side AND top-down gameplay cameras!
    hex_center = Vector((0.0, 0.0, 1.06))
    hex_rot = Euler((math.radians(32.0), math.radians(-16.0), math.radians(12.0)), "XYZ").to_matrix()
    hex_nrm = hex_rot @ Vector((0.0, 0.0, 1.0))
    add_triangle_frame(bm, hex_center + hex_nrm * 0.014, radius=0.62, bar_w=0.088, bar_h=0.022,
                       mat_idx=1, rot_mat=hex_rot, phase_deg=0.0)
    add_triangle_frame(bm, hex_center - hex_nrm * 0.014, radius=0.62, bar_w=0.088, bar_h=0.022,
                       mat_idx=1, rot_mat=hex_rot, phase_deg=60.0)

    # --- Part D: 4 Sharp Floating Blade-Shards Orbiting at R = 0.72 m (diagonal azimuths -> zero overlap!) ---
    shard_specs = [
        # (az_deg, z_center, h_top, h_bot, tilt_out_deg)
        ( 45.0, 0.72, 0.34, 0.42, 12.0),
        (135.0, 1.22, 0.36, 0.40, 14.0),
        (225.0, 0.78, 0.34, 0.42, 12.0),
        (315.0, 1.26, 0.36, 0.40, 14.0),
    ]
    for az_deg, zc, ht, hb, tilt_deg in shard_specs:
        az = math.radians(az_deg)
        pos = Vector((0.72 * math.cos(az), 0.72 * math.sin(az), zc))
        rot = (
            Euler((0.0, 0.0, az), "XYZ").to_matrix()
            @ Euler((0.0, math.radians(tilt_deg), 0.0), "XYZ").to_matrix()
        )
        add_bipyramid(
            bm, center=pos, rx=0.056, ry=0.086,
            half_h_top=ht, half_h_bot=hb,
            sides=4, mat_idx=1, rot_mat=rot, girdle_h=0.045,
        )

    return finalize_and_export(bm, "SM_VfxVoidSpire", mats, ground_min_z=None, center_xy=True)


# ---------------------------------------------------------------------------
# 7. SM_VfxLightningSpear.glb — Malcor Sky Strikes / Storm Weather / Tengu Dive
#    - Centered XY=(0,0), sharp spear tip strictly at Z = 0.0 rising jaggedly to Z = 3.20 m
#    - Thick jagged central plasma spine + 3 sharp branching side-forks (Z = 0.3..1.6 m)
#      + jagged impact crown spikes (Z = 0..0.45 m)
#    - Slots: [0] M_VfxGlowPrimary (core bolt & forks), [1] M_VfxGlowSecondary (white-hot filament)
#    - Budget: 250..750 tris
# ---------------------------------------------------------------------------

def build_lightning_spear():
    clear_scene()
    mats = [
        make_mat("M_VfxGlowPrimary", (0.04, 0.42, 1.0, 1.0),
                 emission_rgba=(0.04, 0.38, 1.0, 1.0), emission_strength=2.2,
                 roughness=0.14, metallic=0.05),
        make_mat("M_VfxGlowSecondary", (0.96, 0.99, 1.0, 1.0),
                 emission_rgba=(0.94, 0.99, 1.0, 1.0), emission_strength=6.2,
                 roughness=0.06, metallic=0.0),
    ]

    bm = bmesh.new()

    # Iconic 3D zig-zag thunderbolt spine: razor tip strictly at (0, 0, 0.0) up to (0, 0, 3.20)!
    spine = [
        (Vector(( 0.00,  0.00, 0.00)), 0.000),  # 0: razor ground spear tip!
        (Vector(( 0.09, -0.06, 0.30)), 0.155),  # 1: lower strike swell
        (Vector((-0.20,  0.14, 0.74)), 0.195),  # 2: bold zig left
        (Vector(( 0.18,  0.16, 1.24)), 0.175),  # 3: sharp zag forward-right
        (Vector((-0.24, -0.14, 1.78)), 0.205),  # 4: dramatic upper bolt elbow
        (Vector(( 0.15, -0.16, 2.28)), 0.150),  # 5: high zag
        (Vector((-0.11,  0.10, 2.74)), 0.110),  # 6: upper lance taper
        (Vector(( 0.04, -0.02, 3.02)), 0.058),  # 7: sky spearhead neck
        (Vector(( 0.00,  0.00, 3.20)), 0.000),  # 8: exact sky apex Z = 3.20 m!
    ]

    # Outer electric storm-blue jagged plasma spine (mat 0)
    add_swept_pointed_tube(
        bm, spine, sides=4, mat_idx=0,
        angle_offset=0.0, cap_start_flat=False, tip_end=True,
    )

    # White-hot central filament (mat 1): sleek 45-deg rotated core spine protruding cleanly along ridges!
    filament_spine = [(p, r * 0.84) for p, r in spine]
    add_swept_pointed_tube(
        bm, filament_spine, sides=4, mat_idx=1,
        angle_offset=math.radians(45.0), cap_start_flat=False, tip_end=True,
    )

    # 3 sharp branching side-forks seamlessly rooted INSIDE the main bolt elbows (Z = 0.3..1.6 m, mat 0)
    forks = [
        # Fork 1: erupts directly out of elbow 4 (Z~1.72) toward -X/-Y down to Z=0.52
        [
            (Vector((-0.22, -0.13, 1.72)), 0.088),
            (Vector((-0.40, -0.26, 1.32)), 0.072),
            (Vector((-0.58, -0.16, 0.92)), 0.048),
            (Vector((-0.78, -0.32, 0.52)), 0.000),
        ],
        # Fork 2: erupts directly out of elbow 3 (Z~1.24) toward +X/+Y down to Z=0.38
        [
            (Vector(( 0.18,  0.16, 1.24)), 0.084),
            (Vector(( 0.38,  0.26, 0.96)), 0.068),
            (Vector(( 0.54,  0.12, 0.66)), 0.044),
            (Vector(( 0.74,  0.26, 0.38)), 0.000),
        ],
        # Fork 3: erupts directly out of elbow 2 (Z~0.74) toward -X/+Y down to Z=0.30
        [
            (Vector((-0.20,  0.14, 0.74)), 0.078),
            (Vector((-0.36,  0.34, 0.56)), 0.060),
            (Vector((-0.56,  0.46, 0.40)), 0.038),
            (Vector((-0.70,  0.54, 0.30)), 0.000),
        ],
    ]
    for f_idx, f_pts in enumerate(forks):
        add_swept_pointed_tube(
            bm, f_pts, sides=4, mat_idx=0,
            angle_offset=math.radians(20.0 * f_idx), cap_start_flat=True, tip_end=True,
        )

    # 2 crisp secondary mini-sparks kicking directly off main elbows for electric snap (mat 0)
    sub_sparks = [
        [
            (Vector(( 0.15, -0.16, 2.28)), 0.056),
            (Vector(( 0.34, -0.26, 1.98)), 0.040),
            (Vector(( 0.50, -0.18, 1.72)), 0.000),
        ],
        [
            (Vector(( 0.38,  0.26, 0.96)), 0.048),
            (Vector(( 0.48,  0.44, 0.76)), 0.034),
            (Vector(( 0.60,  0.52, 0.54)), 0.000),
        ],
    ]
    for s_pts in sub_sparks:
        add_swept_pointed_tube(
            bm, s_pts, sides=4, mat_idx=0,
            angle_offset=math.radians(45.0), cap_start_flat=True, tip_end=True,
        )

    # Jagged impact crown spikes at Z = 0.0..0.45 m radiating explosively from ground strike point!
    for k in range(6):
        az = math.radians(15.0 + 60.0 * k)
        out_r = 0.58 if k % 2 == 0 else 0.44
        tip_h = 0.45 if k % 2 == 0 else 0.32
        c_pts = [
            (Vector((0.03 * math.cos(az), 0.03 * math.sin(az), 0.00)), 0.068),
            (Vector((out_r * 0.52 * math.cos(az + 0.16), out_r * 0.52 * math.sin(az + 0.16), tip_h * 0.58)), 0.052),
            (Vector((out_r * math.cos(az), out_r * math.sin(az), tip_h)), 0.00),
        ]
        add_swept_pointed_tube(
            bm, c_pts, sides=4, mat_idx=0,
            angle_offset=az, cap_start_flat=True, flatten_start_z=0.0, tip_end=True,
        )

    # 3 crisp white-hot inner impact flash shards at Z = 0.0..0.30 m (mat 1)
    for k in range(3):
        az = math.radians(45.0 + 120.0 * k)
        c_pts = [
            (Vector((0.02 * math.cos(az), 0.02 * math.sin(az), 0.00)), 0.044),
            (Vector((0.18 * math.cos(az), 0.18 * math.sin(az), 0.18)), 0.030),
            (Vector((0.32 * math.cos(az), 0.32 * math.sin(az), 0.30)), 0.00),
        ]
        add_swept_pointed_tube(
            bm, c_pts, sides=4, mat_idx=1,
            angle_offset=az + math.radians(45.0), cap_start_flat=True, flatten_start_z=0.0, tip_end=True,
        )

    return finalize_and_export(bm, "SM_VfxLightningSpear", mats, ground_min_z=0.0, center_xy=False)


# ---------------------------------------------------------------------------
# Verification Gate: Fresh Headless Re-Import Audit
# ---------------------------------------------------------------------------

SPECS = [
    (
        "SM_VfxSingularity.glb",
        ["M_VfxDarkCore", "M_VfxGlowPrimary", "M_VfxGlowSecondary"],
        350, 900,
        {"floating": True, "min_z_gt": 0.15},
    ),
    (
        "SM_VfxMushroomCluster.glb",
        ["M_VfxMushroomCap", "M_VfxMushroomGlow", "M_VfxMushroomStem"],
        500, 1200,
        {"grounded_zero": True},
    ),
    (
        "SM_VfxMeteorRock.glb",
        ["M_VfxMeteorRock", "M_VfxGlowPrimary"],
        300, 850,
        {"centered_origin": True},
    ),
    (
        "SM_VfxEarthSpikes.glb",
        ["M_VfxStoneBody", "M_VfxGlowPrimary"],
        300, 850,
        {"grounded_zero": True},
    ),
    (
        "SM_VfxIceSpikes.glb",
        ["M_VfxIceCore", "M_VfxGlowPrimary"],
        300, 850,
        {"grounded_zero": True},
    ),
    (
        "SM_VfxVoidSpire.glb",
        ["M_VfxDarkCore", "M_VfxGlowPrimary"],
        300, 850,
        {"z_range": (0.25, 2.20)},
    ),
    (
        "SM_VfxLightningSpear.glb",
        ["M_VfxGlowPrimary", "M_VfxGlowSecondary"],
        250, 750,
        {"grounded_zero": True, "max_z_target": 3.20},
    ),
]


def verify_exports():
    """Re-import all 7 exported GLBs into fresh empty scenes and verify every metric."""
    print("\n=== FRESH HEADLESS GLB VERIFICATION (7 AoE VFX MESHES) ===")
    report = []
    for filename, expected_mats, tri_min, tri_max, rules in SPECS:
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
        min_x, max_x = min(xs), max(xs)
        min_y, max_y = min(ys), max(ys)
        min_z, max_z = min(zs), max(zs)
        size_cm = ((max_x - min_x) * 100.0, (max_y - min_y) * 100.0, (max_z - min_z) * 100.0)
        tris = len(mesh.loop_triangles)
        uv_count = len(mesh.uv_layers)
        mat_names = [m.name for m in mesh.materials]
        slot_tris = {}
        for tri in mesh.loop_triangles:
            slot_tris[tri.material_index] = slot_tris.get(tri.material_index, 0) + 1

        # Verify no NaN UVs
        if uv_count >= 1:
            uv_layer = mesh.uv_layers[0]
            for d in uv_layer.data:
                assert math.isfinite(d.uv.x) and math.isfinite(d.uv.y), f"{filename}: NaN UV!"

        print(
            f"[VERIFY] {filename}\n"
            f"  File size : {os.path.getsize(path)} bytes\n"
            f"  Bounds (m): X=[{min_x:.3f}, {max_x:.3f}], Y=[{min_y:.3f}, {max_y:.3f}], Z=[{min_z:.3f}, {max_z:.3f}]\n"
            f"  Size (cm) : {size_cm[0]:.1f} x {size_cm[1]:.1f} x {size_cm[2]:.1f} cm\n"
            f"  Triangles : {tris} (budget {tri_min}..{tri_max}) | per-slot={slot_tris}\n"
            f"  UV layers : {uv_count} ({[u.name for u in mesh.uv_layers]})\n"
            f"  Materials : {mat_names} (expected {expected_mats})"
        )

        assert tri_min <= tris <= tri_max, f"{filename}: tris {tris} outside [{tri_min}, {tri_max}]"
        assert uv_count >= 1, f"{filename}: missing UV layers"
        assert mat_names == expected_mats, f"{filename}: materials {mat_names} != {expected_mats}"
        assert all(slot_tris.get(idx, 0) > 0 for idx in range(len(expected_mats))), (
            f"{filename}: unused material slot detected: {slot_tris}"
        )

        if rules.get("grounded_zero"):
            assert abs(min_z) < 0.003, f"{filename}: expected min_z == 0.0, got {min_z:.4f}"
        if "min_z_gt" in rules:
            assert min_z > rules["min_z_gt"], f"{filename}: expected floating min_z > {rules['min_z_gt']}, got {min_z:.4f}"
        if "z_range" in rules:
            lo, hi = rules["z_range"]
            assert min_z >= lo - 0.01 and max_z <= hi + 0.01, (
                f"{filename}: Z=[{min_z:.3f}, {max_z:.3f}] outside [{lo}, {hi}]"
            )
        if "max_z_target" in rules:
            assert abs(max_z - rules["max_z_target"]) < 0.03, (
                f"{filename}: expected max_z ~{rules['max_z_target']}, got {max_z:.4f}"
            )

        report.append({
            "filename": filename,
            "path": path,
            "tris": tris,
            "size_cm": size_cm,
            "bounds_m": ((min_x, max_x), (min_y, max_y), (min_z, max_z)),
            "mats": mat_names,
        })

    print("=== ALL 7 GLB VERIFICATION CHECKS PASSED ===")
    return report


# ---------------------------------------------------------------------------
# Studio Contact Sheet Render (Saved/DuckQA/vfx_meshes_preview.png)
# ---------------------------------------------------------------------------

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


def _add_ground_pad(name, loc, radius=1.18):
    """Add a dark studio circular plinth top strictly at loc.z with a subtle 1m reference ring."""
    bpy.ops.mesh.primitive_cylinder_add(
        vertices=36, radius=radius, depth=0.06,
        location=(loc[0], loc[1], loc[2] - 0.03),
    )
    pad = bpy.context.active_object
    pad.name = f"{name}_Pad"
    mat_pad = make_mat(f"{name}_PadMat", (0.045, 0.052, 0.072, 1.0), roughness=0.78, metallic=0.12)
    pad.data.materials.append(mat_pad)

    # Subtle 1.0 m reference ring at Z = loc.z + 0.003
    bm_r = bmesh.new()
    add_beveled_flat_ring(
        bm_r, center=(loc[0], loc[1], loc[2] + 0.004),
        inner_r=0.98, outer_r=1.01, half_h=0.003, bevel_w=0.004,
        segs=36, mat_idx=0,
    )
    rmesh = bpy.data.meshes.new(f"{name}_RingMesh")
    bm_r.to_mesh(rmesh)
    bm_r.free()
    robj = bpy.data.objects.new(f"{name}_RefRing", rmesh)
    bpy.context.collection.objects.link(robj)
    mat_ring = make_mat(f"{name}_RingMat", (0.28, 0.36, 0.52, 1.0),
                        emission_rgba=(0.24, 0.34, 0.52, 1.0), emission_strength=0.65,
                        roughness=0.35)
    robj.data.materials.append(mat_ring)


def _add_label(text, loc, cam_rot):
    font_curve = bpy.data.curves.new(type="FONT", name=f"Lbl_{text}")
    font_curve.body = text
    font_curve.align_x = "CENTER"
    font_curve.align_y = "TOP"
    font_curve.size = 0.22
    obj = bpy.data.objects.new(name=f"LblObj_{text}", object_data=font_curve)
    bpy.context.collection.objects.link(obj)
    obj.location = Vector(loc)
    obj.rotation_euler = cam_rot
    mat_txt = make_mat(f"TxtMat_{text}", (0.92, 0.95, 1.0, 1.0),
                       emission_rgba=(0.90, 0.94, 1.0, 1.0), emission_strength=1.4,
                       roughness=0.2)
    obj.data.materials.append(mat_txt)


def render_contact_sheet(report):
    clear_scene()
    scene = bpy.context.scene
    scene.render.engine = "CYCLES"
    scene.cycles.device = "CPU"
    scene.cycles.samples = 44
    scene.cycles.use_denoising = True
    scene.cycles.max_bounces = 6
    scene.cycles.diffuse_bounces = 3
    scene.cycles.glossy_bounces = 3
    scene.render.resolution_x = 2400
    scene.render.resolution_y = 1480
    scene.render.resolution_percentage = 100
    scene.render.image_settings.file_format = "PNG"
    scene.render.image_settings.color_mode = "RGBA"
    scene.view_settings.view_transform = "AgX"
    scene.view_settings.look = "AgX - Medium High Contrast"

    world = bpy.data.worlds.new("VfxStudioWorld")
    scene.world = world
    world.use_nodes = True
    bg = world.node_tree.nodes.get("Background")
    if bg:
        bg.inputs["Color"].default_value = (0.016, 0.020, 0.032, 1.0)
        bg.inputs["Strength"].default_value = 0.70

    # Elevated 3/4 orthographic studio camera with generous framing for all 7 meshes & labels!
    cam_pitch_deg = 26.0
    cam_data = bpy.data.cameras.new("VfxSheetCam")
    cam_data.type = "ORTHO"
    cam_data.ortho_scale = 14.0
    cam_data.clip_start = 0.1
    cam_data.clip_end = 100.0
    cam_obj = bpy.data.objects.new("VfxSheetCam", cam_data)
    bpy.context.collection.objects.link(cam_obj)
    cam_target = Vector((0.0, 0.0, 0.92))
    cam_dir = Vector((0.0, -math.cos(math.radians(cam_pitch_deg)), math.sin(math.radians(cam_pitch_deg))))
    cam_obj.location = cam_target + cam_dir * 22.0
    cam_obj.rotation_euler = (-cam_dir).to_track_quat("-Z", "Y").to_euler()
    scene.camera = cam_obj

    # 2 clean stepped studio gallery rows (zero clipping on top flames OR bottom labels!)
    slots = [
        # (x, y, z_pad, display_z_offset, display_yaw_deg, short_label)
        (-4.65,  3.20,  1.88, 0.00, -24.0, "1. Singularity"),
        (-1.55,  3.20,  1.88, 0.00, -18.0, "2. MushroomCluster"),
        ( 1.55,  3.20,  1.88, 0.76, -32.0, "3. MeteorRock (floating)"),
        ( 4.65,  3.20,  1.88, 0.00, -20.0, "4. EarthSpikes"),
        (-3.80, -2.00, -1.45, 0.00, -16.0, "5. IceSpikes"),
        ( 0.00, -2.00, -1.45, 0.00, -18.0, "6. VoidSpire"),
        ( 3.80, -2.00, -1.45, 0.00, -22.0, "7. LightningSpear"),
    ]

    for idx, info in enumerate(report):
        sx, sy, sz, z_off, yaw_deg, short_lbl = slots[idx]
        _add_ground_pad(f"Slot{idx}", (sx, sy, sz), radius=1.16)

        before = set(bpy.context.scene.objects)
        bpy.ops.import_scene.gltf(filepath=info["path"])
        imported = [o for o in bpy.context.scene.objects if o not in before]
        for o in imported:
            if o.parent is None:
                o.location = Vector((sx, sy, sz + z_off))
                o.rotation_euler = Euler((0.0, 0.0, math.radians(yaw_deg)), "XYZ")

        label_text = f"{short_lbl}\n{info['tris']} tris"
        _add_label(label_text, (sx, sy - 1.38, sz - 0.16), cam_obj.rotation_euler)

    # Studio backdrop wall behind both rows
    bpy.ops.mesh.primitive_plane_add(size=36.0, location=(0.0, 7.5, 1.5), rotation=(math.radians(90.0), 0.0, 0.0))
    bg_plane = bpy.context.active_object
    bg_plane.data.materials.append(make_mat("StudioWall", (0.018, 0.022, 0.036, 1.0), roughness=0.95))

    # Crisp 3-point + rim studio lighting to reveal faceted bevels AND dark cores cleanly
    _add_area_light("KeyFrontLeft", (-8.0, -11.0, 10.5), (0.0, 0.5, 1.2), 4200.0, 7.5, (1.0, 0.96, 0.92))
    _add_area_light("FillFrontRight", (9.5, -10.0, 5.5), (0.0, 0.5, 1.0), 2200.0, 8.0, (0.76, 0.88, 1.0))
    _add_area_light("RimBackTop", (0.0, 6.0, 11.0), (0.0, 0.5, 1.2), 3800.0, 11.0, (0.88, 0.94, 1.0))
    _add_area_light("LowBounce", (0.0, -9.0, -4.5), (0.0, 0.5, 0.8), 1100.0, 9.0, (0.72, 0.78, 0.95))

    out_png = os.path.join(QA_DIR, "vfx_meshes_preview.png")
    scene.render.filepath = out_png
    bpy.ops.render.render(write_still=True)
    print(f"[AoE-VFX] Rendered studio contact sheet -> {out_png}")
    return out_png


def main():
    if "--verify-only" in sys.argv:
        report = verify_exports()
        if "--render" in sys.argv:
            render_contact_sheet(report)
        return

    build_singularity()
    build_mushroom_cluster()
    build_meteor_rock()
    build_earth_spikes()
    build_ice_spikes()
    build_void_spire()
    build_lightning_spear()

    report = verify_exports()
    render_contact_sheet(report)


if __name__ == "__main__":
    main()
