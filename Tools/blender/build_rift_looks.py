"""The rift gate of every stage and of Duck Haven: its ring and dais, what floats around it, and what grows on it.

Run in background Blender with --factory-startup. Add -- --only=Mire,Spire to rebuild some looks, and --preview=FOLDER to
render them instead of writing the staged files. RiftGate_X is stone with the shared rift slots, RiftShards_X drifts, and RiftDress_X
wears the stage's own materials. Every dress ends in a bank of the stage's ground that covers uneven land.
SM_RiftCollision.json gets the convex hulls of the solid parts. Tools/unreal/build_rift_assets.py imports all of it.
"""
from math import cos, pi, radians, sin, sqrt, tau
from pathlib import Path
import json
import random
import sys

import bpy
from mathutils import Euler, Matrix, Vector, noise

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parent))
import build_rift as rift  # noqa: E402
from build_rift import BLOCKS, MIDDLE, OUTER, TOP, Part, arc_block, flat, rock, upright, voussoir  # noqa: E402

HULLS = rift.OUT / 'SM_RiftCollision.json'
# Colors for the preview. The game uses the materials named in build_rift_assets.py.
rift.COLORS.update(RiftGem='7FB8FF', HavenPaint='4DB52A', Meadow='5E7A35', MireSnow='DDE8F4', MoonGround='8E88B8', CalderaAsh='6B4A3A', SpireFlagstone='55506E', HavenGround='3FA32A',
                   Bark='6A4A34', Moss='55702C', Amber='E0701C', Honey='F0A030', Russet='A83016', FrostIce='8FD4FF', RiftSnow='EEF4FF', CalderaLava='FF6A10', Ivy='3C5020')
PAINT = dict(yellow=0, orange=1, white=2, black=3, leaf=4, lime=5, moss=6, bark=7, stone=9, lotus=10, gold=11, red=16, pink=24)


def frame(way):
    way = way.normalized()
    side = way.cross(Vector((0, 0, 1)) if abs(way.z) < .9 else Vector((1, 0, 0))).normalized()
    return way, side, side.cross(way)


def hull(part, points):
    part.__dict__.setdefault('hulls', []).append([Vector(p) for p in points])


def tube(part, slot, path, sizes, sides=8, rough=.12, seed=0, solid=0):
    """A round bar along a path. solid gives every so many points a hull."""
    rings, last = [], None
    for i, (p, size) in enumerate(zip(path, sizes)):
        way = (path[min(i + 1, len(path) - 1)] - path[max(i - 1, 0)]).normalized()
        side = way.cross(Vector((1, 0, 0)) if abs(way.x) < .9 else Vector((0, 0, 1))) if last is None else last - way * last.dot(way)
        last = side.normalized()
        up = way.cross(last)
        rings.append([p + (last * cos(tau * k / sides) + up * sin(tau * k / sides)) * size * (1 + rough * 2 * noise.noise(Vector((k * .9, i * .45, seed * 7.7)))) for k in range(sides)])
    part.block = seed
    part.loft(slot, rings)
    for i in range(0, len(rings) - 1, solid) if solid else ():
        hull(part, rings[i] + rings[min(i + solid, len(rings) - 1)])


def curve(points, n):
    """A smooth line through the points"""
    points = [Vector(p) for p in points]
    out = []
    for i in range(len(points) - 1):
        a, b, c, d = points[max(i - 1, 0)], points[i], points[i + 1], points[min(i + 2, len(points) - 1)]
        for k in range(n):
            t = k / n
            out.append(.5 * (2 * b + (c - a) * t + (2 * a - 5 * b + 4 * c - d) * t * t + (3 * b - a - 3 * c + d) * t ** 3))
    return out + [points[-1]]


def crystal(part, slot, base, way, length, size, seed, sides=6, solid=False, tip=.32):
    """A prism with a crooked point"""
    rng = random.Random(seed)
    way, side, up = frame(Vector(way))
    spin = rng.uniform(0, tau)
    around = [side * cos(spin + tau * (k + rng.uniform(-.16, .16)) / sides) + up * sin(spin + tau * k / sides) for k in range(sides)]
    slant = [rng.uniform(-.09, .09) for _ in range(sides)]
    rings = [[Vector(base) + a * size * grow + way * length * (at + (slant[k] if at > .5 else 0)) for k, a in enumerate(around)]
             for at, grow in ((0, .82), (1 - tip, 1.), (.985, .10))]
    part.block = seed
    part.loft(slot, rings)
    if solid:
        hull(part, [p for ring in rings for p in ring])


def column(part, slot, x, y, low, high, size, seed, slant=.25):
    """A hexagonal basalt column, broken off at a slant"""
    rng = random.Random(seed)
    spin, lean = rng.uniform(0, 1), Vector((rng.uniform(-1, 1), rng.uniform(-1, 1), 0)) * slant
    at = [Vector((cos(spin + tau * k / 6), sin(spin + tau * k / 6), 0)) * size * rng.uniform(.93, 1.05) for k in range(6)]
    rings, z = [], low
    while z < high - 30:
        grow = rng.uniform(.95, 1.03)
        rings += [[Vector((x, y, z)) + a * grow for a in at], [Vector((x, y, min(z + 62, high - 14))) + a * grow for a in at]]
        z += 64
    rings += [[Vector((x, y, high + a.dot(lean) - drop)) + a * grow for a in at] for drop, grow in ((5, 1.), (0, .88))]
    part.block = seed
    part.loft(slot, rings)
    hull(part, rings[0] + rings[-1])


