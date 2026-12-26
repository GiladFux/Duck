"""The rift: a broken stone ring gate on a stepped dais, its rune rings, the floating shards and the round rift itself.

Run in background Blender with --factory-startup. Add -- --only=RiftGate,RiftShards to rebuild some of them, and
--preview=FOLDER to render the whole gate instead of writing the staged files. Shapes are in centimetres, +X faces front.
All parts share one origin on the ground, except the rune rings, which turn around the ring's middle.
Corner colors hold ambient occlusion (R), worn edges (G) and a random value for each block (B).
Tools/unreal/build_rift_assets.py imports the parts and makes their materials.
"""
from math import cos, pi, radians, sin, sqrt, tau
from pathlib import Path
import random
import sys

import bmesh
import bpy
from mathutils import Euler, Matrix, Vector, noise
from mathutils.bvhtree import BVHTree

OUT = Path(__file__).resolve().parents[2] / 'AssetsStaging' / 'Meshes'
MIDDLE = 330.                   # Height of the ring's middle. ADuckBossPortal uses it too.
INNER, OUTER = 225., 300.       # Opening and stone ring
TOP = 54.                       # Height of the dais
BLOCKS = 15
LOOSE = (2, 3, 4)               # Blocks that broke out of the ring and float beside it
COLORS = dict(RiftStone='6A6674', RiftGold='E0A33A', RiftRune='B05CFF', RiftSurface='7A2CFF', RiftCorona='8A40FF', RiftBeam='40FFA0')


class Part:
    """Triangles and quads with a slot, a block number and optional UVs"""

    def __init__(self, seed=1):
        self.verts, self.faces, self.slots, self.blocks = [], [], [], []
        self.block, self.rng = 0, random.Random(seed)

    def add(self, slot, verts, faces):
        base = len(self.verts)
        self.verts += [Vector(v) for v in verts]
        for face in faces:
            self.faces.append([base + i for i in face])
            self.slots.append(slot)
            self.blocks.append(self.block)

    def loft(self, slot, rings, loop=False):
        n = len(rings[0])
        faces = [] if loop else [tuple(range(n))[::-1], tuple(range(n * (len(rings) - 1), n * len(rings)))]
        for i in range(len(rings) if loop else len(rings) - 1):
            a, b = i * n, (i + 1) % len(rings) * n
            faces += [(a + j, a + (j + 1) % n, b + (j + 1) % n, b + j) for j in range(n)]
        self.add(slot, [p for ring in rings for p in ring], faces)

    def join(self, other, turn=Matrix()):
        base, first = len(self.verts), max(self.blocks, default=-1) + 1
        self.verts += [turn @ v for v in other.verts]
        self.faces += [[base + i for i in face] for face in other.faces]
        self.slots += other.slots
        self.blocks += [first + b for b in other.blocks]


def upright(a, r, x):
    """A point of the ring: angle from +Y towards +Z, radius, depth"""
    return Vector((x, r * cos(a), MIDDLE + r * sin(a)))


def flat(a, r, z):
    return Vector((r * cos(a), r * sin(a), z))


def resample(outline, step):
    out = []
    for i, p in enumerate(outline):
        q = outline[(i + 1) % len(outline)]
        n = max(1, round((Vector(q) - Vector(p)).length / step))
        out += [tuple(Vector(p).lerp(Vector(q), k / n)) for k in range(n)]
    return out


def shrink(outline, by):
    middle = sum((Vector(p) for p in outline), Vector((0, 0))) / len(outline)
    return [tuple(Vector(p) + (middle - Vector(p)).normalized() * by) for p in outline]


def wear(points, seed, rough=1.6, chips=9.):
    """Rolls and chips a block. Chips only ever cut into it, towards its middle."""
    middle = sum(points, Vector()) / len(points)
    shift = Vector((seed * 37.1, seed * 11.7, seed * 5.3))
    out = []
    for p in points:
        roll = noise.noise_vector(p * .035 + shift) * rough
        cut = max(0., noise.noise(p * .022 + shift) - .22) * chips * 2.2 + max(0., noise.noise(p * .07 - shift) - .3) * chips * .8
        out.append(p + roll + (middle - p).normalized() * cut)
    return out


