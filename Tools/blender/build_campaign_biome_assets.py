"""Headless Blender 4.2 generator for Duck's 20 campaign biome & unique boss GLBs.

Run in a fresh Blender process:
    /home/gilad/.local/bin/blender --background --factory-startup --python Tools/blender/build_campaign_biome_assets.py
Optional visual preview contact renders (saved to /tmp/duck_campaign_previews/):
    /home/gilad/.local/bin/blender --background --factory-startup --python Tools/blender/build_campaign_biome_assets.py -- --preview

Conventions (Duck / UE 5.9):
  - Units: meters (glTF imports as 1 m = 100 UU).
  - Axes: +X forward, Z-up. glTF maps Blender +Y -> UE -Y (Left) and Blender -Y -> UE +Y (Right).
  - Grounded props, archways, and boss bodies: lowest vertex at Z = 0, centered on X/Y.
  - Articulated attachments (Rook shields, Malcor wings): pivoted at mount origin (0, 0, 0).
  - Stylized faceted flat-shaded low-poly craftsmanship with chamfered bevels and smart_project UVs.
"""

import math
import os
import random
import sys
from pathlib import Path

import bmesh
import bpy
from mathutils import Euler, Matrix, Vector

PI = math.pi
TAU = math.tau

PROJECT_ROOT = Path(__file__).resolve().parents[2]
OUT_DIR = PROJECT_ROOT / "AssetsStaging" / "Meshes"
OUT_DIR.mkdir(parents=True, exist_ok=True)


# ============================================================================
# Semantic Material Palette (exact M_* slot names)
# ============================================================================

MATERIAL_DEFS = {
    # Frost / Glacier Biome
    "M_FrostStone": dict(rgba=(0.25, 0.30, 0.38, 1.0), rough=0.82, metal=0.05),
    "M_FrostIce": dict(rgba=(0.34, 0.76, 0.96, 1.0), rough=0.18, metal=0.05, coat=0.68, spec=0.78),
    "M_FrostSnow": dict(rgba=(0.86, 0.91, 0.97, 1.0), rough=0.78, metal=0.0),
    "M_FrostGlow": dict(rgba=(0.38, 0.92, 1.00, 1.0), rough=0.14, emit=(0.28, 0.88, 1.00, 1.0), emit_str=4.6),
    "M_FrostBark": dict(rgba=(0.15, 0.11, 0.09, 1.0), rough=0.88, metal=0.0),
    "M_FrostPine": dict(rgba=(0.055, 0.19, 0.145, 1.0), rough=0.76, metal=0.0),
    # Moon / Lunar Observatory Biome
    "M_MoonSlate": dict(rgba=(0.13, 0.145, 0.22, 1.0), rough=0.76, metal=0.08),
    "M_MoonTrim": dict(rgba=(0.60, 0.64, 0.74, 1.0), rough=0.36, metal=0.58),
    "M_MoonGlow": dict(rgba=(0.70, 0.36, 1.00, 1.0), rough=0.14, emit=(0.66, 0.28, 1.00, 1.0), emit_str=4.8),
    # Crag / Caldera Volcanic Biome
    "M_CragRock": dict(rgba=(0.16, 0.145, 0.155, 1.0), rough=0.86, metal=0.04),
    "M_CragTop": dict(rgba=(0.35, 0.31, 0.28, 1.0), rough=0.82, metal=0.0),
    "M_CalderaBasalt": dict(rgba=(0.105, 0.095, 0.105, 1.0), rough=0.82, metal=0.06),
    "M_CalderaObsidian": dict(rgba=(0.042, 0.038, 0.058, 1.0), rough=0.22, metal=0.22, coat=0.72, spec=0.80),
    "M_CalderaLava": dict(rgba=(1.00, 0.32, 0.04, 1.0), rough=0.15, emit=(1.00, 0.26, 0.02, 1.0), emit_str=5.2),
    # Obsidian Spire / Crow King Biome
    "M_SpireObsidian": dict(rgba=(0.055, 0.05, 0.078, 1.0), rough=0.28, metal=0.24, coat=0.55),
    "M_SpirePlum": dict(rgba=(0.28, 0.06, 0.25, 1.0), rough=0.68, metal=0.04),
    "M_SpireGold": dict(rgba=(0.86, 0.60, 0.16, 1.0), rough=0.26, metal=0.88),
    "M_SpireGlow": dict(rgba=(1.00, 0.64, 0.18, 1.0), rough=0.14, emit=(1.00, 0.56, 0.12, 1.0), emit_str=4.8),
    # Glacier Rook Boss
    "M_RookArmor": dict(rgba=(0.16, 0.22, 0.31, 1.0), rough=0.36, metal=0.72),
    "M_RookIce": dict(rgba=(0.36, 0.80, 0.98, 1.0), rough=0.16, metal=0.05, coat=0.72, spec=0.82),
    "M_RookGold": dict(rgba=(0.85, 0.62, 0.20, 1.0), rough=0.26, metal=0.86),
    # Malcor Boss
    "M_MalcorObsidian": dict(rgba=(0.048, 0.044, 0.072, 1.0), rough=0.24, metal=0.34, coat=0.62),
    "M_MalcorGold": dict(rgba=(0.90, 0.64, 0.16, 1.0), rough=0.22, metal=0.90),
    "M_MalcorPlum": dict(rgba=(0.25, 0.05, 0.23, 1.0), rough=0.70, metal=0.04),
    # Shared Boss Core
    "M_BossCore": dict(rgba=(0.22, 0.90, 1.00, 1.0), rough=0.12, emit=(0.18, 0.88, 1.00, 1.0), emit_str=5.4),
}


def make_material(name):
    cfg = MATERIAL_DEFS[name]
    mat = bpy.data.materials.get(name)
    if mat is None:
        mat = bpy.data.materials.new(name=name)
    mat.use_nodes = True
    mat.diffuse_color = cfg["rgba"]
    bsdf = mat.node_tree.nodes.get("Principled BSDF")
    if bsdf:
        bsdf.inputs["Base Color"].default_value = cfg["rgba"]
        bsdf.inputs["Roughness"].default_value = cfg.get("rough", 0.6)
        bsdf.inputs["Metallic"].default_value = cfg.get("metal", 0.0)
        if "Specular IOR Level" in bsdf.inputs:
            bsdf.inputs["Specular IOR Level"].default_value = cfg.get("spec", 0.5)
        if cfg.get("coat", 0.0) > 0.0 and "Coat Weight" in bsdf.inputs:
            bsdf.inputs["Coat Weight"].default_value = cfg["coat"]
            if "Coat Roughness" in bsdf.inputs:
                bsdf.inputs["Coat Roughness"].default_value = 0.12
        if "emit" in cfg and "Emission Color" in bsdf.inputs:
            bsdf.inputs["Emission Color"].default_value = cfg["emit"]
            bsdf.inputs["Emission Strength"].default_value = cfg.get("emit_str", 4.0)
    return mat


# ============================================================================
# Faceted Low-Poly Stylized Geometry Builder
# ============================================================================

class MeshBuilder:
    """Direct bmesh builder for crisp, beveled, faceted stylized Duck geometry."""

    def __init__(self, name, slot_order):
        self.name = name
        self.slot_order = list(slot_order)
        self.slot_map = {s: i for i, s in enumerate(self.slot_order)}
        self.bm = bmesh.new()

    def _slot(self, mat_name):
        if mat_name not in self.slot_map:
            raise ValueError(f"{self.name}: unexpected material slot '{mat_name}' (allowed: {self.slot_order})")
        return self.slot_map[mat_name]

    def _finish_solid(self, faces, mat_idx):
        for f in faces:
            f.material_index = mat_idx
            f.smooth = False
        bmesh.ops.recalc_face_normals(self.bm, faces=faces)
        return faces

    def _xform_pts(self, pts, loc=(0, 0, 0), rot=(0, 0, 0)):
        rot_m = Euler(rot, "XYZ").to_matrix()
        offset = Vector(loc)
        return [offset + (rot_m @ Vector(p)) for p in pts]

    def loft(self, rings, mat, cap_start=True, cap_end=True, loop=False, mat_top=None, top_thresh=None):
        """Bridge rings of equal vertex count into a closed faceted solid."""
        m_idx = self._slot(mat)
        m_top = self._slot(mat_top) if mat_top else m_idx
        bm_rings = [[self.bm.verts.new(Vector(p)) for p in ring] for ring in rings]
        n_r = len(bm_rings)
        n_s = len(bm_rings[0])
        created = []
        seg_count = n_r if loop else n_r - 1
        for k in range(seg_count):
            r0 = bm_rings[k]
            r1 = bm_rings[(k + 1) % n_r]
            for i in range(n_s):
                ni = (i + 1) % n_s
                try:
                    created.append(self.bm.faces.new((r0[i], r0[ni], r1[ni], r1[i])))
                except ValueError:
                    pass
        if not loop:
            if cap_start and n_s >= 3:
                try:
                    created.append(self.bm.faces.new(list(reversed(bm_rings[0]))))
                except ValueError:
                    pass
            if cap_end and n_s >= 3:
                try:
                    created.append(self.bm.faces.new(bm_rings[-1]))
                except ValueError:
                    pass
        self._finish_solid(created, m_idx)
        if mat_top and top_thresh is not None:
            for f in created:
                f.normal_update()
                if f.normal.z >= top_thresh:
                    f.material_index = m_top
        return created

    def box(self, loc, size, mat, rot=(0, 0, 0), bevel=0.04, taper_top=(1.0, 1.0), slope_y=0.0, slope_x=0.0):
        """Chamfered faceted block centered at loc=(x,y,z) with full dimensions size=(sx,sy,sz)."""
        sx, sy, sz = size
        hx, hy, hz = sx * 0.5, sy * 0.5, sz * 0.5
        tx, ty = taper_top
        if bevel > 0.0:
            b = min(bevel, hx * 0.34, hy * 0.34, hz * 0.34)
            z_levels = [
                (-hz, 1.0, b),
                (-hz + b, 1.0, 0.0),
                (hz - b, 1.0, 0.0),
                (hz, 1.0, b),
            ]
            rings = []
            for z, _, inset in z_levels:
                t = (z + hz) / max(1e-6, sz)
                sc_x = 1.0 + (tx - 1.0) * t
                sc_y = 1.0 + (ty - 1.0) * t
                rx = max(1e-4, hx * sc_x - inset)
                ry = max(1e-4, hy * sc_y - inset)
                c = min(b, rx * 0.45, ry * 0.45) * (0.62 if inset > 0 else 1.0)
                local_ring = [
                    (rx, ry - c), (rx - c, ry),
                    (-rx + c, ry), (-rx, ry - c),
                    (-rx, -ry + c), (-rx + c, -ry),
                    (rx - c, -ry), (rx, -ry + c),
                ]
                ring_3d = [(px, py, z + slope_y * py * t + slope_x * px * t) for px, py in local_ring]
                rings.append(self._xform_pts(ring_3d, loc, rot))
            return self.loft(rings, mat)
        else:
            rings = []
            for z in (-hz, hz):
                t = (z + hz) / max(1e-6, sz)
                rx = hx * (1.0 + (tx - 1.0) * t)
                ry = hy * (1.0 + (ty - 1.0) * t)
                ring_3d = [
                    (rx, ry, z + slope_y * ry * t + slope_x * rx * t),
                    (-rx, ry, z + slope_y * ry * t - slope_x * rx * t),
                    (-rx, -ry, z - slope_y * ry * t - slope_x * rx * t),
                    (rx, -ry, z - slope_y * ry * t + slope_x * rx * t),
                ]
                rings.append(self._xform_pts(ring_3d, loc, rot))
            return self.loft(rings, mat)

    def prism(
        self,
        loc,
        r_bot,
        r_top,
        height,
        sides,
        mat,
        rot=(0, 0, 0),
        bevel=0.03,
        flute=0.0,
        twist=0.0,
        phase=0.0,
        scale_xy=(1.0, 1.0),
        slope_x=0.0,
        slope_y=0.0,
        mat_top=None,
        top_thresh=None,
    ):
        """Faceted polygonal prism/column/spire centered at loc along local Z."""
        hz = height * 0.5
        sx, sy = scale_xy
        b = min(bevel, height * 0.22, max(0.01, min(r_bot, r_top)) * 0.25) if bevel > 0.0 else 0.0
        if b > 1e-4 and r_top > 0.02 and r_bot > 0.02:
            levels = [
                (-hz, r_bot - b, 0.0),
                (-hz + b, r_bot, b / height),
                (hz - b, r_top, 1.0 - b / height),
                (hz, max(0.004, r_top - b), 1.0),
            ]
        else:
            levels = [(-hz, max(0.004, r_bot), 0.0), (hz, max(0.004, r_top), 1.0)]
        rings = []
        for z, rad, t in levels:
            ring = []
            for i in range(sides):
                ang = phase + TAU * i / sides + twist * t
                fm = 1.0 - flute * (i % 2) if flute != 0.0 else 1.0
                px = math.cos(ang) * rad * fm * sx
                py = math.sin(ang) * rad * fm * sy
                pz = z + (slope_x * px + slope_y * py) * t
                ring.append((px, py, pz))
            rings.append(self._xform_pts(ring, loc, rot))
        return self.loft(rings, mat, mat_top=mat_top, top_thresh=top_thresh)

    def profile_turn(self, loc, profile_zr, sides, mat, rot=(0, 0, 0), flute=0.0, phase=0.0, scale_xy=(1.0, 1.0)):
        """Lathe a list of (z, radius) pairs into a crisp faceted column/finial/torso."""
        sx, sy = scale_xy
        rings = []
        for z, rad in profile_zr:
            r = max(0.004, rad)
            ring = []
            for i in range(sides):
                ang = phase + TAU * i / sides
                fm = 1.0 - flute * (i % 2) if flute != 0.0 else 1.0
                ring.append((math.cos(ang) * r * fm * sx, math.sin(ang) * r * fm * sy, z))
            rings.append(self._xform_pts(ring, loc, rot))
        return self.loft(rings, mat)

    def crystal(self, base, axis, length, radius, sides, mat, mid_ratio=0.72, asym=0.14, seed=0):
        """Sharp asymmetric multi-faceted crystal shard sprouting from base along axis."""
        rng = random.Random(seed)
        d = Vector(axis).normalized()
        up_ref = Vector((1, 0, 0)) if abs(d.z) > 0.92 else Vector((0, 0, 1))
        u = d.cross(up_ref).normalized()
        v = d.cross(u).normalized()
        b_pt = Vector(base)
        rad_scales = [1.0 + rng.uniform(-asym, asym) for _ in range(sides)]
        z_jit = [rng.uniform(-0.07, 0.07) * length for _ in range(sides)]
        r_base = [b_pt + (u * math.cos(TAU * i / sides) + v * math.sin(TAU * i / sides)) * (radius * rad_scales[i] * 0.92) for i in range(sides)]
        r_low = [b_pt + d * (length * 0.14) + (u * math.cos(TAU * i / sides) + v * math.sin(TAU * i / sides)) * (radius * rad_scales[i] * 1.05) for i in range(sides)]
        r_mid = [b_pt + d * (length * mid_ratio + z_jit[i]) + (u * math.cos(TAU * i / sides) + v * math.sin(TAU * i / sides)) * (radius * rad_scales[i] * 0.78) for i in range(sides)]
        tip_off = (u * rng.uniform(-0.18, 0.18) + v * rng.uniform(-0.18, 0.18)) * radius
        tip = b_pt + d * length + tip_off
        r_tip = [tip + (u * math.cos(TAU * i / sides) + v * math.sin(TAU * i / sides)) * 0.008 for i in range(sides)]
        return self.loft([r_base, r_low, r_mid, r_tip], mat)

    def tube(self, pts, radii, sides, mat, cap_start=True, cap_end=True, squash=1.0, twist=0.0, flute=0.0, loop=False):
        """Parallel-transport faceted tube along a 3D spine."""
        vecs = [Vector(p) for p in pts]
        n = len(vecs)
        t0 = (vecs[1] - vecs[0]).normalized()
        u = Vector((0, 0, 1)) if abs(t0.z) < 0.9 else Vector((1, 0, 0))
        u = (u - t0 * u.dot(t0)).normalized()
        rings = []
        for idx, p in enumerate(vecs):
            if loop:
                t = (vecs[(idx + 1) % n] - vecs[(idx - 1) % n]).normalized()
            elif idx == 0:
                t = (vecs[1] - vecs[0]).normalized()
            elif idx == n - 1:
                t = (vecs[-1] - vecs[-2]).normalized()
            else:
                t = (vecs[idx + 1] - vecs[idx - 1]).normalized()
            v = t.cross(u)
            if v.length < 1e-6:
                alt = Vector((0, 1, 0)) if abs(t.y) < 0.9 else Vector((1, 0, 0))
                v = t.cross(alt)
            v.normalize()
            u = v.cross(t).normalized()
            rv = radii[idx]
            rx, ry = rv if isinstance(rv, (tuple, list)) else (rv, rv * squash)
            ring = []
            for s in range(sides):
                ang = TAU * s / sides + twist * (idx / max(1, n - 1))
                fm = 1.0 - flute * (s % 2) if flute != 0.0 else 1.0
                ring.append(p + u * (math.cos(ang) * rx * fm) + v * (math.sin(ang) * ry * fm))
            rings.append(ring)
        return self.loft(rings, mat, cap_start=cap_start, cap_end=cap_end, loop=loop)

    def blade(self, pts, widths, thicknesses, normal_hint, mat, edge_bias=0.30):
        """Diamond/hexagonal cross-section swept feather, fin, cape tail, or gothic blade."""
        vecs = [Vector(p) for p in pts]
        hint = Vector(normal_hint).normalized()
        n = len(vecs)
        rings = []
        for idx, p in enumerate(vecs):
            if idx == 0:
                t = (vecs[1] - vecs[0]).normalized()
            elif idx == n - 1:
                t = (vecs[-1] - vecs[-2]).normalized()
            else:
                t = (vecs[idx + 1] - vecs[idx - 1]).normalized()
            if abs(t.dot(hint)) > 0.94:
                alt = Vector((0, 0, 1)) if abs(t.z) < 0.9 else Vector((1, 0, 0))
                side = t.cross(alt).normalized()
            else:
                side = t.cross(hint).normalized()
            thick = side.cross(t).normalized()
            w = max(0.005, widths[idx])
            th = max(0.003, thicknesses[idx])
            wf = w * (0.5 + edge_bias)
            wb = w * (0.5 - edge_bias)
            rings.append([
                p + side * wf,
                p + side * (wf * 0.20) + thick * th,
                p - side * (wb * 0.55) + thick * (th * 0.72),
                p - side * wb,
                p - side * (wb * 0.55) - thick * (th * 0.72),
                p + side * (wf * 0.20) - thick * th,
            ])
        return self.loft(rings, mat)

    def jewel(self, loc, radii, mat, rot=(0, 0, 0), sides=6):
        """Faceted bipyramid diamond / rune / lantern crystal / glowing eye."""
        rx, ry, rz = radii
        mid = [(math.cos(TAU * i / sides) * rx, math.sin(TAU * i / sides) * ry, 0.0) for i in range(sides)]
        top = (0.0, 0.0, rz)
        bot = (0.0, 0.0, -rz)
        mid_w = self._xform_pts(mid, loc, rot)
        top_w, bot_w = self._xform_pts([top, bot], loc, rot)
        m_idx = self._slot(mat)
        vm = [self.bm.verts.new(p) for p in mid_w]
        vt = self.bm.verts.new(top_w)
        vb = self.bm.verts.new(bot_w)
        faces = []
        for i in range(sides):
            ni = (i + 1) % sides
            faces.append(self.bm.faces.new((vm[i], vm[ni], vt)))
            faces.append(self.bm.faces.new((vm[ni], vm[i], vb)))
        return self._finish_solid(faces, m_idx)

    def ring_arc(self, loc, major_r, minor_r, major_segs, minor_segs, mat, rot=(0, 0, 0), frac=1.0, start=0.0, scale=(1, 1, 1)):
        """Faceted ring or partial crescent arc centered at loc (ring lies in local XY plane)."""
        full = frac >= 0.999
        count = major_segs if full else major_segs + 1
        sx, sy, sz = scale
        pts = []
        rads = []
        for i in range(count):
            t = i / major_segs
            ang = start + TAU * frac * t
            pts.append((math.cos(ang) * major_r * sx, math.sin(ang) * major_r * sy, 0.0))
            if full:
                rads.append(minor_r * sz)
            else:
                taper = math.sin(PI * t) ** 0.55
                rads.append(max(0.012, minor_r * taper * sz))
        rot_m = Euler(rot, "XYZ").to_matrix()
        offset = Vector(loc)
        pts_w = [offset + (rot_m @ Vector(p)) for p in pts]
        return self.tube(pts_w, rads, minor_segs, mat, cap_start=not full, cap_end=not full, loop=full)

    def arch_span(
        self,
        half_y,
        z_spring,
        z_apex,
        x_depth,
        radial_thick,
        mat,
        steps=10,
        pointed=0.55,
        x_off=0.0,
        chamfer=0.04,
    ):
        """Symmetric pointed/corbeled arch spanning -half_y .. +half_y along Y, facing +X."""
        # Build each half-arch from pier haunch (t=0) to apex keystone (t=1)
        def eval_yz(sign, t, r_off):
            # Blend smoothly between circular and Gothic pointed profile
            ang = t * (PI * 0.5)
            y_circ = math.cos(ang)
            y_point = (1.0 - t) ** 1.35
            y_norm = y_circ * (1.0 - pointed) + y_point * pointed
            z_circ = math.sin(ang)
            z_point = math.sin(ang) ** 0.88
            z_norm = z_circ * (1.0 - pointed) + z_point * pointed
            # Offset outward along approximate normal
            y = sign * (half_y * y_norm + r_off * (0.35 + 0.65 * y_norm))
            z = z_spring + (z_apex - z_spring) * z_norm + r_off * (0.20 + 0.80 * z_norm)
            return y, z

        dx = x_depth * 0.5
        ch = min(chamfer, dx * 0.35, radial_thick * 0.32)
        for sign in (-1.0, 1.0):
            rings = []
            for k in range(steps + 1):
                t = k / steps
                y0, z0 = eval_yz(sign, t, 0.0)
                y1, z1 = eval_yz(sign, t, radial_thick)
                # Chamfered octagonal cross-section along arch order
                ym0, zm0 = eval_yz(sign, t, ch)
                ym1, zm1 = eval_yz(sign, t, radial_thick - ch)
                ring = [
                    (x_off + dx - ch, y0, z0),
                    (x_off + dx, ym0, zm0),
                    (x_off + dx, ym1, zm1),
                    (x_off + dx - ch, y1, z1),
                    (x_off - dx + ch, y1, z1),
                    (x_off - dx, ym1, zm1),
                    (x_off - dx, ym0, zm0),
                    (x_off - dx + ch, y0, z0),
                ]
                rings.append(ring)
            self.loft(rings, mat)

    def crag_spire(self, base_xy, rx, ry, height, levels, sides, mat_rock, mat_top, top_thresh=0.52, lean=(0, 0), ridge_dir=0.0, seed=0):
        """Sculpted jagged faceted geological crag/cliff tier (not a cone!)."""
        rng = random.Random(seed)
        bx, by = base_xy
        lx, ly = lean
        angle_jit = [rng.uniform(-0.18, 0.18) for _ in range(sides)]
        rad_prof = [0.76 + 0.42 * abs(math.cos(TAU * i / sides - ridge_dir)) + rng.uniform(-0.14, 0.14) for i in range(sides)]
        rings = []
        for k in range(levels + 1):
            t = k / levels
            # Stepped geological strata ledges rather than uniform linear taper
            step_shelf = 0.06 * math.sin(t * PI * 3.5 + seed)
            # Ridge stays broad along ridge_dir while pinching sharply perpendicular at crest
            z = height * (t ** 0.95)
            cx = bx + lx * (t ** 1.2)
            cy = by + ly * (t ** 1.2)
            ring = []
            for i in range(sides):
                ang = TAU * i / sides + angle_jit[i] + 0.12 * math.sin(t * 4.0 + i)
                along = abs(math.cos(ang - ridge_dir))
                # Knife-edge ridge compression near top
                taper = (1.0 - 0.86 * (t ** 1.15)) if along < 0.55 else (1.0 - 0.55 * (t ** 1.35))
                if k == levels:
                    taper = 0.16 * along + 0.03
                r_fac = max(0.03, (taper + step_shelf * (1.0 - t)) * rad_prof[i])
                px = cx + math.cos(ang) * rx * r_fac
                py = cy + math.sin(ang) * ry * r_fac
                pz = max(0.0, z + (0.0 if k == 0 else rng.uniform(-0.22, 0.22) * (height / levels)))
                ring.append((px, py, pz))
            rings.append(ring)
        return self.loft(rings, mat_rock, mat_top=mat_top, top_thresh=top_thresh)

    def build_and_export(self, shift_min_z=True, recenter_xy=False):
        bpy.ops.wm.read_factory_settings(use_empty=True)
        scene = bpy.context.scene
        scene.unit_settings.system = "METRIC"

        bmesh.ops.triangulate(self.bm, faces=list(self.bm.faces))
        # Ensure clean outward normals & remove degenerate micro-faces if any
        for f in list(self.bm.faces):
            f.smooth = False
            if f.calc_area() < 1e-8:
                self.bm.faces.remove(f)

        mesh = bpy.data.meshes.new(self.name)
        self.bm.to_mesh(mesh)
        self.bm.free()

        for slot_name in self.slot_order:
            mesh.materials.append(make_material(slot_name))

        obj = bpy.data.objects.new(self.name, mesh)
        scene.collection.objects.link(obj)
        bpy.context.view_layer.objects.active = obj
        obj.select_set(True)

        if recenter_xy:
            xs = [v.co.x for v in mesh.vertices]
            ys = [v.co.y for v in mesh.vertices]
            dx = 0.5 * (min(xs) + max(xs))
            dy = 0.5 * (min(ys) + max(ys))
            for v in mesh.vertices:
                v.co.x -= dx
                v.co.y -= dy

        if shift_min_z:
            min_z = min(v.co.z for v in mesh.vertices)
            for v in mesh.vertices:
                v.co.z -= min_z
        mesh.update()

        bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
        bpy.ops.object.mode_set(mode="EDIT")
        bpy.ops.mesh.select_all(action="SELECT")
        bpy.ops.uv.smart_project(angle_limit=math.radians(66.0), island_margin=0.01)
        bpy.ops.object.mode_set(mode="OBJECT")

        out_path = OUT_DIR / f"{self.name}.glb"
        bpy.ops.export_scene.gltf(
            filepath=str(out_path),
            export_format="GLB",
            use_selection=True,
            export_yup=True,
            export_normals=True,
            export_apply=True,
        )
        return out_path