def bank(part, slot, seed, rise, front=6., rough=10.):
    """Ground heaped against the dais. It runs far down, so a gate on a slope never shows an edge. rise is the height at the sides."""
    n, shift = 96, Vector((seed * 13.7, seed * 5.1, 0))
    radii = (300, 322, 345, 366, 388, 412, 440, 475, 520, 580, 660)
    base = (0, 4, 9, 8, 3, -5, -13, -28, -55, -98, -172)
    rows = []
    for r, low in zip(radii, base):
        row = []
        for k in range(n):
            a = tau * k / n
            swell = noise.noise(Vector((cos(a) * 2.1, sin(a) * 2.1, r * .004)) + shift)
            fine = noise.noise(Vector((cos(a) * r, sin(a) * r, 0)) * .021 + shift)
            # The way in, front and back, stays low.
            open_ = max(0., min(1., (abs(sin(a)) - .52) / .3))
            high = front * max(0., .3 + swell) + rise * open_ * max(0., .5 + swell * 1.3)
            z = low + high * max(0., 1 - ((r - 352) / (62 if r < 352 else 120)) ** 2) + fine * rough * (r > 345)
            row.append(flat(a, r + swell * 16 * (r > 350), z))
        rows.append(row)
    rows += [[Vector((p.x, p.y, -185)) for p in rows[-1]], [Vector((p.x, p.y, -185)) for p in rows[0]]]
    part.block = 0
    part.loft(slot, rows[::-1], loop=True)
    hull(part, [flat(tau * k / 16, r, z) for k in range(16) for r, z in ((645, -168), (405, -12))])


def cap(part, slot, a0, a1, high, deep, seed, ragged=.5, at=OUTER, steps=44):
    """Moss or snow lying on the ring from angle a0 to a1"""
    rows = []
    for i in range(steps + 1):
        t = i / steps
        a = a0 + (a1 - a0) * t
        thick = high * min(1., 5 * sin(pi * t)) * (1 + ragged * noise.noise(Vector((t * 9, seed, 0))))
        hang = [6 + 26 * max(0., noise.noise(Vector((t * 16, seed + side * 3.3, 1))) + .25) * ragged for side in (0, 1)]
        shape = [(-deep - 5, -hang[0]), (-deep - 7, 2), (-deep * .75, thick * .85), (0, thick * 1.08), (deep * .75, thick * .85), (deep + 7, 2), (deep + 5, -hang[1]), (0, -8)]
        rows.append([upright(a, at + r * min(1., 6 * sin(pi * t) + .1), x) for x, r in shape])
    part.block = seed
    part.loft(slot, rows)


def leaf(part, slot, spot, up, size, rng):
    """A maple leaf: five points, a little folded"""
    _, side, ahead = frame(Vector(up))
    spin = rng.uniform(0, tau)
    x, y = side * cos(spin) + ahead * sin(spin), ahead * cos(spin) - side * sin(spin)
    lift = Vector(up).normalized() * size * .22
    rim = [(0, -.55, 0), (.42, -.3, 1), (.95, .05, .4), (.38, .28, .8), (.5, .8, .2), (0, 1.1, .1), (-.5, .8, .2), (-.38, .28, .8), (-.95, .05, .4), (-.42, -.3, 1)]
    points = [Vector(spot) + (x * u + y * v) * size + lift * w for u, v, w in rim]
    part.add(slot, [Vector(spot)] + points, [(0, i + 1, (i + 1) % 10 + 1) for i in range(10)])


def blade(part, slot, base, way, length, width, seed, edge='RiftGold', thick=5., bend=0., face=Vector((1, 0, 0))):
    """A feather or spike: a ridged blade with a bright quill"""
    way = Vector(way).normalized()
    side = face.cross(way).normalized()
    line = [(0, .30), (.12, .62), (.35, 1.), (.62, .92), (.84, .55), (1, .02)]
    middle = lambda t: Vector(base) + way * length * t + side * bend * t * t
    part.block = seed
    rings = [[middle(t) + side * width * w, middle(t) + face * thick * (1 - t * .7), middle(t) - side * width * w, middle(t) - face * thick * (1 - t * .7)] for t, w in line]
    part.loft(slot, rings)
    if edge:
        quill = [[middle(t) + side * 2.4 * k * (1.1 - t) + face * (thick * (1 - t * .7) + d) * f for k, d, f in ((-1, .2, 1), (1, .2, 1), (1, .2, -1), (-1, .2, -1))] for t in (-.02, .3, .6, .9)]
        part.loft(edge, [[p + face * (1.8 if i < 2 else -1.8) for i, p in enumerate(ring)] for ring in quill])


def ball(part, slot, spot, size, seed=0, detail=2, rough=.0, squash=1.):
    stone = rock(1., seed, (1, 1, 1), detail)
    points = [v.normalized() * (1 + rough * noise.noise(v * 2.2 + Vector((seed * 3.1, 0, 0)))) for v in stone.verts]
    part.block = seed
    part.add(slot, [Vector(spot) + Vector((p.x, p.y, p.z * squash)) * size for p in points], stone.faces)


def strewn(part, slot, count, seed, size, low=250, high=430):
    """Rocks around the foot of the gate, off the way in"""
    rng = random.Random(seed)
    for k in range(count):
        a = rng.choice((1, -1)) * rng.uniform(.75, pi - .75)
        r, big = rng.uniform(low, high), rng.uniform(*size)
        z = 40 if r < 300 else 20 if r < 350 else 4
        stone = rock(big, seed + k, (1, .85, .7), 2)
        stone.slots = [slot] * len(stone.slots)
        part.join(stone, Matrix.Translation(flat(a, r, z + big * .15)) @ Euler((k, k * 2.1, k * .7)).to_matrix().to_4x4())


# ---------------------------------------------------------------- Gilded Highlands: a maple holds the broken ring together