def arc_block(part, slot, outline, a0, a1, place, gap=.55, bevel=2.2, steps=7, worn=True, seed=0):
    """An outline of (depth or height, radius) swept along an arc, with bevelled ends. gap is in cm at radius 260."""
    pad, soft = gap / 260, bevel / 260
    angles = [a0 + pad, a0 + pad + soft] + [a0 + pad + soft + (a1 - a0 - 2 * (pad + soft)) * i / steps for i in range(1, steps)] + [a1 - pad - soft, a1 - pad]
    rings = []
    for i, a in enumerate(angles):
        shape = shrink(outline, bevel) if i in (0, len(angles) - 1) else outline
        rings.append([place(a, r, d) for d, r in shape])
    if worn:
        n = len(rings[0])
        points = wear([p for ring in rings for p in ring], seed)
        rings = [points[i * n:(i + 1) * n] for i in range(len(rings))]
    part.loft(slot, rings)


GLYPHS = [  # Strokes on a grid from -1 to 1: (across, up) pairs
    [((-.6, -1), (-.6, 1)), ((-.6, 1), (.5, .35)), ((-.6, .2), (.5, -.4))],
    [((0, -1), (0, 1)), ((-.7, .3), (0, 1)), ((0, 1), (.7, .3)), ((-.45, -.5), (.45, -.5))],
    [((-.6, -1), (.6, 1)), ((-.6, 1), (.6, -1)), ((-.6, -1), (-.6, 1))],
    [((0, 1), (.7, 0)), ((.7, 0), (0, -1)), ((0, -1), (-.7, 0)), ((-.7, 0), (0, 1)), ((0, -.35), (0, .35))],
    [((-.65, 1), (.65, 1)), ((.65, 1), (-.65, -1)), ((-.65, -1), (.65, -1))],
    [((-.5, -1), (-.5, 1)), ((.5, -1), (.5, 1)), ((-.5, .5), (.5, -.5))],
    [((0, -1), (0, 1)), ((0, .7), (.65, .1)), ((0, .1), (-.65, -.5))],
    [((-.6, .9), (0, .1)), ((.6, .9), (0, .1)), ((0, .1), (0, -1)), ((-.4, -.6), (.4, -.6))],
]


def glyph(part, which, place, half_w, half_h, width, depth):
    """place(across, up, out) gives a point. The strokes are bars with a ridge."""
    for (x0, y0), (x1, y1) in GLYPHS[which % len(GLYPHS)]:
        a, b = Vector((x0 * half_w, y0 * half_h)), Vector((x1 * half_w, y1 * half_h))
        along = (b - a).normalized()
        side = Vector((-along.y, along.x)) * width / 2
        a, b = a - along * width * .3, b + along * width * .3
        low = [a - side, b - side, b + side, a + side]
        ridge = [a + along * width * .5, b - along * width * .5]
        verts = [place(p.x, p.y, 0) for p in low] + [place(p.x, p.y, depth) for p in ridge]
        part.add('RiftRune', verts, [(0, 1, 5, 4), (2, 3, 4, 5), (1, 2, 5), (3, 0, 4)])


def voussoir(index, seed):
    """One block of the ring with its rune channel, gold inlay and glyphs on both faces"""
    part = Part(seed)
    a0 = tau * (index - .5) / BLOCKS + pi / 2
    a1 = a0 + tau / BLOCKS
    grand = index % 3 == 0
    d, out = (50, OUTER + 15) if grand else (43, OUTER)
    outline = [(-d + 7, INNER - 3), (-14, INNER - 3), (-9, INNER + 5), (9, INNER + 5), (14, INNER - 3), (d - 7, INNER - 3), (d, INNER + 4), (d, 242), (d - 7, 245), (d - 7, 277),
               (d, 280), (d, out - 8), (d - 8, out), (12, out), (8, out - 4), (-8, out - 4), (-12, out), (-d + 8, out), (-d, out - 8), (-d, 280), (-d + 7, 277), (-d + 7, 245), (-d, 242), (-d, INNER + 4)]
    arc_block(part, 'RiftStone', resample(outline, 11), a0, a1, upright, seed=seed)
    for face in (-1, 1):
        for r in (241.5, 280.5):
            band = [(face * (d - 3), r - 2.6), (face * (d + 1.6), r - 1.7), (face * (d + 1.6), r + 1.7), (face * (d - 3), r + 2.6)]
            arc_block(part, 'RiftGold', band if face > 0 else band[::-1], a0, a1, upright, gap=1.6, bevel=.6, steps=8, worn=False)
        middle = (a0 + a1) / 2
        for k, spot in enumerate((-.29, 0, .29)):
            a = middle + spot * (a1 - a0)
            glyph(part, index * 5 + k * 3 + (face > 0) * 2 + seed, lambda u, v, w: upright(a + u / 261, 261 + v, face * (d - 7.3 + w)), 8.5 if k == 1 else 6.5, 11.5 if k == 1 else 8, 2.7, 3.4)
        if grand:
            # A gold boss with a glowing heart on the big blocks' crown
            tip = [upright(middle + u / 295, 297 + v, face * (d + w)) for u, v, w in ((-8, 0, -1), (0, -8, -1), (8, 0, -1), (0, 8, -1), (-5, 0, 3), (0, -5, 3), (5, 0, 3), (0, 5, 3), (0, 0, 7))]
            part.add('RiftGold', tip[:8], [(i, (i + 1) % 4, 4 + (i + 1) % 4, 4 + i) for i in range(4)])
            part.add('RiftRune', tip[4:], [(i, (i + 1) % 4, 4) for i in range(4)])
    return part