# ============================================================================
# 1. SM_GlacierArch (~3.2 x 12.2 x 9.6 m)
# ============================================================================

def build_glacier_arch():
    mb = MeshBuilder("SM_GlacierArch", ["M_FrostStone", "M_FrostIce", "M_FrostSnow", "M_FrostGlow"])

    # Two massive stepped Nordic stone piers centered at Y = +-4.85 (inner edge |Y| >= 3.55 -> >=7.1m clear!)
    for s in (-1.0, 1.0):
        py = s * 4.80
        # Stepped Nordic granite plinths (X depth = 3.20m at base, outer Y = 6.10m -> 12.2m span)
        mb.box((0, py, 0.30), (3.20, 2.50, 0.60), "M_FrostStone", bevel=0.06)
        mb.box((0, py, 0.82), (2.86, 2.26, 0.48), "M_FrostStone", bevel=0.05)
        # Main battered carved pier courses (Z = 1.04 .. 5.80)
        mb.box((0, py, 2.30), (2.48, 2.02, 2.56), "M_FrostStone", bevel=0.06, taper_top=(0.94, 0.95))
        mb.box((0, py, 4.65), (2.28, 1.92, 2.24), "M_FrostStone", bevel=0.06, taper_top=(0.96, 0.96))
        # Flanking buttress shoulder fins on outer sides (+-Y)
        mb.box((0, s * 5.82, 2.20), (1.72, 0.56, 4.40), "M_FrostStone", bevel=0.05, taper_top=(0.82, 0.62))
        # Heavy canted capital cornice (Z = 5.75 .. 6.45)
        mb.box((0, py, 6.12), (2.68, 2.28, 0.72), "M_FrostStone", bevel=0.06, taper_top=(1.06, 1.06))
        # Snow drifts resting atop pier plinth & capital ledges
        mb.box((0, s * 5.60, 0.70), (2.65, 0.70, 0.22), "M_FrostSnow", bevel=0.05)
        mb.box((0, py, 6.56), (2.62, 2.18, 0.24), "M_FrostSnow", bevel=0.05)

        # Glowing Nordic vertical carved rune slits on front (+X) & back (-X) pier faces
        for fx in (-1.0, 1.0):
            mb.box((fx * 1.18, py, 3.45), (0.14, 0.22, 2.65), "M_FrostGlow", bevel=0.02)
            # Carved stone rune frame bars
            for dy in (-0.36, 0.36):
                mb.box((fx * 1.22, py + dy, 3.45), (0.18, 0.16, 2.90), "M_FrostStone", bevel=0.03)

        # Jutting glacial ice crystal clusters erupting from pier shoulders (up to Z = 9.6m!)
        mb.crystal((0.10, s * 4.82, 6.45), (0.06, s * 0.10, 1.0), 3.15, 0.66, 6, "M_FrostIce", seed=int(10 + s * 3))
        mb.crystal((-0.42, s * 5.20, 6.35), (-0.14, s * 0.22, 0.96), 2.30, 0.46, 5, "M_FrostIce", seed=int(20 + s * 3))
        mb.crystal((0.46, s * 4.28, 6.45), (0.12, -s * 0.08, 0.98), 2.10, 0.42, 5, "M_FrostIce", seed=int(30 + s * 3))
        # Base frost crystal buttress shards hugging the outer plinth
        mb.crystal((0.45, s * 5.62, 0.50), (0.16, s * 0.16, 0.96), 2.00, 0.36, 5, "M_FrostIce", seed=int(40 + s * 3))

        # Hanging icicle teeth along pier capitals & high outer soffits (all outside |Y|<3.50 or Z >= 6.85)
        for k, (ix, iy, iz, ilen, irad) in enumerate([
            (1.12, s * 4.25, 5.82, 0.85, 0.14),
            (-1.12, s * 4.25, 5.82, 0.80, 0.14),
            (1.02, s * 5.35, 5.82, 1.05, 0.16),
            (-1.02, s * 5.35, 5.82, 0.95, 0.15),
            (0.85, s * 2.15, 7.72, 0.66, 0.12),
            (-0.85, s * 2.15, 7.72, 0.66, 0.12),
        ]):
            mb.crystal((ix, iy, iz), (0.0, 0.0, -1.0), ilen, irad, 5, "M_FrostIce", mid_ratio=0.35, seed=100 + k)

    # Sweeping Nordic stone arch lintel (clear width >= 7.0m, soffit Z >= 6.75m -> apex 7.95m)
    mb.arch_span(half_y=3.65, z_spring=6.55, z_apex=7.95, x_depth=2.24, radial_thick=1.10, mat="M_FrostStone", steps=6, pointed=0.42, chamfer=0.06)
    # Recessed inner frost-ice arch rim
    mb.arch_span(half_y=3.62, z_spring=6.58, z_apex=7.92, x_depth=1.40, radial_thick=0.22, mat="M_FrostIce", steps=6, pointed=0.42, chamfer=0.02)
    # Snow crest riding the upper arch extrados
    mb.arch_span(half_y=3.55, z_spring=7.62, z_apex=9.02, x_depth=1.95, radial_thick=0.26, mat="M_FrostSnow", steps=6, pointed=0.42, chamfer=0.04)

    # Bold central diamond keystone & glowing Nordic rune inlay on both +X and -X faces
    mb.box((0, 0, 8.50), (2.56, 1.18, 1.48), "M_FrostStone", bevel=0.06, taper_top=(0.94, 1.14))
    mb.box((0, 0, 9.28), (2.40, 1.24, 0.22), "M_FrostSnow", bevel=0.04)
    for fx in (-1.0, 1.0):
        mb.jewel((fx * 1.32, 0, 8.52), (0.14, 0.44, 0.60), "M_FrostIce", sides=6)
        mb.jewel((fx * 1.40, 0, 8.52), (0.10, 0.24, 0.36), "M_FrostGlow", sides=4)

    return mb.build_and_export(shift_min_z=True)


# ============================================================================
# 2. SM_GlacierSpire (~3.4 x 3.4 x 7.6 m)
# ============================================================================

