"""
Procedural Stylized Open-World Terrain, Architecture, Prop & VFX Mesh Generator for Duck (UE 5.9).

Run headlessly:
    /home/gilad/.local/bin/blender --background --python /home/gilad/Projects/Duck/Tools/blender/build_open_world_assets.py

Outputs Unreal-ready .glb meshes (meters -> Unreal cm, +X forward, Z-up)
into AssetsStaging/Meshes/:
  1. SM_StageTerrain.glb    — ~108m diameter open-world floating island meadow (center plaza at Z=0)
  2. SM_BossTerrain.glb     — ~62m diameter obsidian volcanic boss sanctum (arena floor at Z=0)
  3. SM_DistantIslands.glb  — 360-degree horizon archipelago ring (R=135..240m, Z=-12..+58m)
  4. SM_BossPortalArch.glb  — ~4.8m wide, 5.6m tall carved stone boss gateway arch (min_z=0)
  5. SM_LootPedestal.glb    — ~0.95m wide, 1.15m tall octagonal relic/loot cradle (min_z=0)
  6. SM_VfxSlashArc.glb     — ~3.2m wide 150-deg crescent melee slash ribbon (+X forward, clean 0..1 UVs)
  7. SM_GrassClump.glb      — ~0.85m wide, 0.65m tall 7-blade grass & wildflower tuft (min_z=0)
"""

import math
import os
import random
import bpy
import bmesh
from mathutils import Vector, Matrix

PROJECT_ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
OUT_DIR = os.path.join(PROJECT_ROOT, "AssetsStaging", "Meshes")
os.makedirs(OUT_DIR, exist_ok=True)


def clear_scene():
    bpy.ops.wm.read_factory_settings(use_empty=True)


def make_mat(name, rgba, roughness=0.65, metallic=0.0, emission=None, emission_strength=0.0):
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


def smoothstep(edge0, edge1, x):
    if edge1 == edge0:
        return 0.0 if x < edge0 else 1.0
    t = max(0.0, min(1.0, (x - edge0) / (edge1 - edge0)))
    return t * t * (3.0 - 2.0 * t)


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