def rock(size, seed, stretch=(1, 1, 1), detail=3):
    """A faceted, broken stone"""
    part = Part(seed)
    bm = bmesh.new()
    bmesh.ops.create_icosphere(bm, subdivisions=detail, radius=1)
    rng = random.Random(seed)
    cuts = [(Vector((rng.gauss(0, 1), rng.gauss(0, 1), rng.gauss(0, 1))).normalized(), rng.uniform(.42, .8)) for _ in range(9)]
    points = []
    for v in bm.verts:
        p = v.co.copy()
        for axis, at in cuts:
            over = p.dot(axis) - at
            if over > 0:
                p -= axis * over
        p += noise.noise_vector(p * 2.3 + Vector((seed, 0, 0))) * .05
        points.append(Vector((p.x * stretch[0], p.y * stretch[1], p.z * stretch[2])) * size)
    bm.verts.index_update()
    part.add('RiftStone', points, [[v.index for v in f.verts] for f in bm.faces])
    bm.free()
    return part


def RiftGate():
    gate = Part(7)
    for i in range(BLOCKS):
        if i not in LOOSE:
            gate.join(voussoir(BLOCKS - i, i))
    # Three low steps out of separate slabs over a rough foundation that hides uneven ground
    number = 0
    for ring, (inner, outer, low, top, count) in enumerate(((246, 360, -30, 18, 17), (200, 311, 0, 36, 15), (92, 263, 14, TOP, 12))):
        spin = gate.rng.uniform(0, 1)
        cuts = [tau * (k + gate.rng.uniform(-.13, .13)) / count + spin for k in range(count)]
        for k in range(count):
            number += 1
            sink, slab = gate.rng.uniform(-1.6, .4), Part(number)
            outline = [(low, inner), (low, outer), (top - 4 + sink, outer), (top + sink, outer - 4), (top + sink, inner + 1)]
            arc_block(slab, 'RiftStone', resample(outline[::-1], 17), cuts[k], cuts[k + 1] if k + 1 < count else cuts[0] + tau, flat, gap=.9 * 260 / outer, bevel=2, steps=5, seed=number + 40)
            gate.join(slab)
    heart = Part(60)
    heart.loft('RiftStone', [wear([flat(tau * i / 40, r, z) for i in range(40)], 77 + z, 1.) for r, z in ((93, 10), (93, 50), (89, 53), (60, 53.5), (30, 53.5), (6, 53.5))])
    gate.join(heart)
    base = Part(61)
    base.loft('RiftStone', [wear([flat(tau * i / 72, r, z) for i in range(72)], 90 + k, 7., 14.) for k, (r, z) in enumerate(((430, -170), (405, -90), (384, -40), (366, -8), (352, 5), (200, 5)))])
    gate.join(base)

    # A glowing circle of runes on the top step, between two gold rings
    circle = Part(62)
    for r in (196, 246):
        outline = [(TOP - 3, r + 2.4), (TOP + 1.2, r + 1.4), (TOP + 1.2, r - 1.4), (TOP - 3, r - 2.4)]
        for k in range(12):
            arc_block(circle, 'RiftGold', outline, tau * k / 12, tau * (k + 1) / 12, flat, gap=.8, bevel=.4, steps=6, worn=False)
    for k in range(26):
        a = tau * (k + .5) / 26
        glyph(circle, k * 3 + 1, lambda u, v, w: flat(a - u / 221, 221 - v, TOP - .4 + w), 7.5, 13, 3, 2.2)
    gate.join(circle)

    # Curved cradles hold the ring on both sides
    for side in (-1, 1):
        for k, (y0, y1, high, deep) in enumerate(((76, 142, 98, 74), (136, 196, 146, 64), (190, 240, 204, 54))):
            cradle = Part(63)
            grid = [(-1, -.86), (-.86, -1), (.86, -1), (1, -.86), (1, .86), (.86, 1), (-.86, 1), (-1, .86)]
            grid = resample(grid, .34)
            rows = [(1.06, 40), (1.06, 62), (1., 66), (1., 66 + (high - 66) * .4), (1., high - 13), (1.05, high - 9), (1.05, high - 1), (.99, high + 2)]
            points = [Vector((x * deep * s, side * ((y0 + y1) / 2 + y * (y1 - y0) / 2 * s), z)) for s, z in rows for x, y in grid]
            points = wear(points, 120 + k + side, 1.3, 7.)
            n = len(grid)
            cradle.loft('RiftStone', [points[i * n:(i + 1) * n] for i in range(len(rows))])
            for face in (-1, 1):
                x, y = face * deep, side * (y0 + y1) / 2
                glyph(cradle, k * 3 + 4 + side, lambda u, v, w: Vector((x + face * (w - .4), y + u, (66 + high - 11) / 2 + v)), 8, min(26, (high - 80) * .34), 3, 2.8)
            band = [(s * deep * (1.055 if abs(s) > .9 else 1), side * ((y0 + y1) / 2 + t * (y1 - y0) / 2 * 1.055)) for s, t in ((-1, -.88), (-.88, -1), (.88, -1), (1, -.88), (1, .88), (.88, 1), (-.88, 1), (-1, .88))]
            cradle.loft('RiftGold', [[Vector((px * g, side * (y0 + y1) / 2 + (py - side * (y0 + y1) / 2) * g, z)) for px, py in band] for g, z in ((1., high - 14.5), (1.025, high - 13.5), (1.025, high - 10.5), (1., high - 9.5))])
            gate.join(cradle)

    # What fell off
    for k, (degrees, r, size) in enumerate(((52, 330, 30), (66, 392, 38), (80, 372, 16), (38, 398, 17), (112, 405, 22), (196, 398, 26), (214, 372, 13), (300, 402, 20), (-18, 395, 12))):
        a = radians(degrees)
        z = 36 if r < 312 else 18 if r < 360 else 0
        gate.join(rock(size, 200 + k, (1, .85, .7)), Matrix.Translation(flat(a, r, z + size * .22)) @ Euler((k, k * 2.1, k * .7)).to_matrix().to_4x4())
    return gate.export('RiftGate')