def build_glacier_spire():
    mb = MeshBuilder("SM_GlacierSpire", ["M_FrostStone", "M_FrostIce", "M_FrostSnow"])

    # Asymmetric snow-crusted rocky crag plinth (footprint ~3.4 x 3.4 m)
    mb.crag_spire((0.0, 0.0), 1.48, 1.44, 1.75, levels=4, sides=9, mat_rock="M_FrostStone", mat_top="M_FrostSnow", top_thresh=0.52, ridge_dir=0.4, seed=21)
    mb.crag_spire((0.52, -0.44), 0.90, 0.84, 1.38, levels=3, sides=7, mat_rock="M_FrostStone", mat_top="M_FrostSnow", top_thresh=0.52, ridge_dir=-0.7, seed=22)
    mb.crag_spire((-0.52, 0.48), 0.92, 0.88, 1.26, levels=3, sides=7, mat_rock="M_FrostStone", mat_top="M_FrostSnow", top_thresh=0.52, ridge_dir=1.1, seed=23)
    # Beveled frost-stone perimeter shelf boulders & snow drifts
    for i in range(4):
        a = i * PI * 0.5 + 0.35
        mb.box((math.cos(a) * 1.08, math.sin(a) * 1.08, 0.46), (0.78, 0.68, 0.68), "M_FrostStone", rot=(0.08 * math.sin(a), -0.08 * math.cos(a), a), bevel=0.05, taper_top=(0.82, 0.80))
        mb.box((math.cos(a) * 1.04, math.sin(a) * 1.04, 0.84), (0.64, 0.56, 0.18), "M_FrostSnow", rot=(0.06 * math.sin(a), -0.06 * math.cos(a), a), bevel=0.04)

    # 5 dramatic asymmetric faceted glacial crystal shards erupting from the base (tallest to Z = 7.6m)
    shards = [
        # (base, axis, length, radius, sides, seed)
        ((0.04, 0.04, 0.55), (0.03, -0.04, 1.00), 7.05, 0.72, 6, 31),   # Hero spire -> Z ~ 7.6m
        ((0.48, 0.36, 0.50), (0.18, 0.16, 0.97), 5.05, 0.54, 6, 32),    # Tall eastern flank
        ((-0.46, -0.32, 0.45), (-0.20, -0.14, 0.97), 4.35, 0.50, 6, 33), # Mid western flank
        ((-0.34, 0.54, 0.35), (-0.18, 0.28, 0.94), 3.15, 0.42, 5, 34),   # Low angled shard
        ((0.40, -0.54, 0.30), (0.22, -0.26, 0.94), 2.55, 0.38, 5, 35),   # Secondary buttress shard
    ]
    for base, axis, length, rad, sides, seed in shards:
        mb.crystal(base, axis, length, rad, sides, "M_FrostIce", mid_ratio=0.74, asym=0.14, seed=seed)

    # Crisp drifted snow collar tucked in the crystal saddle
    mb.prism((0.0, 0.0, 1.48), 1.08, 0.82, 0.38, 8, "M_FrostSnow", bevel=0.05, scale_xy=(1.04, 0.96))

    return mb.build_and_export(shift_min_z=True, recenter_xy=True)


# ============================================================================
# 3. SM_FrozenFloe (~4.4 x 4.4 x 1.2 m)
# ============================================================================

def build_frozen_floe():
    mb = MeshBuilder("SM_FrozenFloe", ["M_FrostIce", "M_FrostSnow", "M_FrostStone"])
    rng = random.Random(303)
    sides = 10
    radii = [2.16 + rng.uniform(-0.22, 0.18) for _ in range(sides)]

    # Faceted jagged stepped ice-floe hull with underside crystal keel & beveled walls
    # Rings from underside keel (Z=0) -> mid ice ledge -> beveled upper ice rim (Z=1.06)
    def poly_ring(z, scale, jitter=0.0):
        ring = []
        for i in range(sides):
            a = TAU * i / sides
            r = radii[i] * scale * (1.0 + rng.uniform(-jitter, jitter))
            ring.append((math.cos(a) * r, math.sin(a) * r, z))
        return ring

    ice_rings = [
        poly_ring(0.00, 0.52, 0.06),   # Underside keel bottom at Z=0
        poly_ring(0.32, 0.84, 0.05),   # Underside faceted bevel
        poly_ring(0.56, 1.02, 0.03),   # Jagged widest ice shelf
        poly_ring(0.98, 0.97, 0.02),   # Crisp beveled vertical ice wall
        poly_ring(1.08, 0.90, 0.01),   # Upper ice chamfer
    ]
    mb.loft(ice_rings, "M_FrostIce")

    # Flat walkable snow-crusted top plateau (level at Z = 1.20m)
    snow_rings = [
        poly_ring(1.03, 0.89, 0.0),
        poly_ring(1.14, 0.86, 0.0),
        poly_ring(1.20, 0.80, 0.0),
    ]
    mb.loft(snow_rings, "M_FrostSnow")

    # Underside protruding faceted ice crystal ridges & embedded frost-stone boulders around rim
    for i in range(5):
        a = TAU * i / 5 + 0.35
        r = radii[(i * 2) % sides]
        mb.crystal(
            (math.cos(a) * r * 0.65, math.sin(a) * r * 0.65, 0.42),
            (math.cos(a) * 0.42, math.sin(a) * 0.42, -0.90),
            0.46, 0.34, 5, "M_FrostIce", mid_ratio=0.55, seed=310 + i,
        )
    for i in range(4):
        a = TAU * i / 4 + 0.62
        r = radii[(i * 2 + 1) % sides] * 0.88
        mb.prism(
            (math.cos(a) * r, math.sin(a) * r, 0.72),
            0.34, 0.24, 0.52, 6, "M_FrostStone",
            rot=(0.12 * math.sin(a), -0.12 * math.cos(a), a),
            bevel=0.04,
        )

    return mb.build_and_export(shift_min_z=True)


# ============================================================================
# 4. SM_SnowPine (~6.8 x 6.8 x 7.6 m, ALL branches & foliage Z >= 2.65 m!)
# ============================================================================

def build_snow_pine():
    mb = MeshBuilder("SM_SnowPine", ["M_FrostBark", "M_FrostPine", "M_FrostSnow"])
    rng = random.Random(404)

    # Strong gnarled tapering trunk (base radius ~0.48 m at Z = 0, gentle alpine wind-curve)
    trunk_pts = [
        (0.00, 0.00, 0.00),
        (0.05, -0.04, 0.90),
        (0.11, 0.04, 1.95),
        (0.04, 0.12, 3.05),
        (-0.08, 0.06, 4.25),
        (-0.04, -0.05, 5.45),
        (0.02, -0.02, 6.55),
        (0.00, 0.00, 7.25),
    ]
    trunk_rads = [0.48, 0.39, 0.33, 0.28, 0.22, 0.16, 0.10, 0.045]
    mb.tube(trunk_pts, trunk_rads, sides=8, mat="M_FrostBark", twist=0.85, flute=0.10)

    # 6 splayed gnarled buttress roots gripping the ground at Z = 0 .. 0.85 m
    for i in range(6):
        a = TAU * i / 6 + rng.uniform(-0.14, 0.14)
        reach = rng.uniform(1.18, 1.48)
        ca, sa = math.cos(a), math.sin(a)
        r_pts = [
            (ca * 0.24, sa * 0.24, 0.82),
            (ca * 0.62, sa * 0.62, 0.38),
            (ca * (reach * 0.78), sa * (reach * 0.78), 0.14),
            (ca * reach, sa * reach, 0.03),
        ]
        mb.tube(r_pts, [0.22, 0.16, 0.10, 0.035], sides=5, mat="M_FrostBark")

    # Helper: sculpted star-lobed pine bough tier + crisp snow mantle (strictly Z >= 2.68 m!)
    def pine_tier(cx, cy, z_base, height, radius, lobes, phase, snow_frac=0.92):
        # Exposed stout bark support branches strictly inside/above z_base + 0.15
        for i in range(min(4, lobes)):
            ba = phase + TAU * i / min(4, lobes)
            p0 = (cx, cy, z_base + 0.35)
            p1 = (cx + math.cos(ba) * radius * 0.48, cy + math.sin(ba) * radius * 0.48, z_base + 0.24)
            p2 = (cx + math.cos(ba) * radius * 0.72, cy + math.sin(ba) * radius * 0.72, z_base + 0.18)
            mb.tube([p0, p1, p2], [0.11, 0.07, 0.03], sides=5, mat="M_FrostBark")

        # Faceted star-lobed pine bough skirt (2*lobes vertices alternating outer bough tip & inner notch)
        n_v = lobes * 2
        z_bot = max(2.68, z_base)  # Hard safety clamp: NEVER below 2.68m!
        z_mid = z_bot + height * 0.32
        z_top = z_bot + height
        ring_under = []
        ring_rim = []
        ring_upper = []
        ring_top = []
        for i in range(n_v):
            ang = phase + TAU * i / n_v
            outer = (i % 2 == 0)
            r_j = rng.uniform(0.92, 1.08) if outer else rng.uniform(0.56, 0.66)
            r = radius * r_j
            drop = 0.0 if outer else 0.12 * height
            ring_under.append((cx + math.cos(ang) * r * 0.62, cy + math.sin(ang) * r * 0.62, z_bot + 0.08))
            ring_rim.append((cx + math.cos(ang) * r, cy + math.sin(ang) * r, z_bot + drop))
            ring_upper.append((cx + math.cos(ang) * r * 0.66, cy + math.sin(ang) * r * 0.66, z_mid + height * 0.28))
            ring_top.append((cx + math.cos(ang) * max(0.06, radius * 0.16), cy + math.sin(ang) * max(0.06, radius * 0.16), z_top))
        mb.loft([ring_under, ring_rim, ring_upper, ring_top], "M_FrostPine")

        # Crisp snow mantle resting cleanly ABOVE the upper sloped pine boughs!
        s_bot = []
        s_mid = []
        s_top = []
        for i in range(n_v):
            ang = phase + TAU * i / n_v
            outer = (i % 2 == 0)
            r_j = (0.98 if outer else 0.62) * snow_frac
            r = radius * r_j
            z_e = z_bot + (0.14 if outer else 0.24) * height + 0.08
            s_bot.append((cx + math.cos(ang) * r, cy + math.sin(ang) * r, z_e))
            s_mid.append((cx + math.cos(ang) * r * 0.68, cy + math.sin(ang) * r * 0.68, z_mid + height * 0.42))
            s_top.append((cx + math.cos(ang) * max(0.05, radius * 0.16), cy + math.sin(ang) * max(0.05, radius * 0.16), z_top + 0.14))
        mb.loft([s_bot, s_mid, s_top], "M_FrostSnow")

    # 5 layered alpine tiers (widest ~3.55m radius -> ~6.75m diameter; crown apex -> Z = 7.6m)
    pine_tier(0.04, 0.06, 2.68, 1.38, 3.60, lobes=7, phase=0.10)
    pine_tier(-0.04, 0.04, 3.72, 1.32, 2.92, lobes=7, phase=0.55)
    pine_tier(-0.06, -0.02, 4.72, 1.24, 2.18, lobes=6, phase=0.22)
    pine_tier(0.00, -0.04, 5.62, 1.14, 1.46, lobes=6, phase=0.78)
    pine_tier(0.00, 0.00, 6.45, 1.08, 0.80, lobes=5, phase=0.30, snow_frac=0.96)

    return mb.build_and_export(shift_min_z=True)


# ============================================================================
# 5. SM_MoonArch (~3.0 x 12.0 x 10.6 m)
# ============================================================================

def build_moon_arch():
    mb = MeshBuilder("SM_MoonArch", ["M_MoonSlate", "M_MoonTrim", "M_MoonGlow"])

    # Twin gothic lunar observatory piers at Y = +-4.78 (inner edge |Y| >= 3.55 -> >=7.1m clear!)
    for s in (-1.0, 1.0):
        py = s * 4.78
        # Stepped octagonal slate & silver-trim plinth (X depth 3.0m, outer Y = 6.0m -> 12.0m span)
        mb.box((0, py, 0.28), (3.00, 2.44, 0.56), "M_MoonSlate", bevel=0.06)
        mb.box((0, py, 0.68), (2.74, 2.22, 0.26), "M_MoonTrim", bevel=0.04)
        mb.box((0, py, 1.05), (2.52, 2.04, 0.52), "M_MoonSlate", bevel=0.05)

        # Core pier shaft + clustered fluted gothic colonnettes (Z = 1.28 .. 6.25)
        mb.box((0, py, 3.76), (1.96, 1.76, 4.98), "M_MoonSlate", bevel=0.05)
        for fx in (-1.0, 1.0):
            for dy in (-0.82, 0.82):
                mb.prism((fx * 0.96, py + dy, 3.76), 0.22, 0.20, 4.95, 8, "M_MoonSlate", bevel=0.0, flute=0.14)
                mb.prism((fx * 0.96, py + dy, 6.18), 0.28, 0.30, 0.26, 6, "M_MoonTrim", bevel=0.02)
            # Pierced lancet inlay with glowing violet rune strip
            mb.box((fx * 0.98, py, 3.75), (0.14, 0.28, 3.30), "M_MoonGlow", bevel=0.0)
            for dy in (-0.24, 0.24):
                mb.box((fx * 1.04, py + dy, 3.75), (0.12, 0.10, 3.45), "M_MoonTrim", bevel=0.0)

        # Pier cornice & gothic spirelet pinnacle shoulder (rising to Z = 8.95m)
        mb.box((0, py, 6.45), (2.54, 2.24, 0.46), "M_MoonTrim", bevel=0.05)
        mb.box((0, s * 5.05, 7.25), (1.42, 1.38, 1.25), "M_MoonSlate", bevel=0.05, taper_top=(0.86, 0.86))
        mb.prism((0, s * 5.05, 8.48), 0.54, 0.04, 1.32, 6, "M_MoonTrim", bevel=0.0)
        mb.jewel((0, s * 5.05, 9.18), (0.14, 0.14, 0.24), "M_MoonGlow", sides=6)

    # Tall pointed gothic lunar arch (soffit >= 6.68m at |Y|=3.55 -> apex 8.55m)
    mb.arch_span(half_y=3.60, z_spring=6.66, z_apex=8.58, x_depth=2.04, radial_thick=0.82, mat="M_MoonSlate", steps=7, pointed=0.72, chamfer=0.05)
    # Gilded/silver inner & outer archivolts
    mb.arch_span(half_y=3.56, z_spring=6.64, z_apex=8.55, x_depth=2.24, radial_thick=0.16, mat="M_MoonTrim", steps=7, pointed=0.72, chamfer=0.02)
    mb.arch_span(half_y=3.62, z_spring=7.34, z_apex=9.28, x_depth=2.24, radial_thick=0.18, mat="M_MoonTrim", steps=7, pointed=0.72, chamfer=0.02)

    # Glowing violet keystone inlays on both faces
    mb.box((0, 0, 8.95), (2.28, 0.96, 1.05), "M_MoonSlate", bevel=0.05)
    for fx in (-1.0, 1.0):
        mb.jewel((fx * 1.18, 0, 8.95), (0.12, 0.30, 0.44), "M_MoonGlow", sides=6)
        # Flanking violet constellation studs along upper arch haunches
        for s in (-1.0, 1.0):
            mb.jewel((fx * 1.06, s * 1.85, 8.20), (0.10, 0.16, 0.16), "M_MoonGlow", sides=4)

    # Carved upward-horned Crescent Moon finial crowning the apex (Z = 9.45 .. 10.65 m)
    # rot=(0, PI/2, 0) maps local +X -> -Z, local +Y -> +Y, so ang=0 is bottom and ang=PI is open top!
    mb.ring_arc(
        (0, 0, 10.06), major_r=0.58, minor_r=0.14, major_segs=14, minor_segs=6,
        mat="M_MoonTrim", rot=(0, PI * 0.5, 0), frac=0.72, start=-0.72 * PI,
    )
    # Glowing violet moon-orb nestled cleanly inside the upward-curving crescent horns
    mb.jewel((0, 0, 10.14), (0.20, 0.28, 0.30), "M_MoonGlow", sides=6)

    return mb.build_and_export(shift_min_z=True)


# ============================================================================
# 6. SM_MoonObelisk (~2.3 x 2.3 x 9.2 m)
# ============================================================================

def build_moon_obelisk():
    mb = MeshBuilder("SM_MoonObelisk", ["M_MoonSlate", "M_MoonTrim", "M_MoonGlow"])

    # Stepped gothic octagonal plinth (2.30 x 2.30 m footprint, Z = 0 .. 1.32 m)
    mb.prism((0, 0, 0.30), 1.24, 1.18, 0.60, 8, "M_MoonSlate", bevel=0.05, phase=PI / 8)
    mb.prism((0, 0, 0.78), 1.06, 0.96, 0.38, 8, "M_MoonTrim", bevel=0.03, phase=PI / 8)
    mb.prism((0, 0, 1.14), 0.92, 0.84, 0.38, 8, "M_MoonSlate", bevel=0.04, phase=PI / 8)

    # Fractured 3-tier tapered lunar monolith with glowing violet fissure seams
    mb.prism((0, 0, 2.55), 0.76, 0.64, 2.48, 8, "M_MoonSlate", bevel=0.04, phase=PI / 8)
    # Glowing fissure band 1 (Z = 3.78 .. 4.02)
    mb.prism((0, 0, 3.90), 0.56, 0.55, 0.28, 8, "M_MoonGlow", bevel=0.01, phase=PI / 8)
    mb.ring_arc((0, 0, 3.90), 0.66, 0.055, 8, 5, "M_MoonTrim", start=PI / 8)

    # Mid fractured tier slightly twisted for ancient arcane weightlessness
    mb.prism((0, 0, 5.10), 0.62, 0.48, 2.15, 8, "M_MoonSlate", bevel=0.04, phase=PI / 8 + 0.06)
    # Glowing fissure band 2 (Z = 6.18 .. 6.44)
    mb.prism((0, 0, 6.30), 0.42, 0.40, 0.28, 8, "M_MoonGlow", bevel=0.01, phase=PI / 8)
    mb.ring_arc((0, 0, 6.30), 0.52, 0.05, 8, 5, "M_MoonTrim", start=PI / 8)

    # Upper tapered obelisk spirelet cap (Z = 6.42 .. 7.82)
    mb.prism((0, 0, 7.12), 0.48, 0.14, 1.42, 8, "M_MoonSlate", bevel=0.02, phase=PI / 8)

    # Four silver-trim vertical corner ribs + glowing recessed rune inlays
    for i in range(4):
        a = i * PI * 0.5
        ca, sa = math.cos(a), math.sin(a)
        mb.box((ca * 0.64, sa * 0.64, 2.55), (0.09, 0.12, 2.05), "M_MoonGlow", rot=(0, 0, a), bevel=0.01)
        ba = a + PI * 0.25
        mb.box((math.cos(ba) * 0.72, math.sin(ba) * 0.72, 3.80), (0.14, 0.14, 4.90), "M_MoonTrim", rot=(0, 0, ba), bevel=0.02, taper_top=(0.62, 0.62))

    # Hovering upward-horned carved Crescent Crown + glowing violet lunar heart (Z = 8.0 .. 9.20 m)
    mb.ring_arc(
        (0, 0, 8.62), major_r=0.56, minor_r=0.12, major_segs=14, minor_segs=6,
        mat="M_MoonTrim", rot=(0, PI * 0.5, 0), frac=0.72, start=-0.72 * PI,
    )
    mb.jewel((0, 0, 8.70), (0.22, 0.22, 0.36), "M_MoonGlow", sides=6)

    return mb.build_and_export(shift_min_z=True)


