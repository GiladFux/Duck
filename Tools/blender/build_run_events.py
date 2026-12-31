"""The Cursed Trove, the trial bell, the trial feather, the rival's sack and the revive totem.

Run in background Blender with --factory-startup. Add -- --only=DuckTrialBell to rebuild some of them, and
--preview=FOLDER to render them too. Shapes are in centimetres, +X faces front.
The closed trove lid sits at (-74, 0, 112) on the body. The sack's origin touches the back of whoever carries it.
"""
from math import cos, pi, radians, sin, tau
from pathlib import Path
import sys

import bpy
from mathutils import Euler, Vector

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parent))
import build_haven as haven  # noqa: E402
from build_haven import Model, OUT, dome, rounded  # noqa: E402

HINGE = (-74, 0, 112)
# Tools/unreal/import_run_events.py makes a material instance for each of these.
haven.WORLD.update(TroveIron='34313F', TroveGlow='8B2CFF', TrialBronze='B9722E', TrialGlow='FFA814', TotemGlow='3FE0B0')
GLOWS = {'TroveGlow': 2.2, 'TrialGlow': .7, 'TotemGlow': 1.4}


def relic(model, name, at, turn=(0, 0, 0), size=1.):
    """Adds a real relic model. turn is in degrees."""
    before = set(bpy.data.objects)
    bpy.ops.import_scene.gltf(filepath=str(OUT / f'SM_Loot_{name}.glb'))
    added = [obj for obj in bpy.data.objects if obj not in before]
    spin = Euler([radians(v) for v in turn]).to_matrix()
    for obj in added:
        if obj.type != 'MESH':
            continue
        place = [spin @ (obj.matrix_world @ v.co * 100 * size) + Vector(at) for v in obj.data.vertices]
        for index, mat in enumerate(obj.data.materials):
            faces = [list(p.vertices) for p in obj.data.polygons if p.material_index == index]
            used = {v: i for i, v in enumerate(dict.fromkeys(v for face in faces for v in face))}
            model.add(mat.name.split('.')[0].removeprefix('M_Loot_'), [place[v] for v in used], [[used[v] for v in face] for face in faces])
    for obj in added:
        bpy.data.objects.remove(obj, do_unlink=True)


def curve(model, color, points, radii, n=6):
    """A bent, tapering rod such as a horn"""
    points = [Vector(p) for p in points]
    rings, u = [], None
    for i, (p, r) in enumerate(zip(points, radii)):
        axis = (points[min(i + 1, len(points) - 1)] - points[max(i - 1, 0)]).normalized()
        u = (axis.orthogonal() if u is None else u - axis * u.dot(axis)).normalized()
        v = axis.cross(u)
        rings.append([p + r * (u * cos(tau * j / n) + v * sin(tau * j / n)) for j in range(n)])
    model.loft(color, rings)


def crystal(model, color, foot, tip, radius, n=5):
    foot, tip = Vector(foot), Vector(tip)
    curve(model, color, [foot, foot.lerp(tip, .62), tip], [radius * .72, radius, .4], n)


def coin(model, at, turn, radius=10):
    piece = Model()
    piece.lathe('gold', [(radius - 1.5, -2), (radius, 0), (radius - 1.5, 2)], n=8)
    piece.lathe('amber', [(radius * .5, 1.8), (radius * .5, 2.8)], n=4)
    spin = Euler([radians(v) for v in turn]).to_matrix()
    piece.verts = [tuple(spin @ Vector(v) + Vector(at)) for v in piece.verts]
    model.join(piece)