def Highlands():
    d, rng = Part(21), random.Random(5)
    bank(d, 'Meadow', 1, 46)
    # Roots climb the ring from the left and end in a small maple on its crown.
    around = lambda deg, r, x: upright(radians(deg), r, x)
    roots = [
        ([flat(radians(262), 510, -40), flat(radians(267), 412, 42), around(201, 346, 20), around(178, 322, -18), around(155, 330, 26), around(128, 326, -6), around(112, 322, 4)], (36, 34, 30, 28, 25, 24, 30)),
        ([flat(radians(296), 480, -40), flat(radians(286), 392, 44), around(200, 330, 62), around(176, 300, 60), around(152, 296, 58), around(133, 318, 34), around(114, 326, 8)], (26, 25, 22, 19, 17, 17, 22)),
        ([flat(radians(240), 485, -40), flat(radians(252), 392, 40), around(203, 334, -60), around(170, 306, -58), around(140, 300, -52), around(118, 322, -10)], (28, 26, 21, 18, 17, 22)),
        ([around(112, 322, 4), around(96, 322, 20), around(80, 312, 40), around(66, 296, 52), around(54, 276, 58)], (25, 18, 13, 9, 3)),
        ([around(112, 322, 0), around(98, 324, -24), around(84, 314, -44), around(73, 300, -54)], (20, 14, 9, 3)),
        ([flat(radians(78), 480, -40), flat(radians(83), 384, 40), around(-22, 330, 26), around(-6, 312, 50), around(8, 292, 54)], (30, 26, 20, 12, 3)),
        ([flat(radians(114), 470, -40), flat(radians(104), 380, 34), around(-26, 328, -38), around(-12, 306, -56)], (24, 20, 14, 3)),
        ([around(168, 318, 58), around(172, 268, 56), around(186, 246, 54), around(200, 250, 52)], (13, 9, 6, 2)),
    ]
    for k, (path, sizes) in enumerate(roots):
        fine = curve(path, 7)
        scale = [sizes[min(int(i / 7), len(sizes) - 1)] + (sizes[min(int(i / 7) + 1, len(sizes) - 1)] - sizes[min(int(i / 7), len(sizes) - 1)]) * (i % 7) / 7 for i in range(len(fine))]
        tube(d, 'Bark', fine, scale, 9, .2, k, solid=7 if sizes[0] >= 24 and k != 3 else 0)
    crown = around(112, 325, 2)
    trunk = curve([crown, crown + Vector((8, -14, 62)), crown + Vector((-6, 4, 122)), crown + Vector((6, 26, 176))], 6)
    tube(d, 'Bark', trunk, [30 - 1.05 * i for i in range(len(trunk))], 9, .2, 31)
    limbs = [((30, -96, 60), 74), ((-46, -64, 104), 70), ((20, 92, 74), 80), ((-52, 58, 98), 66), ((52, 14, 120), 74), ((-4, 0, 142), 70), ((-60, -10, 52), 52)]
    for k, (out, size) in enumerate(limbs):
        start = trunk[8 + k % 5]
        tip = start + Vector(out)
        path = curve([start, start + Vector(out) * .5 + Vector((0, 0, -12)), tip], 5)
        tube(d, 'Bark', path, [13 - 1.05 * i for i in range(len(path))], 6, .15, 40 + k)
        for i in range(96):
            way = Vector((rng.gauss(0, 1), rng.gauss(0, 1), rng.gauss(0, 1))).normalized()
            spot = tip + Vector((way.x * size, way.y * size, way.z * size * .5)) * rng.uniform(.6, 1.15)
            leaf(d, rng.choice(('Amber', 'Amber', 'Honey', 'Russet')), spot, way + Vector((0, 0, .7)), rng.uniform(15, 23), rng)
    # Twigs with leaves where the roots grip
    for deg, r, x in ((158, 334, 30), (182, 326, -20), (68, 300, 56), (-8, 318, 50), (140, 322, 50), (96, 332, 24)):
        spot = around(deg, r, x)
        for i in range(9):
            way = Vector((rng.gauss(x * .02, .6), rng.gauss(0, 1), rng.gauss(.5, .6)))
            leaf(d, rng.choice(('Amber', 'Honey')), spot + way.normalized() * rng.uniform(8, 26), way, rng.uniform(9, 14), rng)
    cap(d, 'Moss', radians(74), radians(106), 17, 46, 3, 1.3)
    cap(d, 'Moss', radians(122), radians(166), 15, 45, 4, 1.4)
    cap(d, 'Moss', radians(26), radians(37), 13, 44, 5, 1., steps=16)
    for side, y, z, wide in ((1, 109, 99, 60), (1, 166, 147, 52), (-1, 109, 99, 58), (-1, 215, 205, 42)):
        ball(d, 'Moss', (0, side * y, z - 3), wide * .62, 70 + int(y), 3, .35, .16)
    for i in range(150):
        a, r = rng.uniform(0, tau), sqrt(rng.uniform(.1, 1)) * 470
        z = TOP + 1 if r < 262 else 37 if r < 311 else 19 if r < 352 else 14 if r < 400 else 8 if r < 430 else 5
        if abs(r * cos(a)) < 74 and 60 < abs(r * sin(a)) < 250:
            continue
        leaf(d, rng.choice(('Amber', 'Honey', 'Russet')), flat(a, r, z + 1.5), Vector((rng.gauss(0, .16), rng.gauss(0, .16), 1)), rng.uniform(8, 13), rng)
    strewn(d, 'RiftStone', 9, 500, (14, 34), 340, 450)
    return dict(loose=(2, 3, 4), crown=15, worn=1.5), d, stones('RiftStone', (2, 3, 4), 15, 1.5)


