"""Blender 4.2 generator for the upgraded Sunken Sanctum boss-arena kit.

Meters, +X forward, Z-up. Exports five bespoke Elden-style gothic boss-arena
meshes to AssetsStaging/Meshes/SM_<Name>.glb:
  - SM_SanctumColossusPillar  (18m fluted shattered obsidian monolith column)
  - SM_SanctumChandelier      (8.5m wide ornate hanging gilded chandelier + chains)
  - SM_SanctumBrazierTower    (4.2m monumental processional fire brazier)
  - SM_SanctumGnarledRoot     (14m petrified ancient arching roots for outer chasm)
  - SM_SanctumEclipseMonolith (14m floating shattered obsidian & gold apse relic)
"""
from math import cos, sin, pi, sqrt
from pathlib import Path
import random
import sys

import bpy
import bmesh
from mathutils import Vector, Euler, Matrix

sys.path.insert(0, str(Path(__file__).parent))
import build_new_enemies as art

PALETTE = {
    'BossObsidian': (0.045, 0.042, 0.065),
    'BossStone': (0.11, 0.11, 0.145),
    'RuinStone': (0.17, 0.18, 0.23),
    'BossGold': (0.85, 0.56, 0.16),
    'RuinTrimGold': (0.76, 0.48, 0.15),
    'LanternGlow': (1.0, 0.62, 0.18),
    'ChargerMagma': (1.0, 0.22, 0.03),
    'BossCore': (0.18, 0.82, 1.0),
    'WetSlate': (0.09, 0.10, 0.13),
}

parts = []


def mat(name):
    return art.make_mat('M_' + name, (*PALETTE[name], 1.0))


def box(m, loc, scale, rot=(0, 0, 0), bevel=0.04):
    parts.append(art.add_part('cube', loc, rot, scale, mat(m), bevel=bevel, smooth=False))


def cyl(m, loc, r, h, segs=12, rot=(0, 0, 0), bevel=0.0):
    parts.append(art.add_part('cylinder', loc, rot, (1, 1, 1), mat(m),
                              segments=segs, radius=r, depth=h, bevel=bevel, smooth=False))


def cone(m, loc, r1, r2, h, segs=12, rot=(0, 0, 0)):
    parts.append(art.add_part('cone', loc, rot, (1, 1, 1), mat(m),
                              segments=segs, radius=r1, radius2=r2, depth=h, smooth=False))


def ring(m, loc, r, thickness, rot=(0, 0, 0), segs=24, minor=6, scale=(1, 1, 1)):
    parts.append(art.add_part('torus', loc, rot, scale, mat(m), radius=r, depth=thickness,
                              segments=segs, minor_segments=minor, smooth=False))


def ico(m, loc, radii, rot=(0, 0, 0), segs=1, smooth=False):
    parts.append(art.add_part('ico', loc, rot, radii, mat(m), segments=segs, smooth=smooth))