def DuckCursedTrove():
    model = Model()
    model.loft('TroveIron', [rounded(58, 98, 20, 6), rounded(66, 108, 20, 20), rounded(73, 117, 20, 58), rounded(68, 110, 20, 94)])
    model.loft('ink', [rounded(63, 103, 20, 8), rounded(71, 111, 20, 10), rounded(72, 113, 20, 18), rounded(66, 107, 20, 22)])
    # Rim, then a cavity that glows around the hoard
    model.loft('ink', [rounded(69, 111, 20, 90), rounded(77, 119, 20, 94), rounded(77, 119, 20, 106), rounded(73, 115, 20, 112),
                        rounded(58, 100, 16, 112), rounded(55, 97, 16, 92)], caps=False)
    model.loft('TroveGlow', [rounded(56, 98, 16, 94), rounded(56, 98, 16, 98)])
    model.ball('gold', (-4, 0, 88), (46, 84, 30), 2)
    for i in range(14):
        a = i * 2.4
        coin(model, (34 * cos(a) - 4, 66 * sin(a), 108 + 5 * cos(i * 1.7)), (25 * sin(i * 3), 30 * cos(i * 2), 0), 11)
    relic(model, 'GlassCrown', (-4, -36, 110), (0, 14, 0), .62)
    relic(model, 'SoulChalice', (4, 34, 106), (0, 10, 35), .55)
    for side in (-1, 1):
        # Bands with rivets, on the front and the back
        for y in (side * 62, side * 98):
            for face in (-1, 1):
                model.loft('ink', [[(face * x, y + a, z) for x, z in ((57, 8), (72, 20), (79, 58), (74, 94), (60, 94), (60, 8))] for a in (-7, 7)])
                for x, z in ((76, 28), (80, 56), (77, 84)):
                    model.ball('gold', (face * x, y, z), (3.5, 4, 4), 1)
        # Violet light breaking through the iron
        for face in (-1, 1):
            crack = [(47, 90), (38, 72), (44, 62), (33, 44), (39, 34), (30, 18), (44, 36), (39, 46), (50, 61), (45, 71), (54, 90)]
            model.plate('TroveGlow', [(side * y, z) for y, z in crack], *sorted((face * 62, face * 75.5)))
        flank = [(-30, 90), (-22, 66), (-30, 54), (-14, 26), (-19, 53), (-11, 65), (-18, 90)]
        for mirror in (-1, 1):
            model.loft('TroveGlow', [[(mirror * x, side * y, z) for x, z in flank] for y in (100, 119.5)])
        # Ring handles
        model.lathe('gold', [(13, 60), (13, 74)], 0, side * 115, 6)
        curve(model, 'ink', [(24 * sin(tau * i / 10), side * (121 + 5 * (1 - cos(tau * i / 10))), 45 - 22 * -cos(tau * i / 10)) for i in range(11)], [4.5] * 11, 5)
        for sign in (-1, 1):
            # Taloned feet and crystals bursting from the corners
            curve(model, 'gold', [(sign * 50, side * 88, 24), (sign * 70, side * 110, 21), (sign * 82, side * 123, 0)], [15, 11, 2.5], 6)
            curve(model, 'gold', [(sign * 48, side * 82, 18), (sign * 80, side * 92, 13), (sign * 92, side * 94, 0)], [11, 8, 2], 5)
            crystal(model, 'TroveGlow', (sign * 58, side * 96, 62), (sign * 84, side * 138, 104), 11)
            crystal(model, 'violet', (sign * 58, side * 98, 52), (sign * 92, side * 130, 66), 8)
            crystal(model, 'purple', (sign * 52, side * 100, 68), (sign * 62, side * 142, 78), 8)
    # A duck skull for a lock
    skull = Model()
    skull.ball('ivory', (76, 0, 76), (17, 27, 24), 2)
    skull.ball('ivory', (76, 0, 60), (18, 21, 15), 1)
    bill = [[(76, 17, 66), (76, -17, 66), (76, -15, 53), (76, 15, 53)], [(96, 20, 58), (96, -20, 58), (96, -20, 50), (96, 20, 50)],
            [(110, 17, 51), (110, -17, 51), (110, -16, 45), (110, 16, 45)], [(116, 9, 48), (116, -9, 48), (116, -9, 45), (116, 9, 45)]]
    skull.loft('ivory', bill)
    skull.loft('ivory', [[(74, 14, 50), (74, -14, 50), (74, -13, 38), (74, 13, 38)], [(102, 13, 41), (102, -13, 41), (102, -12, 34), (102, 12, 34)]])
    skull.box('TroveGlow', (82, 0, 47), (26, 23, 9))
    for side in (-1, 1):
        skull.ball('ink', (87, side * 12.5, 76), (7, 9.5, 10), 1)
        skull.ball('TroveGlow', (92, side * 12, 75), (4, 5.5, 6), 1)
        skull.ball('ink', (101, side * 6, 57.5), (4, 1.8, 2), 1)
        skull.plate('ivory', [(side * 3, 82), (side * 25, 95), (side * 27, 87), (side * 6, 76)], 82, 95)
    skull.verts = [(74 + (x - 74) * 1.2, y * 1.32, 66 + (z - 66) * 1.32) for x, y, z in skull.verts]
    model.join(skull)
    # Coins that spilled out: help yourself
    for x, y, z, turn in ((96, 44, 2, (4, 0, 0)), (108, 58, 2, (0, 0, 40)), (99, 55, 6, (14, -10, 0)), (100, -38, 2, (0, 0, 20)),
                          (93, -52, 9, (0, 62, 20)), (113, -48, 2, (0, 0, 0)), (90, 66, 2, (0, 0, 0))):
        coin(model, (x, y, z), turn, 9)
    return model.export('DuckCursedTrove')