def stones(slot, loose, crown, worn, spots=None):
    """The loose blocks of the ring and chips beside the gap"""
    shards = Part(9)
    for i, (out, turn, lift) in zip(loose, ((26, (6, -5, 7), 4), (74, (-12, 10, -14), 26), (30, (8, 7, -9), -6))):
        a = pi / 2 - tau * i / BLOCKS
        middle = upright(a, 262, 0)
        away = Vector((0, cos(a), sin(a))) * out + Vector((lift * .5, 0, lift))
        spin = Euler([radians(v) for v in turn]).to_matrix().to_4x4()
        block = voussoir(BLOCKS - i, i, crown, worn)
        block.blocks = [0] * len(block.blocks)
        shards.join(block, Matrix.Translation(middle + away) @ spin @ Matrix.Translation(-middle))
    for k, (degrees, r, x, size) in enumerate(spots or ((58, 398, 22, 24), (38, 428, -30, 30), (22, 372, 34, 15), (70, 352, -36, 13), (12, 420, 6, 19), (47, 470, 10, 13), (84, 372, 28, 10),
                                                        (30, 344, -44, 10), (2, 352, -26, 12), (64, 452, -12, 8), (26, 478, -14, 9))):
        chip = rock(size, 300 + k, (.8, .8, 1.35), 3 if size > 14 else 2)
        chip.slots = [slot] * len(chip.slots)
        shards.join(chip, Matrix.Translation(upright(radians(degrees), r, x)) @ Euler((k * .9, k * 1.7, k * 2.9)).to_matrix().to_4x4())
    return shards


# ---------------------------------------------------------------- Frostbound Mire: the ring stands between fans of ice

def Mire():
    d, rng = Part(22), random.Random(8)
    bank(d, 'MireSnow', 2, 74, 9., 12.)
    cap(d, 'RiftSnow', radians(34), radians(146), 30, 46, 6, .8, steps=60)
    for side in (-1, 1):
        for y, z, deep, wide in ((109, 98, 74, 36), (166, 146, 64, 32), (217, 204, 54, 28)):
            first = len(d.verts)
            ball(d, 'RiftSnow', (0, side * y, z - 2), 1, 80 + y + side, 3, .12)
            for i in range(first, len(d.verts)):
                v = d.verts[i] - Vector((0, side * y, z - 2))
                squared = lambda t: max(-1., min(1., t * 1.35))
                d.verts[i] = Vector((squared(v.x) * (deep + 6), side * y + squared(v.y) * (wide + 4), z - 4 + max(v.z, -.35) * 22))
    # Icicles under the snow and inside the arch
    for deg in range(38, 143, 4):
        a = radians(deg + rng.uniform(-1.5, 1.5))
        for x in (-34, 34):
            if rng.random() < .8:
                long = rng.uniform(16, 52) * (1.1 - abs(deg - 90) / 110)
                crystal(d, 'FrostIce', upright(a, rift.INNER + 4, x + rng.uniform(-6, 6)), (0, 0, -1), long, rng.uniform(3.2, 6), 900 + deg + x, 5, tip=.92)
    for deg in list(range(18, 48, 5)) + list(range(134, 166, 5)):
        for x in (-44, 44):
            crystal(d, 'FrostIce', upright(radians(deg), 306, x), (0, 0, -1), rng.uniform(26, 66), rng.uniform(4, 7), 700 + deg + x, 5, tip=.93)
    # Two uneven fans of glacier ice. The higher one leans away from the ring like a wing.
    for k, (x, y, way, long, size) in enumerate(((-10, 318, (-.05, .26, 1), 560, 50), (30, 366, (.12, .46, 1), 430, 44), (-52, 350, (-.26, .36, 1), 400, 40), (4, 404, (.02, .82, 1), 330, 38), (62, 330, (.4, .22, 1), 230, 30),
                                                 (-84, 320, (-.55, .12, 1), 210, 28), (40, 430, (.3, 1.2, 1), 210, 27), (-34, 436, (-.3, 1.3, 1), 190, 25),
                                                 (6, -322, (.03, -.24, 1), 390, 44), (-44, -358, (-.24, -.5, 1), 300, 36), (48, -350, (.3, -.44, 1), 260, 34), (2, -402, (0, -.95, 1), 230, 32), (70, -316, (.6, -.1, 1), 150, 22),
                                                 (-76, -316, (-.6, -.1, 1), 160, 22))):
        crystal(d, 'FrostIce', (x, y, -46), way, long, size, 100 + k, solid=long > 200)
    for deg, long in ((58, 74), (68, 104), (79, 128), (90, 96), (101, 70)):
        a = radians(deg)
        crystal(d, 'FrostIce', upright(a, 292, 0), (0, cos(a), sin(a)), long, 15, 150 + deg)
    strewn(d, 'FrostIce', 14, 540, (12, 30), 330, 450)
    ice = Part(12)
    for k, (deg, r, x, long) in enumerate(((44, 356, 26, 62), (31, 392, -24, 86), (18, 372, 20, 48), (56, 412, 0, 40), (24, 436, 14, 34), (66, 384, -30, 28), (38, 446, -8, 26), (150, 372, 20, 44), (163, 366, -20, 30), (140, 398, 0, 26))):
        a = radians(deg)
        crystal(ice, 'RiftGem', upright(a, r, x), (x * .012, cos(a), sin(a) + .5), long, long * .2, 200 + k)
        ice.blocks[-8:] = [k] * 8
    return dict(loose=(), crown=12, worn=1.2, rubble=False), d, ice


# ---------------------------------------------------------------- Moonlit Cliffs: a silver crescent holds the ring