def RiftShards():
    shards = Part(9)
    # The three loose blocks drift out and turn away
    for i, (out, turn, lift) in zip(LOOSE, ((26, (6, -5, 7), 4), (74, (-12, 10, -14), 26), (30, (8, 7, -9), -6))):
        a = pi / 2 - tau * i / BLOCKS
        middle = upright(a, 262, 0)
        away = Vector((0, cos(a), sin(a))) * out + Vector((lift * .5, 0, lift))
        spin = Euler([radians(v) for v in turn]).to_matrix().to_4x4()
        block = voussoir(BLOCKS - i, i)
        block.blocks = [0] * len(block.blocks)
        shards.join(block, Matrix.Translation(middle + away) @ spin @ Matrix.Translation(-middle))
    for k, (degrees, r, x, size) in enumerate(((58, 398, 22, 24), (38, 428, -30, 30), (22, 372, 34, 15), (70, 352, -36, 13), (12, 420, 6, 19), (47, 470, 10, 13), (84, 372, 28, 10),
                                               (30, 344, -44, 10), (150, 352, 26, 14), (168, 372, -22, 20), (184, 350, 30, 11), (134, 382, -10, 10), (2, 352, -26, 12), (64, 452, -12, 8), (26, 478, -14, 9))):
        shards.join(rock(size, 300 + k, (.8, .8, 1.35), 3 if size > 14 else 2), Matrix.Translation(upright(radians(degrees), r, x)) @ Euler((k * .9, k * 1.7, k * 2.9)).to_matrix().to_4x4())
    return shards.export('RiftShards')