def export_obj(obj, asset_name, shift_min_z=True, smart_uv=True, shade_smooth=False):
    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    obj.name = asset_name

    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)

    if shift_min_z:
        min_z = min((obj.matrix_world @ Vector(corner)).z for corner in obj.bound_box)
        for v in obj.data.vertices:
            v.co.z -= min_z
        obj.data.update()

    if smart_uv:
        bpy.ops.object.mode_set(mode="EDIT")
        bpy.ops.mesh.select_all(action="SELECT")
        bpy.ops.uv.smart_project(angle_limit=math.radians(66.0), island_margin=0.015)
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
    xs = [v.co.x for v in obj.data.vertices]
    ys = [v.co.y for v in obj.data.vertices]
    zs = [v.co.z for v in obj.data.vertices]
    print(
        f"[OpenWorldAssets] Exported {asset_name}.glb | "
        f"polys={len(obj.data.polygons)} | "
        f"bounds X=[{min(xs):.2f},{max(xs):.2f}] Y=[{min(ys):.2f},{max(ys):.2f}] Z=[{min(zs):.2f},{max(zs):.2f}] | "
        f"mats={[m.name for m in obj.data.materials]}"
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


# ---------------------------------------------------------------------------
# Helper: Triangulated Organic Polar Disc Terrain Generator
# ---------------------------------------------------------------------------

def build_polar_island_bmesh(ring_radii, target_seg_len, coast_fn, height_fn,
                             jitter_fn=None, bottom_z=-10.5, rng_seed=101):
    """
    Build a cleanly triangulated faceted island mesh using concentric rings
    with density-matched angular divisions so triangles stay near-equilateral.
    Includes a steep cliff skirt down to bottom_z and a closed bottom cap.
    """
    rng = random.Random(rng_seed)
    bm = bmesh.new()

    center_v = bm.verts.new((0.0, 0.0, height_fn(0.0, 0.0, 0.0, 0.0)))
    rings = []

    for ri, r_nom in enumerate(ring_radii):
        # Choose angular segment count proportional to circumference, clamped cleanly
        segs = max(12, int(round((2.0 * math.pi * r_nom) / target_seg_len)))
        # Keep segment count a multiple of 3 for subtle 3-way symmetry near center
        segs = max(12, (segs // 3) * 3)
        ring_verts = []
        # Alternate half-step phase so triangles form natural diamond/hex triangulation
        phase = (math.pi / segs) if (ri % 2 == 1) else 0.0
        for si in range(segs):
            ang = (2.0 * math.pi * si) / segs + phase
            coast_scale = coast_fn(ang)
            # Blend organic coastline deformation from 0 at center plaza to full near rim
            r_eff = r_nom * (1.0 + (coast_scale - 1.0) * smoothstep(14.0, 44.0, r_nom))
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
        v_curr = r0[i][0]
        v_next = r0[(i + 1) % len(r0)][0]
        bm.faces.new((center_v, v_curr, v_next))

    # Stitch adjacent rings with clean triangle strip advancing the smaller angular cursor
    for ri in range(len(rings) - 1):
        inner = rings[ri]
        outer = rings[ri + 1]
        ni = len(inner)
        no = len(outer)

        # Sort by angle for monotonic traversal
        inner_sorted = sorted(inner, key=lambda t: t[1])
        outer_sorted = sorted(outer, key=lambda t: t[1])

        # Build unwrapped angle arrays covering [0, 2*pi] + wrap
        i_idx = 0
        o_idx = 0
        # Advance both indices cleanly until both complete a full loop
        while i_idx < ni or o_idx < no:
            vi_curr = inner_sorted[i_idx % ni][0]
            vo_curr = outer_sorted[o_idx % no][0]
            vi_next = inner_sorted[(i_idx + 1) % ni][0]
            vo_next = outer_sorted[(o_idx + 1) % no][0]

            if i_idx == ni:
                # Only outer advances left
                bm.faces.new((vi_curr, vo_curr, vo_next))
                o_idx += 1
            elif o_idx == no:
                # Only inner advances left
                bm.faces.new((vi_curr, vo_curr, vi_next))
                i_idx += 1
            else:
                # Compare next angular progress (normalized 0..1)
                p_i = (i_idx + 1) / ni
                p_o = (o_idx + 1) / no
                if p_o <= p_i:
                    bm.faces.new((vi_curr, vo_curr, vo_next))
                    o_idx += 1
                else:
                    bm.faces.new((vi_curr, vo_curr, vi_next))
                    i_idx += 1

    # Add underwater bottom skirt ring tucked slightly inward + bottom center cap
    outer_ring = sorted(rings[-1], key=lambda t: t[1])
    skirt_verts = []
    for v_top, ang in outer_ring:
        r_top = math.hypot(v_top.co.x, v_top.co.y)
        r_bot = r_top * 0.86
        v_bot = bm.verts.new((r_bot * math.cos(ang), r_bot * math.sin(ang), bottom_z))
        skirt_verts.append(v_bot)

    n_out = len(outer_ring)
    for i in range(n_out):
        vt0 = outer_ring[i][0]
        vt1 = outer_ring[(i + 1) % n_out][0]
        vb0 = skirt_verts[i]
        vb1 = skirt_verts[(i + 1) % n_out]
        bm.faces.new((vt0, vb0, vb1))
        bm.faces.new((vt0, vb1, vt1))

    # Bottom cap (faces downward)
    v_bot_center = bm.verts.new((0.0, 0.0, bottom_z - 1.5))
    for i in range(n_out):
        vb0 = skirt_verts[i]
        vb1 = skirt_verts[(i + 1) % n_out]
        bm.faces.new((v_bot_center, vb1, vb0))

    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    return bm


# ---------------------------------------------------------------------------
# 1. SM_StageTerrain.glb — Open-World Stylized Floating Island Meadow (~108m)
# ---------------------------------------------------------------------------

def stage_path_distance(x, y):
    """Minimum distance in meters to the 3 curved dirt trails radiating from center plaza."""
    r = math.hypot(x, y)
    if r < 10.5 or r > 45.5:
        return 999.0
    ang = math.atan2(y, x)
    # 3 scenic paths radiating toward East (+X), NW, and SW landmarks
    base_angles = [0.12, 2.22, -2.05]
    best_dist = 999.0
    for b_ang in base_angles:
        # Gentle organic S-curve along radial distance
        target_ang = b_ang + 0.24 * math.sin((r - 11.5) * 0.11) + 0.08 * math.cos((r - 11.5) * 0.19)
        da = math.atan2(math.sin(ang - target_ang), math.cos(ang - target_ang))
        arc_dist = abs(da) * r
        if arc_dist < best_dist:
            best_dist = arc_dist
    return best_dist


def build_stage_terrain():
    clear_scene()

    m_plaza = make_mat("M_TerrainPlazaStone", (0.64, 0.60, 0.52, 1.0), roughness=0.78)
    m_path = make_mat("M_TerrainDirtPath", (0.60, 0.45, 0.28, 1.0), roughness=0.88)
    m_grass = make_mat("M_TerrainGrass", (0.24, 0.58, 0.24, 1.0), roughness=0.82)
    m_cliff = make_mat("M_TerrainCliffRock", (0.32, 0.36, 0.42, 1.0), roughness=0.88)

    # Organic irregular coastline modulation around R=54m
    def coast_fn(ang):
        return (
            1.0
            + 0.055 * math.sin(3.0 * ang + 0.4)
            + 0.040 * math.cos(5.0 * ang - 0.8)
            + 0.025 * math.sin(8.0 * ang + 1.3)
        )

    def height_fn(x, y, r, ang):
        # Normalized coastal radius at this angle
        r_coast = 54.0 * coast_fn(ang)
        r_rim_start = 47.5 * coast_fn(ang)

        # Center sanctuary plaza (r <= 11.5m): dead-flat Z = 0.0m
        if r <= 11.2:
            return 0.0

        # Subtle carved stone ring lip around plaza edge (11.2m .. 12.6m)
        if r < 12.6:
            lip = 0.09 * math.sin(math.pi * (r - 11.2) / 1.4)
            return lip

        # Inner rolling meadows (12.6m .. 34m): gentle walkable hills (-0.4m .. +3.1m), max slope < 19 deg
        w_meadow = smoothstep(12.6, 23.0, r)
        # Smooth multi-frequency trig heightfield (gentle spatial freqs keep max grade strictly < 20 deg)
        h_hills = (
            1.05
            + 0.88 * math.sin(x * 0.062 + 0.4) * math.cos(y * 0.058 - 0.3)
            + 0.60 * math.sin((x * 0.044 - y * 0.052) + 1.1)
            + 0.34 * math.cos((x * 0.068 + y * 0.062) - 0.7)
        )
        # Gently settle trails toward comfortable walking grade without creating steep ditches
        p_dist = stage_path_distance(x, y)
        path_flatten = 1.0 - 0.16 * (1.0 - smoothstep(2.0, 6.0, p_dist))
        z = w_meadow * h_hills * path_flatten

        # Outer scenic ridges (34m .. r_rim_start): scenic hilltops (+2.0m .. +6.5m) with coastal coves
        if r > 33.5:
            w_ridge = smoothstep(33.5, 44.5, r)
            # Modulate ridge height around the perimeter so there are dramatic bluffs and lower scenic overlooks
            ridge_profile = (
                2.85
                + 1.85 * math.sin(3.0 * ang - 0.5)
                + 1.05 * math.cos(5.0 * ang + 0.9)
                + 0.50 * math.sin(7.0 * ang + 0.2)
            )
            # Keep trail ends slightly lower so overlooks are walkable
            ridge_profile *= (1.0 - 0.38 * (1.0 - smoothstep(2.0, 5.8, p_dist)))
            z += w_ridge * max(0.40, ridge_profile)

        # Dramatic faceted cliff skirt (r > r_rim_start to r_coast): plunges to Z = -10.0m
        if r > r_rim_start:
            t_cliff = smoothstep(r_rim_start, r_coast, r)
            cliff_jagged = 0.55 * math.sin(11.0 * ang + r * 0.6) * math.sin(math.pi * t_cliff)
            z = z * (1.0 - t_cliff) + (-10.0) * t_cliff + cliff_jagged

        return z

    def jitter_fn(r_nom, ang, rng):
        # Keep center plaza ring and curb crisp; subtle organic low-poly jitter outside
        if r_nom <= 12.8:
            return 0.0, 0.0
        if r_nom >= 52.5:
            return rng.uniform(-0.55, 0.55), rng.uniform(-0.014, 0.014)
        return rng.uniform(-0.28, 0.28), rng.uniform(-0.015, 0.015)

    # 24 concentric rings from center to R=54m (~48x48 equivalent density, ~2.3m edge length)
    ring_radii = [
        2.8, 5.6, 8.4, 10.8, 11.5, 12.3,
        14.6, 17.0, 19.5, 22.0, 24.5, 27.0, 29.5, 32.0,
        34.5, 37.0, 39.5, 42.0, 44.5, 47.0,
        49.2, 51.2, 52.8, 54.0,
    ]

    bm = build_polar_island_bmesh(
        ring_radii=ring_radii,
        target_seg_len=2.45,
        coast_fn=coast_fn,
        height_fn=height_fn,
        jitter_fn=jitter_fn,
        bottom_z=-10.5,
        rng_seed=42,
    )

    mesh = bpy.data.meshes.new("SM_StageTerrain_Mesh")
    bm.to_mesh(mesh)
    bm.free()

    obj = bpy.data.objects.new("SM_StageTerrain", mesh)
    bpy.context.collection.objects.link(obj)

    for m in (m_plaza, m_path, m_grass, m_cliff):
        obj.data.materials.append(m)

    # Assign semantic material slots per polygon face & verify walkable slope!
    max_inner_slope_deg = 0.0
    mat_counts = [0, 0, 0, 0]
    for poly in obj.data.polygons:
        c = poly.center
        r = math.hypot(c.x, c.y)
        n = poly.normal
        # Slope angle relative to +Z up
        nz = max(-1.0, min(1.0, n.z))
        slope_deg = math.degrees(math.acos(max(0.0, nz)))

        if 12.6 < r < 34.0 and n.z > 0.0:
            if slope_deg > max_inner_slope_deg:
                max_inner_slope_deg = slope_deg

        # Underside or steep coastal cliffs -> CliffRock (3)
        if n.z <= 0.15 or c.z < -0.65 or r > 46.8 or slope_deg >= 31.0:
            idx = 3
        elif r < 11.6:
            idx = 0  # PlazaStone
        elif stage_path_distance(c.x, c.y) < 2.25 and r < 43.5:
            idx = 1  # DirtPath
        else:
            idx = 2  # Grass

        poly.material_index = idx
        mat_counts[idx] += 1

    print(
        f"[StageTerrain] Max walkable slope (12.6m<r<34m): {max_inner_slope_deg:.1f} deg | "
        f"face counts Plaza={mat_counts[0]}, Dirt={mat_counts[1]}, Grass={mat_counts[2]}, Cliff={mat_counts[3]}"
    )

    # Add subtle carved sandstone border blocks around center plaza (r = 11.5m)
    curb_parts = [obj]
    num_curbs = 18
    for i in range(num_curbs):
        ang = (2.0 * math.pi * i) / num_curbs
        # Leave clean openings where the 3 dirt paths exit
        cx = 11.65 * math.cos(ang)
        cy = 11.65 * math.sin(ang)
        if stage_path_distance(cx, cy) < 2.6:
            continue
        curb = add_part(
            "cube",
            location=(cx, cy, 0.11),
            rotation=(0.0, 0.0, ang),
            scale=(0.55, 1.85, 0.24),
            bevel=0.05,
            mat=m_plaza,
            name=f"PlazaCurb_{i}",
        )
        curb_parts.append(curb)

    final_obj = join_parts(curb_parts, "SM_StageTerrain")
    # CRITICAL: Do NOT shift min_z to 0! Center plaza MUST stay at Z = 0.0m.
    export_obj(final_obj, "SM_StageTerrain", shift_min_z=False, smart_uv=True, shade_smooth=False)


# ---------------------------------------------------------------------------
# 2. SM_BossTerrain.glb — Sculpted Ancient Obsidian Boss Island Sanctum (~62m)
# ---------------------------------------------------------------------------

def build_boss_terrain():
    clear_scene()

    m_rune = make_mat("M_BossRuneFloor", (0.20, 0.18, 0.28, 1.0), roughness=0.55, metallic=0.25)
    m_stone = make_mat("M_BossStone", (0.14, 0.14, 0.18, 1.0), roughness=0.72, metallic=0.15)
    m_cliff = make_mat("M_BossCliff", (0.09, 0.08, 0.11, 1.0), roughness=0.88)

    def coast_fn(ang):
        return (
            1.0
            + 0.048 * math.sin(4.0 * ang + 0.3)
            + 0.035 * math.cos(7.0 * ang - 0.6)
        )

    def height_fn(x, y, r, ang):
        r_coast = 31.0 * coast_fn(ang)
        r_rim_peak = 25.4 * coast_fn(ang)

        # Playable ceremonial arena floor (r <= 21.8m) cleanly at Z = 0.0m
        if r <= 21.8:
            # Subtle concentric carved micro-bevel ring at r ~ 11.5m (max +0.06m)
            step = 0.05 * math.exp(-((r - 11.5) ** 2) / 0.65)
            return step

        # Dramatic volcanic colosseum rim (21.8m .. 27.0m), rising +1.2m .. +3.5m
        if r <= r_rim_peak:
            t = smoothstep(21.8, r_rim_peak, r)
            crag = (
                2.35
                + 0.72 * math.sin(6.0 * ang + 0.4)
                + 0.45 * math.cos(10.0 * ang - 0.8)
            )
            # Lower gateway overlook notch at -X (ang ~ pi) so boss portal approach reads dramatically
            da_gate = abs(math.atan2(math.sin(ang - math.pi), math.cos(ang - math.pi)))
            gate_dip = 1.0 - 0.58 * (1.0 - smoothstep(0.18, 0.48, da_gate))
            return t * crag * gate_dip

        # Steep jagged cliff skirt plunging to Z = -10.0m
        t_cliff = smoothstep(r_rim_peak, r_coast, r)
        crag_peak = (
            2.35
            + 0.72 * math.sin(6.0 * ang + 0.4)
            + 0.45 * math.cos(10.0 * ang - 0.8)
        )
        da_gate = abs(math.atan2(math.sin(ang - math.pi), math.cos(ang - math.pi)))
        gate_dip = 1.0 - 0.58 * (1.0 - smoothstep(0.18, 0.48, da_gate))
        peak_h = crag_peak * gate_dip
        jagged = 0.45 * math.sin(13.0 * ang + r * 0.8) * math.sin(math.pi * t_cliff)
        return peak_h * (1.0 - t_cliff) + (-10.0) * t_cliff + jagged

    def jitter_fn(r_nom, ang, rng):
        if r_nom <= 21.5:
            return 0.0, 0.0
        return rng.uniform(-0.35, 0.35), rng.uniform(-0.02, 0.02)

    ring_radii = [
        2.5, 5.2, 8.2, 11.2, 12.2, 15.2, 18.4, 21.5,
        23.2, 24.8, 26.2, 27.8, 29.5, 31.0,
    ]

    bm = build_polar_island_bmesh(
        ring_radii=ring_radii,
        target_seg_len=2.1,
        coast_fn=coast_fn,
        height_fn=height_fn,
        jitter_fn=jitter_fn,
        bottom_z=-10.5,
        rng_seed=77,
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

        if n.z <= 0.15 or r >= 22.0 or c.z > 0.35 or c.z < -0.5:
            idx = 2  # M_BossCliff
        else:
            # Ceremonial rune center disc + 6 radial arcane spokes
            spoke = abs(math.sin(3.0 * ang)) * r < 1.35
            if r < 11.4 or spoke or (18.0 < r < 19.8):
                idx = 0  # M_BossRuneFloor
            else:
                idx = 1  # M_BossStone
        poly.material_index = idx

    # Add 8 dramatic angular volcanic monolith teeth around the outer colosseum ridge (r ~ 24.8m)
    parts = [obj]
    for i in range(8):
        ang = (2.0 * math.pi * i) / 8.0 + 0.35
        # Keep -X entrance clear
        da_gate = abs(math.atan2(math.sin(ang - math.pi), math.cos(ang - math.pi)))
        if da_gate < 0.45:
            continue
        r_m = 25.0 * coast_fn(ang)
        mx = r_m * math.cos(ang)
        my = r_m * math.sin(ang)
        h_m = 4.2 + (i % 3) * 1.4
        tooth = add_part(
            "cone",
            location=(mx, my, 1.4 + h_m * 0.38),
            rotation=(0.14 * math.sin(ang), -0.14 * math.cos(ang), ang),
            radius=2.1,
            radius2=0.35,
            depth=h_m,
            segments=6,
            mat=m_cliff,
            name=f"BossRimSpire_{i}",
        )
        parts.append(tooth)

    final_obj = join_parts(parts, "SM_BossTerrain")
    # CRITICAL: Playable arena floor MUST stay cleanly at Z = 0.0m!
    export_obj(final_obj, "SM_BossTerrain", shift_min_z=False, smart_uv=True, shade_smooth=False)


# ---------------------------------------------------------------------------
# 3. SM_DistantIslands.glb — 360-Degree Open-World Horizon Archipelago
# ---------------------------------------------------------------------------

def build_distant_islands():
    clear_scene()

    m_rock = make_mat("M_DistantRock", (0.28, 0.33, 0.42, 1.0), roughness=0.88)
    m_snow = make_mat("M_DistantSnowCap", (0.88, 0.92, 0.96, 1.0), roughness=0.55)
    m_foliage = make_mat("M_DistantFoliage", (0.16, 0.44, 0.26, 1.0), roughness=0.78)

    rng = random.Random(2026)
    parts = []

    # 12 varied scenic horizon islands encircling 360 degrees at R = 138m..235m
    island_specs = [
        # (angle_deg, radius_m, height_m, width_m, kind)
        (10,  165.0, 48.0, 34.0, "snow_peak"),
        (42,  148.0, 26.0, 28.0, "pine_mesa"),
        (74,  210.0, 56.0, 42.0, "snow_peak"),
        (104, 152.0, 34.0, 24.0, "spire_pair"),
        (135, 188.0, 44.0, 36.0, "pine_peak"),
        (166, 228.0, 54.0, 40.0, "snow_peak"),
        (195, 144.0, 22.0, 26.0, "pine_mesa"),
        (224, 198.0, 42.0, 30.0, "spire_pair"),
        (256, 160.0, 32.0, 30.0, "pine_peak"),
        (286, 220.0, 58.0, 44.0, "snow_peak"),
        (316, 140.0, 24.0, 25.0, "pine_mesa"),
        (342, 182.0, 38.0, 32.0, "spire_pair"),
    ]

    base_z = -12.0
    for idx, (ang_deg, dist, h, w, kind) in enumerate(island_specs):
        ang = math.radians(ang_deg)
        cx = dist * math.cos(ang)
        cy = dist * math.sin(ang)
        yaw = rng.uniform(0.0, math.tau)

        total_h = h - base_z
        # Main mountain/island mass
        main_peak = add_part(
            "cone",
            location=(cx, cy, base_z + total_h * 0.5),
            rotation=(rng.uniform(-0.06, 0.06), rng.uniform(-0.06, 0.06), yaw),
            radius=w * 0.62,
            radius2=(w * 0.24 if kind == "pine_mesa" else w * 0.06),
            depth=total_h,
            segments=7,
            mat=m_rock,
            name=f"DistIsland_{idx}_Main",
        )
        parts.append(main_peak)

        # Secondary flanking shoulder ridge for organic mountain silhouette
        for s_idx in range(2):
            s_ang = yaw + s_idx * 2.1 + rng.uniform(-0.3, 0.3)
            s_off = w * rng.uniform(0.35, 0.55)
            sh = h * rng.uniform(0.45, 0.72)
            s_total = sh - base_z
            parts.append(add_part(
                "cone",
                location=(cx + s_off * math.cos(s_ang), cy + s_off * math.sin(s_ang), base_z + s_total * 0.5),
                rotation=(rng.uniform(-0.08, 0.08), rng.uniform(-0.08, 0.08), s_ang),
                radius=w * rng.uniform(0.32, 0.45),
                radius2=w * 0.06,
                depth=s_total,
                segments=6,
                mat=m_rock,
                name=f"DistIsland_{idx}_Sub_{s_idx}",
            ))

        if kind == "snow_peak":
            # Crisp faceted snow cap crowning the upper 32% of the peak
            cap_h = total_h * 0.34
            parts.append(add_part(
                "cone",
                location=(cx, cy, h - cap_h * 0.46),
                rotation=(0.0, 0.0, yaw),
                radius=w * 0.26,
                radius2=w * 0.04,
                depth=cap_h,
                segments=7,
                mat=m_snow,
                name=f"DistIsland_{idx}_Snow",
            ))
            # Lower pine belt around mid-slope
            parts.append(add_part(
                "cone",
                location=(cx, cy, base_z + total_h * 0.36),
                rotation=(0.0, 0.0, yaw + 0.3),
                radius=w * 0.54,
                radius2=w * 0.38,
                depth=total_h * 0.16,
                segments=7,
                mat=m_foliage,
                name=f"DistIsland_{idx}_Belt",
            ))
        elif kind == "pine_mesa":
            # Lush emerald plateau cap + stylized distant giant pine silhouettes
            parts.append(add_part(
                "cylinder",
                location=(cx, cy, h - 1.2),
                rotation=(0.0, 0.0, yaw),
                radius=w * 0.27,
                depth=3.2,
                segments=7,
                mat=m_foliage,
                name=f"DistIsland_{idx}_Turf",
            ))
            for t_i in range(4):
                ta = yaw + t_i * (math.tau / 4.0) + 0.4
                tr = w * 0.14
                parts.append(add_part(
                    "cone",
                    location=(cx + tr * math.cos(ta), cy + tr * math.sin(ta), h + 4.8),
                    radius=3.8,
                    radius2=0.3,
                    depth=9.5,
                    segments=6,
                    mat=m_foliage,
                    name=f"DistIsland_{idx}_Pine_{t_i}",
                ))
        elif kind == "pine_peak":
            parts.append(add_part(
                "cone",
                location=(cx, cy, h * 0.55),
                rotation=(0.0, 0.0, yaw + 0.2),
                radius=w * 0.36,
                radius2=w * 0.12,
                depth=h * 0.48,
                segments=7,
                mat=m_foliage,
                name=f"DistIsland_{idx}_Foliage",
            ))
        elif kind == "spire_pair":
            # Dramatic tilted volcanic twin spire beside main peak
            sp_ang = ang + 0.055
            sp_x = (dist - 12.0) * math.cos(sp_ang)
            sp_y = (dist - 12.0) * math.sin(sp_ang)
            sp_h = h * 0.88 - base_z
            parts.append(add_part(
                "cone",
                location=(sp_x, sp_y, base_z + sp_h * 0.5),
                rotation=(0.12 * math.cos(ang), 0.12 * math.sin(ang), yaw + 0.8),
                radius=w * 0.24,
                radius2=w * 0.03,
                depth=sp_h,
                segments=6,
                mat=m_rock,
                name=f"DistIsland_{idx}_Spire",
            ))

    final_obj = join_parts(parts, "SM_DistantIslands")
    # Do NOT shift min_z to 0 — bases sit at Z = -12m below the ocean!
    export_obj(final_obj, "SM_DistantIslands", shift_min_z=False, smart_uv=True, shade_smooth=False)


# ---------------------------------------------------------------------------
# 4. SM_BossPortalArch.glb — Ancient Carved Boss Gateway Arch (~4.8m W, 5.6m H)
# ---------------------------------------------------------------------------

def build_boss_portal_arch():
    clear_scene()

    m_stone = make_mat("M_PortalStone", (0.24, 0.23, 0.30, 1.0), roughness=0.72, metallic=0.15)
    m_glow = make_mat(
        "M_PortalRuneGlow",
        (0.32, 0.85, 1.0, 1.0),
        roughness=0.18,
        emission=(0.30, 0.82, 1.0, 1.0),
        emission_strength=4.2,
    )

    parts = []
    # Stepped plinth bases left & right (opening along X, span along Y = ~4.8m)
    for side in (-1.0, 1.0):
        # Wide bottom plinth step
        parts.append(add_part(
            "cube",
            location=(0.0, side * 1.92, 0.22),
            scale=(1.35, 1.08, 0.44),
            bevel=0.05,
            mat=m_stone,
            name=f"PlinthBot_{side}",
        ))
        # Upper plinth step
        parts.append(add_part(
            "cube",
            location=(0.0, side * 1.88, 0.60),
            scale=(1.10, 0.86, 0.34),
            bevel=0.04,
            mat=m_stone,
            name=f"PlinthTop_{side}",
        ))

        # Curving segmented stone arch pillars meeting at peaked crown (z=5.15m)
        arch_nodes = [
            # (y, z, tilt_x_rad, thickness_y, length_z)
            (1.86, 1.32,  0.04, 0.68, 1.15),
            (1.78, 2.38,  0.14, 0.64, 1.12),
            (1.56, 3.38,  0.34, 0.60, 1.08),
            (1.14, 4.24,  0.64, 0.56, 1.02),
            (0.54, 4.86,  0.96, 0.52, 0.92),
        ]
        for seg_i, (py, pz, tilt, ty, lz) in enumerate(arch_nodes):
            parts.append(add_part(
                "cube",
                location=(0.0, side * py, pz),
                rotation=(side * tilt, 0.0, 0.0),
                scale=(0.82 - seg_i * 0.03, ty, lz),
                bevel=0.045,
                mat=m_stone,
                name=f"PillarSeg_{side}_{seg_i}",
            ))
            # Carved stone collar ring between segments
            if seg_i in (1, 3):
                parts.append(add_part(
                    "cube",
                    location=(0.0, side * (py - 0.02), pz + 0.48),
                    rotation=(side * tilt, 0.0, 0.0),
                    scale=(0.94, ty + 0.14, 0.16),
                    bevel=0.025,
                    mat=m_stone,
                    name=f"PillarCollar_{side}_{seg_i}",
                ))
            # Glowing recessed arcane rune inlay on both +X and -X faces
            for face_x in (-1.0, 1.0):
                parts.append(add_part(
                    "cube",
                    location=(face_x * (0.42 - seg_i * 0.015), side * py, pz),
                    rotation=(side * tilt, 0.0, 0.0),
                    scale=(0.07, 0.16, lz * 0.58),
                    bevel=0.01,
                    mat=m_glow,
                    name=f"RuneInlay_{side}_{seg_i}_{face_x}",
                ))

        # Inner threshold glowing guide strip on inner face of pillar
        parts.append(add_part(
            "cube",
            location=(0.0, side * 1.50, 1.95),
            rotation=(side * 0.08, 0.0, 0.0),
            scale=(0.14, 0.08, 2.20),
            bevel=0.01,
            mat=m_glow,
            name=f"InnerGlow_{side}",
        ))

    # Dramatic peaked keystone crown at top (reaching Z ~ 5.6m)
    parts.append(add_part(
        "cube",
        location=(0.0, 0.0, 5.02),
        rotation=(math.radians(45), 0.0, 0.0),
        scale=(0.96, 0.78, 0.78),
        bevel=0.05,
        mat=m_stone,
        name="KeystoneCrown",
    ))
    parts.append(add_part(
        "cone",
        location=(0.0, 0.0, 5.36),
        radius=0.32,
        radius2=0.04,
        depth=0.52,
        segments=6,
        mat=m_glow,
        name="CrownCrystal",
    ))
    # Subtle ground threshold slab connecting left & right plinths
    parts.append(add_part(
        "cube",
        location=(0.0, 0.0, 0.07),
        scale=(1.15, 3.60, 0.14),
        bevel=0.03,
        mat=m_stone,
        name="ThresholdSlab",
    ))
    parts.append(add_part(
        "cube",
        location=(0.0, 0.0, 0.145),
        scale=(0.24, 2.85, 0.03),
        bevel=0.005,
        mat=m_glow,
        name="ThresholdRune",
    ))

    final_obj = join_parts(parts, "SM_BossPortalArch")
    export_obj(final_obj, "SM_BossPortalArch", shift_min_z=True, smart_uv=True, shade_smooth=False)


# ---------------------------------------------------------------------------
# 5. SM_LootPedestal.glb — Stylized Relic / Loot Shrine Cradle (~0.95m W, 1.15m H)
# ---------------------------------------------------------------------------

def build_loot_pedestal():
    clear_scene()

    m_stone = make_mat("M_PedestalStone", (0.30, 0.32, 0.38, 1.0), roughness=0.68, metallic=0.12)
    m_gold = make_mat("M_PedestalGold", (0.95, 0.75, 0.22, 1.0), roughness=0.28, metallic=0.88)

    parts = [
        # Octagonal stepped stone base (~0.95m wide)
        add_part("cylinder", (0.0, 0.0, 0.11), radius=0.475, depth=0.22, segments=8, bevel=0.025, mat=m_stone, name="BaseLower"),
        add_part("cylinder", (0.0, 0.0, 0.26), radius=0.39, depth=0.12, segments=8, bevel=0.02, mat=m_stone, name="BaseUpper"),
        # Gold trim ring around base
        add_part("torus", (0.0, 0.0, 0.31), radius=0.35, depth=0.028, segments=8, mat=m_gold, name="BaseGoldRing"),
        # Tapered octagonal fluted pedestal column
        add_part("cone", (0.0, 0.0, 0.56), radius=0.31, radius2=0.23, depth=0.48, segments=8, mat=m_stone, name="ColumnShaft"),
        # Upper stone capital crown
        add_part("cone", (0.0, 0.0, 0.85), radius=0.24, radius2=0.36, depth=0.16, segments=8, mat=m_stone, name="Capital"),
        add_part("cylinder", (0.0, 0.0, 0.95), radius=0.37, depth=0.07, segments=8, bevel=0.015, mat=m_gold, name="CradleCollar"),
    ]

    # 4 delicate angled golden claw prongs cradling the floating loot orb (reaching z = 1.15m)
    for i in range(4):
        ang = (i * math.pi / 2.0) + (math.pi / 4.0)
        # Lower outward-angled strut
        r1 = 0.31
        parts.append(add_part(
            "cube",
            location=(r1 * math.cos(ang), r1 * math.sin(ang), 1.01),
            rotation=(0.0, -math.radians(26), ang),
            scale=(0.07, 0.09, 0.18),
            bevel=0.012,
            mat=m_gold,
            name=f"ClawLower_{i}",
        ))
        # Upper inward-curving claw tip reaching ~1.15m
        r2 = 0.33
        parts.append(add_part(
            "cone",
            location=(r2 * math.cos(ang), r2 * math.sin(ang), 1.10),
            rotation=(0.0, math.radians(22), ang),
            radius=0.048,
            radius2=0.010,
            depth=0.14,
            segments=5,
            mat=m_gold,
            name=f"ClawTip_{i}",
        ))

    final_obj = join_parts(parts, "SM_LootPedestal")
    export_obj(final_obj, "SM_LootPedestal", shift_min_z=True, smart_uv=True, shade_smooth=False)


# ---------------------------------------------------------------------------
# 6. SM_VfxSlashArc.glb — Dynamic Sweeping Melee Crescent Blade Arc (~3.2m W)
# ---------------------------------------------------------------------------

def build_vfx_slash_arc():
    clear_scene()

    m_slash = make_mat(
        "M_SlashArc",
        (1.0, 0.85, 0.25, 1.0),
        roughness=0.15,
        emission=(1.0, 0.80, 0.22, 1.0),
        emission_strength=5.0,
    )

    bm = bmesh.new()
    uv_layer = bm.loops.layers.uv.new("UVMap")

    # 150-degree sweeping crescent arc in XY plane, centered around +X forward (-75..+75 deg)
    arc_deg = 150.0
    half_arc = math.radians(arc_deg * 0.5)
    n_arc = 28     # Smooth sweeping curve along U (0..1)
    n_rad = 4      # Cross-width steps along V (0..1) from trailing edge to bright leading edge

    # Outer radius chosen so total Y span ~= 3.2m wide
    r_outer_peak = 1.88
    max_thickness = 0.88

    # Build grid of vertices: rows along U (i=0..n_arc), cols along V (j=0..n_rad)
    # Give a subtle sculpted leading-edge ridge in Z (±0.035m) so it catches light & reads at grazing angles
    grid = []
    for i in range(n_arc + 1):
        u = i / n_arc
        ang = -half_arc + u * (2.0 * half_arc)
        # Taper smoothly to razor tips at both ends of the crescent
        tip_taper = math.sin(math.pi * u) ** 0.72
        # Slight leading-edge flare forward in the middle of the swing
        r_out = r_outer_peak * (0.86 + 0.14 * math.sin(math.pi * u) ** 0.6)
        thickness = max_thickness * tip_taper
        r_in = max(0.25, r_out - thickness)

        row = []
        for j in range(n_rad + 1):
            v = j / n_rad  # 0 = feathered trailing inner edge, 1 = bright sharp leading outer edge
            r = r_in + (r_out - r_in) * v
            # Subtle graceful dynamic pitch/swoop along the arc + thin blade bevel near v=0.8
            swoop_z = 0.08 * math.sin(math.pi * u) * (v - 0.5)
            x = r * math.cos(ang)
            y = r * math.sin(ang)
            vert = bm.verts.new((x, y, swoop_z))
            row.append((vert, u, v))
        grid.append(row)

    # Create clean quad strip with exact (u, v) in [0, 1]
    for i in range(n_arc):
        for j in range(n_rad):
            v00, u00, w00 = grid[i][j]
            v10, u10, w10 = grid[i + 1][j]
            v11, u11, w11 = grid[i + 1][j + 1]
            v01, u01, w01 = grid[i][j + 1]
            face = bm.faces.new((v00, v10, v11, v01))
            uvs = [(u00, w00), (u10, w10), (u11, w11), (u01, w01)]
            for loop, uv in zip(face.loops, uvs):
                loop[uv_layer].uv = uv

    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)

    mesh = bpy.data.meshes.new("SM_VfxSlashArc_Mesh")
    bm.to_mesh(mesh)
    bm.free()

    obj = bpy.data.objects.new("SM_VfxSlashArc", mesh)
    bpy.context.collection.objects.link(obj)
    obj.data.materials.append(m_slash)

    # Keep centered at (0, 0, 0) and PRESERVE exact 0..1 UVs (smart_uv=False)!
    export_obj(obj, "SM_VfxSlashArc", shift_min_z=False, smart_uv=False, shade_smooth=True)


# ---------------------------------------------------------------------------
# 7. SM_GrassClump.glb — Stylized Low-Poly Meadow Grass & Wildflower Tuft
# ---------------------------------------------------------------------------

def make_curved_blade_obj(name, base_xy, yaw, height, width, lean, mat):
    """Create a crisp 3-segment faceted curved grass blade mesh."""
    bm = bmesh.new()
    bx, by = base_xy
    dx, dy = math.cos(yaw), math.sin(yaw)
    px, py = -dy, dx  # Perpendicular width direction

    # 3 levels of paired left/right vertices + pointed tip
    levels = [
        (0.00, width * 0.50, 0.00),
        (0.36, width * 0.42, lean * 0.22),
        (0.72, width * 0.24, lean * 0.62),
    ]
    rows = []
    for h_frac, half_w, out_d in levels:
        cx = bx + dx * out_d
        cy = by + dy * out_d
        cz = height * h_frac
        # Add subtle central spine crease so blade catches stylized rim light
        vl = bm.verts.new((cx - px * half_w, cy - py * half_w, cz))
        vm = bm.verts.new((cx - dx * 0.015, cy - dy * 0.015, cz))
        vr = bm.verts.new((cx + px * half_w, cy + py * half_w, cz))
        rows.append((vl, vm, vr))

    v_tip = bm.verts.new((bx + dx * lean, by + dy * lean, height))

    for r_i in range(len(rows) - 1):
        l0, m0, r0 = rows[r_i]
        l1, m1, r1 = rows[r_i + 1]
        bm.faces.new((l0, m0, m1, l1))
        bm.faces.new((m0, r0, r1, m1))

    lt, mt, rt = rows[-1]
    bm.faces.new((lt, mt, v_tip))
    bm.faces.new((mt, rt, v_tip))

    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    mesh = bpy.data.meshes.new(name + "_Mesh")
    bm.to_mesh(mesh)
    bm.free()

    obj = bpy.data.objects.new(name, mesh)
    bpy.context.collection.objects.link(obj)
    obj.data.materials.append(mat)
    return obj


def build_grass_clump():
    clear_scene()

    m_blade = make_mat("M_GrassBlade", (0.28, 0.68, 0.24, 1.0), roughness=0.72)
    m_flower = make_mat(
        "M_Wildflower",
        (1.0, 0.84, 0.24, 1.0),
        roughness=0.35,
        emission=(0.95, 0.78, 0.20, 1.0),
        emission_strength=0.65,
    )

    parts = []
    # 7 angled faceted grass blades fanning organically (~0.85m wide, ~0.65m tall)
    blade_specs = [
        # (base_xy, yaw_deg, height, width, lean)
        (( 0.05,  0.02),   15, 0.65, 0.14, 0.34),
        ((-0.06,  0.05),   68, 0.58, 0.13, 0.39),
        ((-0.09, -0.02),  122, 0.62, 0.14, 0.35),
        ((-0.05, -0.08),  175, 0.54, 0.13, 0.40),
        (( 0.04, -0.09),  228, 0.60, 0.14, 0.37),
        (( 0.10, -0.04),  282, 0.50, 0.12, 0.38),
        (( 0.08,  0.07),  332, 0.56, 0.13, 0.35),
    ]
    for i, (bxy, yaw_deg, h, w, lean) in enumerate(blade_specs):
        parts.append(make_curved_blade_obj(
            f"Blade_{i}", bxy, math.radians(yaw_deg), h, w, lean, m_blade
        ))

    # 2 tiny stylized golden wildflower stems + blossom buds
    flower_specs = [
        ((-0.12, 0.14), 0.56, 0.058),
        (( 0.15, -0.10), 0.48, 0.052),
    ]
    for fi, ((fx, fy), fh, fr) in enumerate(flower_specs):
        # Slender stem
        parts.append(add_part(
            "cylinder",
            location=(fx * 0.65, fy * 0.65, fh * 0.46),
            rotation=(-fy * 1.1, fx * 1.1, 0.0),
            radius=0.016,
            depth=fh * 0.92,
            segments=5,
            mat=m_blade,
            name=f"FlowerStem_{fi}",
        ))
        # Faceted blossom bud
        parts.append(add_part(
            "ico",
            location=(fx, fy, fh),
            scale=(1.1, 1.1, 0.85),
            radius=fr,
            mat=m_flower,
            name=f"FlowerBud_{fi}",
        ))

    final_obj = join_parts(parts, "SM_GrassClump")
    export_obj(final_obj, "SM_GrassClump", shift_min_z=True, smart_uv=True, shade_smooth=False)


def main():
    builders = [
        build_stage_terrain,
        build_boss_terrain,
        build_distant_islands,
        build_boss_portal_arch,
        build_loot_pedestal,
        build_vfx_slash_arc,
        build_grass_clump,
    ]
    for fn in builders:
        fn()
    print(f"[OpenWorldAssets] All {len(builders)} open-world assets generated in {OUT_DIR}")


if __name__ == "__main__":
    main()