def Cliffs():
    d, rng = Part(23), random.Random(11)
    bank(d, 'MoonGround', 3, 40)
    big, small, off, opening = 384., 338., 66., radians(68)
    inner = lambda t: off * cos(t) + sqrt(small ** 2 - (off * sin(t)) ** 2)
    first = next(t / 1000 for t in range(200, 2000) if inner(t / 1000) < big - 1.5)
    n, rows, rims = 72, [], []
    for i in range(n + 1):
        t = first + (tau - 2 * first) * i / n
        low, high, deep = min(inner(t), big - 1), big, 16 + 22 * sin(pi * i / n)
        soft = min(7., (high - low) * .3)
        rows.append([upright(opening + t, r, x) for x, r in ((-deep + 6, low), (deep - 6, low), (deep, low + soft), (deep, high - soft), (deep - 6, high), (-deep + 6, high), (-deep, high - soft), (-deep, low + soft))])
        rims.append((opening + t, low, high, deep))
    d.loft('RiftStone', rows)
    for i in range(0, n, 6):
        if any(p.z > -40 for ring in rows[i:i + 7] for p in ring):
            hull(d, rows[i] + rows[i + 6])
    # Silver edges, and runes of the phases of the moon on the broad part
    for face in (-1, 1):
        for pick in (0, 1):
            d.loft('RiftGold', [[upright(a, (low + 4 if pick == 0 else high - 4) + v, face * (deep + w)) for v, w in ((-3, -3), (-2, 2.2), (2, 2.2), (3, -3))] for a, low, high, deep in rims[2:-2]])
        for i in range(12, 61, 6):
            a, low, high, deep = rims[i]
            r, full = (max(low, 302) + high) / 2, abs(i - 36) / 24
            size = 13
            for k in range(10):
                t0, t1 = pi * k / 10 - pi / 2, pi * (k + 1) / 10 - pi / 2
                shape = [(cos(t) * s * size, sin(t) * size) for t, s in ((t0, 1), (t1, 1), (t1, full * 2 - 1), (t0, full * 2 - 1))]
                points = [upright(a + u / r, r + v, face * (deep + 1.2)) for u, v in shape]
                d.add('RiftRune', points + [p - Vector((face * 4, 0, 0)) for p in points], [(0, 1, 2, 3), (7, 6, 5, 4), (0, 4, 5, 1), (1, 5, 6, 2), (2, 6, 7, 3), (3, 7, 4, 0)])
    # Moonstone crystals grow out of the foot and up one side.
    for k, (x, y, way, long, size) in enumerate(((54, 330, (.35, .35, 1), 210, 26), (-50, 338, (-.4, .3, 1), 240, 27), (66, 292, (.7, .1, 1), 120, 17), (70, 376, (.5, .8, 1), 130, 19), (-66, 392, (-.4, 1., 1), 140, 19), (-74, 296, (-.8, 0, 1), 110, 15),
                                                 (4, 432, (0, 1.2, 1), 120, 18), (58, -320, (.4, -.2, 1), 150, 21), (-54, -330, (-.4, -.2, 1), 170, 22), (74, -372, (.6, -.7, 1), 100, 15), (-70, -384, (-.6, -.7, 1), 110, 16), (92, -300, (1, 0, 1), 70, 11))):
        crystal(d, 'RiftGem', (x, y, -22), way, long, size, 100 + k, solid=long > 125)
    for deg, r, x, long, size in ((166, 384, 0, 78, 12), (173, 384, 12, 54, 9), (159, 383, -10, 50, 9), (204, 384, 0, 60, 11), (150, 382, 8, 34, 7), (-22, 384, 0, 56, 10), (-14, 384, -8, 40, 8)):
        a = radians(deg)
        crystal(d, 'RiftGem', upright(a, r - 12, x), (x * .02, cos(a), sin(a) + rng.uniform(-.2, .4)), long, size, 160 + deg)
    strewn(d, 'RiftStone', 9, 560, (14, 32), 340, 450)
    moon = Part(13)
    ball(moon, 'RiftGem', upright(opening, 372, 0), 30, 5, 3)
    for k, (deg, r, x, size) in enumerate(((52, 352, 14, 9), (84, 358, -14, 7), (60, 418, 0, 6), (76, 424, 6, 5), (44, 402, -10, 6), (92, 410, 10, 5))):
        a = radians(deg)
        crystal(moon, 'RiftGem', upright(a, r, x), (.1, cos(a), sin(a)), size * 5, size, 220 + k, tip=.5)
    return dict(loose=(), crown=6, worn=.7, rubble=False), d, moon


# ---------------------------------------------------------------- Ashen Caldera: organ pipes of basalt around a cracked, horned ring