def loft(m, sections, segs=12, flute=0.0, sharp=34):
    rings = [
        art.make_ellipse_ring((x, y, z), rx, ry, segments=segs, flute_amp=flute, flute_count=segs // 2)
        for z, rx, ry, x, y in sections
    ]
    parts.append(art.build_loft(rings, mat=mat(m), subsurf=0, sharp_angle_deg=sharp))


def tube(m, pts, radii, segs=7, squash=1.0):
    parts.append(art.build_tube_along_spine(pts, radii, mat=mat(m), segments=segs, aspect_y=squash, sharp_angle_deg=44))


def export_mesh(name, shift_min_z=True):
    art.join_and_export(parts, 'SM_' + name, shift_min_z=shift_min_z)
    parts.clear()
    art.clear_scene()


def build_colossus_pillar():
    """18m colossal fluted shattered obsidian pillar with gilded bands & rune slits."""
    # Massive stepped octagonal plinth base
    cyl('BossObsidian', (0, 0, 0.55), 2.85, 1.10, segs=8, bevel=0.06)
    cyl('BossStone', (0, 0, 1.45), 2.42, 0.72, segs=8, bevel=0.05)
    ring('RuinTrimGold', (0, 0, 1.84), 2.18, 0.14, segs=16, minor=5)
    cyl('BossObsidian', (0, 0, 2.25), 2.08, 0.65, segs=12, bevel=0.04)

    # Fluted monumental shaft (2.5m to 15.2m)
    loft('BossStone', [
        (2.45, 1.92, 1.92, 0, 0),
        (5.50, 1.80, 1.80, 0, 0),
        (9.60, 1.66, 1.66, 0, 0),
        (13.60, 1.56, 1.56, 0, 0),
        (15.30, 1.72, 1.72, 0, 0),
    ], segs=24, flute=0.095, sharp=30)

    # Four gothic vertical buttress ribs clinging to the lower/mid shaft
    for i in range(4):
        ang = i * pi / 2 + pi / 4
        cx, cy = cos(ang), sin(ang)
        box('BossObsidian', (cx * 1.92, cy * 1.92, 4.4), (0.48, 0.62, 6.2), rot=(0, 0, ang), bevel=0.05)
        box('RuinTrimGold', (cx * 2.10, cy * 2.10, 7.55), (0.28, 0.44, 0.32), rot=(0, 0, ang), bevel=0.03)
        # Subtle vertical glowing rune slit recessed in each cardinal face
        cang = i * pi / 2
        box('LanternGlow', (cos(cang) * 1.66, sin(cang) * 1.66, 9.5), (0.09, 0.11, 4.2), rot=(0, 0, cang), bevel=0.01)

    # Tarnished gold collar bands & chain anchor rings
    for z, r in [(5.4, 1.84), (9.6, 1.70), (13.6, 1.62)]:
        ring('RuinTrimGold', (0, 0, z), r, 0.11, segs=20, minor=5)
        ring('BossObsidian', (0, 0, z + 0.22), r + 0.04, 0.08, segs=16, minor=4)

    # Ornate flared gothic capital collar
    cyl('BossObsidian', (0, 0, 15.65), 2.15, 0.72, segs=8, bevel=0.05)
    ring('BossGold', (0, 0, 15.35), 2.02, 0.13, segs=16, minor=5)
    ring('BossGold', (0, 0, 16.02), 2.22, 0.11, segs=16, minor=5)

    # Shattered jagged broken-crown silhouette at top (asymmetric for dramatic skyline!)
    shards = [
        (0.95, 0.60, 16.85, 0.85, 0.75, 2.25, (0.08, -0.14, 0.3)),
        (-0.85, 0.75, 17.25, 0.90, 0.80, 3.05, (-0.12, 0.10, 1.1)),
        (-0.70, -0.95, 16.55, 0.78, 0.88, 1.70, (0.14, 0.08, -0.6)),
        (0.80, -0.85, 17.05, 0.72, 0.68, 2.55, (-0.06, -0.16, 0.8)),
        (0.10, 0.15, 16.50, 1.15, 1.05, 1.40, (0.05, 0.04, 0.2)),
    ]
    for x, y, z, sx, sy, sz, rot in shards:
        box('BossStone', (x, y, z), (sx, sy, sz), rot=rot, bevel=0.04)

    # Hanging broken chain anchor lugs on two sides
    for side in (-1, 1):
        ring('BossObsidian', (side * 2.18, 0, 13.55), 0.32, 0.085, rot=(pi / 2, 0, 0), segs=12, minor=4)
        for k in range(3):
            ring('BossObsidian', (side * (2.28 + k * 0.05), 0, 13.05 - k * 0.44), 0.22, 0.065,
                 rot=(pi / 2 if k % 2 == 0 else 0, 0, pi / 2 if k % 2 else 0), segs=10, minor=4)

    export_mesh('SanctumColossusPillar', shift_min_z=True)


def build_chandelier():
    """8.5m wide x 12m tall ornate hanging gilded gothic chandelier with chains & glow."""
    # Bottom ornate drop finial at Z=0..2.2
    cone('BossGold', (0, 0, 0.55), 0.04, 0.42, 1.10, segs=8)
    ico('LanternGlow', (0, 0, 1.28), (0.34, 0.34, 0.46), segs=1)
    ring('BossObsidian', (0, 0, 1.28), 0.52, 0.09, segs=12, minor=4)
    cyl('BossObsidian', (0, 0, 3.8), 0.28, 4.8, segs=8)

    # Lower monumental chandelier wheel (R = 4.1m at Z = 2.6m)
    ring('BossObsidian', (0, 0, 2.60), 4.10, 0.26, segs=24, minor=6)
    ring('BossGold', (0, 0, 2.86), 4.18, 0.14, segs=24, minor=5)
    ring('BossGold', (0, 0, 2.34), 4.02, 0.12, segs=24, minor=5)
    ring('BossObsidian', (0, 0, 2.60), 2.25, 0.16, segs=18, minor=5)

    # 8 spoked iron arms + 16 ornate gothic crown spikes & glowing flame bowls on outer ring
    for i in range(8):
        ang = i * pi / 4
        cx, cy = cos(ang), sin(ang)
        box('BossObsidian', (cx * 2.1, cy * 2.1, 2.60), (3.95, 0.16, 0.22), rot=(0, 0, ang), bevel=0.02)
        box('BossGold', (cx * 2.1, cy * 2.1, 2.76), (3.70, 0.08, 0.08), rot=(0, 0, ang), bevel=0.01)

    for i in range(12):
        ang = i * pi / 6
        rx, ry = cos(ang) * 4.18, sin(ang) * 4.18
        # Candle pedestal cup + bright lantern flame
        cone('BossGold', (rx, ry, 3.05), 0.12, 0.28, 0.34, segs=8)
        ico('LanternGlow', (rx, ry, 3.55), (0.24, 0.24, 0.42), segs=1)
        # Hanging pendant lantern cage below every other spoke
        if i % 2 == 0:
            cyl('BossObsidian', (rx * 0.96, ry * 0.96, 1.55), 0.06, 1.45, segs=6)
            box('BossGold', (rx * 0.96, ry * 0.96, 0.72), (0.42, 0.42, 0.64), bevel=0.03)
            ico('LanternGlow', (rx * 0.96, ry * 0.96, 0.72), (0.18, 0.18, 0.26), segs=1)

    # Upper inner gilded crown tier (R = 2.35m at Z = 4.65m)
    ring('BossObsidian', (0, 0, 4.65), 2.35, 0.20, segs=20, minor=5)
    ring('BossGold', (0, 0, 4.86), 2.42, 0.12, segs=20, minor=5)
    for i in range(6):
        ang = i * pi / 3 + pi / 6
        rx, ry = cos(ang) * 2.38, sin(ang) * 2.38
        box('BossObsidian', (cos(ang) * 1.18, sin(ang) * 1.18, 4.65), (2.25, 0.13, 0.18), rot=(0, 0, ang), bevel=0.02)
        cone('BossGold', (rx, ry, 5.02), 0.10, 0.24, 0.28, segs=8)
        ico('LanternGlow', (rx, ry, 5.42), (0.20, 0.20, 0.34), segs=1)

    # 3 sweeping diagonal suspension chains converging to a massive crown ring at Z = 8.4m + vertical anchor chain to Z = 13.5m
    ring('BossGold', (0, 0, 8.40), 0.72, 0.16, segs=14, minor=5)
    for i in range(3):
        ang = i * 2 * pi / 3
        p0 = Vector((cos(ang) * 4.05, sin(ang) * 4.05, 2.85))
        p1 = Vector((cos(ang) * 2.28, sin(ang) * 2.28, 4.75))
        p2 = Vector((cos(ang) * 0.55, sin(ang) * 0.55, 8.35))
        tube('BossObsidian', [tuple(p0), tuple(p1), tuple(p2)], [0.11, 0.10, 0.11], segs=6)
    # Long vertical ceiling chain ascending into the storm sky
    for k in range(11):
        z = 8.95 + k * 0.52
        ring('BossObsidian', (0, 0, z), 0.28, 0.085,
             rot=(pi / 2, 0, (pi / 2) if (k % 2) else 0), segs=10, minor=4)

    export_mesh('SanctumChandelier', shift_min_z=True)


def build_brazier_tower():
    """4.2m monumental processional gothic fire brazier with blazing crown."""
    # Stepped obsidian base
    cyl('BossObsidian', (0, 0, 0.24), 1.18, 0.48, segs=8, bevel=0.04)
    cyl('BossStone', (0, 0, 0.64), 0.92, 0.36, segs=8, bevel=0.03)
    ring('RuinTrimGold', (0, 0, 0.85), 0.84, 0.075, segs=16, minor=4)

    # Fluted dark stone shaft
    loft('BossObsidian', [
        (0.84, 0.72, 0.72, 0, 0),
        (1.65, 0.58, 0.58, 0, 0),
        (2.45, 0.64, 0.64, 0, 0),
        (2.85, 0.98, 0.98, 0, 0),
    ], segs=16, flute=0.08, sharp=30)

    # Four gothic iron fins + gold trim collar
    for i in range(4):
        ang = i * pi / 2
        box('BossGold', (cos(ang) * 0.72, sin(ang) * 0.72, 1.72), (0.26, 0.12, 1.55), rot=(0, 0, ang), bevel=0.02)
    ring('BossGold', (0, 0, 2.86), 1.04, 0.09, segs=16, minor=5)

    # Wide flared iron fire cradle bowl with 8 gothic curved prongs
    cone('BossObsidian', (0, 0, 3.16), 0.86, 1.32, 0.56, segs=10)
    ring('BossGold', (0, 0, 3.44), 1.32, 0.09, segs=18, minor=5)
    for i in range(8):
        ang = i * pi / 4
        cx, cy = cos(ang), sin(ang)
        tube('BossObsidian',
             [(cx * 0.95, cy * 0.95, 2.88), (cx * 1.42, cy * 1.42, 3.35), (cx * 1.24, cy * 1.24, 3.82)],
             [0.09, 0.075, 0.025], segs=5)

    # Glowing ember bed + stylized roaring layered flame crown
    ico('ChargerMagma', (0, 0, 3.42), (0.96, 0.96, 0.34), segs=2)
    flame_tongues = [
        ((0.0, 0.0, 3.85), (0.58, 0.58, 0.95), 'LanternGlow', (0, 0, 0)),
        ((0.36, 0.18, 3.74), (0.34, 0.30, 0.72), 'ChargerMagma', (0.12, -0.18, 0.4)),
        ((-0.34, 0.24, 3.76), (0.32, 0.30, 0.78), 'ChargerMagma', (-0.14, 0.15, 1.2)),
        ((0.05, -0.38, 3.72), (0.36, 0.28, 0.68), 'LanternGlow', (0.18, 0.10, -0.7)),
        ((-0.22, -0.25, 3.68), (0.28, 0.28, 0.58), 'ChargerMagma', (-0.10, -0.14, 2.0)),
    ]
    for loc, rad, m, rot in flame_tongues:
        ico(m, loc, rad, rot=rot, segs=1)

    export_mesh('SanctumBrazierTower', shift_min_z=True)


def build_gnarled_root():
    """14m dramatic petrified ancient gnarled root cluster (Deeproot vibe)."""
    rng = random.Random(42)
    # Central massive twisted root trunk rising and arching wildly
    main_branches = [
        # Primary sweeping colossal arch
        ([(0, 0, 0), (1.1, 0.5, 2.4), (2.6, 1.4, 5.2), (4.8, 0.8, 7.6), (7.2, -0.4, 8.8), (9.4, -1.2, 7.9), (11.2, -1.6, 6.2)],
         [1.45, 1.18, 0.95, 0.76, 0.56, 0.32, 0.08], 'BossStone'),
        # Secondary high twisting bough sweeping opposite
        ([(-0.4, 0.3, 0), (-1.5, -0.7, 2.8), (-2.8, -1.8, 6.0), (-3.6, -1.2, 9.2), (-2.4, 0.5, 11.4), (-0.5, 1.4, 12.2)],
         [1.25, 0.98, 0.78, 0.58, 0.35, 0.07], 'WetSlate'),
        # Low gripping claw roots anchoring into the cliff
        ([(0.2, 0.4, 1.6), (2.2, 2.5, 0.9), (4.6, 4.1, 0.2), (6.5, 4.8, -0.4)],
         [0.82, 0.60, 0.36, 0.08], 'BossObsidian'),
        ([(-0.5, -0.4, 1.8), (-2.4, 2.0, 1.2), (-4.5, 3.5, 0.4), (-6.2, 4.2, -0.3)],
         [0.78, 0.55, 0.32, 0.07], 'BossObsidian'),
        # Mid-height intertwined coiled tendrils
        ([(1.4, 0.7, 3.2), (3.4, -1.2, 4.6), (5.6, -2.6, 5.4), (7.6, -2.0, 4.2), (8.8, -1.0, 2.6)],
         [0.62, 0.48, 0.36, 0.22, 0.06], 'BossStone'),
        ([(-1.2, -0.5, 3.6), (-3.2, 0.6, 5.8), (-5.2, 1.8, 7.2), (-6.8, 2.2, 6.4)],
         [0.58, 0.44, 0.28, 0.06], 'WetSlate'),
        # Pale silver-gold ancient veins wrapping the primary bough
        ([(0.8, 0.2, 1.4), (2.2, 1.6, 4.4), (4.4, 1.2, 7.1), (6.8, 0.1, 8.5), (8.8, -0.8, 8.1)],
         [0.24, 0.20, 0.16, 0.12, 0.04], 'RuinTrimGold'),
    ]
    for pts, rads, m in main_branches:
        tube(m, pts, rads, segs=7)

    # Extra organic jagged root spurs for rich silhouette
    for k in range(6):
        ang = k * pi / 3 + 0.3
        r0 = 0.8
        z0 = 1.8 + k * 1.1
        p0 = (cos(ang) * r0, sin(ang) * r0, z0)
        p1 = (cos(ang + 0.35) * (r0 + 2.1), sin(ang + 0.35) * (r0 + 2.1), z0 + 1.6 + rng.uniform(-0.4, 0.7))
        p2 = (cos(ang + 0.55) * (r0 + 3.8), sin(ang + 0.55) * (r0 + 3.8), z0 + 2.4 + rng.uniform(-0.6, 0.8))
        tube('BossStone' if k % 2 == 0 else 'WetSlate', [p0, p1, p2], [0.42, 0.26, 0.05], segs=6)

    export_mesh('SanctumGnarledRoot', shift_min_z=True)


def build_eclipse_monolith():
    """14m floating shattered obsidian-and-gold celestial relic for the eastern apse."""
    # Central split obsidian shard monolith (hovering above Z=0)
    cone('BossObsidian', (0, 0, 2.2), 0.10, 1.55, 4.4, segs=6)
    cone('BossObsidian', (0, 0, 10.6), 1.65, 0.08, 5.2, segs=6)
    # Gap in center (Z=4.4..8.0) holding a radiant celestial storm core
    ico('LanternGlow', (0, 0, 6.2), (1.15, 1.15, 1.45), segs=2, smooth=True)
    ico('BossCore', (0, 0, 6.2), (0.72, 0.72, 2.05), segs=1)

    # Concentric tilted gilded astrolabe / eclipse halo rings framing the heart
    ring('BossGold', (0, 0, 6.2), 3.35, 0.22, rot=(0, pi / 2, 0), segs=28, minor=6)
    ring('BossObsidian', (0, 0, 6.2), 3.72, 0.14, rot=(0, pi / 2, 0), segs=24, minor=5)
    ring('BossGold', (0, 0, 6.2), 2.55, 0.15, rot=(0.45, pi / 2 - 0.35, 0.2), segs=24, minor=5)
    ring('RuinTrimGold', (0, 0, 6.2), 4.45, 0.16, rot=(-0.28, pi / 2 + 0.18, 0), segs=28, minor=5)

    # 8 radial sun/eclipse gold blades around the main vertical ring
    for i in range(8):
        ang = i * pi / 4
        y, z = sin(ang) * 4.15, 6.2 + cos(ang) * 4.15
        box('BossGold', (0, y, z), (0.28, 0.34, 1.35), rot=(ang, 0, 0), bevel=0.03)

    # Orbiting fractured obsidian stone fragments floating around the monolith
    shards = [
        (0.6, 2.8, 3.8, (0.65, 0.55, 1.55), (0.2, 0.3, 0.4)),
        (-0.5, -2.9, 4.2, (0.58, 0.68, 1.40), (-0.25, 0.15, -0.5)),
        (0.4, 3.1, 8.6, (0.62, 0.52, 1.65), (-0.18, -0.25, 0.7)),
        (-0.6, -2.7, 8.9, (0.70, 0.60, 1.35), (0.22, -0.18, 1.1)),
        (1.4, 0.0, 6.2, (0.42, 0.62, 1.20), (0.0, 0.4, 0.0)),
    ]
    for x, y, z, sc, rot in shards:
        box('BossStone', (x, y, z), sc, rot=rot, bevel=0.04)

    export_mesh('SanctumEclipseMonolith', shift_min_z=True)


if __name__ == '__main__':
    art.clear_scene()
    build_colossus_pillar()
    build_chandelier()
    build_brazier_tower()
    build_gnarled_root()
    build_eclipse_monolith()
    print('[Duck] Exported 5 Sanctum boss-arena GLBs successfully.')