def DuckCursedTroveLid():
    model = Model()
    dome(model, 'TroveIron', -114, 114, 52, 74, 6)
    model.loft('gold', [rounded(77, 119, 20, 0), rounded(80, 122, 20, 3), rounded(80, 122, 20, 11), rounded(75, 117, 20, 14)])
    for y in (-98, -50, 50, 98):
        dome(model, 'ink', y - 8, y + 8, 58, 78, 6)
        for i in (2, 3, 5, 6):
            a = pi * i / 8
            model.ball('gold', (-78 * cos(a), y, 6 + 58 * sin(a)), (4, 4, 4), 1)
    for side in (-1, 1):
        # Glowing seams, horns that curl over the front, teeth over the rim
        dome(model, 'TroveGlow', *sorted((side * 72, side * 78)), 53.5, 75.5, 6)
        curve(model, 'gold', [(20, side * 72, 50), (26, side * 82, 72)], [18, 14], 8)
        curve(model, 'ivory', [(24, side * 80, 66), (30, side * 102, 88), (44, side * 116, 108), (64, side * 116, 124), (84, side * 106, 130)],
              [13, 11.5, 9, 5.5, .8], 7)
        for i, length in enumerate((26, 20, 23, 17)):
            y = side * (31 + 21 * i)
            model.rod('ivory', (77, y, 5), (83, y, 5 - length), 6.5, 5, .6)
    for y, height, lean in ((0, 116, 4), (-24, 92, -16), (24, 96, 14), (-41, 76, -24), (40, 74, 26)):
        crystal(model, 'TroveGlow' if abs(y) < 30 else 'violet', (0, y * .8, 50), (-4 + abs(lean) * .3, y + lean, height), 12 if y == 0 else 9)
    # A crowned brow above the skull
    model.plate('gold', [(-30, 4), (30, 4), (36, 34), (18, 22), (0, 40), (-18, 22), (-36, 34)], 70, 86)
    model.ball('TroveGlow', (86, 0, 18), (5, 7, 9), 1)
    # Seen when open: an iron panel and a burning eye
    model.loft('ink', [rounded(66, 108, 18, -1), rounded(66, 108, 18, 2)])
    def eye(color, x, y, z):
        model.loft(color, [[(0, -y, h), (-x, -y * .35, h), (-x, y * .35, h), (0, y, h), (x, y * .35, h), (x, -y * .35, h)] for h in (z, 1)])
    eye('TroveGlow', 40, 84, -2)
    eye('ink', 30, 62, -3)
    eye('TroveGlow', 24, 20, -4)
    eye('ink', 20, 5, -5)
    model.verts = [(x - HINGE[0], y, z) for x, y, z in model.verts]
    return model.export('DuckCursedTroveLid')