# ============================================================================
# 7. SM_MoonBridgePier (~2.0 x 2.0 x 4.6 m)
# ============================================================================

def build_moon_bridge_pier():
    mb = MeshBuilder("SM_MoonBridgePier", ["M_MoonSlate", "M_MoonTrim", "M_MoonGlow"])

    # Gothic stepped balustrade pier plinth (2.0 x 2.0 m base, Z = 0 .. 0.76 m)
    mb.box((0, 0, 0.22), (2.00, 2.00, 0.44), "M_MoonSlate", bevel=0.05)
    mb.box((0, 0, 0.60), (1.68, 1.68, 0.34), "M_MoonSlate", bevel=0.04)
    mb.box((0, 0, 0.84), (1.50, 1.50, 0.16), "M_MoonTrim", bevel=0.03)

    # Carved gothic pier shaft with corner pilasters & lancet reliefs (Z = 0.90 .. 2.86 m)
    mb.box((0, 0, 1.88), (1.24, 1.24, 1.98), "M_MoonSlate", bevel=0.04)
    for sx in (-1.0, 1.0):
        for sy in (-1.0, 1.0):
            mb.prism((sx * 0.60, sy * 0.60, 1.88), 0.16, 0.15, 1.96, 8, "M_MoonSlate", bevel=0.02)
    for i in range(4):
        a = i * PI * 0.5
        ca, sa = math.cos(a), math.sin(a)
        mb.box((ca * 0.63, sa * 0.63, 1.88), (0.08, 0.28, 1.38), "M_MoonTrim", rot=(0, 0, a), bevel=0.015)

    # Overhanging beveled gothic cornice cap (Z = 2.86 .. 3.38 m)
    mb.box((0, 0, 3.04), (1.58, 1.58, 0.32), "M_MoonSlate", bevel=0.05, taper_top=(1.12, 1.12))
    mb.box((0, 0, 3.30), (1.76, 1.76, 0.20), "M_MoonTrim", bevel=0.04)

    # Forged gothic metal lantern bracket cradle + crystal lantern head (Z = 3.38 .. 4.60 m)
    mb.prism((0, 0, 3.50), 0.56, 0.38, 0.24, 8, "M_MoonTrim", bevel=0.02)
    # 4 curved forged gothic lantern cage ribs
    for i in range(4):
        a = i * PI * 0.5 + PI * 0.25
        ca, sa = math.cos(a), math.sin(a)
        mb.tube(
            [(ca * 0.36, sa * 0.36, 3.52), (ca * 0.52, sa * 0.52, 3.92), (ca * 0.36, sa * 0.36, 4.26), (ca * 0.10, sa * 0.10, 4.46)],
            [0.06, 0.055, 0.05, 0.03], sides=5, mat="M_MoonTrim",
        )
    # Glowing crystal lantern core
    mb.jewel((0, 0, 3.92), (0.34, 0.34, 0.44), "M_MoonGlow", sides=6)
    # Pointed lantern finial hood reaching Z = 4.60 m
    mb.prism((0, 0, 4.44), 0.42, 0.03, 0.32, 8, "M_MoonTrim", bevel=0.0)

    return mb.build_and_export(shift_min_z=True)


# ============================================================================
# 8. SM_CragPeak (~12.0 x 10.0 x 16.0 m, multi-tiered faceted rock crag)
# ============================================================================

def build_crag_peak():
    mb = MeshBuilder("SM_CragPeak", ["M_CragRock", "M_CragTop"])

    # Seven dramatic interlocking sculpted geological strata crag formations (NOT a cone/pyramid!)
    # 1. Dominant soaring jagged central-west cliff blade rising to Z = 16.0 m
    mb.crag_spire(
        base_xy=(-0.6, 0.2), rx=4.0, ry=3.4, height=16.0, levels=7, sides=11,
        mat_rock="M_CragRock", mat_top="M_CragTop", top_thresh=0.48,
        lean=(1.2, -0.5), ridge_dir=0.28, seed=801,
    )
    # 2. High fractured shoulder peak separated by a dramatic cleft (Z ~ 12.2 m)
    mb.crag_spire(
        base_xy=(-2.7, -1.4), rx=3.1, ry=2.7, height=12.2, levels=6, sides=9,
        mat_rock="M_CragRock", mat_top="M_CragTop", top_thresh=0.48,
        lean=(-0.8, -0.6), ridge_dir=-0.55, seed=802,
    )
    # 3. Bold eastern cliff buttress with sheared diagonal crest (Z ~ 10.4 m)
    mb.crag_spire(
        base_xy=(2.7, 0.9), rx=3.0, ry=2.6, height=10.4, levels=6, sides=9,
        mat_rock="M_CragRock", mat_top="M_CragTop", top_thresh=0.46,
        lean=(0.7, 0.5), ridge_dir=0.75, seed=803,
    )
    # 4. Forward-south jagged stepped rock outcrop (Z ~ 6.8 m)
    mb.crag_spire(
        base_xy=(2.2, -2.1), rx=2.6, ry=2.2, height=6.8, levels=5, sides=8,
        mat_rock="M_CragRock", mat_top="M_CragTop", top_thresh=0.45,
        lean=(0.5, -0.4), ridge_dir=-0.20, seed=804,
    )
    # 5. Rear-north stepped scree & cliff terrace shoulder (Z ~ 7.6 m)
    mb.crag_spire(
        base_xy=(-1.7, 2.2), rx=2.9, ry=2.4, height=7.6, levels=5, sides=8,
        mat_rock="M_CragRock", mat_top="M_CragTop", top_thresh=0.45,
        lean=(-0.4, 0.4), ridge_dir=1.10, seed=805,
    )
    # 6 & 7. Flanking jagged basaltic cliff-rib spurs adding faceted strata relief
    mb.crag_spire(
        base_xy=(0.2, 2.6), rx=2.1, ry=1.9, height=5.4, levels=4, sides=7,
        mat_rock="M_CragRock", mat_top="M_CragTop", top_thresh=0.45,
        lean=(0.3, 0.5), ridge_dir=0.10, seed=806,
    )
    mb.crag_spire(
        base_xy=(-3.2, 1.0), rx=2.2, ry=2.0, height=8.4, levels=5, sides=7,
        mat_rock="M_CragRock", mat_top="M_CragTop", top_thresh=0.46,
        lean=(-0.5, 0.3), ridge_dir=-0.90, seed=807,
    )

    return mb.build_and_export(shift_min_z=True, recenter_xy=True)


# ============================================================================
# 9. SM_BasaltCluster (~3.6 x 3.6 x 8.6 m, 7 interlocking hex columns + magma)
# ============================================================================

def build_basalt_cluster():
    mb = MeshBuilder("SM_BasaltCluster", ["M_CalderaBasalt", "M_CalderaObsidian", "M_CalderaLava"])

    # 7 tightly interlocking hexagonal volcanic basalt columns in honeycomb arrangement
    col_specs = [
        # (x, y, radius, height, tilt_x, tilt_y, slope_x, slope_y)
        (0.00, 0.00, 0.68, 8.60, 0.02, -0.02, 0.16, 0.10),      # Hero central column (8.6m)
        (1.06, 0.22, 0.62, 6.85, 0.05, 0.03, -0.22, 0.12),      # Ring 1
        (0.42, 1.04, 0.60, 5.75, -0.03, 0.05, 0.18, -0.18),     # Ring 2
        (-0.78, 0.88, 0.62, 4.95, -0.05, 0.04, -0.14, 0.20),    # Ring 3
        (-1.10, -0.22, 0.60, 3.85, -0.06, -0.04, 0.20, -0.14),  # Ring 4
        (-0.34, -1.06, 0.58, 2.95, 0.04, -0.06, -0.18, -0.16),  # Ring 5
        (0.84, -0.82, 0.56, 2.15, 0.05, -0.05, 0.16, 0.18),     # Ring 6
    ]
    for idx, (cx, cy, rad, h, tx, ty, sx, sy) in enumerate(col_specs):
        # Stepped basalt column shaft with slight horizontal fracture waist
        h_low = h * 0.45
        h_hi = h - h_low - 0.34
        mb.prism((cx, cy, h_low * 0.5), rad * 1.06, rad * 0.98, h_low, 6, "M_CalderaBasalt", rot=(tx, ty, PI / 6), bevel=0.05)
        mb.prism((cx + ty * h * 0.25, cy - tx * h * 0.25, h_low + h_hi * 0.5), rad * 0.99, rad * 0.90, h_hi, 6, "M_CalderaBasalt", rot=(tx, ty, PI / 6), bevel=0.05)
        # Beveled stepped dark obsidian cap with angled fracture plane
        cap_z = h - 0.18
        mb.prism(
            (cx + ty * h * 0.5, cy - tx * h * 0.5, cap_z),
            rad * 0.92, rad * 0.78, 0.36, 6, "M_CalderaObsidian",
            rot=(tx, ty, PI / 6), bevel=0.04, slope_x=sx, slope_y=sy,
        )
        # Glowing magma seam peeking cleanly from the horizontal fracture joint
        if idx < 6:
            mb.prism((cx, cy, h_low), rad * 0.99, rad * 0.99, 0.22, 6, "M_CalderaLava", rot=(tx, ty, PI / 6), bevel=0.01)

    # Recessed vertical glowing magma seams wedged visibly in the V-valleys between adjacent outer columns
    valley_specs = [
        (0.82, 0.72, 4.9),
        (-0.22, 1.06, 4.4),
        (-1.02, 0.42, 3.6),
        (-0.84, -0.74, 2.8),
        (0.28, -1.04, 2.1),
        (1.04, -0.38, 2.0),
    ]
    for idx, (vx, vy, vh) in enumerate(valley_specs):
        a = math.atan2(vy, vx)
        mb.box((vx, vy, vh * 0.5 + 0.16), (0.22, 0.16, vh), "M_CalderaLava", rot=(0, 0, a), bevel=0.02)

    return mb.build_and_export(shift_min_z=True, recenter_xy=True)


# ============================================================================
# 10. SM_CalderaGate (~3.4 x 13.0 x 10.6 m, horned basalt/obsidian fortress gate)
# ============================================================================

def build_caldera_gate():
    mb = MeshBuilder("SM_CalderaGate", ["M_CalderaBasalt", "M_CalderaObsidian", "M_CalderaLava"])

    # Massive battered volcanic basalt fortress piers at Y = +-5.05 (inner edge |Y| >= 3.55 -> >=7.1m clear!)
    for s in (-1.0, 1.0):
        py = s * 5.05
        # Heavy sloped basalt base bastion (X depth 3.40m, outer Y = 6.50m -> 13.0m span)
        mb.box((0, py, 0.45), (3.40, 2.90, 0.90), "M_CalderaBasalt", bevel=0.07, taper_top=(0.95, 0.96))
        mb.box((0, py, 2.45), (3.00, 2.58, 3.20), "M_CalderaBasalt", bevel=0.07, taper_top=(0.88, 0.92))
        mb.box((0, py, 5.25), (2.68, 2.38, 2.50), "M_CalderaBasalt", bevel=0.06, taper_top=(0.96, 1.02))
        # Jagged dark obsidian armor shoulder plates & bastion cap
        mb.box((0, s * 6.08, 3.10), (2.05, 0.72, 5.20), "M_CalderaObsidian", bevel=0.05, taper_top=(0.76, 0.65))
        mb.box((0, py, 6.72), (2.94, 2.66, 0.64), "M_CalderaObsidian", bevel=0.06, taper_top=(1.04, 1.06))

        # Glowing molten grate vents recessed on front (+X) & back (-X) faces with forged obsidian bars
        for fx in (-1.0, 1.0):
            mb.box((fx * 1.32, py, 3.15), (0.16, 0.88, 2.30), "M_CalderaLava", bevel=0.02)
            # Vertical & horizontal obsidian fortress grate bars
            for dy in (-0.42, 0.0, 0.42):
                mb.box((fx * 1.44, py + dy, 3.15), (0.14, 0.14, 2.48), "M_CalderaObsidian", bevel=0.02)
            for dz in (2.25, 3.15, 4.05):
                mb.box((fx * 1.44, py, dz), (0.14, 1.02, 0.14), "M_CalderaObsidian", bevel=0.02)

        # Sweeping monumental jagged obsidian fortress horns crowning each pier (reaching Z = 10.6 m!)
        horn_pts = [
            (0.0, s * 5.20, 6.95),
            (0.0, s * 5.75, 8.15),
            (0.0, s * 6.08, 9.45),
            (0.0, s * 5.65, 10.60),
        ]
        mb.tube(horn_pts, [(0.66, 0.56), (0.48, 0.42), (0.28, 0.24), (0.04, 0.04)], sides=6, mat="M_CalderaObsidian")
        # Inner secondary brow horn framing the gateway crown
        brow_pts = [
            (0.0, s * 3.85, 7.10),
            (0.0, s * 3.35, 8.20),
            (0.0, s * 2.55, 9.25),
        ]
        mb.tube(brow_pts, [(0.42, 0.36), (0.28, 0.24), (0.04, 0.04)], sides=6, mat="M_CalderaObsidian")

    # Heavy angular corbeled volcanic basalt & obsidian arch lintel (soffit >= 6.75m across |Y|<=3.55!)
    mb.arch_span(half_y=3.62, z_spring=6.72, z_apex=7.90, x_depth=2.50, radial_thick=1.18, mat="M_CalderaBasalt", steps=7, pointed=0.35, chamfer=0.06)
    mb.arch_span(half_y=3.58, z_spring=6.68, z_apex=7.86, x_depth=2.70, radial_thick=0.22, mat="M_CalderaObsidian", steps=7, pointed=0.35, chamfer=0.03)
    # Molten magma fissure keystone emblem & horned central crown
    mb.box((0, 0, 8.65), (2.78, 1.56, 1.48), "M_CalderaObsidian", bevel=0.06, taper_top=(0.90, 1.18))
    for fx in (-1.0, 1.0):
        mb.jewel((fx * 1.42, 0, 8.65), (0.14, 0.44, 0.58), "M_CalderaLava", sides=6)
        mb.box((fx * 1.46, 0, 8.65), (0.12, 0.14, 1.24), "M_CalderaObsidian", bevel=0.02)

    return mb.build_and_export(shift_min_z=True)


# ============================================================================
# 11. SM_VolcanicVent (~5.2 x 5.2 x 1.2 m, octagonal dais + magma rim vents)
# ============================================================================