def Caldera():
    d, rng = Part(24), random.Random(14)
    bank(d, 'CalderaAsh', 4, 50)
    k = 0
    for x, y, high, size in ((-14, 336, 560, 42), (-50, 398, 452, 40), (26, 402, 372, 38), (-90, 332, 300, 34), (60, 344, 236, 34), (-12, 452, 262, 36), (54, 452, 158, 32), (-88, 454, 176, 32), (96, 392, 104, 29), (10, 505, 118, 28),
                             (-10, -334, 432, 40), (-54, -392, 334, 38), (28, -398, 262, 36), (62, -338, 166, 32), (-94, -334, 206, 32), (-8, -450, 176, 33), (58, -448, 92, 29), (100, -386, 64, 26)):
        k += 1
        column(d, 'RiftStone', x, y, -170, high, size, k)
    # Embers show between the columns
    for x, y, high, size in ((-30, 366, 318, 24), (12, 372, 250, 22), (20, 432, 150, 20), (-32, 430, 190, 20), (-32, -364, 226, 22), (10, -368, 172, 20), (24, -424, 92, 18)):
        k += 1
        column(d, 'CalderaLava', x, y, -40, high, size, k)
    d.hulls = d.hulls[:-7]
    # Glowing cracks run across the ring and down the cradles.
    for face in (-1, 1):
        for i in range(17):
            a, r, x = tau * i / 17 + rng.uniform(-.1, .1), rng.uniform(296, 303), 44.2
            line = []
            while r > 226:
                line.append((a, r))
                a, r = a + rng.uniform(-.055, .055), r - rng.uniform(9, 17)
            for j in range(len(line) - 1):
                (a0, r0), (a1, r1) = line[j], line[j + 1]
                w0, w1 = 2.8 * (1 - j / len(line)) + .7, 2.8 * (1 - (j + 1) / len(line)) + .7
                at = 44.4 if min(r0, r1) > 279 or max(r0, r1) < 243 else 40
                points = [upright(a0 - w0 / r0, r0, face * at), upright(a0 + w0 / r0, r0, face * at), upright(a1 + w1 / r1, r1, face * at), upright(a1 - w1 / r1, r1, face * at)]
                d.add('RiftRune', points + [p - Vector((face * 5, 0, 0)) for p in points], [(0, 1, 2, 3), (7, 6, 5, 4), (0, 4, 5, 1), (1, 5, 6, 2), (2, 6, 7, 3), (3, 7, 4, 0)])
    # Horns
    for side, deg in ((1, 62), (-1, 118)):
        a = radians(deg)
        base = upright(a, 286, 0)
        path = curve([base, base + Vector((0, side * 70, 50)), base + Vector((0, side * 122, 128)), base + Vector((0, side * 116, 224)), base + Vector((0, side * 78, 292))], 7)
        tube(d, 'RiftStone', path, [44 * (1 - i / len(path)) ** .75 + 1 for i in range(len(path))], 8, .1, 60 + deg, solid=7)
        for i in (3, 7, 11):
            tube(d, 'RiftGold', [path[i], path[i].lerp(path[i + 1], .8)], [44 * (1 - i / len(path)) ** .75 + 6] * 2, 8, 0., 64 + i)
    strewn(d, 'RiftStone', 12, 580, (14, 36), 340, 460)
    chunks = Part(15)
    for n, (deg, r, x, size) in enumerate(((52, 356, 16, 22), (36, 372, -24, 17), (90, 372, 0, 24), (80, 402, 20, 12), (101, 404, -16, 13), (126, 352, 18, 18), (144, 372, -22, 14), (70, 430, 6, 9), (112, 442, 4, 9), (90, 448, -8, 8))):
        spot = Matrix.Translation(upright(radians(deg), r, x)) @ Euler((n * .9, n * 1.7, n * 2.9)).to_matrix().to_4x4()
        chunks.join(rock(size, 320 + n, (.8, .9, 1.2), 3), spot)
        core = rock(size * .93, 340 + n, (.8, .9, 1.2), 2)
        core.slots = ['RiftGem'] * len(core.slots)
        core.blocks = [0] * len(core.blocks)
        chunks.join(core, spot @ Euler((.5, .4, .3)).to_matrix().to_4x4())
        last = chunks.blocks[-1]
        chunks.blocks = [last - 1 if b == last else b for b in chunks.blocks]
    return dict(loose=(), sides=6, crown=24, worn=1.7), d, chunks


# ---------------------------------------------------------------- Malcor's Spire: a crown of blades between two crow wings

def Spire():
    d, rng = Part(25), random.Random(17)
    bank(d, 'SpireFlagstone', 5, 26, 5., 5.)
    for i in range(-6, 7):
        a = radians(90 + i * 8.5)
        long = (188 if i == 0 else 128 if i % 2 == 0 else 74) * (1 - abs(i) * .045)
        way = Vector((0, cos(a), sin(a)))
        blade(d, 'RiftStone', upright(a, 288, 0), way, long, 22 if i % 2 == 0 else 14, 10 + i, thick=17 if i % 2 == 0 else 11)
        if i % 2 == 0:
            hull(d, [upright(a + t, 296, x) for t in (-.06, .06) for x in (-14, 14)] + [upright(a, 288 + long, 0)])
    # Two crow wings fold up around the crown.
    for side in (-1, 1):
        for row, (count, r, long, width, x) in enumerate(((8, 316, 285, 25, 0), (7, 312, 178, 22, 16), (7, 312, 178, 22, -16), (6, 306, 96, 19, 30), (6, 306, 96, 19, -30))):
            for k in range(count):
                t = k / (count - 1)
                a = radians(-16 + 44 * t)
                way = radians(26 + 56 * t)
                reach = long * (.42 + .58 * t)
                base = Vector((x, side * r * cos(a), MIDDLE + r * sin(a)))
                blade(d, 'RiftStone', base, (0, side * cos(way), sin(way)), reach, width, 40 + row * 10 + k + (side > 0) * 60, 'RiftGold' if row in (1, 2) or k % 3 == 1 else None, 5, side * 14)
        arm = [Vector((0, side * r * cos(radians(deg)), MIDDLE + r * sin(radians(deg)))) for deg, r in ((-38, 296), (-22, 314), (-4, 320), (14, 318), (30, 306))]
        tube(d, 'RiftGold', curve(arm, 5), [9 + 13 * sin(pi * min(1, i / 20 + .08)) for i in range(21)], 8, .08, 170 + side)
        hull(d, [Vector((x, side * y, z)) for x in (-24, 24) for y, z in ((290, 236), (408, 330), (412, 420), (372, 640), (300, 470))])
        # Thin gold spires on plinths flank the steps.
        for x in (-1, 1):
            spot = Vector((x * 128, side * 318, 0))
            box = [[spot + Vector((u * s, v * s, z)) for u, v in ((-1, -1), (1, -1), (1, 1), (-1, 1))] for s, z in ((30, -170), (30, 50), (24, 56), (20, 58), (18, 112), (24, 118), (24, 126), (15, 130))]
            d.block = 300 + side + x
            d.loft('RiftStone', box)
            d.loft('RiftGold', [[spot + Vector((u * s, v * s, z)) for u, v in ((-1, -1), (1, -1), (1, 1), (-1, 1))] for s, z in ((11, 129), (15, 140), (11, 150), (1, 236))])
            hull(d, box[0] + box[1] + box[-1])
    # The red eye on the crown stone, with golden lids
    for face in (-1, 1):
        for s, deep, slot in ((1.35, 0, 'RiftGold'), (1., 5, 'RiftGem')):
            rim = [upright(pi / 2 + u * s / 300, 290 + v * s, face * (50 + deep)) for u, v in ((-34, 0), (-16, 15), (0, 20), (16, 15), (34, 0), (16, -15), (0, -20), (-16, -15))]
            d.block = 400
            d.loft(slot, [[p - Vector((face * 14, 0, 0)) for p in rim], rim, [p.lerp(upright(pi / 2, 290, face * (50 + deep)), .55) + Vector((face * 7, 0, 0)) for p in rim]])
    for i in range(14):
        a, r = rng.choice((1, -1)) * rng.uniform(.5, pi - .5), rng.uniform(270, 440)
        z = 39 if r < 311 else 21 if r < 358 else 14 if r < 400 else 7
        way = Vector((rng.gauss(0, 1), rng.gauss(0, 1), 0))
        blade(d, 'RiftStone', flat(a, r, z), way, rng.uniform(44, 74), 8, 420 + i, 'RiftGold' if i % 4 == 0 else None, 1.4, rng.uniform(-8, 8), Vector((0, 0, 1)))
    strewn(d, 'RiftStone', 8, 600, (12, 28), 350, 440)
    feathers = Part(16)
    for k, (deg, r, x, long) in enumerate(((38, 372, 40, 62), (52, 402, -34, 50), (64, 452, 24, 40), (118, 446, -24, 44), (130, 398, 36, 58), (144, 376, -40, 46), (76, 480, -10, 34), (102, 492, 12, 36), (24, 430, 30, 40), (156, 428, -28, 40))):
        blade(feathers, 'RiftStone', upright(radians(deg), r, x), (rng.gauss(0, .5), rng.gauss(0, 1), rng.gauss(0, 1)), long, long * .15, k, 'RiftGold' if k % 2 else None, 2, 12, Vector((1, .3, .2)).normalized())
    return dict(loose=(), sides=8, crown=20, worn=.45, rubble=False), d, feathers