def DuckTrialBell():
    model = Model()
    # A stone step and two carved posts
    model.loft('stone', [rounded(46, 100, 16, 0), rounded(46, 100, 16, 9), rounded(42, 96, 16, 13)])
    model.loft('bark', [rounded(33, 60, 14, 12), rounded(33, 60, 14, 15), rounded(30, 57, 14, 17)])
    for side in (-1, 1):
        y = side * 76
        model.loft('wood', [[(a * w, y + b * w, z) for a, b in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
                            for w, z in ((13, 12), (13, 34), (9.5, 42), (8.5, 98), (11, 104), (11, 118), (8.5, 124), (8.5, 176))])
        for z, w in ((36, 14.5), (103, 12.5), (117, 12.5)):
            model.box('gold', (0, y, z), (2 * w, 2 * w, 5))
        for face in (-1, 1):
            # Feather carving up the post
            for i in range(3):
                z = 52 + 14 * i
                model.plate('gold', [(y, z - 6), (y + 6.5, z + 4), (y + 5, z + 10), (y, z + 4), (y - 5, z + 10), (y - 6.5, z + 4)], *sorted((face * 7, face * 10.5)))
            model.plate('TrialGlow', [(y - 6, 110.5), (y, 104.5), (y + 6, 110.5), (y, 116.5)], *sorted((face * 10, face * 13)))
            model.rod('wood', (face * 34, y, 13), (face * 7, y, 58), 6, 6, 4.5)
        # Braces under the beam
        model.rod('wood', (0, side * 70, 142), (0, side * 44, 168), 5, 6)
        # The beam ends in duck heads that look away from the bell
        curve(model, 'wood', [(0, side * 84, 176), (0, side * 100, 180), (0, side * 109, 194), (0, side * 111, 204)], [11, 10.5, 9.5, 9], 8)
        model.ball('wood', (0, side * 114, 209), (12, 15, 13), 2)
        model.loft('gold', [[(a, side * yy, z) for a, z in ((-w, lo), (w, lo), (w, hi), (-w, hi))] for yy, w, lo, hi in ((125, 7, 202, 211), (137, 9, 201, 206), (145, 6, 201, 204))])
        for face in (-1, 1):
            model.ball('ink', (face * 10.5, side * 118, 213), (2.4, 3, 3.4), 1)
        model.lathe('gold', [(12.5, 185), (12.5, 190)], 0, side * 106, 8)
    # Crossbeam under a small tiled roof
    model.loft('wood', [[(a, y, z) for a, z in ((-10, 166), (10, 166), (10, 184), (-10, 184))] for y in (-90, 90)])
    for face in (-1, 1):
        for i, color in enumerate(('teal', 'teal')):
            inner, outer, z = 2 + 14 * i, 20 + 14 * i, 202 - 9 * i
            model.loft(color, [[(face * a, y, h) for a, h in ((inner, z), (outer, z - 9), (outer, z - 13), (inner, z - 5))] for y in (-72 - 6 * i, 72 + 6 * i)])
    model.rod('gold', (0, -78, 202), (0, 78, 202), 5, 6)
    model.lathe('gold', [(8, 202), (9, 208), (4, 212), (6, 217), (.5, 228)], n=8)
    # The bell
    model.ring('gold', (0, 0, 157), 9, 3.5, 12)
    model.lathe('TrialBronze', [(6, 153), (17, 150), (25, 142), (28, 128), (30, 106), (35, 90), (45, 76), (47, 70), (43, 66), (38, 70), (4, 76)], n=16)
    for r0, r1, z in ((29, 31.5, 128), (31, 33.5, 104), (45, 49, 72)):
        model.lathe('gold', [(r0, z - 4), (r1, z - 3), (r1, z + 3), (r0, z + 4)], n=16)
    for face in (-1, 1):
        star = [((14 if i % 2 == 0 else 6) * sin(tau * i / 8), 116 + (14 if i % 2 == 0 else 6) * cos(tau * i / 8)) for i in range(8)]
        model.plate('TrialGlow', star, *sorted((face * 27, face * 35)))
    # Clapper and pull rope
    model.rod('wood', (0, 0, 76), (0, 0, 58), 3.5, 6)
    model.ball('gold', (0, 0, 57), (10, 10, 10), 1)
    model.rod('straw', (0, 0, 50), (0, 0, 32), 2.5, 5)
    model.lathe('red', [(3, 35), (6, 32), (8, 20), (2, 20)], n=6)
    return model.export('DuckTrialBell')


def DuckTrialFeather():
    """Broad and upright: its outline must read from 30 m while it spins"""
    model = Model()
    def spine(t):
        return 16 * sin(t * 2.5) - 6, 4 + 116 * t        # y, z
    left = [(.20, 4), (.27, 17), (.37, 24), (.40, 13), (.44, 26), (.58, 32), (.68, 31), (.71, 18), (.75, 30), (.86, 23), (.94, 12)]
    right = [(.22, 4), (.30, 18), (.44, 27), (.52, 28), (.55, 15), (.60, 28), (.74, 27), (.86, 19), (.95, 9)]
    for side, edge in ((-1, left), (1, right)):
        for (t0, w0), (t1, w1) in zip(edge, edge[1:] + [(1.08, 0)]):
            # The barbs sweep up, the vane is thick at the shaft and sharp at the rim
            (y0, z0), (y1, z1) = spine(t0), spine(t1)
            a, b = (0, y0, z0), (0, y1, z1)
            c, d = (0, y1 + side * w1, z1 + 9 * (w1 > 0)), (0, y0 + side * w0, z0 + 9)
            thick = 4.5
            if w1 == 0:
                points = [(thick, *a[1:]), (-thick, *a[1:]), (0, *b[1:]), d]
                faces = [(0, 2, 3), (1, 3, 2), (0, 1, 2), (0, 3, 1)]
            else:
                points = [(thick, *a[1:]), (-thick, *a[1:]), (thick, *b[1:]), (-thick, *b[1:]), c, d]
                faces = [(0, 2, 4, 5), (1, 5, 4, 3), (0, 1, 3, 2), (2, 3, 4), (0, 5, 1)]
            model.add('TrialGlow', points, faces)
    points = [(0, *spine(t)) for t in (-.03, .12, .3, .5, .7, .97)]
    curve(model, 'ivory', points, [3.5, 4.8, 6.2, 6.4, 5.8, 1], 6)
    # Gold collar with a drop, like a treasure rather than a moulted feather
    y, z = spine(.17)
    model.lathe('gold', [(5, z - 5), (8.5, z - 3), (8.5, z + 3), (5, z + 5)], 0, y, 8)
    for face in (-1, 1):
        model.ball('red', (face * 8, y, z), (3, 4, 4), 1)
    return model.export('DuckTrialFeather')


def DuckRivalSack():
    model = Model()
    def sack(z, w, d, x=-34, turn=0., wave=0.):
        return [(x + d * cos(tau * i / 12) * (1 + wave * (i % 2)), w * sin(tau * i / 12) * (1 + wave * (i % 2)), z + turn * sin(tau * i / 12)) for i in range(12)]
    # Lumpy cloth, flat where it rests on the back, gathered by a rope and open at the top
    rows = [sack(-40, 20, 17), sack(-34, 34, 28, -35, 1), sack(-18, 44, 36, -37, 2, .04), sack(4, 45, 36, -37, -2, .05),
            sack(24, 36, 29, -34, 2, .05), sack(36, 25, 21, -31, 1, .08), sack(43, 25, 21, -31, 1, .08), sack(56, 36, 30, -32, 3, .10)]
    rows = [[(min(x, -1 - .02 * abs(z)), y, z) for x, y, z in row] for row in rows]
    model.loft('bark', rows)
    model.loft('wood', [sack(53, 34, 28, -32, 3, .10), sack(58, 39, 33, -32, 3, .10), sack(61, 36, 30, -32, 3, .10), sack(57, 30, 24, -32, 3, .08)], caps=False)
    model.loft('straw', [sack(36, 26, 22, -31), sack(38, 29.5, 25.5, -31), sack(42, 29.5, 25.5, -31), sack(44, 26, 22, -31)])
    model.ball('straw', (-57, 6, 40), (6, 7, 6), 1)
    for y, z in ((0, 22), (16, 24)):
        model.rod('straw', (-58, 6, 38), (-70, y, z), 2.6, 5)
    # Patches, one with the mark of a web foot
    model.loft('straw', [[(x + .012 * y * y, y, z) for y, z in ((-20, -20), (-4, -23), (14, -21), (17, 8), (0, 11), (-19, 9))] for x in (-62, -75.5)])
    foot = [(0, -17), (-3, -5), (-14, 3), (-6, 1), (-1, 7), (4, 1), (13, 2), (3, -5)]
    model.plate('red', foot, -77.5, -70)
    # Stolen goods
    model.ball('gold', (-32, 0, 48), (25, 30, 13), 2)
    relic(model, 'GlassCrown', (-46, -22, 56), (-22, -14, 0), .62)
    relic(model, 'GoldenIdol', (-26, 22, 48), (-14, -6, 180), .72)
    relic(model, 'HoneyKey', (-22, -9, 46), (8, 8, 100), .85)
    relic(model, 'SoulChalice', (-50, 15, 52), (-24, -22, 0), .55)
    for x, y, z, turn in ((-60, -4, 60, (20, -30, 0)), (-14, 8, 58, (30, 20, 0)), (-58, -24, 57, (-30, -20, 0))):
        coin(model, (x, y, z), turn, 9)
    model.verts = [(x * .8, y * .8, z * .8) for x, y, z in model.verts]
    return model.export('DuckRivalSack')


def DuckTotemPole():
    """Three wooden decoys stacked on a stone, the top one with its wings spread. The eyes glow while it can still help."""
    model = Model()
    model.loft('stone', [rounded(74, 74, 26, 0), rounded(74, 74, 26, 12), rounded(68, 68, 24, 17)])
    model.loft('TotemGlow', [rounded(60, 60, 22, 16), rounded(60, 60, 22, 20)])
    model.loft('stone', [rounded(54, 54, 20, 16), rounded(54, 54, 20, 30), rounded(48, 48, 18, 35)])

    def head(z, k, paint, cheek, glow=True, bill='amber'):
        """A carved block of a head that is k times 100 cm tall, its foot at z"""
        part = Model()
        part.lathe(paint, [(39, 6), (45, 18), (47, 44), (44, 68), (34, 86), (22, 92)], n=10, turn=tau / 20)
        # The white ring of a drake, and a groove above it
        part.lathe('ivory', [(41, 0), (46, 2), (46, 11), (41, 13)], n=10, turn=tau / 20)
        # A flat bill that turns up at the tip
        rows = [(36, 25, 40, 58), (56, 23, 38, 52), (74, 25, 37, 46), (86, 20, 40, 47), (91, 11, 43, 47)]
        part.loft(bill, [[(x, -w, lo), (x, w, lo), (x, w * .84, hi), (x, -w * .84, hi)] for x, w, lo, hi in rows])
        part.loft('ink', [[(x, -w, z0), (x, w, z0), (x, w, z0 + 2.4), (x, -w, z0 + 2.4)] for x, w, z0 in ((44, 25.4, 42), (74, 25.8, 40.5), (85, 20.5, 42.5))])
        for side in (-1, 1):
            part.ball('ink', (43, side * 12, 53.5), (5, 2, 2), 1)
            # Eyes in a carved socket, a brow over them
            part.ball(cheek, (30, side * 28, 62), (15, 12, 15), 2)
            part.ball('ink', (36, side * 31, 63), (11, 9.5, 11), 2)
            part.ball('TotemGlow' if glow else 'ivory', (42, side * 33, 64), (8, 7.5, 8), 2)
            part.plate(paint, [(side * 13, 84), (side * 41, 78), (side * 44, 70), (side * 15, 77)], 26, 47)
        part.verts = [(x * k, y * k, z + h * k) for x, y, h in part.verts]
        model.join(part)

    def wing(z, span, drop, feathers, paint, tip):
        for side in (-1, 1):
            for i in range(feathers):
                a = i / max(1, feathers - 1)
                y0, y1, up = 30, 40 + span * (1 - .34 * a), z + 26 - 24 * a
                rise = drop * (1 - a) - 14 * a
                outline = [(side * y0, up + 11), (side * (y0 + (y1 - y0) * .6), up + 13 + rise * .62), (side * (y1 - 6), up + 9 + rise),
                           (side * y1, up + rise), (side * (y1 - 10), up - 7 + rise), (side * y0, up - 11)]
                x = -8 - 5 * i
                model.plate(paint if i % 2 == 0 else tip, outline, x - 4.5, x + 4.5)

    head(34, .98, 'teal', 'teal')
    wing(70, 34, -30, 2, 'bark', 'wood')
    head(126, .84, 'red', 'red')
    wing(222, 104, 44, 4, 'teal', 'ivory')
    head(204, .9, 'teal', 'teal')
    # A crest of three feathers with a light in it
    for i, (y, z, lean) in enumerate(((0, 334, 0), (-17, 322, -13), (17, 322, 13))):
        model.plate('amber' if i == 0 else 'gold', [(y * .4 - 6, 280), (y * .4 + 6, 280), (y + 9, z - 22), (y + lean * .4, z), (y - 9, z - 22)], -9 - 3 * (i > 0), 1 - 3 * (i > 0))
    model.ball('TotemGlow', (4, 0, 299), (7, 7, 9), 1)
    # Ropes with feathers, tied by those who came home
    for z, radius in ((123, 45), (202, 41)):
        model.lathe('straw', [(radius - 3, z - 5), (radius + 2, z - 2), (radius + 2, z + 3), (radius - 3, z + 6)], n=10, turn=tau / 20)
    for y, z, c in ((-38, 118, 'ivory'), (39, 116, 'gold'), (31, 197, 'ivory')):
        model.plate(c, [(y - 1, z), (y + 5, z - 10), (y + 3, z - 28), (y - 1, z - 34), (y - 5, z - 26), (y - 5, z - 9)], 21, 24.5)
    for a in range(5):
        # Runes around the stone
        spin = tau * a / 5 + .3
        x, y = 71 * cos(spin), 71 * sin(spin)
        model.box('TotemGlow', (x, y, 7), (3, 12, 4), spin)
    return model.export('DuckTotemPole')


ALL = (DuckCursedTrove, DuckCursedTroveLid, DuckTrialBell, DuckTrialFeather, DuckRivalSack, DuckTotemPole)


def preview(built, folder):
    """Cycles on the CPU. Three views: front, the player's eye, rear. The trove is also shown open."""
    scene = bpy.context.scene
    scene.render.engine = 'CYCLES'
    scene.cycles.device = 'CPU'
    scene.cycles.samples = 24
    scene.cycles.use_denoising = False
    scene.render.resolution_x, scene.render.resolution_y = 640, 600
    scene.view_settings.view_transform = 'Standard'
    scene.world = bpy.data.worlds.new('Studio')
    scene.world.use_nodes = True
    scene.world.node_tree.nodes['Background'].inputs[0].default_value = (.20, .23, .30, 1)
    for place, power in (((4, 3, 5), 420), ((-4, -3, 4), 260), ((3, -5, 2), 160)):
        bpy.ops.object.light_add(type='AREA', location=place)
        light = bpy.context.object
        light.rotation_euler = (-Vector(place)).to_track_quat('-Z', 'Y').to_euler()
        light.data.energy, light.data.size = power, 3
    camera = scene.camera = bpy.data.objects.new('Camera', bpy.data.cameras.new('Camera'))
    scene.collection.objects.link(camera)
    camera.data.type = 'ORTHO'
    for name, strength in GLOWS.items():
        if name in haven.materials:
            shader = haven.materials[name].node_tree.nodes['Principled BSDF']
            shader.inputs['Emission Color'].default_value = shader.inputs['Base Color'].default_value
            shader.inputs['Emission Strength'].default_value = strength
    objects = {obj.name.removeprefix('SM_Duck'): obj for obj in built}
    for obj in built:
        obj.hide_render = True
    shots = [([name], 0) for name in objects if not name.startswith('CursedTrove')]
    if 'CursedTrove' in objects and 'CursedTroveLid' in objects:
        shots += [(['CursedTrove', 'CursedTroveLid'], 0), (['CursedTrove', 'CursedTroveLid'], -100)]
        objects['CursedTroveLid'].location = [v / 100 for v in HINGE]
    for names, opened in shots:
        group = [objects[name] for name in names]
        if len(group) > 1:
            group[1].rotation_euler = (0, radians(opened), 0)
        for obj in group:
            obj.hide_render = False
        bpy.context.view_layer.update()
        for view, look in enumerate(((-1, -.02, -.12), (-1, -.75, -.6), (1, -.6, -.35))):
            camera.rotation_euler = Vector(look).to_track_quat('-Z', 'Y').to_euler()
            basis = camera.rotation_euler.to_matrix()
            points = [basis.transposed() @ (obj.matrix_world @ v.co) for obj in group for v in obj.data.vertices]
            low, high = [Vector(op(p[i] for p in points) for i in range(3)) for op in (min, max)]
            camera.location = basis @ ((low + high) / 2 + Vector((0, 0, 20)))
            camera.data.ortho_scale = max(high.x - low.x, (high.y - low.y) * 640 / 600) * 1.08
            scene.render.filepath = str(Path(folder) / f"{names[0]}{'Open' if opened else ''}_{view}.png")
            bpy.ops.render.render(write_still=True)
        for obj in group:
            obj.hide_render = True


if __name__ == '__main__':
    options = dict(arg.removeprefix('--').split('=', 1) for arg in sys.argv if arg.startswith('--') and '=' in arg)
    bpy.ops.wm.read_factory_settings(use_empty=True)
    chosen = options['only'].split(',') if 'only' in options else [build.__name__ for build in ALL]
    # The preview pass shows a color per material, so it must not write the staged files.
    if 'preview' in options:
        haven.one_material = False
        haven.OUT = Path(options['preview'])
    objects = [build() for build in ALL if build.__name__ in chosen]
    if 'preview' in options:
        preview(objects, options['preview'])