def build_volcanic_vent():
    mb = MeshBuilder("SM_VolcanicVent", ["M_CalderaBasalt", "M_CalderaObsidian", "M_CalderaLava"])

    # Wide stepped octagonal basalt lower foundation (diameter ~5.2m -> radius 2.60/cos(pi/8) ~ 2.72 -> flats at +-2.55)
    mb.prism((0, 0, 0.24), 2.78, 2.64, 0.48, 8, "M_CalderaBasalt", bevel=0.05, phase=PI / 8)
    # Recessed glowing magma moat channel circling the perimeter rim (Z = 0.46 .. 0.94)
    mb.prism((0, 0, 0.72), 2.38, 2.32, 0.48, 8, "M_CalderaLava", bevel=0.02, phase=PI / 8)
    # Central stepped octagonal obsidian dais with FLAT walkable top deck at Z = 1.20 m
    mb.prism((0, 0, 0.84), 2.08, 1.98, 0.72, 8, "M_CalderaObsidian", bevel=0.05, phase=PI / 8)
    # Flush decorative basalt medallion ring inlaid into the center walkable top (max Z = 1.20)
    mb.prism((0, 0, 1.16), 1.08, 1.02, 0.08, 8, "M_CalderaBasalt", bevel=0.02, phase=PI / 8)
    mb.prism((0, 0, 1.17), 0.62, 0.56, 0.06, 8, "M_CalderaObsidian", bevel=0.015, phase=PI / 8)

    # 8 heavy forged basalt radial ribs & obsidian rim tooth-buttresses framing the 8 perimeter magma vents
    for i in range(8):
        a = TAU * i / 8 + PI / 8
        ca, sa = math.cos(a), math.sin(a)
        # Radial forged basalt rib spanning from outer plinth over the magma channel into the obsidian dais
        mb.box((ca * 2.24, sa * 2.24, 0.78), (0.86, 0.34, 0.70), "M_CalderaBasalt", rot=(0, 0, a), bevel=0.04, taper_top=(0.82, 0.86))
        # Outer obsidian vent guard tooth hugging each corner
        mb.box((ca * 2.48, sa * 2.48, 0.64), (0.34, 0.42, 0.54), "M_CalderaObsidian", rot=(0, 0, a), bevel=0.03, taper_top=(0.76, 0.82))
        # Recessed grate lip over each flat face vent
        fa = TAU * i / 8
        mb.box((math.cos(fa) * 2.32, math.sin(fa) * 2.32, 0.92), (0.20, 0.84, 0.14), "M_CalderaObsidian", rot=(0, 0, fa), bevel=0.02)

    return mb.build_and_export(shift_min_z=True)


# ============================================================================
# 12. SM_SpireButtress (~3.2 x 3.2 x 12.0 m, gothic dark-cathedral buttress)
# ============================================================================

def build_spire_buttress():
    mb = MeshBuilder("SM_SpireButtress", ["M_SpireObsidian", "M_SpirePlum", "M_SpireGold", "M_SpireGlow"])

    # Multi-tiered dark obsidian gothic plinth (3.2 x 3.2 m footprint, Z = 0 .. 1.65 m)
    mb.box((0, 0, 0.36), (3.20, 3.20, 0.72), "M_SpireObsidian", bevel=0.07)
    mb.box((0, 0, 0.96), (2.72, 2.72, 0.54), "M_SpireObsidian", bevel=0.06)
    mb.box((0, 0, 1.38), (2.54, 2.54, 0.24), "M_SpireGold", bevel=0.04)

    # Soaring dark cathedral buttress shaft (Z = 1.48 .. 9.35 m)
    mb.box((0, 0, 5.42), (1.96, 1.96, 7.90), "M_SpireObsidian", bevel=0.06, taper_top=(0.86, 0.86))

    # 4 cardinal faces: stepped flying-buttress shoulders, recessed lancet reliefs (Plum), gilded ribs, ember sconces
    for i in range(4):
        a = i * PI * 0.5
        ca, sa = math.cos(a), math.sin(a)
        # Lower stepped gothic buttress fin shoulder (Z = 1.4 .. 5.2 m)
        mb.box((ca * 1.18, sa * 1.18, 3.30), (0.64, 0.52, 3.70), "M_SpireObsidian", rot=(0, 0, a), bevel=0.04, taper_top=(0.55, 0.80))
        # Recessed gothic pointed lancet arch relief backed with imperial plum inlay (Z = 5.4 .. 8.8 m)
        mb.box((ca * 0.92, sa * 0.92, 7.05), (0.14, 0.62, 2.85), "M_SpirePlum", rot=(0, 0, a), bevel=0.02, taper_top=(1.0, 0.70))
        # Twin gilded vertical filigree ribs framing each lancet face
        for side in (-1.0, 1.0):
            ox = ca * 0.98 - sa * (side * 0.42)
            oy = sa * 0.98 + ca * (side * 0.42)
            mb.box((ox, oy, 5.50), (0.14, 0.14, 7.75), "M_SpireGold", rot=(0, 0, a), bevel=0.02)
        # Warm glowing sconce band at Z = 5.45 m & Z = 8.95 m
        mb.box((ca * 1.06, sa * 1.06, 5.38), (0.28, 0.34, 0.22), "M_SpireGold", rot=(0, 0, a), bevel=0.02)
        mb.jewel((ca * 1.14, sa * 1.14, 5.66), (0.16, 0.18, 0.26), "M_SpireGlow", rot=(0, 0, a), sides=6)
        mb.jewel((ca * 0.96, sa * 0.96, 8.92), (0.12, 0.24, 0.22), "M_SpireGlow", rot=(0, 0, a), sides=4)

    # Ornate gilded upper crown cornice (Z = 9.25 .. 9.75 m)
    mb.box((0, 0, 9.48), (2.16, 2.16, 0.46), "M_SpireObsidian", bevel=0.05, taper_top=(1.06, 1.06))
    mb.box((0, 0, 9.76), (2.26, 2.26, 0.16), "M_SpireGold", bevel=0.03)

    # Towering spiked gothic finial crown (central needle spire to Z = 12.0 m + 4 corner spirelets)
    mb.prism((0, 0, 10.90), 0.72, 0.04, 2.22, 8, "M_SpireObsidian", bevel=0.0, phase=PI / 8)
    mb.prism((0, 0, 11.45), 0.24, 0.02, 1.10, 4, "M_SpireGold", bevel=0.0)
    for sx in (-1.0, 1.0):
        for sy in (-1.0, 1.0):
            mb.prism((sx * 0.88, sy * 0.88, 10.48), 0.28, 0.03, 1.38, 6, "M_SpireObsidian", bevel=0.0)
            mb.jewel((sx * 0.88, sy * 0.88, 11.20), (0.08, 0.08, 0.14), "M_SpireGold", sides=4)

    return mb.build_and_export(shift_min_z=True)


# ============================================================================
# 13. SM_SpireGate (~3.4 x 13.2 x 11.8 m, grand gothic Obsidian Spire portal)
# ============================================================================

def build_spire_gate():
    mb = MeshBuilder("SM_SpireGate", ["M_SpireObsidian", "M_SpirePlum", "M_SpireGold", "M_SpireGlow"])

    # Twin soaring spiked gothic flanking towers at Y = +-5.10 (inner edge |Y| >= 3.55 -> >=7.1m clear!)
    for s in (-1.0, 1.0):
        py = s * 5.10
        # Stepped obsidian & gold base (X depth 3.40m, outer Y = 6.60m -> 13.2m span)
        mb.box((0, py, 0.38), (3.40, 3.00, 0.76), "M_SpireObsidian", bevel=0.07)
        mb.box((0, py, 0.92), (3.06, 2.70, 0.34), "M_SpireObsidian", bevel=0.05)
        mb.box((0, py, 1.18), (2.94, 2.60, 0.18), "M_SpireGold", bevel=0.03)

        # Tall tower shaft (Z = 1.25 .. 9.15 m)
        mb.box((0, py, 5.20), (2.46, 2.30, 7.90), "M_SpireObsidian", bevel=0.06, taper_top=(0.90, 0.92))
        # Outer gothic flying-buttress shoulder rib
        mb.box((0, s * 6.32, 3.40), (1.65, 0.56, 5.60), "M_SpireObsidian", bevel=0.05, taper_top=(0.70, 0.62))

        # Front (+X) & back (-X) royal plum cathedral banner inlays, gilded filigree ribs & ember sconces
        for fx in (-1.0, 1.0):
            # Recessed royal plum vertical gothic tapestry banner
            mb.box((fx * 1.18, py, 4.85), (0.14, 0.88, 4.95), "M_SpirePlum", bevel=0.02)
            # Pointed gilded banner tail & filigree vertical border ribs
            mb.jewel((fx * 1.24, py, 2.15), (0.08, 0.44, 0.46), "M_SpirePlum", sides=4)
            for dy in (-0.52, 0.52):
                mb.box((fx * 1.22, py + dy, 5.10), (0.14, 0.14, 7.45), "M_SpireGold", bevel=0.02)
            # Warm ember sconce lantern bracket mounted at Z = 4.65 m & upper tower brazier at Z = 8.45 m
            mb.box((fx * 1.38, py, 4.35), (0.34, 0.36, 0.24), "M_SpireGold", bevel=0.02)
            mb.jewel((fx * 1.44, py, 4.74), (0.18, 0.20, 0.34), "M_SpireGlow", sides=6)
            mb.jewel((fx * 1.20, py, 8.35), (0.14, 0.28, 0.32), "M_SpireGlow", sides=4)

        # Tower crown cornice & tall gothic spiked pinnacle soaring to Z = 11.8 m!
        mb.box((0, py, 9.25), (2.56, 2.44, 0.44), "M_SpireObsidian", bevel=0.05)
        mb.box((0, py, 9.54), (2.64, 2.52, 0.18), "M_SpireGold", bevel=0.03)
        mb.prism((0, py, 10.72), 0.92, 0.04, 2.20, 8, "M_SpireObsidian", bevel=0.0, phase=PI / 8)
        mb.prism((0, py, 11.25), 0.24, 0.02, 1.12, 4, "M_SpireGold", bevel=0.0)
        # Flanking corner spikelets on each tower crown
        for dx in (-0.86, 0.86):
            mb.prism((dx, s * 5.75, 10.22), 0.24, 0.03, 1.25, 6, "M_SpireObsidian", bevel=0.0)

    # Grand sweeping pointed gothic arch (soffit >= 6.72m at |Y|=3.55 -> apex 8.95m!)
    mb.arch_span(half_y=3.62, z_spring=6.68, z_apex=8.95, x_depth=2.24, radial_thick=0.92, mat="M_SpireObsidian", steps=9, pointed=0.76, chamfer=0.05)
    # Gilded inner & outer filigree archivolts
    mb.arch_span(half_y=3.58, z_spring=6.64, z_apex=8.90, x_depth=2.42, radial_thick=0.18, mat="M_SpireGold", steps=9, pointed=0.76, chamfer=0.02)
    mb.arch_span(half_y=3.64, z_spring=7.48, z_apex=9.76, x_depth=2.42, radial_thick=0.20, mat="M_SpireGold", steps=9, pointed=0.76, chamfer=0.02)

    # Central Obsidian Crow-Crest Keystone & Apex Spire Finial (Z = 9.0 .. 11.2 m)
    mb.box((0, 0, 9.50), (2.48, 1.24, 1.22), "M_SpireObsidian", bevel=0.05)
    mb.prism((0, 0, 10.65), 0.46, 0.03, 1.18, 6, "M_SpireGold", bevel=0.0)
    for fx in (-1.0, 1.0):
        mb.jewel((fx * 1.28, 0, 9.52), (0.14, 0.42, 0.54), "M_SpirePlum", sides=6)
        mb.jewel((fx * 1.38, 0, 9.52), (0.10, 0.20, 0.30), "M_SpireGlow", sides=4)

    return mb.build_and_export(shift_min_z=True)


# ============================================================================
# 14. SM_CrowThrone (~6.5 x 11.0 x 13.5 m, Obsidian Crow Throne & Egg Shrine)
# ============================================================================

def build_crow_throne():
    mb = MeshBuilder("SM_CrowThrone", ["M_SpireObsidian", "M_SpirePlum", "M_SpireGold", "M_SpireGlow"])

    # 1. Monumental stepped obsidian dais facing +X (X in [-3.1, +3.4] = 6.5m, Y in [-5.5, +5.5] = 11.0m)
    mb.box((0.15, 0, 0.25), (6.50, 9.60, 0.50), "M_SpireObsidian", bevel=0.06)
    mb.box((-0.20, 0, 0.72), (5.40, 8.20, 0.48), "M_SpireObsidian", bevel=0.06)
    mb.box((-0.55, 0, 1.20), (4.40, 6.80, 0.50), "M_SpireObsidian", bevel=0.06)
    mb.box((-0.85, 0, 1.62), (3.60, 5.60, 0.38), "M_SpireObsidian", bevel=0.05)
    # Gilded stair trim bands & royal plum ceremonial carpet runner climbing the front +X steps
    for sx, sz in ((3.38, 0.50), (2.48, 0.96), (1.62, 1.44), (0.94, 1.80)):
        mb.box((sx, 0, sz), (0.12, 3.60, 0.08), "M_SpireGold", bevel=0.015)
    mb.box((1.15, 0, 0.52), (4.40, 2.30, 0.07), "M_SpirePlum", bevel=0.02)
    mb.box((0.65, 0, 0.98), (3.60, 2.30, 0.07), "M_SpirePlum", bevel=0.02)
    mb.box((0.15, 0, 1.46), (2.80, 2.30, 0.07), "M_SpirePlum", bevel=0.02)
    mb.box((-0.70, 0, 1.82), (2.90, 2.40, 0.08), "M_SpirePlum", bevel=0.02)

    # 2. Central Golden Egg Shrine Altar Pedestal (sits inside the open gilded arch at X=-0.55, Z=1.82..2.65)
    mb.prism((-0.55, 0, 2.08), 1.05, 0.88, 0.50, 8, "M_SpireObsidian", bevel=0.04, phase=PI / 8)
    mb.prism((-0.55, 0, 2.44), 0.94, 0.86, 0.24, 8, "M_SpireGold", bevel=0.03, phase=PI / 8)
    mb.ring_arc((-0.55, 0, 2.58), 0.72, 0.08, 12, 5, "M_SpireGlow")

    # 3. Open Central Gilded Shrine Arch framing the Golden Egg (X=-1.10, clear central bay Y in [-2.1,+2.1], Z=1.8..8.6)
    for s in (-1.0, 1.0):
        # Shrine arch piers flanking the open Egg sanctuary
        mb.box((-1.10, s * 2.45, 4.35), (1.30, 0.92, 5.10), "M_SpireObsidian", bevel=0.05)
        mb.box((-0.44, s * 2.45, 4.35), (0.18, 0.28, 5.05), "M_SpireGold", bevel=0.02)
        mb.box((-0.65, s * 2.45, 4.35), (0.30, 0.54, 3.80), "M_SpirePlum", bevel=0.02)
        mb.jewel((-0.34, s * 2.45, 5.85), (0.16, 0.18, 0.34), "M_SpireGlow", sides=6)
    mb.arch_span(half_y=2.25, z_spring=6.55, z_apex=9.20, x_depth=1.22, radial_thick=0.58, mat="M_SpireGold", steps=7, pointed=0.80, x_off=-1.10, chamfer=0.04)
    mb.arch_span(half_y=2.32, z_spring=7.08, z_apex=9.75, x_depth=1.40, radial_thick=0.45, mat="M_SpireObsidian", steps=7, pointed=0.80, x_off=-1.28, chamfer=0.04)
    # Sovereign golden halo & central jagged crown finial soaring to Z = 13.50 m!
    mb.ring_arc((-1.15, 0, 6.20), 1.65, 0.10, 14, 5, "M_SpireGold", rot=(0, PI * 0.5, 0))
    mb.blade(
        [(-1.55, 0.0, 9.60), (-1.70, 0.0, 11.40), (-1.50, 0.0, 13.50)],
        [1.15, 0.72, 0.04], [0.28, 0.18, 0.02], Vector((1, 0, 0)), "M_SpireObsidian",
    )
    mb.blade(
        [(-1.35, 0.0, 9.85), (-1.45, 0.0, 11.60), (-1.35, 0.0, 13.30)],
        [0.42, 0.26, 0.03], [0.12, 0.08, 0.02], Vector((1, 0, 0)), "M_SpireGold",
    )

    # 4. Towering Jagged Winged Obsidian Stone Backrest fanning dramatically outward from behind the arch!
    mb.box((-2.25, 0, 5.40), (1.35, 5.20, 7.60), "M_SpireObsidian", bevel=0.07, taper_top=(0.82, 0.88))
    mb.box((-1.55, 0, 5.20), (0.14, 3.60, 6.40), "M_SpirePlum", bevel=0.02)
    for s in (-1.0, 1.0):
        # 4 sweeping feathered obsidian stone "crow-wing" backrest blades per side
        wing_blades = [
            # (base_y, base_z, mid_y, mid_z, tip_y, tip_z, width, is_gold)
            (1.10, 8.20, 2.35, 10.60, 3.25, 12.80, 0.92, False),
            (1.90, 6.90, 3.50, 9.20, 4.65, 11.40, 0.96, False),
            (2.40, 5.40, 4.15, 7.40, 5.35, 9.35, 0.94, False),
            (2.60, 3.90, 4.20, 5.30, 5.45, 6.80, 0.86, False),
        ]
        for by, bz, my, mz, ty, tz, w, _ in wing_blades:
            mb.blade(
                [(-2.30, s * by, bz), (-2.10, s * my, mz), (-1.75, s * ty, tz)],
                [w * 0.72, w, 0.06], [0.24, 0.18, 0.03], Vector((1, 0.12 * s, 0)), "M_SpireObsidian",
            )
            # Razor gilded rib tracing the leading edge of each obsidian wing blade
            mb.blade(
                [(-2.02, s * by, bz + 0.12), (-1.85, s * my, mz + 0.14), (-1.56, s * ty, tz + 0.06)],
                [w * 0.22, w * 0.24, 0.03], [0.09, 0.07, 0.02], Vector((1, 0.12 * s, 0)), "M_SpireGold",
            )

        # 5. Flanking Gothic Obsidian Spires anchoring the outer wings at Y = +-4.70 m (Z = 0 .. 10.8 m)
        sy_sp = s * 4.70
        mb.box((-0.65, sy_sp, 0.85), (2.10, 1.60, 1.70), "M_SpireObsidian", bevel=0.06)
        mb.box((-0.65, sy_sp, 4.80), (1.56, 1.44, 6.40), "M_SpireObsidian", bevel=0.05, taper_top=(0.76, 0.76))
        mb.box((0.10, sy_sp, 4.80), (0.14, 0.42, 4.90), "M_SpirePlum", bevel=0.02)
        mb.box((-0.65, sy_sp, 8.10), (1.68, 1.56, 0.30), "M_SpireGold", bevel=0.03)
        mb.prism((-0.65, sy_sp, 9.52), 0.68, 0.04, 2.65, 8, "M_SpireObsidian", bevel=0.0, phase=PI / 8)
        # Ember brazier sconce facing forward on each flanking spire
        mb.box((0.32, sy_sp, 4.45), (0.42, 0.44, 0.26), "M_SpireGold", bevel=0.03)
        mb.jewel((0.36, sy_sp, 4.90), (0.24, 0.24, 0.40), "M_SpireGlow", sides=6)

    return mb.build_and_export(shift_min_z=True)