def rune_ring(name, inner, outer, arcs, glyphs, thick):
    """A thin metal band around its own middle"""
    ring = Part(4)
    place = lambda a, r, x: upright(a, r, x) - Vector((0, 0, MIDDLE))
    middle = (inner + outer) / 2
    for k in range(arcs):
        a0, a1 = tau * k / arcs, tau * (k + (.86 if arcs > 1 else 1)) / arcs
        wall = [(-thick, inner + 1.5), (thick, inner + 1.5), (thick, outer - 1.5), (-thick, outer - 1.5)]
        arc_block(ring, 'RiftStone', wall, a0, a1, place, gap=0, bevel=.1, steps=72 // arcs, worn=False)
        for r in (inner + 1, outer - 1):
            lip = [(-thick - 1.2, r - 1.3), (thick + 1.2, r - 1.3), (thick + 1.2, r + 1.3), (-thick - 1.2, r + 1.3)]
            arc_block(ring, 'RiftGold', lip, a0, a1, place, gap=0, bevel=.1, steps=72 // arcs, worn=False)
        for face in (-1, 1):
            for j in range(glyphs):
                a = a0 + (a1 - a0) * (j + .5) / glyphs
                glyph(ring, k * glyphs + j * 5, lambda u, v, w: place(a + u / middle, middle + v, face * (thick - .2 + w)), (outer - inner) * .23, (outer - inner) * .3, 1.7, 1.2)
        # Pointed gold tips on the ends of the arcs, or four spikes on a full ring
        for a, way in ((a0, -1), (a1, 1)) if arcs > 1 else [(tau * q / 4, 0) for q in range(4)]:
            size = (outer - inner) * .75
            points = [(-.6, 0), (0, -.7), (.6, 0), (0, .7)] if way else [(-.45, 0), (0, -1.15), (.45, 0), (0, 1.15)]
            rim = [place(a + way * size * .35 / middle + u * size / middle, middle + v * size, 0) for u, v in points]
            hub = place(a + way * size * .35 / middle, middle, 0)
            deep = Vector((thick + 3, 0, 0))
            ring.add('RiftGold', rim + [hub + deep, hub - deep], [(i, (i + 1) % 4, 4) for i in range(4)] + [((i + 1) % 4, i, 5) for i in range(4)])
    return ring.export(name)


def RiftRingOuter():
    return rune_ring('RiftRingOuter', 196, 219, 1, 40, 3)


def RiftRingInner():
    return rune_ring('RiftRingInner', 171, 184, 3, 9, 2)


def disc(name, slot, radii, bulge, n=64):
    """Rows of (radius, depth) around the ring's middle. The UVs are the flat position, 0 to 1 across the widest radius."""
    part = Part()
    rows = [[upright(tau * i / n, r, bulge(r)) for i in range(n)] for r in radii]
    verts = [p for row in rows for p in row]
    faces = [(k * n + i, (k + 1) * n + i, (k + 1) * n + (i + 1) % n, k * n + (i + 1) % n) for k in range(len(rows) - 1) for i in range(n)]
    if radii[0] < 1:
        faces = [f if f[0] >= n else (f[0], f[1], f[2]) for f in faces]
    part.add(slot, verts, faces)
    part.wide = radii[-1]
    return part.export(name)


def RiftSurface():
    # The rim sits in the groove of the blocks, so the edge never shows.
    return disc('RiftSurface', 'RiftSurface', [.01, 30, 60, 90, 120, 150, 180, 205, 220, 232], lambda r: 13 * (1 - (r / 232) ** 2))


def RiftCorona():
    return disc('RiftCorona', 'RiftCorona', [214, 235, 256, 278, 300, 325, 350, 380], lambda r: 54 + 10 * (r - 214) / 166)


def RiftBeam():
    """The light that marks the way out after a boss"""
    part, n = Part(), 32
    rows = [(70, 0), (74, 300), (80, 800), (90, 1600), (104, 2800)]
    part.add('RiftBeam', [Vector((r * cos(tau * i / n), r * sin(tau * i / n), z)) for r, z in rows for i in range(n)],
             [(k * n + i, k * n + (i + 1) % n, (k + 1) * n + (i + 1) % n, (k + 1) * n + i) for k in range(len(rows) - 1) for i in range(n)])
    part.wide = 104
    return part.export('RiftBeam')


def material(slot):
    mat = bpy.data.materials.get('M_' + slot)
    if mat:
        return mat
    mat = bpy.data.materials.new('M_' + slot)
    color = [(v / 255) ** 2.2 for v in bytes.fromhex(COLORS[slot])]
    mat.use_nodes = True
    shader = mat.node_tree.nodes['Principled BSDF']
    shader.inputs['Base Color'].default_value = (*color, 1)
    shader.inputs['Roughness'].default_value = .35 if slot == 'RiftGold' else .85
    shader.inputs['Metallic'].default_value = float(slot == 'RiftGold')
    if slot not in ('RiftStone', 'RiftGold'):
        shader.inputs['Emission Color'].default_value = (*color, 1)
        shader.inputs['Emission Strength'].default_value = dict(RiftRune=4, RiftSurface=.8).get(slot, .3)
    if slot == 'RiftStone':
        # Shows the baked occlusion and edge wear in the preview
        tree = mat.node_tree
        colors = tree.nodes.new('ShaderNodeVertexColor')
        colors.layer_name = 'Color'
        split, wear_mix, dark = tree.nodes.new('ShaderNodeSeparateColor'), tree.nodes.new('ShaderNodeMix'), tree.nodes.new('ShaderNodeMix')
        for mix in (wear_mix, dark):
            mix.data_type = 'RGBA'
        dark.inputs['A'].default_value, wear_mix.inputs['B'].default_value = (.01, .01, .014, 1), (.42, .38, .34, 1)
        dark.inputs['B'].default_value = (*color, 1)
        tree.links.new(colors.outputs['Color'], split.inputs[0])
        tree.links.new(split.outputs['Red'], dark.inputs['Factor'])
        tree.links.new(dark.outputs['Result'], wear_mix.inputs['A'])
        tree.links.new(split.outputs['Green'], wear_mix.inputs['Factor'])
        tree.links.new(wear_mix.outputs['Result'], shader.inputs['Base Color'])
    return mat


def bake(bm, blocks, seed, worn=1.):
    """Occlusion, worn edges and a random value for each block, for every corner"""
    layer = bm.loops.layers.color.new('Color')
    tree = BVHTree.FromBMesh(bm)
    rng = random.Random(seed)
    rays = []
    for i in range(20):
        z = sqrt((i + .5) / 20)
        rays.append(Vector((sqrt(1 - z * z) * cos(i * 2.39996), sqrt(1 - z * z) * sin(i * 2.39996), z)))
    values = [rng.random() for _ in range(max(blocks) + 1)]
    open_sky = {}
    for vert in bm.verts:
        turn = vert.normal.to_track_quat('Z', 'Y') if vert.normal.length else None
        hits = 0.
        if turn:
            for ray in rays:
                way = turn @ ray
                hit = tree.ray_cast(vert.co + vert.normal * .015 + way * .004, way, .9)
                if hit[0]:
                    hits += 1 - hit[3] / .9 * .7
        bend = max((e.calc_face_angle_signed(0) for e in vert.link_edges if len(e.link_faces) == 2), default=0)
        open_sky[vert.index] = (max(0., 1 - hits / len(rays) * 1.15), min(1., max(0., bend - .35) * 1.1) * worn)
    for face in bm.faces:
        for loop in face.loops:
            sky, edge = open_sky[loop.vert.index]
            loop[layer] = (sky, edge, values[blocks[face.index]], 1)


def export(part, name):
    mesh = bpy.data.meshes.new('SM_' + name)
    mesh.from_pydata([v / 100 for v in part.verts], [], part.faces)
    order = list(dict.fromkeys(part.slots))
    for slot in order:
        mesh.materials.append(material(slot))
    for poly, slot in zip(mesh.polygons, part.slots):
        poly.material_index = order.index(slot)
    wide = getattr(part, 'wide', 0)
    bm = bmesh.new()
    bm.from_mesh(mesh)
    if not wide:
        bmesh.ops.recalc_face_normals(bm, faces=list(bm.faces))
    bm.normal_update()
    bm.faces.ensure_lookup_table()
    uv = bm.loops.layers.uv.new('UVMap')
    for face in bm.faces:
        face.smooth = True
        axis = max(range(3), key=lambda i: abs(face.normal[i]))
        for loop in face.loops:
            p = loop.vert.co * 100
            if name == 'RiftBeam':
                loop[uv].uv = (.5 + p.y / wide / 2, p.z / 2800)
            elif wide:
                loop[uv].uv = (.5 + p.y / wide / 2, .5 + (p.z - MIDDLE) / wide / 2)
            else:
                # One tile of stone is two metres on every face.
                loop[uv].uv = [(p.y, p.z), (p.x, p.z), (p.x, p.y)][axis][0] / 200, [(p.y, p.z), (p.x, p.z), (p.x, p.y)][axis][1] / 200
    for edge in bm.edges:
        edge.smooth = bool(wide) or (len(edge.link_faces) == 2 and edge.calc_face_angle(0) < radians(38))
    if not wide:
        bake(bm, part.blocks, 5, 0. if 'Ring' in name else 1.)
    bm.to_mesh(mesh)
    bm.free()
    obj = bpy.data.objects.new('SM_' + name, mesh)
    bpy.context.scene.collection.objects.link(obj)
    bpy.context.view_layer.update()
    mesh.calc_loop_triangles()
    print('RIFT', name, len(mesh.loop_triangles), 'tris', [tuple(round(v * 100) for v in (min(a), max(a))) for a in zip(*obj.bound_box)], flush=True)
    if not folder:
        bpy.ops.object.select_all(action='DESELECT')
        obj.select_set(True)
        bpy.context.view_layer.objects.active = obj
        if not wide:
            mesh.color_attributes.active_color = mesh.color_attributes['Color']
        bpy.ops.export_scene.gltf(filepath=str(OUT / f'SM_{name}.glb'), use_selection=True, export_format='GLB', export_yup=True, export_animations=False,
                                  export_vertex_color='NONE' if wide else 'ACTIVE', export_all_vertex_colors=False)
    return obj


Part.export = export


def preview(objects):
    scene = bpy.context.scene
    scene.render.engine = 'BLENDER_EEVEE_NEXT'
    scene.eevee.taa_render_samples = 32
    scene.eevee.use_shadows = True
    scene.eevee.use_raytracing = True
    scene.render.resolution_x, scene.render.resolution_y = 1000, 800
    scene.view_settings.view_transform = 'AgX'
    world = scene.world = bpy.data.worlds.new('World')
    world.use_nodes = True
    world.node_tree.nodes['Background'].inputs[0].default_value = (.55, .68, .9, 1)
    world.node_tree.nodes['Background'].inputs[1].default_value = .7
    bpy.ops.object.light_add(type='SUN', rotation=(radians(48), radians(12), radians(55)))
    bpy.context.object.data.energy = 3.4
    bpy.ops.mesh.primitive_plane_add(size=120)
    ground = bpy.data.materials.new('Ground')
    ground.use_nodes = True
    ground.node_tree.nodes['Principled BSDF'].inputs['Base Color'].default_value = (.09, .13, .04, 1)
    bpy.context.object.data.materials.append(ground)
    for obj in objects:
        if 'Ring' in obj.name:
            obj.location = ((.3 if 'Outer' in obj.name else .4), 0, MIDDLE / 100)
        if obj.name in ('SM_RiftBeam', 'SM_RiftCorona'):
            obj.hide_render = True
    bpy.ops.object.camera_add()
    camera = scene.camera = bpy.context.object
    camera.data.lens = 32
    for view, (spot, aim) in dict(front=((11, 0, 2.2), (0, 0, 3.1)), side=((7.5, -7.5, 2.4), (0, 0, 2.9)), high=((8, 4, 7.5), (0, 0, 2.2)), back=((-9, 4.5, 1.8), (0, 0, 3)), close=((4.4, 1.8, 2.0), (0, 1.9, 2.4))).items():
        camera.location = spot
        camera.rotation_euler = (Vector(aim) - Vector(spot)).to_track_quat('-Z', 'Y').to_euler()
        scene.render.filepath = str(Path(folder) / f'rift_{view}.png')
        bpy.ops.render.render(write_still=True)


ALL = [RiftGate, RiftShards, RiftRingOuter, RiftRingInner, RiftSurface, RiftCorona, RiftBeam]
folder = ''

if __name__ == '__main__':
    options = dict(arg.removeprefix('--').split('=', 1) for arg in sys.argv if arg.startswith('--') and '=' in arg)
    bpy.ops.wm.read_factory_settings(use_empty=True)
    folder = options.get('preview', '')
    chosen = options['only'].split(',') if 'only' in options else [build.__name__ for build in ALL]
    objects = [build() for build in ALL if build.__name__ in chosen]
    if folder:
        preview(objects)