def Loop():
    """Beside the boss rift of the last stage: no wings and no crown, but two golden arrows that chase each other around the ring"""
    d = Part(26)
    bank(d, 'SpireFlagstone', 7, 24, 5., 5.)
    for turn in (0, pi):
        a0, a1 = turn + radians(34), turn + radians(168)
        shape = [(-15, 300), (15, 300), (17, 306), (15, 330), (-15, 330), (-17, 306)]
        d.block = 1
        arc_block(d, 'RiftGold', shape, a0, a1, upright, gap=0, bevel=1, steps=30, worn=False)
        for face in (-1, 1):
            arc_block(d, 'RiftRune', [(face * x, r) for x, r in ((12, 309), (19, 311), (19, 321), (12, 323))][::face], a0 + .05, a1, upright, gap=0, bevel=.4, steps=30, worn=False)
        head = [(a1 - .02, 288), (a1 + .23, 316), (a1 - .02, 346), (a1 + .05, 316)]
        d.loft('RiftGold', [[upright(a, r, x) for a, r in head] for x in (-19, 19)])
        for i in range(5):
            if turn == 0 or i:
                hull(d, [upright(a0 + (a1 - a0) * t / 5, r, x) for t in (i, i + 1) for r in (300, 330) for x in (-16, 16)])
    strewn(d, 'RiftStone', 6, 640, (12, 26), 350, 440)
    return None, d, None


# ---------------------------------------------------------------- Duck Haven: garden stone, flowers and a golden duck on top

