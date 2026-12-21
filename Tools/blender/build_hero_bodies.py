"""Stylized Risk-of-Rain-2-inspired playable Duck Champions (UE 5.9).

Run headlessly:
    /home/gilad/.local/bin/blender --background --factory-startup --python-exit-code 1 --python Tools/blender/build_hero_bodies.py

Exports 5 wildly distinct stylized hero meshes + material palette JSON to AssetsStaging/Meshes/:
  - SM_DuckHero_Aegis.glb         (Ironbeak — Industrial Exo-Mech Duck)
  - SM_DuckHero_Strider.glb       (Ricochet — Cyber-Outlaw Desperado Duck)
  - SM_DuckHero_PyreSeer.glb      (Solaris — Levitating Astral Gravity Mage Duck)
  - SM_DuckHero_UmbraBlade.glb    (Vex — Spectral Shadow-Oni Scythe-Reaper Duck)
  - SM_DuckHero_VerdantWarden.glb (Bramble — Bio-Alchemist Fungal Woodland Monster Duck)
  - hero_palette.json

Coordinate & Rig Contract:
  - Meters (1 m = 100 UU in UE), +X forward, Z-up, applied transforms, smart UV unwrapped.
  - Shared articulated limbs in UE mount at:
      FootL/R = (-0.02, +-0.15, 0.26) m   (extends to Z = 0.00 m)
      WingL/R = (-0.04, +-0.32, 0.56) m
      Weapon  = (+0.18, -0.44, 0.56) m (Blender -Y = UE +Y right hand)
  - Body bounds stay within import_hero_bodies.py checks:
      Z_min in [0.18, 0.36] m, Z_max in [1.40, 1.98] m,
      size_x in (0.48, 1.56) m, size_y in (0.48, 1.76) m, bmin.y < 0 < bmax.y.
  - Every hero includes all 7 core material slots for RefreshVisualsFromClass() limb sharing:
      M_<Hero>Plate, M_<Hero>Trim, M_<Hero>Down, M_<Hero>Light, M_<Hero>Cloth,
      M_PortraitBill, M_PortraitLeather  (+ optional hero accent slots in hero_palette.json).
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
OUT_DIR = PROJECT_ROOT / "AssetsStaging" / "Meshes"
OUT_DIR.mkdir(parents=True, exist_ok=True)

PALETTE = {}
PARTS = []


# ---------------------------------------------------------------------------
# Scene & Material Helpers
# ---------------------------------------------------------------------------

def clear_scene():
    if bpy.context.active_object and bpy.context.active_object.mode != "OBJECT":
        try:
            bpy.ops.object.mode_set(mode="OBJECT")
        except Exception:
            pass
    for obj in list(bpy.data.objects):
        bpy.data.objects.remove(obj, do_unlink=True)
    for col in list(bpy.data.collections):
        bpy.data.collections.remove(col)
    for store in (
        bpy.data.meshes,
        bpy.data.materials,
        bpy.data.lights,
        bpy.data.cameras,
        bpy.data.curves,
        bpy.data.images,
    ):
        for item in list(store):
            if item.users == 0:
                store.remove(item)
    PARTS.clear()


def hex_to_linear(hex_rgb):
    return [(int(hex_rgb[i : i + 2], 16) / 255.0) ** 2.2 for i in (0, 2, 4)]


def make_mat(name, hex_rgb, metal=0.0, rough=0.54, glow=0.0):
    full_name = name if name.startswith("M_") else "M_" + name
    color = hex_to_linear(hex_rgb)
    PALETTE[full_name] = {
        "color": color,
        "metallic": float(metal),
        "roughness": float(rough),
        "emissive": float(glow),
    }
    mat = bpy.data.materials.get(full_name)
    if mat is None:
        mat = bpy.data.materials.new(full_name)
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


# ---------------------------------------------------------------------------
# Stylized Faceted Low-Poly Geometry Builders
# ---------------------------------------------------------------------------

def _register_bmesh(bm, name, mat, smooth=False, sharp_deg=38.0, bevel=0.0, bevel_segs=1):
    bmesh.ops.remove_doubles(bm, verts=bm.verts[:], dist=1e-5)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces[:])
    mesh = bpy.data.meshes.new(name)
    bm.to_mesh(mesh)
    bm.free()

    obj = bpy.data.objects.new(name, mesh)
    bpy.context.collection.objects.link(obj)
    if mat is not None:
        if isinstance(mat, list):
            for m in mat:
                mesh.materials.append(m)
        else:
            mesh.materials.append(mat)

    if bevel > 0.0:
        bpy.ops.object.select_all(action="DESELECT")
        obj.select_set(True)
        bpy.context.view_layer.objects.active = obj
        mod = obj.modifiers.new("Bevel", "BEVEL")
        mod.width = bevel
        mod.segments = bevel_segs
        mod.limit_method = "ANGLE"
        mod.angle_limit = radians(34.0)
        mod.use_clamp_overlap = True
        bpy.ops.object.modifier_apply(modifier=mod.name)

    # Apply stylized shading: smooth across shallow creases, crisp facets on hard edges
    bm2 = bmesh.new()
    bm2.from_mesh(obj.data)
    thresh = radians(sharp_deg)
    for f in bm2.faces:
        f.smooth = smooth
    if smooth:
        for e in bm2.edges:
            if len(e.link_faces) == 2:
                e.smooth = e.calc_face_angle(0.0) < thresh
            else:
                e.smooth = False
    bm2.to_mesh(obj.data)
    bm2.free()
    obj.data.update()

    PARTS.append(obj)
    return obj


def _ring(center, ax, ay, count=10, phase=0.0):
    c = Vector(center)
    u = Vector(ax)
    v = Vector(ay)
    return [c + u * cos(phase + i * tau / count) + v * sin(phase + i * tau / count) for i in range(count)]


def add_loft(rows, mat, bands=None, cap_start=True, cap_end=True, smooth=True, sharp_deg=38.0, name="Loft"):
    """Join closed vertex rings with optional per-band material overrides."""
    n = len(rows[0])
    verts = [tuple(v) for row in rows for v in row]
    faces = []
    face_mats = []
    bands = bands or {}

    if cap_start:
        faces.append(list(reversed(range(n))))
        face_mats.append(bands.get("start", mat))

    for j in range(len(rows) - 1):
        m = bands.get(j, mat)
        for i in range(n):
            a = j * n + i
            b = j * n + (i + 1) % n
            faces.append((a, b, b + n, a + n))
            face_mats.append(m)

    if cap_end:
        faces.append(list(range(len(verts) - n, len(verts))))
        face_mats.append(bands.get("end", mat))

    mesh = bpy.data.meshes.new(name)
    mesh.from_pydata(verts, [], faces)
    unique_mats = list(dict.fromkeys(face_mats))
    for m in unique_mats:
        mesh.materials.append(m)
    mat_idx = {m.name: idx for idx, m in enumerate(unique_mats)}
    for poly, m in zip(mesh.polygons, face_mats):
        poly.material_index = mat_idx[m.name]

    bm = bmesh.new()
    bm.from_mesh(mesh)
    bmesh.ops.remove_doubles(bm, verts=bm.verts[:], dist=1e-5)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces[:])
    thresh = radians(sharp_deg)
    for f in bm.faces:
        f.smooth = smooth and len(f.verts) == 4
    if smooth:
        for e in bm.edges:
            if len(e.link_faces) == 2:
                e.smooth = e.calc_face_angle(0.0) < thresh
            else:
                e.smooth = False
    bm.to_mesh(mesh)
    bm.free()
    mesh.update()

    obj = bpy.data.objects.new(name, mesh)
    bpy.context.collection.objects.link(obj)
    PARTS.append(obj)
    return obj


def add_shell(profile, mat, bands=None, y=0.0, count=10, phase=0.0, smooth=True, sharp_deg=38.0, name="Shell"):
    """Profile entries: (z, x, rx, ry) or (z, x, rx, ry, rot_y_deg)."""
    rows = []
    for entry in profile:
        if len(entry) == 4:
            z, x, rx, ry = entry
            ry_deg = 0.0
        else:
            z, x, rx, ry, ry_deg = entry
        ang = radians(ry_deg)
        ax = (rx * cos(ang), 0.0, -rx * sin(ang))
        ay = (0.0, ry, 0.0)
        rows.append(_ring((x, y, z), ax, ay, count=count, phase=phase))
    return add_loft(rows, mat, bands=bands, smooth=smooth, sharp_deg=sharp_deg, name=name)


def add_box(
    center,
    size,
    mat,
    rot=(0.0, 0.0, 0.0),
    bevel=0.012,
    taper_top=(1.0, 1.0),
    taper_bot=(1.0, 1.0),
    smooth=False,
    name="Box",
):
    """Beveled, optionally tapered stylized prism."""
    bm = bmesh.new()
    sx, sy, sz = size[0] * 0.5, size[1] * 0.5, size[2] * 0.5
    tx, ty = taper_top
    bx, by = taper_bot
    coords = [
        (-sx * bx, -sy * by, -sz),
        (sx * bx, -sy * by, -sz),
        (sx * bx, sy * by, -sz),
        (-sx * bx, sy * by, -sz),
        (-sx * tx, -sy * ty, sz),
        (sx * tx, -sy * ty, sz),
        (sx * tx, sy * ty, sz),
        (-sx * tx, sy * ty, sz),
    ]
    vs = [bm.verts.new(Vector(c)) for c in coords]
    bm.faces.new((vs[3], vs[2], vs[1], vs[0]))
    bm.faces.new((vs[4], vs[5], vs[6], vs[7]))
    bm.faces.new((vs[0], vs[1], vs[5], vs[4]))
    bm.faces.new((vs[1], vs[2], vs[6], vs[5]))
    bm.faces.new((vs[2], vs[3], vs[7], vs[6]))
    bm.faces.new((vs[3], vs[0], vs[4], vs[7]))
    xform = Matrix.Translation(Vector(center)) @ Euler(rot, "XYZ").to_matrix().to_4x4()
    bmesh.ops.transform(bm, matrix=xform, verts=bm.verts[:])
    return _register_bmesh(bm, name, mat, smooth=smooth, bevel=bevel, bevel_segs=1)


def _ortho_frame(tangent):
    t = tangent.normalized()
    ref = Vector((0.0, 0.0, 1.0)) if abs(t.z) < 0.92 else Vector((1.0, 0.0, 0.0))
    u = t.cross(ref).normalized()
    v = t.cross(u).normalized()
    return u, v


def add_cyl(p0, p1, r0, r1, mat, segs=8, cap=True, smooth=True, sharp_deg=38.0, name="Cyl"):
    v0, v1 = Vector(p0), Vector(p1)
    axis = v1 - v0
    if axis.length < 1e-6:
        return None
    u, v = _ortho_frame(axis)
    rows = [
        _ring(v0, u * r0, v * r0, count=segs),
        _ring(v1, u * r1, v * r1, count=segs),
    ]
    return add_loft(rows, mat, cap_start=cap, cap_end=cap, smooth=smooth, sharp_deg=sharp_deg, name=name)


def add_tube(pts, radii, mat, segs=6, cap_start=True, cap_end=True, bands=None, smooth=True, sharp_deg=42.0, name="Tube"):
    """Swept curved tube along polyline using parallel transport to avoid twisting."""
    vecs = [Vector(p) for p in pts]
    n = len(vecs)
    rows = []
    t_prev = (vecs[1] - vecs[0]).normalized()
    u, v = _ortho_frame(t_prev)
    for idx, p in enumerate(vecs):
        if idx == 0:
            t = (vecs[1] - vecs[0]).normalized()
        elif idx == n - 1:
            t = (vecs[-1] - vecs[-2]).normalized()
        else:
            t = (vecs[idx + 1] - vecs[idx - 1]).normalized()
        rot_axis = t_prev.cross(t)
        if rot_axis.length > 1e-5:
            ang = t_prev.angle(t)
            q = Matrix.Rotation(ang, 3, rot_axis.normalized())
            u = (q @ u).normalized()
            v = t.cross(u).normalized()
        t_prev = t
        r = radii[idx]
        rx, ry = r if isinstance(r, tuple) else (r, r)
        rows.append(_ring(p, u * rx, v * ry, count=segs))
    return add_loft(
        rows, mat, bands=bands, cap_start=cap_start, cap_end=cap_end, smooth=smooth, sharp_deg=sharp_deg, name=name
    )


def add_torus(center, major_r, minor_r, mat, rot=(0.0, 0.0, 0.0), major_segs=18, minor_segs=6, scale=(1, 1, 1), smooth=False, name="Torus"):
    bm = bmesh.new()
    rings = []
    for i in range(major_segs):
        a = i * tau / major_segs
        ca, sa = cos(a), sin(a)
        rc = Vector((ca * major_r, sa * major_r, 0.0))
        rad = Vector((ca, sa, 0.0))
        up = Vector((0.0, 0.0, 1.0))
        rverts = []
        for j in range(minor_segs):
            b = j * tau / minor_segs + pi / minor_segs
            pt = rc + (rad * cos(b) + up * sin(b)) * minor_r
            pt = Vector((pt.x * scale[0], pt.y * scale[1], pt.z * scale[2]))
            rverts.append(bm.verts.new(pt))
        rings.append(rverts)
    for i in range(major_segs):
        r0 = rings[i]
        r1 = rings[(i + 1) % major_segs]
        for j in range(minor_segs):
            nj = (j + 1) % minor_segs
            bm.faces.new((r0[j], r1[j], r1[nj], r0[nj]))
    xform = Matrix.Translation(Vector(center)) @ Euler(rot, "XYZ").to_matrix().to_4x4()
    bmesh.ops.transform(bm, matrix=xform, verts=bm.verts[:])
    return _register_bmesh(bm, name, mat, smooth=smooth, sharp_deg=35.0)


def add_ribbon(pts, widths, thicks, mat, normal_hint=(0.0, 0.0, 1.0), bands=None, tip_point=False, smooth=False, name="Ribbon"):
    """Double-sided sculpted cloth/blade strip along a 3D spine."""
    vecs = [Vector(p) for p in pts]
    hint = Vector(normal_hint).normalized()
    n = len(vecs)
    rows = []
    for i, p in enumerate(vecs):
        if i == 0:
            t = (vecs[1] - vecs[0]).normalized()
        elif i == n - 1:
            t = (vecs[-1] - vecs[-2]).normalized()
        else:
            t = (vecs[i + 1] - vecs[i - 1]).normalized()
        side = t.cross(hint)
        if side.length < 1e-4:
            side = t.cross(Vector((1.0, 0.0, 0.0)))
        side.normalize()
        nrm = side.cross(t).normalized()
        w = widths[i] * 0.5
        th = thicks[i] * 0.5
        rows.append([
            p + side * w,
            p + nrm * th,
            p - side * w,
            p - nrm * th,
        ])
    if tip_point:
        last = vecs[-1] + (vecs[-1] - vecs[-2]).normalized() * 0.03
        rows.append([last + Vector((0, 0, 1e-4)), last + Vector((0, 1e-4, 0)), last - Vector((0, 0, 1e-4)), last - Vector((0, 1e-4, 0))])
    return add_loft(rows, mat, bands=bands, smooth=smooth, sharp_deg=30.0, name=name)


def add_prism(center, rx, ry, rz, mat, rot=(0.0, 0.0, 0.0), sides=4, name="Crystal"):
    """Sharp faceted bipyramid star-crystal / gem."""
    bm = bmesh.new()
    top = bm.verts.new(Vector((0.0, 0.0, rz)))
    bot = bm.verts.new(Vector((0.0, 0.0, -rz)))
    eq = [bm.verts.new(Vector((rx * cos(i * tau / sides), ry * sin(i * tau / sides), 0.0))) for i in range(sides)]
    for i in range(sides):
        ni = (i + 1) % sides
        bm.faces.new((eq[i], eq[ni], top))
        bm.faces.new((eq[ni], eq[i], bot))
    xform = Matrix.Translation(Vector(center)) @ Euler(rot, "XYZ").to_matrix().to_4x4()
    bmesh.ops.transform(bm, matrix=xform, verts=bm.verts[:])
    return _register_bmesh(bm, name, mat, smooth=False)


def add_jewel(x, y, z, radius, frame_mat, light_mat, yaw=0.0, pitch=0.0, count=8, name="Jewel"):
    nrm = Euler((0.0, pitch, yaw), "XYZ").to_matrix() @ Vector((1.0, 0.0, 0.0))
    u, v = _ortho_frame(nrm)
    rows = [
        _ring(Vector((x, y, z)) + nrm * (radius * d), u * (radius * r), v * (radius * r), count=count)
        for d, r in [(-0.45, 0.85), (0.0, 1.0), (0.18, 0.92), (0.24, 0.72), (0.42, 0.56)]
    ]
    return add_loft(rows, light_mat, bands={0: frame_mat, 1: frame_mat, 2: frame_mat}, smooth=False, name=name)


def add_duck_head(
    cx,
    cz,
    head_rx,
    head_ry,
    head_rz,
    down_mat,
    bill_mat,
    bill_len=0.28,
    bill_w=0.135,
    bill_z_off=-0.065,
    bill_thick=0.044,
    cheek_puff=1.0,
    segs=10,
):
    """Expressive stylized duck head with sculpted cheeks and double-lipped bill."""
    profile = [
        (cz - head_rz * 0.92, cx - 0.015, head_rx * 0.54, head_ry * 0.58),
        (cz - head_rz * 0.56, cx + 0.015, head_rx * 0.88, head_ry * 0.88 * cheek_puff),
        (cz - head_rz * 0.14, cx + 0.025, head_rx * 1.00, head_ry * 0.98 * cheek_puff),
        (cz + head_rz * 0.28, cx + 0.012, head_rx * 0.96, head_ry * 0.94),
        (cz + head_rz * 0.68, cx - 0.008, head_rx * 0.74, head_ry * 0.72),
        (cz + head_rz * 0.95, cx - 0.016, head_rx * 0.34, head_ry * 0.34),
    ]
    add_shell(profile, down_mat, count=segs, smooth=True, sharp_deg=44.0, name="DuckHead")

    # Expressive double-lipped duck bill (upper bill broader, lower jaw tucked underneath)
    bx0 = cx + head_rx * 0.78
    bz = cz + bill_z_off
    # Lower bill
    add_loft(
        [
            _ring((bx0 + bill_len * t, 0.0, bz - 0.024 + dz), (0.0, bill_w * w, 0.0), (0.0, 0.0, bill_thick * 0.56 * h), count=6)
            for t, w, dz, h in [
                (0.00, 0.72, 0.000, 0.82),
                (0.42, 0.92, -0.004, 0.95),
                (0.84, 0.84, -0.007, 0.66),
                (1.00, 0.45, -0.005, 0.28),
            ]
        ],
        bill_mat,
        smooth=True,
        sharp_deg=42.0,
        name="BillLower",
    )
    # Upper bill (with slight classic upturned duck tip!)
    add_loft(
        [
            _ring((bx0 + bill_len * t, 0.0, bz + 0.014 + dz), (0.0, bill_w * w, 0.0), (0.0, 0.0, bill_thick * 0.92 * h), count=7)
            for t, w, dz, h in [
                (0.00, 0.80, 0.008, 0.88),
                (0.36, 1.04, 0.003, 1.00),
                (0.76, 1.06, -0.006, 0.72),
                (1.04, 0.62, 0.002, 0.32),
            ]
        ],
        bill_mat,
        smooth=True,
        sharp_deg=42.0,
        name="BillUpper",
    )


# ---------------------------------------------------------------------------
# HERO 1: SM_DuckHero_Aegis — IRONBEAK (Industrial Exo-Mech Duck)
# ---------------------------------------------------------------------------

def build_aegis():
    clear_scene()
    plate = make_mat("AegisPlate", "d8921c", metal=0.45, rough=0.34)
    trim = make_mat("AegisTrim", "96a7b8", metal=0.86, rough=0.26)
    accent = make_mat("AegisAccent", "242a34", metal=0.72, rough=0.38)
    down = make_mat("AegisDown", "f2d08b", metal=0.0, rough=0.56)
    light = make_mat("AegisLight", "06d4ff", metal=0.05, rough=0.14, glow=2.4)
    cloth = make_mat("AegisCloth", "1b2029", metal=0.05, rough=0.62)
    bill = make_mat("PortraitBill", "eb8e2a", metal=0.02, rough=0.32)
    leather = make_mat("PortraitLeather", "171320", metal=0.08, rough=0.42)

    # 1. Pelvis chassis & heavy piston waist belt (Z = 0.24..0.48)
    add_box((-0.02, 0.0, 0.33), (0.42, 0.44, 0.17), accent, bevel=0.018, taper_bot=(0.82, 0.78), name="PelvisBlock")
    add_box((0.0, 0.0, 0.44), (0.48, 0.56, 0.10), plate, bevel=0.014, name="WaistBelt")
    add_box((0.245, 0.0, 0.44), (0.07, 0.16, 0.115), trim, bevel=0.010, name="BeltBuckle")
    for s in (-1, 1):
        # Side hip hydraulic pistons
        add_cyl((-0.02, s * 0.29, 0.32), (0.02, s * 0.33, 0.48), 0.030, 0.026, trim, segs=6, name="HipPiston")
        add_box((0.02, s * 0.29, 0.37), (0.14, 0.07, 0.10), cloth, bevel=0.008, name="HipPouch")

    # 2. Wide boxy beveled Industrial Exo-Frame Chest & Front Bumper (Z = 0.48..0.96)
    add_box((0.01, 0.0, 0.71), (0.52, 0.68, 0.44), plate, bevel=0.026, taper_bot=(0.84, 0.78), taper_top=(0.94, 1.02), name="MechTorso")
    # Dark gunmetal recessed lower abdomen & side rib vents
    add_box((0.18, 0.0, 0.55), (0.24, 0.48, 0.16), accent, bevel=0.014, name="LowerChassis")
    # Heavy bolted front chest bumper frame
    add_box((0.26, 0.0, 0.74), (0.14, 0.56, 0.26), accent, bevel=0.018, taper_top=(0.85, 0.92), name="ChestBumper")
    add_box((0.30, 0.0, 0.84), (0.10, 0.44, 0.07), plate, bevel=0.010, name="ChestHoodPlate")
    # Electric-cyan Chest Plasma Reactor Core
    add_jewel(0.325, 0.0, 0.71, 0.105, trim, light, yaw=0.0, count=8, name="ChestCore")
    for s in (-1, 1):
        # Hazard-yellow bumper cheek blocks & steel bolts
        add_box((0.24, s * 0.25, 0.72), (0.11, 0.12, 0.20), plate, rot=(0, 0, s * radians(12)), bevel=0.012, name="BumperCheek")
        add_cyl((0.26, s * 0.24, 0.85), (0.31, s * 0.24, 0.85), 0.018, 0.018, trim, segs=6, name="ChestBolt")

    # 3. Massive Blocky Beveled Mech Shoulder Pauldrons (Z = 0.66..1.05, Y = +-0.42..0.58)
    for s in (-1, 1):
        add_box(
            (-0.02, s * 0.45, 0.84),
            (0.42, 0.24, 0.34),
            plate,
            rot=(s * radians(-14), 0.0, 0.0),
            bevel=0.022,
            taper_top=(0.86, 0.82),
            name="MechPauldron",
        )
        # Gunmetal inner bumper guard & top trim bar
        add_box(
            (-0.02, s * 0.46, 0.70),
            (0.44, 0.20, 0.08),
            accent,
            rot=(s * radians(-14), 0.0, 0.0),
            bevel=0.010,
            name="PauldronLip",
        )
        add_box(
            (-0.02, s * 0.42, 1.00),
            (0.32, 0.12, 0.06),
            trim,
            rot=(s * radians(-14), 0.0, 0.0),
            bevel=0.008,
            name="PauldronRail",
        )
        # Glowing cyan shoulder vent strip
        add_box(
            (0.16, s * 0.48, 0.85),
            (0.05, 0.10, 0.12),
            light,
            rot=(s * radians(-14), 0.0, 0.0),
            bevel=0.005,
            name="PauldronVent",
        )

    # 4. Industrial Roll-Cage Bars framing the head (Z = 0.88..1.52)
    for s in (-1, 1):
        add_tube(
            [
                (0.24, s * 0.24, 0.90),
                (0.22, s * 0.30, 1.24),
                (0.06, s * 0.26, 1.48),
                (-0.18, s * 0.24, 1.44),
                (-0.24, s * 0.22, 0.92),
            ],
            [0.024, 0.022, 0.022, 0.022, 0.025],
            trim,
            segs=6,
            name="RollCageSide",
        )
    # Crossbar over top of roll-cage + beacon light
    add_cyl((0.06, -0.26, 1.48), (0.06, 0.26, 1.48), 0.022, 0.022, trim, segs=6, name="RollCageTop")
    add_cyl((-0.18, -0.24, 1.44), (-0.18, 0.24, 1.44), 0.020, 0.020, accent, segs=6, name="RollCageRear")
    add_box((0.06, 0.0, 1.525), (0.08, 0.14, 0.05), light, bevel=0.008, name="CageBeacon")

    # 5. BACKPACK: Twin Tall Angled Exhaust Stacks + Glowing Cyan Plasma Capacitor Tank + Cables!
    add_box((-0.30, 0.0, 0.76), (0.24, 0.48, 0.40), accent, bevel=0.018, taper_top=(0.86, 0.90), name="BackChassis")
    add_box((-0.31, 0.0, 0.97), (0.20, 0.42, 0.08), plate, bevel=0.010, name="BackTopHood")
    # Horizontal Glowing Cyan Plasma Capacitor Tank mounted prominently on back!
    add_cyl((-0.44, -0.22, 0.74), (-0.44, 0.22, 0.74), 0.105, 0.105, light, segs=10, name="PlasmaTankCore")
    for yy in (-0.23, 0.23):
        add_cyl((-0.44, yy - 0.035, 0.74), (-0.44, yy + 0.035, 0.74), 0.122, 0.122, trim, segs=10, name="TankCap")
    for yy in (-0.10, 0.0, 0.10):
        add_cyl((-0.44, yy - 0.016, 0.74), (-0.44, yy + 0.016, 0.74), 0.116, 0.116, accent, segs=10, name="TankRib")

    # Twin Tall Angled Hydraulic Exhaust Stacks rising high above shoulders (Z -> 1.66 m!)
    for s in (-1, 1):
        p_base = Vector((-0.33, s * 0.22, 0.88))
        p_mid = Vector((-0.42, s * 0.31, 1.28))
        p_top = Vector((-0.49, s * 0.37, 1.62))
        add_cyl(p_base, p_top, 0.056, 0.048, accent, segs=8, name="ExhaustStack")
        # Hazard-yellow armored heat-shield collar halfway up
        add_cyl(p_base.lerp(p_mid, 0.45), p_mid.lerp(p_top, 0.25), 0.074, 0.068, plate, segs=8, name="ExhaustShield")
        # Flared machined steel exhaust nozzle + glowing cyan plasma vent core
        p_tip = Vector((-0.51, s * 0.39, 1.69))
        add_cyl(p_top, p_tip, 0.056, 0.068, trim, segs=8, name="ExhaustTip")
        add_cyl(p_top.lerp(p_tip, 0.4), p_tip + Vector((-0.008, s * 0.008, 0.014)), 0.040, 0.044, light, segs=8, name="ExhaustGlow")

        # Heavy curved power cables looping from plasma tank to waist/pelvis
        add_tube(
            [
                (-0.44, s * 0.22, 0.66),
                (-0.46, s * 0.32, 0.54),
                (-0.34, s * 0.34, 0.44),
                (-0.14, s * 0.28, 0.43),
            ],
            [0.022, 0.022, 0.022, 0.020],
            leather,
            segs=5,
            name="PowerCable",
        )

    # 6. Head, Industrial Hard-Hat Cap, Bolted Cyan Goggles & Expressive Duck Bill
    add_box((0.02, 0.0, 0.94), (0.36, 0.40, 0.10), accent, bevel=0.014, name="MechCollar")
    add_duck_head(
        cx=0.08,
        cz=1.13,
        head_rx=0.25,
        head_ry=0.24,
        head_rz=0.23,
        down_mat=down,
        bill_mat=bill,
        bill_len=0.27,
        bill_w=0.145,
        bill_z_off=-0.065,
        bill_thick=0.048,
        cheek_puff=1.04,
        segs=10,
    )
    # Chunky Industrial Hazard-Yellow Mech Cap / Half-Helmet
    add_shell(
        [
            (1.19, 0.07, 0.28, 0.27),
            (1.25, 0.06, 0.29, 0.28),
            (1.34, 0.05, 0.24, 0.23),
            (1.40, 0.04, 0.13, 0.13),
        ],
        plate,
        bands={0: accent},
        count=10,
        smooth=False,
        name="HardHatCap",
    )
    # Central steel helmet crest fin
    add_box((0.07, 0.0, 1.38), (0.28, 0.05, 0.09), trim, bevel=0.008, taper_top=(0.75, 0.6), name="HelmetCrest")
    # Bolted Industrial Goggles with Blazing Cyan Lenses
    add_torus((0.08, 0.0, 1.18), 0.255, 0.024, leather, major_segs=14, minor_segs=5, scale=(1.04, 0.98, 1.15), name="GoggleStrap")
    for s in (-1, 1):
        add_jewel(0.32, s * 0.115, 1.175, 0.076, accent, light, yaw=s * radians(22), count=8, name="GoggleLens")
        # Angled fierce determined steel brow ridge over each goggle
        add_box(
            (0.325, s * 0.115, 1.242),
            (0.06, 0.145, 0.032),
            trim,
            rot=(s * radians(14), 0.0, s * radians(20)),
            bevel=0.005,
            name="GoggleBrow",
        )
        # Ear-muff comm pods on sides of head
        add_cyl((0.04, s * 0.24, 1.15), (0.04, s * 0.30, 1.15), 0.078, 0.068, accent, segs=8, name="EarComm")
        add_cyl((0.04, s * 0.29, 1.15), (0.04, s * 0.315, 1.15), 0.038, 0.034, trim, segs=6, name="EarCap")

    return _export_hero("Aegis", required_extra=["M_AegisAccent"])


# ---------------------------------------------------------------------------
# HERO 2: SM_DuckHero_Strider — RICOCHET (Cyber-Outlaw Desperado Duck)
# ---------------------------------------------------------------------------

def build_strider():
    clear_scene()
    plate = make_mat("StriderPlate", "2b4858", metal=0.48, rough=0.38)
    trim = make_mat("StriderTrim", "c8a46e", metal=0.86, rough=0.24)
    accent = make_mat("StriderAccent", "3f291e", metal=0.04, rough=0.58)
    down = make_mat("StriderDown", "efe6d8", metal=0.0, rough=0.54)
    light = make_mat("StriderLight", "ff8c08", metal=0.05, rough=0.14, glow=2.4)
    cloth = make_mat("StriderCloth", "1d2e3a", metal=0.05, rough=0.62)
    bill = make_mat("PortraitBill", "eb8e2a", metal=0.02, rough=0.32)
    leather = make_mat("PortraitLeather", "171320", metal=0.08, rough=0.42)

    # 1. Tall, Lean Sleek Outlaw Torso & Utility Belt (Z = 0.28..0.98)
    add_shell(
        [
            (0.28, -0.02, 0.16, 0.19),
            (0.38, -0.02, 0.22, 0.23),
            (0.49, -0.01, 0.24, 0.24),
            (0.54, 0.00, 0.25, 0.25),
            (0.72, 0.01, 0.27, 0.31),
            (0.88, 0.03, 0.25, 0.30),
            (0.96, 0.04, 0.17, 0.19),
        ],
        plate,
        bands={0: leather, 2: accent, 3: trim},
        count=10,
        smooth=True,
        sharp_deg=38.0,
        name="OutlawTorso",
    )
    # Copper gunslinger belt buckle & side cyber-holster pouches
    add_box((0.255, 0.0, 0.51), (0.05, 0.12, 0.085), trim, bevel=0.008, name="OutlawBuckle")
    add_box((0.275, 0.0, 0.51), (0.025, 0.05, 0.04), light, bevel=0.004, name="BuckleCore")
    for s in (-1, 1):
        add_box((-0.02, s * 0.26, 0.45), (0.12, 0.07, 0.13), accent, rot=(0, radians(10), 0), bevel=0.008, name="HipHolster")
        # Sleek shoulder armor caps above wings (asymmetric clearance for weapon arm on -Y)
        add_box(
            (-0.02, s * 0.34, 0.77),
            (0.26, 0.15, 0.14),
            plate,
            rot=(s * radians(-18), 0.0, 0.0),
            bevel=0.014,
            taper_top=(0.8, 0.75),
            name="SleekPauldron",
        )

    # 2. Sweeping Split Duster Coat-Tails on Back & Sides (Z = 0.24..0.60, iconic back silhouette!)
    for s in (-1, 1):
        # Asymmetric sweeping notched coat-tails flowing cleanly behind the legs
        tail_pts = [
            (-0.18, s * 0.11, 0.54),
            (-0.26, s * 0.16, 0.43),
            (-0.36, s * 0.21, 0.33),
            (-0.46, s * 0.24, 0.245),
        ]
        add_ribbon(
            tail_pts,
            widths=[0.20, 0.24, 0.25, 0.14],
            thicks=[0.032, 0.028, 0.024, 0.016],
            mat=cloth,
            normal_hint=(0.8, -s * 0.25, 0.45),
            bands={2: trim},
            tip_point=True,
            name="DusterTail",
        )
        # Side hip coat flap
        add_ribbon(
            [
                (0.02, s * 0.25, 0.53),
                (-0.04, s * 0.30, 0.41),
                (-0.10, s * 0.33, 0.30),
            ],
            widths=[0.18, 0.20, 0.12],
            thicks=[0.024, 0.022, 0.016],
            mat=cloth,
            normal_hint=(0.0, s * 1.0, 0.2),
            bands={1: trim},
            tip_point=True,
            name="SideFlap",
        )

    # 3. Asymmetric Draped Notched Duster Poncho across Shoulders (longer on +Y left, cropped high on -Y right gun-arm!)
    poncho_rings = []
    segs_p = 14
    for j, (r_scale, z_base, droop_l, droop_back) in enumerate([
        (0.52, 0.97, 0.00, 0.00),
        (0.84, 0.90, 0.06, 0.04),
        (1.06, 0.80, 0.17, 0.13),
        (1.13, 0.75, 0.24, 0.19),
        (1.17, 0.72, 0.27, 0.22),
    ]):
        row = []
        for i in range(segs_p):
            a = i * tau / segs_p
            ca, sa = cos(a), sin(a)
            # Swept back toward -X, longer over left (+Y, sa>0), notched up over right gun-arm (-Y, sa<0)
            rx = (0.31 if ca > 0 else 0.40) * r_scale
            ry = (0.44 if sa > 0 else 0.32) * r_scale
            t_j = j / 4.0
            z_off = -droop_l * max(0.0, sa) - droop_back * max(0.0, -ca) + 0.08 * max(0.0, -sa) * t_j
            # Subtle outlaw V-notch at front chest
            z_off -= 0.07 * max(0.0, ca) * t_j
            row.append((0.02 + rx * ca, ry * sa, z_base + z_off))
        poncho_rings.append(row)
    # Dark slate-teal poncho with crisp thin copper hem & razor-thin glowing amber circuit stripe!
    add_loft(poncho_rings, cloth, bands={2: trim, 3: light}, cap_start=False, cap_end=False, smooth=False, name="AsymPoncho")
    # Solidify inner cap under poncho neck so no gap ever shows from below
    add_shell(
        [(0.88, 0.03, 0.25, 0.28), (0.96, 0.04, 0.21, 0.23), (1.06, 0.02, 0.24, 0.26), (1.10, 0.01, 0.22, 0.24)],
        cloth,
        bands={2: trim},
        count=10,
        smooth=False,
        name="HighTacticalCollar",
    )

    # 4. Diagonal Ammo Bandolier (Front & Back) sitting proudly OUTSIDE poncho + Glowing Amber Plasma Cartridges!
    band_pts = [
        (0.28, 0.22, 0.90),
        (0.36, 0.06, 0.78),
        (0.35, -0.09, 0.66),
        (0.27, -0.23, 0.55),
        (0.06, -0.29, 0.52),
        (-0.22, -0.26, 0.56),
        (-0.38, -0.10, 0.68),
        (-0.39, 0.08, 0.80),
        (-0.28, 0.24, 0.91),
        (0.02, 0.30, 0.93),
    ]
    add_tube(band_pts, [0.024] * len(band_pts), accent, segs=5, name="BandolierStrap")
    # Glowing plasma cartridges along chest & back of bandolier!
    cart_locs = [
        ((0.35, 0.14, 0.84), (0.0, 0.0, 0.0)),
        ((0.38, 0.02, 0.75), (0.0, 0.0, 0.0)),
        ((0.36, -0.10, 0.65), (0.0, 0.0, 0.0)),
        ((-0.40, 0.13, 0.83), (0.0, 0.0, pi)),
        ((-0.42, 0.00, 0.73), (0.0, 0.0, pi)),
        ((-0.38, -0.12, 0.64), (0.0, 0.0, pi)),
    ]
    for pos, _ in cart_locs:
        p = Vector(pos)
        add_cyl(p + Vector((0, -0.015, -0.036)), p + Vector((0, 0.015, 0.012)), 0.020, 0.020, trim, segs=6, name="CartBrass")
        add_cyl(p + Vector((0, 0.015, 0.012)), p + Vector((0, 0.028, 0.042)), 0.018, 0.014, light, segs=6, name="CartGlow")

    # Compact cyber-revolver capacitor pack on lower back waist
    add_box((-0.26, 0.0, 0.55), (0.14, 0.26, 0.14), plate, bevel=0.012, name="BackBatteryPack")
    add_cyl((-0.34, -0.09, 0.55), (-0.34, 0.09, 0.55), 0.036, 0.036, light, segs=8, name="BackBatteryCell")
    add_box((-0.34, 0.0, 0.55), (0.05, 0.08, 0.10), trim, bevel=0.006, name="BackBatteryClamp")

    # 5. Tall Sleek Duck Head + Glowing Cyber-Amber Targeting Monocle + Asymmetric Wide-Brimmed Outlaw Hat!
    add_duck_head(
        cx=0.07,
        cz=1.18,
        head_rx=0.23,
        head_ry=0.22,
        head_rz=0.22,
        down_mat=down,
        bill_mat=bill,
        bill_len=0.29,
        bill_w=0.125,
        bill_z_off=-0.06,
        bill_thick=0.040,
        cheek_puff=0.94,
        segs=10,
    )
    # Right eye (-Y): Glowing Amber Cybernetic Targeting Monocle + side temple sensor bracket
    add_jewel(0.285, -0.105, 1.225, 0.072, trim, light, yaw=-radians(22), count=8, name="CyberMonocle")
    add_tube(
        [(0.27, -0.16, 1.225), (0.18, -0.23, 1.23), (0.04, -0.24, 1.23)],
        [0.015, 0.014, 0.018],
        trim,
        segs=5,
        name="MonocleArm",
    )
    # Left eye (+Y): Sleek fierce outlaw eye + angled feathered brow
    add_jewel(0.275, 0.105, 1.22, 0.044, leather, leather, yaw=radians(24), count=8, name="OutlawEyeL")
    add_jewel(0.298, 0.112, 1.232, 0.015, light, light, yaw=radians(24), count=6, name="EyeGlintL")
    add_box((0.28, 0.105, 1.275), (0.05, 0.11, 0.025), cloth, rot=(radians(16), 0.0, radians(22)), bevel=0.004, name="OutlawBrowL")

    # ICONIC WIDE-BRIMMED ASYMMETRIC OUTLAW HAT (Z = 1.32..1.74, dramatically tilted!)
    hat_pivot = Vector((0.04, 0.0, 1.37))
    hat_rot = Euler((radians(11.0), radians(-9.0), radians(-5.0)), "XYZ").to_matrix()

    def _hat_pt(x, y, z):
        return hat_pivot + (hat_rot @ Vector((x, y, z)))

    # Sculpted curved cowboy/outlaw brim (curled up on left/right sides, swooping down front/back!)
    brim_segs = 14
    brim_rows = []
    for rad_s, z_t in [(0.23, 0.025), (0.37, -0.015), (0.50, 0.035), (0.50, 0.015), (0.37, -0.035), (0.23, 0.005)]:
        row = []
        for i in range(brim_segs):
            a = i * tau / brim_segs
            ca, sa = cos(a), sin(a)
            # Slightly longer front-to-back, asymmetric notched curl higher on +Y side
            rx = rad_s * (1.06 if ca > 0 else 1.02)
            ry = rad_s * (0.98 if sa > 0 else 0.90)
            curl = (0.085 * (sa * sa) + 0.035 * max(0.0, sa) - 0.045 * (ca * ca)) * max(0.0, (rad_s - 0.22) / 0.28)
            row.append(_hat_pt(rx * ca, ry * sa, z_t + curl))
        brim_rows.append(row)
    add_loft(brim_rows, accent, bands={2: trim}, smooth=False, name="OutlawHatBrim")

    # Pinched outlaw crown + burnished copper hatband + glowing amber trim line
    crown_rows = []
    for z_c, rx_c, ry_c, pinch in [
        (0.01, 0.24, 0.22, 0.0),
        (0.075, 0.235, 0.215, 0.0),
        (0.11, 0.225, 0.205, 0.02),
        (0.22, 0.195, 0.175, 0.16),
        (0.28, 0.165, 0.135, 0.22),
    ]:
        row = []
        for i in range(12):
            a = i * tau / 12
            ca, sa = cos(a), sin(a)
            # Classic pinched front crease
            px = rx_c * ca
            py = ry_c * sa * (1.0 - pinch * max(0.0, ca))
            pz = z_c - 0.035 * pinch * (1.0 - abs(sa))
            row.append(_hat_pt(px, py, pz))
        crown_rows.append(row)
    add_loft(crown_rows, accent, bands={0: trim, 1: light}, smooth=False, name="OutlawHatCrown")

    # Glowing Cyber-Amber Sensor Fin jutting sharply from the hatband (+Y side, visible from BOTH front & rear!)
    fin_pts = [
        _hat_pt(0.04, 0.22, 0.08),
        _hat_pt(-0.06, 0.30, 0.19),
        _hat_pt(-0.18, 0.36, 0.34),
    ]
    add_ribbon(fin_pts, [0.11, 0.08, 0.02], [0.028, 0.022, 0.012], trim, normal_hint=(0.0, 1.0, 0.0), bands={1: light}, tip_point=True, name="HatSensorFin")
    # Small glowing amber LED jewel on front of hatband
    p_led = _hat_pt(0.24, 0.0, 0.065)
    add_prism(p_led, 0.022, 0.036, 0.026, light, rot=(0.0, radians(-9), 0.0), sides=4, name="HatBandJewel")

    return _export_hero("Strider", required_extra=["M_StriderAccent"])


# ---------------------------------------------------------------------------
# HERO 3: SM_DuckHero_PyreSeer — SOLARIS (Levitating Astral Gravity Mage Duck)
# ---------------------------------------------------------------------------

def build_pyreseer():
    clear_scene()
    plate = make_mat("PyreSeerPlate", "5c1836", metal=0.38, rough=0.36)
    trim = make_mat("PyreSeerTrim", "ffbf3c", metal=0.92, rough=0.20)
    accent = make_mat("PyreSeerAccent", "f4ead8", metal=0.10, rough=0.22)
    down = make_mat("PyreSeerDown", "ffe4b5", metal=0.0, rough=0.52)
    light = make_mat("PyreSeerLight", "ff6e0c", metal=0.05, rough=0.14, glow=2.6)
    glow2 = make_mat("PyreSeerGlow2", "1cd8ff", metal=0.05, rough=0.14, glow=2.4)
    cloth = make_mat("PyreSeerCloth", "24143e", metal=0.06, rough=0.58)
    bill = make_mat("PortraitBill", "eb8e2a", metal=0.02, rough=0.32)
    leather = make_mat("PortraitLeather", "171320", metal=0.08, rough=0.42)

    # 1. Floating Flared Layered Starlight Mage Robes (Z = 0.26..1.00)
    # Tapered slender waist flaring elegantly down to scalloped floating hem above feet!
    add_shell(
        [
            (0.26, -0.02, 0.30, 0.34),
            (0.32, -0.02, 0.32, 0.35),
            (0.46, -0.01, 0.25, 0.26),
            (0.60, 0.00, 0.20, 0.22),
            (0.65, 0.00, 0.21, 0.23),
            (0.80, 0.02, 0.26, 0.29),
            (0.94, 0.03, 0.23, 0.25),
            (1.01, 0.03, 0.16, 0.18),
        ],
        cloth,
        bands={0: trim, 3: trim, 5: plate},
        count=12,
        smooth=True,
        sharp_deg=38.0,
        name="CelestialRobe",
    )
    # Front & Rear Gilded Solar-Crimson Tabard Stoles floating slightly away from the robe
    add_ribbon(
        [(0.24, 0.0, 0.64), (0.29, 0.0, 0.48), (0.34, 0.0, 0.30)],
        [0.16, 0.19, 0.12],
        [0.026, 0.022, 0.016],
        plate,
        normal_hint=(1.0, 0.0, 0.15),
        bands={1: trim},
        tip_point=True,
        name="FrontStole",
    )
    add_ribbon(
        [(-0.22, 0.0, 0.72), (-0.30, 0.0, 0.52), (-0.38, 0.0, 0.29)],
        [0.24, 0.32, 0.20],
        [0.028, 0.024, 0.018],
        plate,
        normal_hint=(-1.0, 0.0, 0.2),
        bands={1: trim},
        tip_point=True,
        name="BackStole",
    )

    # Radiant Chest Star-Core & Gold Filigree Sunburst
    add_jewel(0.265, 0.0, 0.78, 0.095, trim, light, yaw=0.0, count=8, name="ChestStarCore")
    for ang_deg in (0, 60, 120, 180, 240, 300):
        a = radians(ang_deg)
        p0 = Vector((0.26, 0.08 * cos(a), 0.78 + 0.08 * sin(a)))
        p1 = Vector((0.24, 0.15 * cos(a), 0.78 + 0.15 * sin(a)))
        add_cyl(p0, p1, 0.014, 0.004, trim, segs=4, name="ChestRay")

    # Pointed Gilded Celestial Shoulder Mantles (above WingL/R)
    for s in (-1, 1):
        add_ribbon(
            [(0.02, s * 0.24, 0.88), (-0.01, s * 0.36, 0.86), (-0.04, s * 0.48, 0.78)],
            [0.22, 0.26, 0.10],
            [0.040, 0.032, 0.016],
            plate,
            normal_hint=(0.0, s * 0.3, 1.0),
            bands={1: trim},
            tip_point=True,
            name="SolarMantle",
        )
        # Subtle dark sash tie at waist
        add_box((0.0, s * 0.22, 0.63), (0.08, 0.05, 0.07), leather, bevel=0.006, name="WaistSashNode")

    # 2. Sweeping Ceremonial Flared High Collar (open at front, soaring behind head Z = 0.92..1.34!)
    collar_segs = 10
    collar_rows = []
    for r, z_h, sweep_back in [(0.21, 0.94, 0.0), (0.31, 1.10, -0.05), (0.38, 1.24, -0.10), (0.35, 1.27, -0.11)]:
        row = []
        for i in range(collar_segs):
            # Arc from -115 deg around back (180 deg) to +115 deg (open at front +X!)
            a = radians(65.0) + (i / (collar_segs - 1)) * radians(230.0)
            ca, sa = cos(a), sin(a)
            rise = max(0.0, -ca) * 0.12
            row.append((0.02 + sweep_back + r * ca, r * sa, z_h + rise))
        collar_rows.append(row)
    # Close ribbon loop cleanly by wrapping into a thin curved fan shell
    bm_c = bmesh.new()
    vgrid = [[bm_c.verts.new(Vector(p)) for p in row] for row in collar_rows]
    # Add inner thickness offset
    vgrid_in = [[bm_c.verts.new(Vector(p) * 0.94 + Vector((0.02, 0.0, 0.0))) for p in row] for row in collar_rows]
    for j in range(len(collar_rows) - 1):
        for i in range(collar_segs - 1):
            bm_c.faces.new((vgrid[j][i], vgrid[j][i + 1], vgrid[j + 1][i + 1], vgrid[j + 1][i]))
            bm_c.faces.new((vgrid_in[j][i + 1], vgrid_in[j][i], vgrid_in[j + 1][i], vgrid_in[j + 1][i + 1]))
    # Cap top golden rim
    for i in range(collar_segs - 1):
        bm_c.faces.new((vgrid[-1][i], vgrid[-1][i + 1], vgrid_in[-1][i + 1], vgrid_in[-1][i]))
    _register_bmesh(bm_c, "CeremonialCollar", plate, smooth=False)
    # Thick golden wire rim along top edge of collar
    add_tube(collar_rows[-1], [0.022] * len(collar_rows[-1]), trim, segs=6, name="CollarGoldRim")

    # 3. GIANT FLOATING CONCENTRIC SUN-ASTROLABE HALO + ORBITING STAR PRISMS (Iconic 360 deg Landmark!)
    halo_c = Vector((-0.24, 0.0, 1.24))
    halo_rot_outer = (0.0, radians(82.0), 0.0)  # Mostly vertical facing +X/-X, tilted slightly back!
    add_torus(halo_c, 0.56, 0.026, trim, rot=halo_rot_outer, major_segs=20, minor_segs=5, name="AstrolabeOuter")
    # Inner tilted armillary ring with glowing solar core ring
    halo_rot_inner = (radians(22.0), radians(74.0), radians(16.0))
    add_torus(halo_c, 0.39, 0.020, trim, rot=halo_rot_inner, major_segs=16, minor_segs=5, name="AstrolabeInner")
    add_torus(halo_c, 0.48, 0.012, light, rot=halo_rot_outer, major_segs=18, minor_segs=4, name="AstrolabeGlowRing")

    # 8 Radiating Golden Sun-Spikes around the outer Astrolabe ring
    m_halo = Euler(halo_rot_outer, "XYZ").to_matrix()
    for i in range(8):
        a = i * tau / 8.0
        dir_local = Vector((cos(a), sin(a), 0.0))
        dir_w = m_halo @ dir_local
        p0 = halo_c + dir_w * 0.56
        p1 = halo_c + dir_w * (0.69 if i % 2 == 0 else 0.64)
        add_cyl(p0, p1, 0.026 if i % 2 == 0 else 0.018, 0.004, trim, segs=4, name="HaloSpike")

    # 4 Floating Orbiting Starlight-Cyan Star Prisms around the outer halo!
    for a_deg, rad, dist_x in [(36, 0.66, 0.04), (144, 0.66, 0.04), (218, 0.63, -0.02), (322, 0.63, -0.02)]:
        a = radians(a_deg)
        pos = halo_c + (m_halo @ Vector((cos(a) * rad, sin(a) * rad, dist_x)))
        add_prism(pos, 0.046, 0.046, 0.088, glow2, rot=(radians(15), radians(-10), a), sides=4, name="OrbitStarPrism")
        add_torus(pos, 0.068, 0.008, trim, rot=(radians(72), radians(20), a), major_segs=10, minor_segs=4, name="StarCage")

    # 4. Head, Porcelain Celestial Half-Mask & Elaborate Winged Crescent Sun-Crown (Z = 1.04..1.88)
    add_duck_head(
        cx=0.05,
        cz=1.22,
        head_rx=0.22,
        head_ry=0.21,
        head_rz=0.215,
        down_mat=down,
        bill_mat=bill,
        bill_len=0.26,
        bill_w=0.115,
        bill_z_off=-0.065,
        bill_thick=0.036,
        cheek_puff=0.92,
        segs=10,
    )
    # Sculpted Porcelain Celestial Half-Mask with sleek V-brow dip + dark royal eye cutouts for high contrast!
    mask_rows = []
    for z_m, x_m, rx_m, ry_m, dip in [
        (1.205, 0.085, 0.215, 0.215, -0.032),
        (1.260, 0.082, 0.236, 0.232, -0.012),
        (1.330, 0.070, 0.222, 0.218, 0.012),
        (1.375, 0.055, 0.180, 0.178, 0.006),
    ]:
        row = []
        for i in range(10):
            a = i * tau / 10
            ca, sa = cos(a), sin(a)
            z_v = z_m + dip * max(0.0, ca) ** 2
            row.append((x_m + rx_m * ca, ry_m * sa, z_v))
        mask_rows.append(row)
    add_loft(mask_rows, accent, bands={0: trim, 2: trim}, smooth=False, name="PorcelainMask")

    # Dark royal-indigo eye sockets behind blazing fiery-gold eyes so they POP unmistakably!
    for s in (-1, 1):
        add_prism(
            (0.295, s * 0.095, 1.255),
            0.024,
            0.062,
            0.038,
            cloth,
            rot=(s * radians(12), 0.0, s * radians(26)),
            sides=4,
            name="SolarEyeSocket",
        )
        add_prism(
            (0.312, s * 0.098, 1.256),
            0.020,
            0.044,
            0.022,
            light,
            rot=(s * radians(12), 0.0, s * radians(26)),
            sides=4,
            name="SolarEye",
        )
    add_prism((0.315, 0.0, 1.335), 0.024, 0.032, 0.056, light, sides=4, name="ForeheadSun")

    # Elaborate Winged Crescent Sun-Crown + Floating Crown Star Orb (Z -> 1.86 m!)
    add_torus((0.06, 0.0, 1.39), 0.215, 0.024, trim, rot=(0.0, radians(-8), 0.0), major_segs=14, minor_segs=5, name="CrownCirclet")
    for s in (-1, 1):
        # Sweeping crescent gold horns arching skyward around the floating crown orb
        add_tube(
            [
                (0.16, s * 0.14, 1.40),
                (0.15, s * 0.25, 1.54),
                (0.11, s * 0.27, 1.72),
                (0.08, s * 0.15, 1.84),
            ],
            [0.028, 0.026, 0.020, 0.006],
            trim,
            segs=6,
            name="SunCrownCrescent",
        )
        # Side celestial crown wings fanning outward
        add_ribbon(
            [
                (0.06, s * 0.20, 1.41),
                (0.01, s * 0.34, 1.50),
                (-0.05, s * 0.44, 1.62),
            ],
            [0.09, 0.11, 0.03],
            [0.022, 0.018, 0.010],
            trim,
            normal_hint=(1.0, 0.0, 0.0),
            bands={1: light},
            tip_point=True,
            name="CrownWing",
        )
    # Floating Blazing Solar Orb cradled inside the crescent crown!
    add_prism((0.12, 0.0, 1.68), 0.068, 0.068, 0.078, light, sides=6, name="CrownSunOrb")

    return _export_hero("PyreSeer", required_extra=["M_PyreSeerAccent", "M_PyreSeerGlow2"])


# ---------------------------------------------------------------------------
# HERO 4: SM_DuckHero_UmbraBlade — VEX (Spectral Shadow-Oni Scythe-Reaper Duck)
# ---------------------------------------------------------------------------

def build_umbrablade():
    clear_scene()
    plate = make_mat("UmbraBladePlate", "1b1526", metal=0.68, rough=0.28)
    trim = make_mat("UmbraBladeTrim", "d8d0e8", metal=0.42, rough=0.32)
    down = make_mat("UmbraBladeDown", "c8bfd9", metal=0.0, rough=0.56)
    light = make_mat("UmbraBladeLight", "c818ff", metal=0.05, rough=0.14, glow=2.6)
    cloth = make_mat("UmbraBladeCloth", "26183b", metal=0.04, rough=0.64)
    bill = make_mat("PortraitBill", "eb8e2a", metal=0.02, rough=0.32)
    leather = make_mat("PortraitLeather", "171320", metal=0.08, rough=0.42)

    # 1. Lean Predatory Forward-Leaning Wrapped Torso & Jagged Waist Shroud (Z = 0.24..0.98)
    add_shell(
        [
            (0.30, -0.02, 0.16, 0.18),
            (0.42, -0.01, 0.20, 0.22),
            (0.54, 0.01, 0.22, 0.24),
            (0.70, 0.04, 0.25, 0.29),
            (0.86, 0.06, 0.24, 0.28),
            (0.96, 0.08, 0.16, 0.18),
        ],
        plate,
        bands={0: cloth, 2: leather, 4: cloth},
        count=8,
        smooth=False,
        name="WraithTorso",
    )
    # Crisscross shadow-wrappings + blazing neon-magenta sternum rune slashes
    for s in (-1, 1):
        add_tube(
            [(0.24, s * 0.16, 0.86), (0.28, 0.0, 0.72), (0.24, -s * 0.16, 0.56)],
            [0.018, 0.020, 0.018],
            cloth,
            segs=5,
            name="ChestWrap",
        )
    add_prism((0.28, 0.0, 0.72), 0.026, 0.042, 0.115, light, sides=4, name="ChestVoidRune")

    # Jagged serrated waist-shroud plates hanging to Z = 0.24
    for a_deg in (0, 60, 120, 180, 240, 300):
        a = radians(a_deg)
        ca, sa = cos(a), sin(a)
        add_ribbon(
            [
                (0.01 + 0.21 * ca, 0.22 * sa, 0.52),
                (-0.01 + 0.26 * ca, 0.27 * sa, 0.38),
                (-0.04 + 0.30 * ca, 0.31 * sa, 0.245),
            ],
            [0.14, 0.11, 0.02],
            [0.024, 0.020, 0.012],
            plate if a_deg % 120 == 0 else cloth,
            normal_hint=(ca, sa, 0.2),
            bands={1: light if a_deg in (0, 180) else cloth},
            tip_point=True,
            name="WaistTatter",
        )

    # 2. ASYMMETRIC SPIKED BONE-WHITE SHOULDER GUARD (+Y Left) vs Sleek Obsidian Blade-Pauldron (-Y Right)
    # Layered predatory bone-silver oni pauldron on Left (+Y) with sweeping curved tier plates!
    add_ribbon(
        [(0.05, 0.25, 0.90), (0.04, 0.39, 0.87), (0.01, 0.50, 0.76)],
        [0.26, 0.28, 0.10],
        [0.055, 0.046, 0.020],
        trim,
        normal_hint=(0.0, 0.35, 1.0),
        bands={1: plate},
        tip_point=True,
        name="BonePauldronTier1",
    )
    add_ribbon(
        [(0.04, 0.28, 0.95), (0.02, 0.42, 0.94), (-0.01, 0.52, 0.85)],
        [0.20, 0.22, 0.08],
        [0.042, 0.034, 0.016],
        trim,
        normal_hint=(0.0, 0.4, 1.0),
        tip_point=True,
        name="BonePauldronTier2",
    )
    # 3 curved bone spikes bursting from the Left shoulder guard!
    for sx, sz_end, sy_end in [(0.09, 1.10, 0.52), (0.00, 1.15, 0.56), (-0.09, 1.08, 0.51)]:
        add_cyl((sx, 0.40, 0.91), (sx - 0.04, sy_end, sz_end), 0.030, 0.005, trim, segs=5, name="ShoulderBoneSpike")
    add_prism((0.16, 0.40, 0.86), 0.022, 0.028, 0.068, light, rot=(radians(-22), 0, 0), sides=4, name="ShoulderRuneL")

    # Sleek razor-angled dark obsidian pauldron on Right (-Y, clean for scythe arm!)
    add_ribbon(
        [(0.06, -0.24, 0.88), (0.04, -0.36, 0.84), (0.00, -0.45, 0.74)],
        [0.24, 0.22, 0.06],
        [0.038, 0.028, 0.014],
        plate,
        normal_hint=(0.0, -0.4, 1.0),
        bands={1: trim},
        tip_point=True,
        name="SleekPauldronR",
    )

    # 3. FLOATING TWIN CRESCENT PHANTOM DAGGERS + JAGGED BILLOWING SHADOW-RIBBONS (Unmistakable Back Silhouette!)
    for s in (-1, 1):
        # Floating Crescent Phantom Dagger hovering behind each shoulder in an aggressive V-fan!
        base = Vector((-0.26, s * 0.34, 1.02))
        mid = Vector((-0.34, s * 0.50, 1.28))
        tip = Vector((-0.28, s * 0.62, 1.56))
        # Obsidian hilt & bone-silver crossguard
        add_cyl(base + Vector((0.03, -s * 0.06, -0.14)), base, 0.018, 0.022, plate, segs=5, name="FloatDaggerHilt")
        add_box(base, (0.04, 0.14, 0.035), trim, rot=(s * radians(28), 0.0, s * radians(-18)), bevel=0.005, name="FloatDaggerGuard")
        # Curved crescent obsidian spine + blazing neon-magenta phantom cutting blade!
        add_ribbon(
            [base, mid, tip],
            [0.09, 0.13, 0.02],
            [0.024, 0.020, 0.010],
            plate,
            normal_hint=(0.85, -s * 0.45, 0.1),
            bands={0: plate, 1: light},
            tip_point=True,
            name="FloatPhantomDagger",
        )
        # Inner neon-magenta glowing energy edge hugging the crescent curve
        add_ribbon(
            [base + Vector((0.04, -s * 0.02, 0.04)), mid + Vector((0.06, -s * 0.04, 0.02)), tip + Vector((0.04, -s * 0.02, -0.02))],
            [0.045, 0.065, 0.015],
            [0.014, 0.012, 0.008],
            light,
            normal_hint=(0.85, -s * 0.45, 0.1),
            tip_point=True,
            name="DaggerEnergyEdge",
        )

    # 3 Jagged Billowing Spectral Shadow-Ribbons streaming back from collar/back!
    ribbon_specs = [
        (
            [(-0.14, 0.0, 0.94), (-0.34, 0.03, 0.80), (-0.52, -0.04, 0.62), (-0.64, 0.02, 0.44)],
            [0.16, 0.22, 0.18, 0.04],
        ),
        (
            [(-0.14, 0.16, 0.90), (-0.30, 0.28, 0.72), (-0.46, 0.38, 0.52), (-0.56, 0.44, 0.34)],
            [0.13, 0.17, 0.13, 0.03],
        ),
        (
            [(-0.14, -0.16, 0.90), (-0.30, -0.26, 0.74), (-0.46, -0.34, 0.56), (-0.55, -0.38, 0.38)],
            [0.13, 0.17, 0.13, 0.03],
        ),
    ]
    for pts_r, ws_r in ribbon_specs:
        add_ribbon(
            pts_r,
            ws_r,
            [0.026, 0.022, 0.018, 0.010],
            cloth,
            normal_hint=(0.55, 0.0, 0.82),
            bands={2: light},
            tip_point=True,
            name="ShadowRibbon",
        )

    # 4. Head, Tattered Pointed Hood, Sharp Horned Oni/Crow Half-Mask & Neon-Magenta Slit Eyes
    add_duck_head(
        cx=0.12,
        cz=1.15,
        head_rx=0.22,
        head_ry=0.21,
        head_rz=0.21,
        down_mat=down,
        bill_mat=bill,
        bill_len=0.27,
        bill_w=0.112,
        bill_z_off=-0.068,
        bill_thick=0.036,
        cheek_puff=0.90,
        segs=9,
    )
    # Shadowed jaw-scarf wrap under the bill
    add_shell(
        [(0.95, 0.10, 0.22, 0.22), (1.03, 0.11, 0.24, 0.24), (1.08, 0.10, 0.22, 0.22)],
        leather,
        count=9,
        smooth=False,
        name="JawScarf",
    )
    # Sharp Tattered Hooded Cowl pulled over head & sweeping to a jagged point behind!
    hood_rows = []
    for x, z, ry, rz, sweep in [
        (-0.42, 1.32, 0.025, 0.025, 0.0),
        (-0.24, 1.24, 0.19, 0.20, 0.0),
        (-0.04, 1.18, 0.28, 0.28, 0.02),
        (0.14, 1.17, 0.30, 0.30, 0.09),
        (0.24, 1.17, 0.28, 0.28, 0.14),
        (0.22, 1.17, 0.25, 0.25, 0.13),
        (0.02, 1.16, 0.22, 0.22, 0.04),
    ]:
        hood_rows.append([(x + sweep * sin(a), ry * cos(a), z + rz * sin(a)) for a in (i * tau / 10 for i in range(10))])
    add_loft(hood_rows, cloth, bands={3: plate, 4: plate}, smooth=False, name="TatteredHood")

    # Sharp Bone-Silver Oni/Crow Half-Mask with sculpted fierce V-brow & pointed crow beak-bridge!
    oni_rows = []
    for z_o, x_o, rx_o, ry_o, v_dip in [
        (1.135, 0.155, 0.205, 0.210, -0.045),
        (1.200, 0.162, 0.228, 0.225, -0.022),
        (1.275, 0.145, 0.215, 0.212, 0.018),
        (1.330, 0.125, 0.165, 0.165, 0.010),
    ]:
        row = []
        for i in range(8):
            a = i * tau / 8
            ca, sa = cos(a), sin(a)
            z_v = z_o + v_dip * max(0.0, ca) ** 2
            row.append((x_o + rx_o * ca, ry_o * sa, z_v))
        oni_rows.append(row)
    add_loft(oni_rows, trim, bands={2: plate}, smooth=False, name="OniMask")
    # Central sharp crow-bridge nose crest on mask
    add_box((0.365, 0.0, 1.20), (0.095, 0.052, 0.14), trim, rot=(0.0, radians(22), 0.0), bevel=0.006, taper_top=(0.5, 0.5), name="MaskBeakCrest")

    # Fierce Dark-Socketed Slanted Glowing Neon-Magenta Oni Slit Eyes!
    for s in (-1, 1):
        add_prism(
            (0.352, s * 0.094, 1.196),
            0.024,
            0.068,
            0.036,
            leather,
            rot=(s * radians(22), 0.0, s * radians(28)),
            sides=4,
            name="OniEyeSocket",
        )
        add_prism(
            (0.368, s * 0.096, 1.198),
            0.020,
            0.052,
            0.019,
            light,
            rot=(s * radians(22), 0.0, s * radians(28)),
            sides=4,
            name="OniSlitEye",
        )
        # Sharp Twin Swept Oni Horns bursting upward through the hood (Z -> 1.72 m!)
        add_tube(
            [
                (0.22, s * 0.12, 1.32),
                (0.24, s * 0.21, 1.46),
                (0.18, s * 0.28, 1.60),
                (0.08, s * 0.30, 1.72),
            ],
            [0.044, 0.036, 0.024, 0.006],
            trim,
            segs=6,
            bands={1: plate, 2: plate},
            name="OniHorn",
        )
        # Glowing magenta rune band near base of each horn
        add_torus((0.23, s * 0.17, 1.40), 0.042, 0.011, light, rot=(s * radians(-30), radians(15), 0.0), major_segs=8, minor_segs=4, name="HornRuneRing")

    return _export_hero("UmbraBlade")


# ---------------------------------------------------------------------------
# HERO 5: SM_DuckHero_VerdantWarden — BRAMBLE (Bio-Alchemist Fungal Beast Duck)
# ---------------------------------------------------------------------------

def build_verdantwarden():
    clear_scene()
    plate = make_mat("VerdantWardenPlate", "2c4d30", metal=0.08, rough=0.68)
    trim = make_mat("VerdantWardenTrim", "c89638", metal=0.84, rough=0.30)
    accent = make_mat("VerdantWardenAccent", "5c3e26", metal=0.04, rough=0.78)
    down = make_mat("VerdantWardenDown", "dbe6b8", metal=0.0, rough=0.56)
    light = make_mat("VerdantWardenLight", "18f058", metal=0.05, rough=0.14, glow=2.4)
    cloth = make_mat("VerdantWardenCloth", "1e5e46", metal=0.04, rough=0.58)
    bill = make_mat("PortraitBill", "eb8e2a", metal=0.02, rough=0.32)
    leather = make_mat("PortraitLeather", "171320", metal=0.08, rough=0.42)

    # 1. Stocky Rugged Living Moss-Bark Beast Torso & Root-Girdle (Z = 0.23..0.96)
    add_shell(
        [
            (0.23, -0.02, 0.24, 0.26),
            (0.35, -0.02, 0.34, 0.33),
            (0.47, -0.01, 0.36, 0.35),
            (0.64, 0.02, 0.37, 0.38),
            (0.80, 0.04, 0.33, 0.35),
            (0.92, 0.05, 0.23, 0.24),
        ],
        plate,
        bands={0: accent, 1: leather, 3: plate},
        count=9,
        smooth=False,
        name="BarkTorso",
    )
    # Layered gnarled bark chest ribs & glowing bio-heart valve
    add_box((0.31, 0.0, 0.68), (0.14, 0.42, 0.22), accent, bevel=0.016, taper_top=(0.82, 0.90), name="BarkChestPlate")
    add_jewel(0.375, 0.0, 0.68, 0.085, trim, light, yaw=0.0, count=8, name="BioChestCore")
    # Crossed dark leather alchemy harness straps holding the back tank
    for s in (-1, 1):
        add_tube(
            [(0.30, s * 0.16, 0.86), (0.34, s * 0.18, 0.68), (0.28, s * 0.20, 0.46)],
            [0.022, 0.022, 0.022],
            leather,
            segs=5,
            name="TankHarnessFront",
        )
        # Hanging brass & glowing toxic-emerald belt vials on hips!
        add_cyl((0.12, s * 0.34, 0.32), (0.12, s * 0.34, 0.45), 0.036, 0.036, light, segs=7, name="HipVialGlow")
        add_cyl((0.12, s * 0.34, 0.44), (0.12, s * 0.34, 0.48), 0.042, 0.034, trim, segs=7, name="HipVialCap")
        add_cyl((0.12, s * 0.34, 0.29), (0.12, s * 0.34, 0.33), 0.040, 0.040, trim, segs=7, name="HipVialBase")

    # 2. Asymmetric Mossy Gnarled Bark Shoulder Pauldrons + Blooming Bioluminescent Spore Pods!
    # Left (+Y): Heavy gnarled mossy bark shoulder with 2 glowing spore pods sprouting from it!
    add_box(
        (0.00, 0.41, 0.82),
        (0.38, 0.24, 0.26),
        plate,
        rot=(radians(-18), radians(6), 0.0),
        bevel=0.020,
        taper_top=(0.85, 0.82),
        name="BarkPauldronL",
    )
    add_box((0.02, 0.44, 0.72), (0.36, 0.18, 0.09), accent, rot=(radians(-18), 0, 0), bevel=0.012, name="BarkRimL")
    for p0, p1, r_pod in [
        ((0.02, 0.42, 0.92), (0.04, 0.50, 1.07), 0.068),
        ((-0.09, 0.38, 0.90), (-0.14, 0.48, 1.02), 0.052),
    ]:
        add_cyl(p0, p1, 0.024, 0.030, cloth, segs=6, name="SporePodStem")
        add_prism(p1, r_pod, r_pod, r_pod * 1.15, light, sides=6, name="SporePodGlow")

    # Right (-Y): Rugged bark pauldron with tarnished brass alchemy manifold (clean for weapon arm!)
    add_box(
        (0.00, -0.39, 0.80),
        (0.32, 0.20, 0.22),
        plate,
        rot=(radians(18), 0.0, 0.0),
        bevel=0.018,
        name="BarkPauldronR",
    )
    add_cyl((0.02, -0.44, 0.84), (0.08, -0.50, 0.84), 0.044, 0.036, trim, segs=7, name="BrassManifoldR")

    # 3. PRESSURIZED GLASS & BRASS BIO-SPORE ALCHEMY TANK ON BACK (Iconic 3rd-Person Landmark!)
    tank_x = -0.40
    # Tall pressurized glowing emerald cylinder
    add_cyl((tank_x, 0.0, 0.46), (tank_x, 0.0, 1.02), 0.155, 0.155, light, segs=10, name="BioTankFluid")
    # Heavy tarnished brass end-caps, mid band & pressure valve on top
    add_cyl((tank_x, 0.0, 0.39), (tank_x, 0.0, 0.48), 0.182, 0.178, trim, segs=10, name="BioTankBotCap")
    add_cyl((tank_x, 0.0, 1.00), (tank_x, 0.0, 1.10), 0.178, 0.165, trim, segs=10, name="BioTankTopCap")
    add_cyl((tank_x, 0.0, 0.71), (tank_x, 0.0, 0.77), 0.170, 0.170, trim, segs=10, name="BioTankMidBand")
    add_cyl((tank_x, 0.0, 1.10), (tank_x, 0.0, 1.18), 0.055, 0.045, accent, segs=7, name="TankValveStem")
    add_torus((tank_x, 0.0, 1.18), 0.085, 0.016, trim, major_segs=10, minor_segs=4, name="TankValveWheel")
    # 4 vertical brass protective cage bars around the glowing glass tank
    for i in range(4):
        a = i * tau / 4.0 + pi / 4.0
        bx = tank_x + 0.165 * cos(a)
        by = 0.165 * sin(a)
        add_cyl((bx, by, 0.46), (bx, by, 1.02), 0.018, 0.018, accent, segs=5, name="TankCageBar")

    # Twin curved tarnished-brass alchemy feeder pipes arcing over both shoulders into the manifolds!
    for s in (-1, 1):
        add_tube(
            [
                (tank_x + 0.04, s * 0.11, 1.06),
                (-0.32, s * 0.26, 1.16),
                (-0.14, s * 0.36, 1.08),
                (-0.02, s * 0.38, 0.90),
            ],
            [0.026, 0.024, 0.024, 0.026],
            trim,
            segs=6,
            bands={1: light},
            name="BrassAlchemyPipe",
        )

    # 4. Stocky Duck Head, Mossy Bark Brow-Plates, Fierce Emerald Eyes, GIANT SPOTTED MUSHROOM CAP & THORNY ANTLERS!
    add_duck_head(
        cx=0.10,
        cz=1.08,
        head_rx=0.24,
        head_ry=0.235,
        head_rz=0.22,
        down_mat=down,
        bill_mat=bill,
        bill_len=0.28,
        bill_w=0.148,
        bill_z_off=-0.062,
        bill_thick=0.046,
        cheek_puff=1.06,
        segs=10,
    )
    # Fierce Glowing Acid-Emerald Eyes tucked beneath heavy fierce overhanging mossy bark brow-plates!
    for s in (-1, 1):
        add_jewel(0.32, s * 0.105, 1.11, 0.054, leather, light, yaw=s * radians(24), count=7, name="FungalEye")
        add_box(
            (0.32, s * 0.115, 1.182),
            (0.11, 0.155, 0.054),
            plate,
            rot=(s * radians(18), radians(10), s * radians(22)),
            bevel=0.010,
            name="MossyBrowPlate",
        )

    # GIANT WIDE TILTED SPOTTED BIOLUMINESCENT MUSHROOM CAP (Z = 1.22..1.66, wildest silhouette in the game!!)
    cap_pivot = Vector((0.04, 0.02, 1.27))
    cap_rot = Euler((radians(-8.5), radians(-6.0), radians(4.0)), "XYZ").to_matrix()

    def _cap_pt(x, y, z):
        return cap_pivot + (cap_rot @ Vector((x, y, z)))

    cap_segs = 14
    cap_rows = []
    # Inner gill cone -> wide wavy mushroom rim -> plump bulbous dome top
    for rad_x, rad_y, z_c, wave in [
        (0.22, 0.22, -0.02, 0.00),
        (0.44, 0.48, 0.01, 0.022),
        (0.51, 0.56, 0.08, 0.032),
        (0.45, 0.50, 0.21, 0.018),
        (0.31, 0.34, 0.33, 0.008),
        (0.11, 0.12, 0.39, 0.000),
    ]:
        row = []
        for i in range(cap_segs):
            a = i * tau / cap_segs
            ca, sa = cos(a), sin(a)
            # Organic scalloped mushroom edge waviness
            w_z = wave * sin(a * 5.0 + 0.6)
            w_r = 1.0 + 0.06 * cos(a * 3.0 - 0.4)
            row.append(_cap_pt(rad_x * w_r * ca, rad_y * w_r * sa, z_c + w_z))
        cap_rows.append(row)
    add_loft(cap_rows, cloth, bands={0: down, "start": down}, smooth=False, name="GiantMushroomCap")

    # 12 Raised Glowing Bioluminescent Acid-Emerald Mushroom Spots PROTRUDING proudly on outer dome surface!
    # Placed parametrically by (angle_deg, elevation_t in [0.22..0.88], radius) right outside the dome profile!
    spot_params = [
        (18, 0.36, 0.072),
        (-28, 0.34, 0.064),
        (68, 0.38, 0.066),
        (-74, 0.36, 0.062),
        (122, 0.36, 0.070),
        (-128, 0.38, 0.066),
        (168, 0.34, 0.068),
        (42, 0.68, 0.060),
        (-48, 0.66, 0.058),
        (145, 0.68, 0.064),
        (-142, 0.66, 0.056),
        (8, 0.88, 0.058),
    ]
    for a_deg, elev, sr in spot_params:
        a = radians(a_deg)
        ca, sa = cos(a), sin(a)
        # Interpolate outer cap radius & height smoothly along dome curve (elev=0 rim -> elev=1 crown)
        rx_d = 0.51 * cos(elev * pi * 0.46)
        ry_d = 0.56 * cos(elev * pi * 0.46)
        z_d = 0.08 + 0.31 * sin(elev * pi * 0.5)
        w_r = 1.0 + 0.06 * cos(a * 3.0 - 0.4)
        # Push slightly outward (+0.025m) so every glowing mushroom spot pops cleanly above the cap surface!
        px = rx_d * w_r * ca + 0.028 * ca
        py = ry_d * w_r * sa + 0.028 * sa
        pz = z_d + 0.022
        p_s = _cap_pt(px, py, pz)
        # Orient spot dome outward along cap surface normal
        nrm = (cap_rot @ Vector((ca * 0.85, sa * 0.85, 0.55 + elev * 0.8))).normalized()
        rot_q = nrm.to_track_quat("Z", "X").to_euler()
        add_prism(p_s, sr, sr, sr * 0.62, light, rot=rot_q, sides=6, name="MushroomSpot")

    # ASYMMETRICAL GNARLED THORNY BRANCH-ANTLERS bursting outward & upward (Z -> 1.88 m, Y -> +-0.72 m!)
    # Left antler (+Y): tall forked gnarled bough
    antler_l_main = [
        _cap_pt(0.02, 0.24, 0.18),
        _cap_pt(-0.02, 0.42, 0.30),
        _cap_pt(-0.07, 0.56, 0.44),
        _cap_pt(-0.04, 0.62, 0.56),
    ]
    add_tube(antler_l_main, [0.044, 0.034, 0.022, 0.008], accent, segs=5, name="AntlerLMain")
    add_tube(
        [antler_l_main[1], _cap_pt(0.11, 0.54, 0.44), _cap_pt(0.16, 0.59, 0.52)],
        [0.026, 0.018, 0.006],
        accent,
        segs=5,
        name="AntlerLFork1",
    )
    add_tube(
        [antler_l_main[2], _cap_pt(-0.14, 0.66, 0.50)],
        [0.020, 0.006],
        accent,
        segs=5,
        name="AntlerLFork2",
    )
    add_prism(antler_l_main[-1], 0.036, 0.036, 0.046, light, sides=5, name="AntlerBudL1")

    # Right antler (-Y): wider crooked asymmetric thorny bough with lower sweeping fork!
    antler_r_main = [
        _cap_pt(0.04, -0.26, 0.16),
        _cap_pt(0.00, -0.46, 0.25),
        _cap_pt(-0.07, -0.62, 0.38),
        _cap_pt(-0.11, -0.68, 0.50),
    ]
    add_tube(antler_r_main, [0.046, 0.034, 0.022, 0.008], accent, segs=5, name="AntlerRMain")
    add_tube(
        [antler_r_main[1], _cap_pt(0.13, -0.56, 0.40), _cap_pt(0.18, -0.60, 0.52)],
        [0.028, 0.018, 0.006],
        accent,
        segs=5,
        name="AntlerRFork1",
    )
    add_tube(
        [antler_r_main[2], _cap_pt(-0.04, -0.54, 0.53)],
        [0.020, 0.006],
        accent,
        segs=5,
        name="AntlerRFork2",
    )
    add_prism(_cap_pt(0.18, -0.60, 0.52), 0.036, 0.036, 0.046, light, sides=5, name="AntlerBudR1")

    return _export_hero("VerdantWarden", required_extra=["M_VerdantWardenAccent"])


# ---------------------------------------------------------------------------
# Join, UV Unwrap, Contract Validation & GLB Export
# ---------------------------------------------------------------------------

def _export_hero(hero, required_extra=None):
    asset_name = f"SM_DuckHero_{hero}"
    bpy.ops.object.select_all(action="DESELECT")
    for p in PARTS:
        p.select_set(True)
    bpy.context.view_layer.objects.active = PARTS[0]
    if len(PARTS) > 1:
        bpy.ops.object.join()

    obj = bpy.context.active_object
    obj.name = asset_name
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)

    # Smart UV unwrap
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.uv.smart_project(angle_limit=radians(66.0), island_margin=0.015)
    bpy.ops.object.mode_set(mode="OBJECT")

    # Metrics & strict contract checks
    tris = sum(max(0, len(p.vertices) - 2) for p in obj.data.polygons)
    xs = [v.co.x for v in obj.data.vertices]
    ys = [v.co.y for v in obj.data.vertices]
    zs = [v.co.z for v in obj.data.vertices]
    bmin = (min(xs), min(ys), min(zs))
    bmax = (max(xs), max(ys), max(zs))
    dims = (bmax[0] - bmin[0], bmax[1] - bmin[1], bmax[2] - bmin[2])
    mats = [m.name for m in obj.data.materials if m is not None]

    # Check required material slots
    required = [
        f"M_{hero}Plate",
        f"M_{hero}Trim",
        f"M_{hero}Down",
        f"M_{hero}Light",
        f"M_{hero}Cloth",
        "M_PortraitBill",
        "M_PortraitLeather",
    ] + list(required_extra or [])
    missing = [m for m in required if m not in mats]
    if missing:
        raise RuntimeError(f"{asset_name} missing required material slots: {missing} (has {mats})")
    for m in mats:
        if m not in PALETTE:
            raise RuntimeError(f"{asset_name} material {m} missing from PALETTE")

    # Export GLB (Z-up -> glTF Y-up)
    out_path = OUT_DIR / f"{asset_name}.glb"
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
        f"[HERO EXPORT] {asset_name}.glb | {tris:4d} tris | {size_kb:6.1f} KB | "
        f"dims=({dims[0]:.2f}, {dims[1]:.2f}, {dims[2]:.2f})m | "
        f"X=[{bmin[0]:.2f},{bmax[0]:.2f}] Y=[{bmin[1]:.2f},{bmax[1]:.2f}] Z=[{bmin[2]:.2f},{bmax[2]:.2f}] | "
        f"mats={mats}"
    )

    # Strict silhouette, tri budget & UE import_hero_bodies.py bounds verification
    if not (1000 <= tris <= 2800):
        raise RuntimeError(f"{asset_name} tri count {tris} outside target [1000, 2800]")
    if not (0.16 <= bmin[2] <= 0.36 and 1.40 <= bmax[2] <= 1.98):
        raise RuntimeError(f"{asset_name} Z bounds [{bmin[2]:.3f}, {bmax[2]:.3f}] outside contract")
    if not (0.48 < dims[0] < 1.56 and 0.48 < dims[1] < 1.76 and bmin[1] < 0.0 < bmax[1]):
        raise RuntimeError(f"{asset_name} XY bounds dims={dims} Y=[{bmin[1]:.2f},{bmax[1]:.2f}] outside import_hero_bodies.py limits")

    return {
        "hero": hero,
        "name": asset_name,
        "path": str(out_path),
        "tris": tris,
        "size_kb": round(size_kb, 1),
        "bmin": [round(v, 3) for v in bmin],
        "bmax": [round(v, 3) for v in bmax],
        "dims": [round(v, 3) for v in dims],
        "materials": mats,
    }


def build_all():
    builders = [
        build_aegis,
        build_strider,
        build_pyreseer,
        build_umbrablade,
        build_verdantwarden,
    ]
    report = [fn() for fn in builders]
    palette_path = OUT_DIR / "hero_palette.json"
    palette_path.write_text(json.dumps(PALETTE, indent=2) + "\n")
    print(f"[HERO PALETTE] Wrote {len(PALETTE)} material specs to {palette_path}")
    return report


if __name__ == "__main__":
    build_all()