# ============================================================================
# 15. SM_BossGlacierRook (~2.4 x 2.8 x 3.5 m, hulking ice-armored bird-knight)
# ============================================================================

def build_boss_glacier_rook():
    mb = MeshBuilder("SM_BossGlacierRook", ["M_RookArmor", "M_RookIce", "M_RookGold", "M_BossCore"])

    # 1. Massive Armored Greaves & 3-Talon War-Boots planted cleanly at Z = 0 (wide juggernaut stance)
    for s in (-1.0, 1.0):
        ly = s * 0.58
        # Heavy plated sabaton foot block + 3 forward armored talons + rear spur
        mb.box((0.06, ly, 0.14), (0.64, 0.50, 0.28), "M_RookArmor", bevel=0.04, taper_top=(0.82, 0.84))
        for ti, (ty_off, tlen, tyaw) in enumerate([(-0.18, 0.38, -0.22), (0.0, 0.46, 0.0), (0.18, 0.38, 0.22)]):
            mb.crystal((0.28, ly + ty_off, 0.10), (math.cos(tyaw), math.sin(tyaw), -0.14), tlen, 0.11, 5, "M_RookGold" if ti == 1 else "M_RookArmor", mid_ratio=0.55, seed=150 + ti)
        mb.crystal((-0.24, ly, 0.12), (-1.0, 0.0, -0.15), 0.30, 0.10, 5, "M_RookArmor", mid_ratio=0.55, seed=155)
        # Thick faceted steel greave shin & armored thigh (Z = 0.24 .. 1.38)
        mb.prism((0.02, ly, 0.62), 0.29, 0.34, 0.78, 8, "M_RookArmor", bevel=0.03)
        # Angular gilded knee-guard & frost-ice shin crest
        mb.box((0.30, ly, 0.96), (0.24, 0.38, 0.34), "M_RookGold", rot=(0, 0.20, 0), bevel=0.03, taper_top=(0.8, 0.7))
        mb.crystal((0.24, ly, 0.78), (0.55, s * 0.18, 0.82), 0.44, 0.11, 5, "M_RookIce", seed=int(160 + s))
        mb.prism((-0.02, ly * 0.96, 1.18), 0.34, 0.38, 0.48, 8, "M_RookArmor", bevel=0.03)

    # 2. Armored Pelvis, Crenellated War-Belt & Layered Tasset Plates (Z = 1.15 .. 1.62)
    mb.prism((0.0, 0.0, 1.38), 0.74, 0.84, 0.44, 8, "M_RookArmor", bevel=0.04, scale_xy=(0.88, 1.14), phase=PI / 8)
    mb.prism((0.0, 0.0, 1.54), 0.86, 0.88, 0.18, 8, "M_RookGold", bevel=0.025, scale_xy=(0.90, 1.15), phase=PI / 8)
    mb.box((0.76, 0.0, 1.48), (0.18, 0.44, 0.34), "M_RookGold", bevel=0.03)
    # Front/side armored tasset plates hanging over thighs
    for s in (-1.0, 1.0):
        mb.box((0.38, s * 0.62, 1.16), (0.34, 0.46, 0.56), "M_RookArmor", rot=(s * 0.16, -0.18, s * 0.24), bevel=0.03, taper_top=(0.85, 0.82))
        mb.box((0.00, s * 0.88, 1.18), (0.52, 0.18, 0.52), "M_RookArmor", rot=(s * 0.22, 0.0, 0.0), bevel=0.03)
    # Armored frost-ice tail bustle extending to -X (balances ~2.4 m X silhouette)
    mb.box((-0.72, 0.0, 1.44), (0.62, 0.78, 0.44), "M_RookArmor", rot=(0, -0.28, 0), bevel=0.04, taper_top=(0.74, 0.78))
    for s in (-1.0, 0.0, 1.0):
        mb.crystal((-0.86, s * 0.30, 1.52), (-0.88, s * 0.20, 0.42), 0.48 if s == 0 else 0.38, 0.13, 5, "M_RookIce", seed=int(170 + s))

    # 3. Hulking Broad Plated Breastplate & Hunched Back Carapace (Z = 1.56 .. 2.74)
    chest_rings = []
    for z, rx, ry, ox in [
        (1.56, 0.72, 0.92, 0.00),
        (1.94, 0.92, 1.14, 0.08),
        (2.38, 0.96, 1.18, 0.04),
        (2.74, 0.74, 0.90, -0.06),
    ]:
        ring = []
        for i in range(10):
            a = TAU * i / 10
            keel = 1.14 if math.cos(a) > 0.6 else 1.0
            ring.append((ox + math.cos(a) * rx * keel, math.sin(a) * ry, z))
        chest_rings.append(ring)
    mb.loft(chest_rings, "M_RookArmor")

    # Sculpted Gilded Chest Plate Ribs, Gorget Collar & Blazing Boss Core
    mb.box((0.92, 0.0, 2.18), (0.28, 0.78, 0.76), "M_RookGold", rot=(0, -0.10, 0), bevel=0.03, taper_top=(0.90, 1.14))
    mb.jewel((1.05, 0.0, 2.18), (0.14, 0.28, 0.34), "M_BossCore", sides=6)
    mb.ring_arc((0.06, 0.0, 2.68), 0.64, 0.12, 10, 5, "M_RookGold", scale=(1.02, 1.12, 1.0))
    # Back glacier crystal spines erupting from hunched carapace
    for idx, (bx, by, bz, ax, length, rad) in enumerate([
        (-0.84, 0.0, 2.42, (-0.72, 0.0, 0.68), 0.88, 0.24),
        (-0.78, 0.42, 2.28, (-0.64, 0.34, 0.68), 0.72, 0.18),
        (-0.78, -0.42, 2.28, (-0.64, -0.34, 0.68), 0.72, 0.18),
    ]):
        mb.crystal((bx, by, bz), ax, length, rad, 5, "M_RookIce", seed=180 + idx)

    # 4. Massive Broad Glacier Crystal Pauldrons (spanning Y = +-1.40 m -> 2.80 m total width!) & Armored Arms
    for s in (-1.0, 1.0):
        # Heavy curved armor pauldron dome
        mb.box((0.02, s * 1.02, 2.48), (0.92, 0.62, 0.58), "M_RookArmor", rot=(s * 0.26, 0.06, 0), bevel=0.05, taper_top=(0.86, 0.82))
        mb.box((0.08, s * 1.12, 2.52), (0.94, 0.16, 0.48), "M_RookGold", rot=(s * 0.26, 0.06, 0), bevel=0.03)
        # Jagged glacier crystal clusters bursting outward & upward from each pauldron
        mb.crystal((0.04, s * 1.04, 2.64), (0.04, s * 0.36, 0.93), 0.82, 0.22, 6, "M_RookIce", seed=int(190 + s * 2))
        mb.crystal((-0.22, s * 1.00, 2.56), (-0.24, s * 0.40, 0.88), 0.62, 0.17, 5, "M_RookIce", seed=int(195 + s * 2))
        mb.crystal((0.26, s * 0.98, 2.58), (0.26, s * 0.36, 0.89), 0.54, 0.15, 5, "M_RookIce", seed=int(200 + s * 2))

        # Thick armored juggernaut upper arm + forearm braced forward (ready for SM_Rook_ShieldL/R mount!)
        mb.tube(
            [(0.06, s * 0.94, 2.28), (0.18, s * 1.04, 1.82), (0.56, s * 0.96, 1.62)],
            [0.26, 0.23, 0.22], sides=7, mat="M_RookArmor",
        )
        # Gilded vambrace cuff & armored gauntlet fist
        mb.prism((0.66, s * 0.90, 1.58), 0.24, 0.20, 0.28, 6, "M_RookGold", rot=(0, PI * 0.44, -s * 0.18), bevel=0.02)
        mb.crystal((0.12, s * 1.12, 1.78), (-0.35, s * 0.68, -0.64), 0.38, 0.11, 5, "M_RookIce", seed=int(205 + s))

    # 5. Horned Rook-Crest Avian War Helm with Glowing Visor Core (Z = 2.68 .. 3.50 m)
    mb.prism((0.14, 0.0, 2.98), 0.48, 0.44, 0.58, 8, "M_RookArmor", bevel=0.04, scale_xy=(1.12, 0.96), phase=PI / 8)
    # Forged armored avian war-beak jutting boldly forward (+X -> X ~ +1.05 m)
    mb.tube(
        [(0.52, 0.0, 2.92), (0.86, 0.0, 2.86), (1.06, 0.0, 2.66)],
        [(0.22, 0.20), (0.14, 0.13), (0.02, 0.02)], sides=6, mat="M_RookGold",
    )
    # Menacing glowing visor core slit recessed under the brow
    mb.box((0.62, 0.0, 3.04), (0.16, 0.52, 0.14), "M_BossCore", bevel=0.02)
    mb.box((0.58, 0.0, 3.16), (0.34, 0.64, 0.12), "M_RookGold", bevel=0.02)
    # Crenellated Castle-Rook Crown Battlements (4 merlons crowning the helmet!)
    for i in range(4):
        a = i * PI * 0.5 + PI * 0.25
        mb.box((0.14 + math.cos(a) * 0.34, math.sin(a) * 0.32, 3.34), (0.20, 0.20, 0.24), "M_RookGold", rot=(0, 0, a), bevel=0.02)
    # Twin Swept Glacial Ice War Horns rising to Z = 3.50 m
    for s in (-1.0, 1.0):
        mb.tube(
            [(0.18, s * 0.36, 3.14), (0.12, s * 0.62, 3.30), (0.28, s * 0.72, 3.50)],
            [0.14, 0.10, 0.02], sides=6, mat="M_RookIce",
        )

    return mb.build_and_export(shift_min_z=True)


# ============================================================================
# 16 & 17. SM_Rook_ShieldL & SM_Rook_ShieldR (~0.8 x 1.2 x 1.7 m each, pivot=(0,0,0))
# ============================================================================

def build_rook_shield(side_tag, sy):
    """Jagged glacial bastion tower shield pivoted at inner arm-mount (0,0,0).
    Blender +Y (sy=+1) maps to UE -Y (Left); Blender -Y (sy=-1) maps to UE +Y (Right).
    """
    mb = MeshBuilder(f"SM_Rook_Shield{side_tag}", ["M_RookArmor", "M_RookIce", "M_RookGold"])

    # Guard orientation: shield broad face guards forward (+X) and canted outward (sy*Y)
    # Yaw ~ 30 deg gives ~0.80 x 1.20 x 1.70 m world bounds while looking aggressive & heroic!
    yaw = sy * math.radians(30.0)
    rot_eul = Euler((0.0, math.radians(-5.0), yaw), "XYZ")
    rot_m = rot_eul.to_matrix()

    def xf(pt):
        return tuple(rot_m @ Vector(pt))

    # Inner forged arm-mount bracer cuff & grip bar centered cleanly at pivot (0, 0, 0)
    mb.box(xf((0.00, 0.0, 0.0)), (0.16, 0.28, 0.38), "M_RookGold", rot=tuple(rot_eul), bevel=0.02)
    mb.box(xf((0.10, 0.0, 0.0)), (0.14, 0.42, 0.56), "M_RookArmor", rot=tuple(rot_eul), bevel=0.02)

    # Heavy faceted convex V-keel steel tower shield slab (local X = 0.14..0.44, Y = +-0.44, Z = -0.65..+0.63)
    slab_specs = [
        # (z, half_y, back_x, front_edge_x, front_keel_x)
        (-0.65, 0.08, 0.18, 0.24, 0.30),
        (-0.38, 0.38, 0.14, 0.28, 0.40),
        (0.04, 0.44, 0.12, 0.28, 0.44),
        (0.46, 0.42, 0.14, 0.28, 0.40),
        (0.62, 0.30, 0.18, 0.26, 0.32),
    ]
    slab_rings = []
    for z, hy, bx, fx, kx in slab_specs:
        ring = [
            xf((kx, 0.0, z)),
            xf((fx, hy, z)),
            xf((bx, hy * 0.90, z)),
            xf((bx, -hy * 0.90, z)),
            xf((fx, -hy, z)),
        ]
        slab_rings.append(ring)
    mb.loft(slab_rings, "M_RookArmor")

    # Bold Gold Bastion Bossing, Vertical/Horizontal Reinforcing Cross-Ribs & Rook Crown Emblem
    mb.box(xf((0.40, 0.0, 0.02)), (0.14, 0.15, 1.08), "M_RookGold", rot=tuple(rot_eul), bevel=0.025)
    mb.box(xf((0.36, 0.0, 0.08)), (0.14, 0.82, 0.15), "M_RookGold", rot=tuple(rot_eul), bevel=0.025)
    # Central faceted gold bastion boss diamond
    mb.jewel(xf((0.46, 0.0, 0.08)), (0.14, 0.24, 0.28), "M_RookGold", rot=tuple(rot_eul), sides=6)
    # Crenellated gold rook merlons along the top bastion brow
    for by in (-0.24, 0.0, 0.24):
        mb.box(xf((0.30, by, 0.62)), (0.16, 0.14, 0.16), "M_RookGold", rot=tuple(rot_eul), bevel=0.02)

    # Razor Glacial Ice Rims & Jagged Ramming Crystal Spikes framing top, outer flanks, and bottom!
    ice_spikes = [
        # (local_base, local_axis, length, radius, seed)
        ((0.28, 0.0, 0.60), (0.12, 0.0, 0.99), 0.26, 0.12, 601),              # Top central glacier crown
        ((0.26, sy * 0.38, 0.38), (0.18, sy * 0.72, 0.66), 0.30, 0.12, 602),  # Outer upper jagged rim
        ((0.26, sy * 0.42, 0.04), (0.20, sy * 0.94, 0.18), 0.28, 0.12, 603),  # Outer mid razor blade
        ((0.26, sy * 0.36, -0.30), (0.18, sy * 0.80, -0.56), 0.26, 0.11, 604),# Outer lower glacier barb
        ((0.26, -sy * 0.38, 0.32), (0.16, -sy * 0.76, 0.62), 0.24, 0.10, 605),# Inner upper barb
        ((0.26, -sy * 0.40, -0.10), (0.16, -sy * 0.88, -0.24), 0.22, 0.10, 606),# Inner lower barb
        ((0.28, 0.0, -0.60), (0.14, 0.0, -0.99), 0.24, 0.12, 607),            # Bottom ice ramming spike
    ]
    for base, ax, length, rad, seed in ice_spikes:
        mb.crystal(xf(base), rot_m @ Vector(ax), length, rad, 5, "M_RookIce", mid_ratio=0.55, seed=seed)

    # Ice glaze bevel slabs sheathing outer shield shoulders
    for side in (-1.0, 1.0):
        mb.box(xf((0.31, side * 0.42, 0.04)), (0.12, 0.11, 0.88), "M_RookIce", rot=tuple(rot_eul), bevel=0.02, taper_top=(0.8, 0.8))

    return mb.build_and_export(shift_min_z=False)


# ============================================================================
# 18. SM_BossMalcor (~1.9 x 2.1 x 3.2 m, sleek regal Obsidian Crow King)
# ============================================================================