def Haven():
    d, rng = Part(27), random.Random(20)
    bank(d, 'HavenGround', 6, 40)
    paint = lambda color: f'Paint{PAINT[color]}'
    for k, (x, y, size, color) in enumerate(((20, 372, 62, 'moss'), (-46, 340, 50, 'leaf'), (66, 330, 38, 'lime'), (8, 440, 40, 'leaf'), (22, -366, 54, 'leaf'), (-50, -338, 46, 'moss'), (62, -326, 34, 'lime'), (-10, -430, 34, 'moss'))):
        first = len(d.verts)
        ball(d, paint(color), (x, y, size * .45 + 6), size, 20 + k, 2, .25, .86)
        hull(d, d.verts[first:])
        for i in range(7):
            way = Vector((rng.gauss(0, 1), rng.gauss(0, 1), abs(rng.gauss(.5, .5)))).normalized()
            ball(d, paint(rng.choice(('lotus', 'white', 'yellow', 'red'))), Vector((x, y, size * .45 + 6)) + Vector((way.x, way.y, way.z * .86)) * size * 1.03, 5.5, 40 + i, 1)
    # A flowering vine climbs one side of the ring.
    for start, end, x, phase in ((-34, 62, 46, 0), (-30, 40, -46, 1), (212, 150, 46, 2), (206, 128, -46, 3)):
        path = [upright(radians(start + (end - start) * i / 26), 276 + 24 * sin(i * .7 + phase), x + 4 * sin(i * 1.1)) for i in range(27)]
        tube(d, paint('moss'), path, [6.5 - i * .17 for i in range(27)], 6, .1, 90 + phase)
        for i in range(1, 27):
            out = Vector((x / 46 * 7, 0, 0))
            ball(d, paint('leaf' if i % 2 else 'lime'), path[i] + out + Vector((0, rng.uniform(-13, 13), rng.uniform(-13, 13))), rng.uniform(9, 14), 100 + i, 1, .2, .8)
            if i % 3 == 0:
                spot = path[i] + out * 2.2 + Vector((0, rng.uniform(-9, 9), rng.uniform(-9, 9)))
                for p in range(5):
                    ball(d, paint('lotus' if i % 2 else 'white'), spot + Vector((0, cos(tau * p / 5) * 7, sin(tau * p / 5) * 7)), 5, p, 1)
                ball(d, paint('yellow'), spot + Vector((x / 46 * 3, 0, 0)), 4.5, 9, 1)
    # The duck of the island watches the way out.
    duck = Part(28)
    ball(duck, paint('gold'), (0, 0, 40), 48, 1, 3, 0., .78)
    for i in range(len(duck.verts)):
        v = duck.verts[i]
        if v.x < -10:
            v.z += (-10 - v.x) ** 2 * .02
    ball(duck, paint('gold'), (30, 0, 96), 31, 2, 3)
    for side in (-1, 1):
        ball(duck, paint('yellow'), (-6, side * 38, 46), 26, 3, 2, 0., .7)
        ball(duck, paint('black'), (52, side * 16, 104), 5.5, 4, 2)
        ball(duck, paint('white'), (56, side * 17, 107), 2, 4, 1)
    beak = [[Vector((56, y * 13, 91 + z * 6)) for y, z in ((-1, 0), (0, 1), (1, 0), (0, -1))], [Vector((74, y * 11, 89 + z * 4)) for y, z in ((-1, 0), (0, 1), (1, 0), (0, -1))], [Vector((86, y * 7, 90 + z * 2)) for y, z in ((-1, 0), (0, 1), (1, 0), (0, -1))]]
    duck.loft(paint('orange'), beak)
    d.join(duck, Matrix.Translation((0, 0, MIDDLE + OUTER + 8)))
    ball(d, paint('leaf'), (0, 0, MIDDLE + OUTER + 10), 56, 33, 2, .3, .32)
    eggs = Part(17)
    for k, (deg, r, x, size, color) in enumerate(((40, 352, 20, 12, 'gold'), (24, 372, -20, 9, 'lotus'), (56, 372, -8, 8, 'white'), (140, 356, -18, 11, 'yellow'), (158, 372, 16, 8, 'white'), (124, 384, 6, 8, 'lotus'))):
        for p in range(5):
            spot = upright(radians(deg), r, x)
            ball(eggs, 'RiftGem', spot + Vector((0, cos(tau * p / 5) * size * .8, sin(tau * p / 5) * size * .8)), size * .62, k, 1, 0.)
        ball(eggs, 'RiftGold', spot + Vector((3, 0, 0)), size * .5, k, 1)
    return dict(loose=(), crown=10, worn=.35, rubble=False), d, eggs


def preview(name, objects, folder):
    scene = bpy.context.scene
    scene.render.engine = 'BLENDER_EEVEE_NEXT' if 'BLENDER_EEVEE_NEXT' in scene.render.bl_rna.properties['engine'].enum_items else 'BLENDER_EEVEE'
    scene.render.resolution_x, scene.render.resolution_y = 900, 760
    world = scene.world = bpy.data.worlds.new('World')
    world.use_nodes = True
    world.node_tree.nodes['Background'].inputs[0].default_value = (.55, .68, .9, 1)
    world.node_tree.nodes['Background'].inputs[1].default_value = .7
    bpy.ops.object.light_add(type='SUN', rotation=(radians(48), radians(12), radians(55)))
    bpy.context.object.data.energy = 3.4
    bpy.ops.mesh.primitive_plane_add(size=120)
    bpy.ops.object.camera_add()
    camera = scene.camera = bpy.context.object
    camera.data.lens = 30
    for view, (spot, aim) in dict(front=((11.5, 1.5, 2.4), (0, 0, 3.6)), side=((6.5, 9.5, 3.4), (0, 0, 3.2))).items():
        camera.location = spot
        camera.rotation_euler = (Vector(aim) - Vector(spot)).to_track_quat('-Z', 'Y').to_euler()
        scene.render.filepath = str(Path(folder) / f'{name}_{view}.png')
        bpy.ops.render.render(write_still=True)


LOOKS = [Highlands, Mire, Cliffs, Caldera, Spire, Loop, Haven]

if __name__ == '__main__':
    options = dict(arg.removeprefix('--').split('=', 1) for arg in sys.argv if arg.startswith('--') and '=' in arg)
    folder = rift.folder = options.get('preview', '')
    chosen = options['only'].split(',') if 'only' in options else [look.__name__ for look in LOOKS]
    hulls = json.loads(HULLS.read_text()) if HULLS.exists() else {}
    for look in LOOKS:
        name = look.__name__
        if name not in chosen:
            continue
        bpy.ops.wm.read_factory_settings(use_empty=True)
        shape, dress, floating = look()
        # Every corner of a crystal, column or feather is an edge: worn edges would bleach them whole.
        dress.worn = .08
        if floating and look is not Highlands:
            floating.worn = .08
        objects = [dress.export(f'RiftDress_{name}')]
        hulls[f'RiftDress_{name}'] = [[[round(v, 1) for v in p] for p in points] for points in dress.hulls]
        if shape:
            objects += [rift.gate(f'RiftGate_{name}', **shape), floating.export(f'RiftShards_{name}')]
            solid = rift.gate_hulls(shape['loose'], shape.get('sides', 0))
            hulls[f'RiftGate_{name}'] = [[[round(v, 1) for v in p] for p in points] for points in solid]
        if folder:
            objects.append(rift.RiftSurface())
            preview(name, objects, folder)
    if not folder:
        HULLS.write_text(json.dumps(dict(sorted(hulls.items())), separators=(',', ':')).replace('],"', '],\n"') + '\n')