def build_boss_malcor():
    mb = MeshBuilder("SM_BossMalcor", ["M_MalcorObsidian", "M_MalcorGold", "M_MalcorPlum", "M_BossCore"])

    # 1. Tall Aristocratic Taloned Avian Legs & Gilded Raptor Sabatons (Z = 0 .. 1.18 m)
    for s in (-1.0, 1.0):
        ly = s * 0.36
        # Slender armored obsidian avian foot & 3 lethal gilded claws planted at Z = 0
        mb.box((0.05, ly, 0.09), (0.42, 0.26, 0.18), "M_MalcorObsidian", bevel=0.025)
        for ti, (ty_off, tlen, tyaw) in enumerate([(-0.11, 0.34, -0.24), (0.0, 0.42, 0.0), (0.11, 0.34, 0.24)]):
            mb.crystal((0.20, ly + ty_off, 0.08), (math.cos(tyaw), math.sin(tyaw), -0.14), tlen, 0.065, 5, "M_MalcorGold", mid_ratio=0.52, seed=210 + ti)
        mb.crystal((-0.14, ly, 0.10), (-1.0, 0.0, -0.18), 0.24, 0.055, 5, "M_MalcorGold", mid_ratio=0.52, seed=215)
        # Sleek digitigrade-inspired armored obsidian legs
        mb.tube(
            [(0.02, ly, 0.14), (-0.08, ly, 0.56), (0.06, ly * 0.92, 0.94), (0.00, ly * 0.78, 1.24)],
            [0.13, 0.11, 0.16, 0.19], sides=7, mat="M_MalcorObsidian",
        )
        # Razor gilded shin blade & knee spike
        mb.blade(
            [(0.10, ly, 0.24), (0.18, ly, 0.66), (0.24, ly * 0.94, 1.06)],
            [0.08, 0.12, 0.02], [0.04, 0.05, 0.015], Vector((0, s, 0)), "M_MalcorGold",
        )

    # 2. Slender Regal Armored Raven Torso & Fluted Obsidian Cuirass (Z = 1.18 .. 2.46 m)
    torso_rings = []
    for z, rx, ry, ox in [
        (1.18, 0.34, 0.42, 0.00),
        (1.48, 0.30, 0.38, 0.02),   # Aristocratic narrow waist
        (1.88, 0.46, 0.58, 0.06),   # Broad predatory chest
        (2.26, 0.52, 0.66, 0.04),   # Sharp armored shoulders
        (2.48, 0.34, 0.40, 0.02),   # Neck gorget base
    ]:
        ring = []
        for i in range(10):
            a = TAU * i / 10
            keel = 1.18 if math.cos(a) > 0.55 else 1.0
            ring.append((ox + math.cos(a) * rx * keel, math.sin(a) * ry, z))
        torso_rings.append(ring)
    mb.loft(torso_rings, "M_MalcorObsidian")

    # Gilded Royal Waist Belt, Rib Filigree & Glowing Sovereign Chest Core
    mb.ring_arc((0.02, 0.0, 1.46), 0.38, 0.065, 10, 5, "M_MalcorGold", scale=(0.94, 1.12, 1.0))
    for s in (-1.0, 1.0):
        mb.tube(
            [(0.48, 0.0, 1.72), (0.44, s * 0.34, 2.02), (0.28, s * 0.60, 2.34)],
            [0.045, 0.052, 0.042], sides=5, mat="M_MalcorGold",
        )
    mb.jewel((0.58, 0.0, 2.04), (0.12, 0.18, 0.30), "M_BossCore", sides=6)
    # Front royal plum monarch tabard sash hanging between legs
    mb.blade(
        [(0.34, 0.0, 1.44), (0.40, 0.0, 0.92), (0.34, 0.0, 0.34)],
        [0.42, 0.36, 0.04], [0.05, 0.04, 0.015], Vector((1, 0, 0)), "M_MalcorPlum",
    )
    mb.blade(
        [(0.38, 0.0, 1.42), (0.43, 0.0, 0.92), (0.37, 0.0, 0.42)],
        [0.10, 0.08, 0.02], [0.03, 0.025, 0.01], Vector((1, 0, 0)), "M_MalcorGold",
    )

    # 3. Sweeping Tattered Royal Storm-Cape Mantle & High Jagged Gothic Collar (X back to -1.10, Y to +-1.04!)
    # Sculpted 5 billowing jagged storm-plum cape panels fanning backward & outward
    cape_panels = [
        # (s_y, top_y, mid_x, mid_y, bot_x, bot_y, bot_z, w_mid)
        (0.0, 0.00, -0.68, 0.00, -1.10, 0.00, 0.24, 0.64),
        (1.0, 0.34, -0.58, 0.58, -0.96, 0.78, 0.36, 0.54),
        (-1.0, -0.34, -0.58, -0.58, -0.96, -0.78, 0.36, 0.54),
        (1.0, 0.54, -0.34, 0.80, -0.66, 0.94, 0.66, 0.44),
        (-1.0, -0.54, -0.34, -0.80, -0.66, -0.94, 0.66, 0.44),
    ]
    for sy_p, ty, mx, my, bx, by, bz, wm in cape_panels:
        mb.blade(
            [(-0.24, ty, 2.34), (mx, my, 1.38), (bx, by, bz)],
            [wm * 0.72, wm, 0.05], [0.08, 0.06, 0.02], Vector((0.88, 0.32 * sy_p, 0.18)), "M_MalcorPlum",
        )
    # High dramatic obsidian & gold jagged crow-king collar framing the neck and head
    for s in (-1.0, 1.0):
        mb.blade(
            [(-0.14, s * 0.34, 2.38), (-0.34, s * 0.56, 2.66), (-0.42, s * 0.68, 2.94)],
            [0.34, 0.42, 0.04], [0.08, 0.06, 0.02], Vector((0.85, s * 0.5, 0.1)), "M_MalcorObsidian",
        )
        mb.blade(
            [(-0.08, s * 0.36, 2.40), (-0.26, s * 0.58, 2.68), (-0.34, s * 0.70, 2.92)],
            [0.09, 0.10, 0.02], [0.035, 0.03, 0.01], Vector((0.85, s * 0.5, 0.1)), "M_MalcorGold",
        )

    # 4. Razor Armored Obsidian Shoulder Mantles & Sleek Clawed Royal Arms
    for s in (-1.0, 1.0):
        # Swept raven-feather armored pauldrons
        mb.blade(
            [(0.04, s * 0.46, 2.36), (-0.06, s * 0.78, 2.40), (-0.20, s * 1.02, 2.26)],
            [0.44, 0.48, 0.04], [0.12, 0.10, 0.02], Vector((0.15, 0.2 * s, 0.96)), "M_MalcorObsidian",
        )
        mb.blade(
            [(0.10, s * 0.52, 2.40), (0.00, s * 0.84, 2.44), (-0.12, s * 1.05, 2.30)],
            [0.14, 0.16, 0.02], [0.05, 0.04, 0.015], Vector((0.15, 0.2 * s, 0.96)), "M_MalcorGold",
        )
        # Slender aristocratic arms with gilded clawed hands poised aggressively
        mb.tube(
            [(0.04, s * 0.60, 2.24), (-0.04, s * 0.76, 1.82), (0.34, s * 0.84, 1.56)],
            [0.14, 0.11, 0.10], sides=6, mat="M_MalcorObsidian",
        )
        mb.blade(
            [(-0.06, s * 0.78, 1.84), (-0.18, s * 0.92, 1.72), (-0.34, s * 0.98, 1.52)],
            [0.12, 0.14, 0.02], [0.04, 0.03, 0.01], Vector((0.4, s, 0.2)), "M_MalcorGold",
        )
        # 3 long razor gilded raptor claws per hand
        for ci, dz in enumerate((-0.07, 0.0, 0.07)):
            mb.crystal((0.36, s * 0.84, 1.55 + dz), (0.88, s * 0.22, -0.38 + dz * 2.0), 0.30, 0.035, 4, "M_MalcorGold", mid_ratio=0.45, seed=220 + ci)

    # 5. Curved Sharp Obsidian Crow-Beak Helm, Sovereign Eyes & Jagged Golden King's Crown (Z = 2.46 .. 3.20 m)
    mb.prism((0.06, 0.0, 2.68), 0.30, 0.28, 0.44, 8, "M_MalcorObsidian", bevel=0.03, scale_xy=(1.22, 0.94), phase=PI / 8)
    # Sleek razor-curved predatory obsidian raven beak with gilded ridge crest (X reaching +0.80 m!)
    mb.tube(
        [(0.34, 0.0, 2.69), (0.62, 0.0, 2.65), (0.80, 0.0, 2.50)],
        [(0.14, 0.12), (0.08, 0.07), (0.015, 0.015)], sides=6, mat="M_MalcorObsidian",
    )
    mb.blade(
        [(0.28, 0.0, 2.78), (0.58, 0.0, 2.72), (0.78, 0.0, 2.54)],
        [0.08, 0.06, 0.015], [0.03, 0.025, 0.01], Vector((0, 1, 0)), "M_MalcorGold",
    )
    # Fierce angled glowing sovereign eyes + swept obsidian brow blades
    for s in (-1.0, 1.0):
        mb.jewel((0.34, s * 0.17, 2.74), (0.06, 0.11, 0.055), "M_BossCore", rot=(s * 0.35, 0.0, s * 0.25), sides=4)
        mb.blade(
            [(0.24, s * 0.22, 2.82), (0.00, s * 0.34, 2.88), (-0.34, s * 0.40, 2.98)],
            [0.14, 0.12, 0.02], [0.04, 0.03, 0.01], Vector((0, s, 0.3)), "M_MalcorObsidian",
        )

    # Jagged Regal Golden King's Crown (Z = 2.84 .. 3.20 m) with 5 razor sovereign tines + glowing front gem
    mb.ring_arc((0.06, 0.0, 2.88), 0.31, 0.055, 10, 5, "M_MalcorGold", scale=(1.12, 0.98, 1.0))
    crown_tines = [
        (0.00, 0.34, 0.08),   # Tall front sovereign peak -> Z = 3.20 m
        (0.62, 0.26, 0.065),
        (-0.62, 0.26, 0.065),
        (1.45, 0.22, 0.06),
        (-1.45, 0.22, 0.06),
    ]
    for ang, h, r in crown_tines:
        cx = 0.06 + math.cos(ang) * 0.32
        cy = math.sin(ang) * 0.29
        mb.crystal((cx, cy, 2.87), (math.cos(ang) * 0.24, math.sin(ang) * 0.24, 0.97), h, r, 4, "M_MalcorGold", mid_ratio=0.35, seed=230)
    mb.jewel((0.40, 0.0, 2.92), (0.05, 0.07, 0.11), "M_BossCore", sides=4)

    return mb.build_and_export(shift_min_z=True)


# ============================================================================
# 19 & 20. SM_Malcor_WingL & SM_Malcor_WingR (~1.4 x 2.6 x 1.8 m each, pivot=(0,0,0))
# ============================================================================

def build_malcor_wing(side_tag, sy):
    """Sweeping layered armored obsidian raven wing pivoted at shoulder root (0,0,0).
    Matches Duck's SM_Tengu_WingL/R & SM_Moth_WingL/R handedness:
      - WingL (sy=+1) extends in Blender +Y -> imports into UE as -Y (Left)
      - WingR (sy=-1) extends in Blender -Y -> imports into UE as +Y (Right)
    """
    mb = MeshBuilder(f"SM_Malcor_Wing{side_tag}", ["M_MalcorObsidian", "M_MalcorGold", "M_BossCore"])

    # 1. Armored Obsidian Leading-Edge Wing Spar arching up & outward from shoulder root (0,0,0)
    spar_pts = [
        (0.00, 0.00, 0.00),
        (-0.15, sy * 0.50, 0.46),
        (-0.34, sy * 1.06, 0.90),
        (-0.60, sy * 1.64, 1.00),
        (-0.88, sy * 2.12, 0.80),
    ]
    mb.tube(spar_pts, [0.11, 0.095, 0.085, 0.062, 0.022], sides=7, mat="M_MalcorObsidian")

    # Gilded leading-edge armor trim sheath + glowing sovereign energy vein tracing the wing arch
    gold_spar = [(p[0] + 0.06, p[1], p[2] + 0.04) for p in spar_pts]
    mb.tube(gold_spar, [0.052, 0.055, 0.050, 0.036, 0.014], sides=5, mat="M_MalcorGold")
    core_vein = [(p[0] + 0.02, p[1], p[2] - 0.07) for p in spar_pts[:-1]]
    mb.tube(core_vein, [0.038, 0.036, 0.032, 0.016], sides=4, mat="M_BossCore")

    # Predatory gilded wing-knuckle claw crest at high wing arch (reaching Z ~ +1.22 m)
    mb.blade(
        [(-0.34, sy * 1.06, 0.90), (-0.16, sy * 1.18, 1.10), (0.04, sy * 1.26, 1.22)],
        [0.18, 0.12, 0.02], [0.055, 0.04, 0.01], Vector((0, sy, 0.25)), "M_MalcorGold",
    )

    # 2. 10 Sweeping Overlapping Layered Armored Obsidian Raven Primary & Secondary Feathers
    # Swept generously outward (sy*Y) and back (-X) so feathers overlap into a predatory crow-wing fan!
    feather_specs = [
        # (t_spar, span_y, sweep_x, drop_z, width, gilded_tip, has_vein)
        (0.98, 0.56, -0.50, -0.14, 0.36, True, True),     # Outer primary 1 -> Y ~ 2.60, X ~ -1.38
        (0.90, 0.64, -0.48, -0.38, 0.38, True, False),    # Outer primary 2
        (0.81, 0.66, -0.46, -0.66, 0.40, True, True),     # Primary 3
        (0.72, 0.62, -0.42, -0.92, 0.40, True, False),    # Primary 4
        (0.62, 0.56, -0.36, -1.14, 0.38, False, True),    # Mid primary 5
        (0.52, 0.48, -0.32, -1.26, 0.38, True, False),    # Secondary 6
        (0.42, 0.42, -0.28, -1.24, 0.36, False, True),    # Secondary 7
        (0.32, 0.34, -0.24, -1.10, 0.34, True, False),    # Secondary 8
        (0.22, 0.28, -0.20, -0.92, 0.32, False, False),   # Inner secondary 9
        (0.12, 0.22, -0.16, -0.68, 0.28, False, False),   # Inner covert root -> Z ~ -0.55
    ]
    for t_s, fy, sx, dz, fw, gilded_tip, has_vein in feather_specs:
        idx_f = t_s * (len(spar_pts) - 1)
        i0 = min(len(spar_pts) - 2, int(idx_f))
        frac = idx_f - i0
        p0 = Vector(spar_pts[i0]).lerp(Vector(spar_pts[i0 + 1]), frac)
        p1 = p0 + Vector((sx * 0.44, sy * fy * 0.42, dz * 0.38))
        p2 = p0 + Vector((sx * 0.80, sy * fy * 0.78, dz * 0.74))
        p3 = p0 + Vector((sx * 1.06, sy * fy * 1.00, dz * 1.00))

        if gilded_tip:
            # Obsidian feather body (0..66%) + razor gilded primary blade tip (60..100%)
            mb.blade(
                [p0, p1, p2],
                [fw * 0.64, fw, fw * 0.80], [0.042, 0.030, 0.022],
                Vector((1.0, 0.0, 0.22)), "M_MalcorObsidian",
            )
            p_join = p1.lerp(p2, 0.76)
            mb.blade(
                [p_join, p2, p3],
                [fw * 0.84, fw * 0.72, 0.015], [0.025, 0.020, 0.008],
                Vector((1.0, 0.0, 0.22)), "M_MalcorGold",
            )
        else:
            mb.blade(
                [p0, p1, p2, p3],
                [fw * 0.64, fw, fw * 0.78, 0.015], [0.042, 0.030, 0.020, 0.008],
                Vector((1.0, 0.0, 0.22)), "M_MalcorObsidian",
            )

        if has_vein:
            # Sleek glowing sovereign energy quill vein inlaid along the feather spine
            v0 = p0 + Vector((0.038, 0.0, 0.01))
            v1 = p1 + Vector((0.038, 0.0, 0.01))
            v2 = p2 + Vector((0.028, 0.0, 0.01))
            mb.tube([v0, v1, v2], [0.018, 0.015, 0.006], sides=4, mat="M_BossCore")

    # 3. Layered Upper Shoulder Covert Armor Feathers for rich overlapping wing depth
    for t_c in (0.14, 0.30, 0.46, 0.62, 0.78):
        idx_f = t_c * (len(spar_pts) - 1)
        i0 = min(len(spar_pts) - 2, int(idx_f))
        p0 = Vector(spar_pts[i0]).lerp(Vector(spar_pts[i0 + 1]), idx_f - i0) + Vector((0.04, 0.0, 0.03))
        p1 = p0 + Vector((-0.16, sy * 0.26, -0.24))
        p2 = p0 + Vector((-0.30, sy * 0.46, -0.50))
        mb.blade(
            [p0, p1, p2],
            [0.24, 0.28, 0.02], [0.030, 0.022, 0.008],
            Vector((1.0, 0.0, 0.25)), "M_MalcorGold" if t_c > 0.55 else "M_MalcorObsidian",
        )

    return mb.build_and_export(shift_min_z=False)


# ============================================================================
# Asset Contract Registry, Build Runner, Strict Verification & Preview Renderer
# ============================================================================

ASSET_SPECS = [
    # (name, builder_fn, target_dims, expected_slots, grounded, tri_band, kind)
    ("SM_GlacierArch", build_glacier_arch, (3.2, 12.2, 9.6),
     ["M_FrostStone", "M_FrostIce", "M_FrostSnow", "M_FrostGlow"], True, (1200, 3500), "arch"),
    ("SM_GlacierSpire", build_glacier_spire, (3.4, 3.4, 7.6),
     ["M_FrostStone", "M_FrostIce", "M_FrostSnow"], True, (400, 2500), "prop"),
    ("SM_FrozenFloe", build_frozen_floe, (4.4, 4.4, 1.2),
     ["M_FrostIce", "M_FrostSnow", "M_FrostStone"], True, (400, 2500), "floe"),
    ("SM_SnowPine", build_snow_pine, (6.8, 6.8, 7.6),
     ["M_FrostBark", "M_FrostPine", "M_FrostSnow"], True, (400, 2500), "pine"),
    ("SM_MoonArch", build_moon_arch, (3.0, 12.0, 10.6),
     ["M_MoonSlate", "M_MoonTrim", "M_MoonGlow"], True, (1200, 3500), "arch"),
    ("SM_MoonObelisk", build_moon_obelisk, (2.3, 2.3, 9.2),
     ["M_MoonSlate", "M_MoonTrim", "M_MoonGlow"], True, (400, 2500), "prop"),
    ("SM_MoonBridgePier", build_moon_bridge_pier, (2.0, 2.0, 4.6),
     ["M_MoonSlate", "M_MoonTrim", "M_MoonGlow"], True, (400, 2500), "prop"),
    ("SM_CragPeak", build_crag_peak, (12.0, 10.0, 16.0),
     ["M_CragRock", "M_CragTop"], True, (400, 2500), "prop"),
    ("SM_BasaltCluster", build_basalt_cluster, (3.6, 3.6, 8.6),
     ["M_CalderaBasalt", "M_CalderaObsidian", "M_CalderaLava"], True, (400, 2500), "prop"),
    ("SM_CalderaGate", build_caldera_gate, (3.4, 13.0, 10.6),
     ["M_CalderaBasalt", "M_CalderaObsidian", "M_CalderaLava"], True, (1200, 3500), "arch"),
    ("SM_VolcanicVent", build_volcanic_vent, (5.2, 5.2, 1.2),
     ["M_CalderaBasalt", "M_CalderaObsidian", "M_CalderaLava"], True, (400, 2500), "floe"),
    ("SM_SpireButtress", build_spire_buttress, (3.2, 3.2, 12.0),
     ["M_SpireObsidian", "M_SpirePlum", "M_SpireGold", "M_SpireGlow"], True, (400, 2500), "prop"),
    ("SM_SpireGate", build_spire_gate, (3.4, 13.2, 11.8),
     ["M_SpireObsidian", "M_SpirePlum", "M_SpireGold", "M_SpireGlow"], True, (1200, 3500), "arch"),
    ("SM_CrowThrone", build_crow_throne, (6.5, 11.0, 13.5),
     ["M_SpireObsidian", "M_SpirePlum", "M_SpireGold", "M_SpireGlow"], True, (1200, 3500), "hero"),
    ("SM_BossGlacierRook", build_boss_glacier_rook, (2.4, 2.8, 3.5),
     ["M_RookArmor", "M_RookIce", "M_RookGold", "M_BossCore"], True, (1200, 3500), "boss"),
    ("SM_Rook_ShieldL", lambda: build_rook_shield("L", 1.0), (0.8, 1.2, 1.7),
     ["M_RookArmor", "M_RookIce", "M_RookGold"], False, (400, 2500), "attach"),
    ("SM_Rook_ShieldR", lambda: build_rook_shield("R", -1.0), (0.8, 1.2, 1.7),
     ["M_RookArmor", "M_RookIce", "M_RookGold"], False, (400, 2500), "attach"),
    ("SM_BossMalcor", build_boss_malcor, (1.9, 2.1, 3.2),
     ["M_MalcorObsidian", "M_MalcorGold", "M_MalcorPlum", "M_BossCore"], True, (1200, 3500), "boss"),
    ("SM_Malcor_WingL", lambda: build_malcor_wing("L", 1.0), (1.4, 2.6, 1.8),
     ["M_MalcorObsidian", "M_MalcorGold", "M_BossCore"], False, (400, 2500), "wing_l"),
    ("SM_Malcor_WingR", lambda: build_malcor_wing("R", -1.0), (1.4, 2.6, 1.8),
     ["M_MalcorObsidian", "M_MalcorGold", "M_BossCore"], False, (400, 2500), "wing_r"),
]


def verify_all():
    print("\n=== VERIFYING ALL 20 CAMPAIGN BIOME & BOSS GLBs ===", flush=True)
    failures = []
    rows = []

    for name, _, target_dims, expected_slots, grounded, (min_tri, max_tri), kind in ASSET_SPECS:
        glb_path = OUT_DIR / f"{name}.glb"
        if not glb_path.exists() or glb_path.stat().st_size == 0:
            failures.append(f"{name}: missing or empty GLB")
            continue

        bpy.ops.wm.read_factory_settings(use_empty=True)
        bpy.ops.import_scene.gltf(filepath=str(glb_path))
        mesh_objs = [o for o in bpy.context.scene.objects if o.type == "MESH"]
        if len(mesh_objs) != 1:
            failures.append(f"{name}: expected 1 mesh object, got {len(mesh_objs)}")
            continue

        obj = mesh_objs[0]
        mesh = obj.data
        vs = [obj.matrix_world @ v.co for v in mesh.vertices]
        xs = [v.x for v in vs]
        ys = [v.y for v in vs]
        zs = [v.z for v in vs]
        bmin = (min(xs), min(ys), min(zs))
        bmax = (max(xs), max(ys), max(zs))
        dims = (bmax[0] - bmin[0], bmax[1] - bmin[1], bmax[2] - bmin[2])
        tris = sum(max(0, len(p.vertices) - 2) for p in mesh.polygons)
        uv_ok = len(mesh.uv_layers) > 0 and len(mesh.uv_layers[0].data) > 0
        mats = [m.name for m in mesh.materials if m is not None]

        # 1. UV check
        if not uv_ok:
            failures.append(f"{name}: missing or empty UV layer")

        # 2. Exact material slots check
        if set(mats) != set(expected_slots):
            failures.append(f"{name}: material slots mismatch got={mats} expected={expected_slots}")

        # 3. Triangle count check
        if not (min_tri <= tris <= max_tri):
            failures.append(f"{name}: tris={tris} outside [{min_tri}, {max_tri}]")

        # 4. Grounded min_z == 0 check
        if grounded and abs(bmin[2]) > 0.005:
            failures.append(f"{name}: grounded mesh min_z={bmin[2]:.4f} != 0")

        # 5. Dimension contract tolerance check (within +-14% of target dims)
        for ax_idx, ax_lbl in enumerate(("X", "Y", "Z")):
            t = target_dims[ax_idx]
            d = dims[ax_idx]
            rel_err = abs(d - t) / max(0.01, t)
            if rel_err > 0.14:
                failures.append(f"{name}: {ax_lbl}={d:.2f}m deviates >14% from target {t:.2f}m")

        # 6. Special geometric checks
        extra = ""
        if kind == "arch":
            # Compute clear central opening width (for Z < 6.5) and clear height (for |Y| < 3.25)
            tri_bounds = []
            for p in mesh.polygons:
                pvs = [vs[i] for i in p.vertices]
                tri_bounds.append((min(v.y for v in pvs), max(v.y for v in pvs), min(v.z for v in pvs), max(v.z for v in pvs)))
            low_ys = [max(abs(y0), abs(y1)) if (y0 * y1 <= 0) else min(abs(y0), abs(y1)) for y0, y1, z0, z1 in tri_bounds if z0 < 6.50]
            clear_w = 2.0 * min(low_ys) if low_ys else 0.0
            lane_zs = [z0 for y0, y1, z0, z1 in tri_bounds if y0 < 3.25 and y1 > -3.25]
            clear_h = min(lane_zs) if lane_zs else 0.0
            extra = f"clear={clear_w:.2f}mW x {clear_h:.2f}mH"
            if clear_w < 6.50 or clear_h < 6.50:
                failures.append(f"{name}: arch opening too small ({clear_w:.2f}m W x {clear_h:.2f}m H < 6.5m)")

        elif kind == "pine":
            # Verify ALL foliage & snow vertices are strictly Z >= 2.60 m!
            foliage_slots = {i for i, m in enumerate(mesh.materials) if m and m.name in ("M_FrostPine", "M_FrostSnow")}
            foliage_zs = [vs[vi].z for p in mesh.polygons if p.material_index in foliage_slots for vi in p.vertices]
            min_fz = min(foliage_zs) if foliage_zs else 0.0
            extra = f"foliage_minZ={min_fz:.2f}m"
            if min_fz < 2.60:
                failures.append(f"{name}: foliage dips below 2.60m (min_z={min_fz:.2f}m)")

        elif kind == "wing_l":
            extra = f"BlenderY=[{bmin[1]:+.2f},{bmax[1]:+.2f}]->UE_Y=[{-bmax[1]:+.2f},{-bmin[1]:+.2f}]"
            if bmax[1] < 2.0 or abs(bmin[1]) > 0.25:
                failures.append(f"{name}: unexpected WingL pivot/span Y=[{bmin[1]:.2f},{bmax[1]:.2f}]")

        elif kind == "wing_r":
            extra = f"BlenderY=[{bmin[1]:+.2f},{bmax[1]:+.2f}]->UE_Y=[{-bmax[1]:+.2f},{-bmin[1]:+.2f}]"
            if bmin[1] > -2.0 or abs(bmax[1]) > 0.25:
                failures.append(f"{name}: unexpected WingR pivot/span Y=[{bmin[1]:.2f},{bmax[1]:.2f}]")

        rows.append((name, dims, tris, bmin[2], mats, glb_path.stat().st_size, extra))
        print(
            f"VERIFY {name:20s} | {dims[0]:5.2f} x {dims[1]:5.2f} x {dims[2]:5.2f} m "
            f"| {tris:5d} tris | minZ={bmin[2]:+.3f} | UV={uv_ok} | {mats} {extra}",
            flush=True,
        )

    if failures:
        print("\n!!! VERIFICATION FAILURES !!!", flush=True)
        for f in failures:
            print("  FAIL:", f, flush=True)
        sys.exit(1)
    else:
        print(f"\n[OK] ALL {len(rows)} CAMPAIGN BIOME & BOSS GLBs PASSED EVERY VERIFICATION CHECK!", flush=True)


def render_previews():
    """Render 4 grouped studio contact sheets in /tmp/duck_campaign_previews/ for visual QA."""
    prev_dir = Path("/tmp/duck_campaign_previews")
    prev_dir.mkdir(parents=True, exist_ok=True)
    groups = [
        ("01_frost_biome", ["SM_GlacierArch", "SM_GlacierSpire", "SM_FrozenFloe", "SM_SnowPine"]),
        ("02_moon_crag", ["SM_MoonArch", "SM_MoonObelisk", "SM_MoonBridgePier", "SM_CragPeak"]),
        ("03_caldera_spire", ["SM_BasaltCluster", "SM_CalderaGate", "SM_VolcanicVent", "SM_SpireButtress", "SM_SpireGate", "SM_CrowThrone"]),
        ("04_bosses", ["SM_BossGlacierRook", "SM_Rook_ShieldL", "SM_Rook_ShieldR", "SM_BossMalcor", "SM_Malcor_WingL", "SM_Malcor_WingR"]),
    ]

    for gname, names in groups:
        bpy.ops.wm.read_factory_settings(use_empty=True)
        scene = bpy.context.scene
        scene.render.engine = "CYCLES"
        scene.cycles.samples = 16
        scene.cycles.use_denoising = False
        scene.cycles.max_bounces = 2
        scene.render.resolution_x = 1600
        scene.render.resolution_y = 640
        scene.world = bpy.data.worlds.new("PreviewWorld")
        scene.world.use_nodes = True
        bg = scene.world.node_tree.nodes.get("Background")
        if bg:
            bg.inputs["Color"].default_value = (0.14, 0.16, 0.22, 1.0)
            bg.inputs["Strength"].default_value = 0.7

        # Place objects side by side normalized to comfortable viewing spacing
        spacing = 6.5 if gname == "04_bosses" else 15.0
        for idx, nm in enumerate(names):
            bpy.ops.import_scene.gltf(filepath=str(OUT_DIR / f"{nm}.glb"))
            obj = [o for o in bpy.context.selected_objects if o.type == "MESH"][0]
            # Normalize extreme height differences slightly only for contact sheet framing (keep bosses true-scale!)
            y_pos = (idx - (len(names) - 1) * 0.5) * spacing
            obj.location = (0.0, y_pos, 0.0 if gname != "04_bosses" or "Boss" in nm else 1.5)
            # Rotate bosses/props slightly to 3/4 view toward camera at +X
            obj.rotation_euler = (0.0, 0.0, math.radians(-26.0))

        bpy.ops.object.light_add(type="SUN", rotation=(0.65, 0.45, -0.55))
        bpy.context.object.data.energy = 3.5
        bpy.ops.object.light_add(type="SUN", rotation=(-0.45, -0.75, 0.35))
        bpy.context.object.data.energy = 1.4
        bpy.context.object.data.color = (0.65, 0.80, 1.0)

        bpy.ops.object.camera_add()
        cam = scene.camera = bpy.context.object
        cam.data.type = "ORTHO"
        span_y = max(14.0, len(names) * spacing * 1.12)
        cam.data.ortho_scale = span_y
        target_z = 2.0 if gname == "04_bosses" else 6.2
        cam.location = (38.0, 0.0, target_z + 10.5)
        cam.rotation_euler = (Vector((0.0, 0.0, target_z)) - cam.location).to_track_quat("-Z", "Y").to_euler()
        out_png = prev_dir / f"{gname}.png"
        scene.render.filepath = str(out_png)
        bpy.ops.render.render(write_still=True)
        print(f"PREVIEW rendered {out_png}", flush=True)

    # 5. Close-up assembled hero preview of Glacier Rook (+Shields) and Malcor (+Wings)
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    scene.render.engine = "CYCLES"
    scene.cycles.samples = 24
    scene.cycles.use_denoising = False
    scene.cycles.max_bounces = 2
    scene.render.resolution_x = 1600
    scene.render.resolution_y = 800
    scene.world = bpy.data.worlds.new("PreviewWorld")
    scene.world.use_nodes = True
    bg = scene.world.node_tree.nodes.get("Background")
    if bg:
        bg.inputs["Color"].default_value = (0.12, 0.14, 0.20, 1.0)
        bg.inputs["Strength"].default_value = 0.75

    def place(nm, loc):
        bpy.ops.import_scene.gltf(filepath=str(OUT_DIR / f"{nm}.glb"))
        o = [ob for ob in bpy.context.selected_objects if ob.type == "MESH"][0]
        o.location = loc
        return o

    # Glacier Rook + Shields at Y = -3.4
    ry = -3.4
    place("SM_BossGlacierRook", (0.0, ry, 0.0))
    place("SM_Rook_ShieldL", (0.62, ry + 1.02, 1.62))
    place("SM_Rook_ShieldR", (0.62, ry - 1.02, 1.62))
    # Malcor + Wings at Y = +2.8
    my = 2.8
    place("SM_BossMalcor", (0.0, my, 0.0))
    place("SM_Malcor_WingL", (-0.20, my + 0.32, 2.24))
    place("SM_Malcor_WingR", (-0.20, my - 0.32, 2.24))

    bpy.ops.object.light_add(type="SUN", rotation=(0.65, 0.45, -0.55))
    bpy.context.object.data.energy = 3.8
    bpy.ops.object.light_add(type="SUN", rotation=(-0.45, -0.75, 0.35))
    bpy.context.object.data.energy = 1.6
    bpy.context.object.data.color = (0.65, 0.80, 1.0)

    bpy.ops.object.camera_add()
    cam = scene.camera = bpy.context.object
    cam.data.type = "ORTHO"
    cam.data.ortho_scale = 12.2
    cam.location = (16.0, -2.5, 4.2)
    cam.rotation_euler = (Vector((0.0, 0.0, 1.85)) - cam.location).to_track_quat("-Z", "Y").to_euler()
    out_png = prev_dir / "05_bosses_assembled.png"
    scene.render.filepath = str(out_png)
    bpy.ops.render.render(write_still=True)
    print(f"PREVIEW rendered {out_png}", flush=True)


def main():
    print(f"Building {len(ASSET_SPECS)} Duck campaign biome & boss meshes -> {OUT_DIR}", flush=True)
    for name, fn, _, _, _, _, _ in ASSET_SPECS:
        out = fn()
        print(f"  EXPORTED {name:20s} ({out.stat().st_size:7d} B)", flush=True)
    verify_all()
    if "--preview" in sys.argv:
        render_previews()


if __name__ == "__main__":
    main()
