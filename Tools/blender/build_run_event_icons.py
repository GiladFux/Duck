"""Ping, emote and event icons: 256 px, transparent, with one dark outline so they still read at 28 px.

Run in background Blender with --factory-startup. Add -- --only=Emote_Wave,Ping_Go to redo some of them.
Shapes face +X, y is the right of the picture and z is up. A duck's head is about 100 units in radius.
"""
from math import cos, pi, radians, sin, sqrt, tau
from pathlib import Path
import sys

import bmesh
import bpy
import numpy as np
from mathutils import Euler, Matrix, Vector

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parent))
from build_haven import COLORS, Model  # noqa: E402
from build_run_events import curve  # noqa: E402

UI = Path(__file__).resolve().parents[2] / 'AssetsStaging' / 'Textures' / 'UI'
SIZE, SCALE = 256, 3
INK = (.055, .05, .10)          # Outline, in sRGB
PALETTE = {**COLORS, 'down': 'FFFFFF', 'shade': 'D5DDF0', 'bill': 'FF9417', 'billdark': 'E0650B', 'mouth': '8E1730', 'tongue': 'FF6F86',
           'eye': '17162A', 'cream': 'FFEBBE', 'gold': 'FFB52E', 'golddark': 'C97A12', 'tear': '39B4FF', 'heart': 'FF2F4F', 'rage': 'F23A2E', 'blush': 'FFA3B5'}
FLAT = {'eye', 'mouth', 'tear', 'heart', 'down', 'cream', 'rage', 'tongue', 'blush'}
materials = {}


def material(name):
    if name in materials:
        return materials[name]
    mat = materials[name] = bpy.data.materials.new(name)
    mat.use_nodes = True
    nodes, links = mat.node_tree.nodes, mat.node_tree.links
    if name == 'hull':
        # Only the far side of the hull is drawn: a dark line around a part that lies over another one
        nodes.clear()
        out, mix = nodes.new('ShaderNodeOutputMaterial'), nodes.new('ShaderNodeMixShader')
        clear, ink, side = nodes.new('ShaderNodeBsdfTransparent'), nodes.new('ShaderNodeEmission'), nodes.new('ShaderNodeNewGeometry')
        ink.inputs[0].default_value = (*[v ** 2.2 for v in INK], 1)
        links.new(side.outputs['Backfacing'], mix.inputs[0])
        links.new(clear.outputs[0], mix.inputs[1])
        links.new(ink.outputs[0], mix.inputs[2])
        links.new(mix.outputs[0], out.inputs[0])
        return mat
    color = (*[(v / 255) ** 2.2 for v in bytes.fromhex(PALETTE[name])], 1)
    shader = nodes['Principled BSDF']
    shader.inputs['Base Color'].default_value = color
    shader.inputs['Roughness'].default_value = .6
    shader.inputs['Emission Color'].default_value = color
    shader.inputs['Emission Strength'].default_value = .34 if name in FLAT else .26
    return mat


class Icon(Model):
    def __init__(self):
        super().__init__()
        self.lines = []         # Models that get their own outline

    def lay(self, other, line=7, turn=(0, 0, 0), at=(0, 0, 0), size=1.):
        """Puts a model into the picture, with an outline of its own"""
        spin = Euler([radians(v) for v in turn]).to_matrix()
        other.verts = [tuple(spin @ Vector(v) * size + Vector(at)) for v in other.verts]
        self.join(other)
        if line:
            self.lines.append((other, line))
        for inner, width in getattr(other, 'lines', ()):
            inner.verts = [tuple(spin @ Vector(v) * size + Vector(at)) for v in inner.verts]
            self.lines.append((inner, width * size))


def offset(outline, by):
    """Moves every edge of a counter-clockwise outline outwards"""
    out = []
    for i, p in enumerate(outline):
        a, b = Vector(outline[i - 1]), Vector(outline[(i + 1) % len(outline)])
        p = Vector(p)
        n0, n1 = [Vector((d.y, -d.x)).normalized() for d in (p - a, b - p)]
        miter = (n0 + n1).normalized()
        out.append(tuple(p + miter * by / max(.45, miter.dot(n0))))
    return out


def tile(model, color, outline, x0, x1, bevel=6):
    """A plate whose front edge is cut"""
    if sum(a[0] * b[1] - b[0] * a[1] for a, b in zip(outline, outline[1:] + outline[:1])) < 0:
        outline = outline[::-1]
    cut = offset(outline, -bevel)
    n = len(outline)
    points = [(x0, *p) for p in outline] + [(x1 - bevel, *p) for p in outline] + [(x1, *p) for p in cut]
    sides = [(r * n + i, r * n + (i + 1) % n, (r + 1) * n + (i + 1) % n, (r + 1) * n + i) for r in (0, 1) for i in range(n)]
    model.add(color, points, [tuple(range(n))[::-1]] + sides + [tuple(range(2 * n, 3 * n))])


def emblem(model, outline, x=0, rim=11, front='cream', back='gold', deep=26):
    """Cream on gold, the look of the ping and event icons"""
    if sum(a[0] * b[1] - b[0] * a[1] for a, b in zip(outline, outline[1:] + outline[:1])) < 0:
        outline = outline[::-1]
    tile(model, back, outline, x, x + deep, 5)
    tile(model, front, offset(outline, -rim), x + deep - 3, x + deep + 13, 5)


def circle(y, z, ry, rz=None, n=20, a0=0., a1=tau):
    full = abs(a1 - a0 - tau) < 1e-6
    return [(y + ry * cos(a0 + (a1 - a0) * i / (n if full else n - 1)), z + (rz or ry) * sin(a0 + (a1 - a0) * i / (n if full else n - 1))) for i in range(n)]


def star(y, z, outer, inner, points, turn=0.):
    return [(y + (outer if i % 2 == 0 else inner) * sin(pi * i / points + turn), z + (outer if i % 2 == 0 else inner) * cos(pi * i / points + turn)) for i in range(2 * points)]


def heart(y, z, r):
    pts = []
    for i in range(24):
        if i in (1, 11, 13, 23):
            continue            # They crowd the notch and the tip
        a = tau * i / 24
        pts.append((y + r / 16 * 16 * sin(a) ** 3, z + r / 16 * (13 * cos(a) - 5 * cos(2 * a) - 2 * cos(3 * a) - cos(4 * a))))
    return pts


# ---------------------------------------------------------------------------
# The duck
# ---------------------------------------------------------------------------
HEAD = (88, 96, 90)


def face_x(y, z):
    return HEAD[0] * sqrt(max(.05, 1 - (y / HEAD[1]) ** 2 - (z / HEAD[2]) ** 2))


def stroke(model, color, points, radius, lift=2):
    """A line drawn on the face"""
    curve(model, color, [(face_x(y, z) + lift, y, z) for y, z in points], [radius] * len(points), 6)


def bill(duck, gape=0.):
    """gape is how far it opens, in degrees"""
    def half(color, sign, tilt, reach=1.):
        part = Model()
        rows = [(-14, 46, 16), (22, 50, 15), (52, 47, 11), (72, 34, 7), (80, 16, 4)]
        part.loft(color, [[(x * reach, w * cos(tau * i / 12), sign * max(0, sign * h * sin(tau * i / 12)) if i % 6 else 0) for i in range(12)] for x, w, h in rows])
        turn = Matrix.Rotation(radians(tilt), 3, 'Y')
        part.verts = [tuple(turn @ Vector(v) + Vector((74, 0, -22))) for v in part.verts]
        return part
    if gape:
        inside = Model()
        inside.ball('mouth', (74, 0, -22 - gape * .35), (22, 49, 12 + gape * .62))
        duck.lay(inside, 0)
        tongue = Model()
        tongue.ball('tongue', (0, 0, 0), (34, 25, 8))
        duck.lay(tongue, 0, (0, gape * .72, 0), (92, 0, -26 - gape * .62))
    duck.lay(half('billdark', -1, gape * .85, .86), 5 if gape else 0)
    duck.lay(half('bill', 1, -gape * .38), 5)
    for side in (-1, 1):
        nostril = Model()
        nostril.ball('billdark', (0, side * 12, 0), (5, 3, 3), 1)
        turn = Matrix.Rotation(radians(-gape * .38), 3, 'Y')
        duck.lay(nostril, 0, at=turn @ Vector((34, 0, 13)) + Vector((74, 0, -22)))


def eyes(duck, kind='open'):
    for side in (-1, 1):
        y = side * 42
        if kind == 'happy':
            stroke(duck, 'eye', [(y - 21, 18), (y - 12, 33), (y, 39), (y + 12, 33), (y + 21, 18)], 6.5)
        elif kind == 'squeeze':
            stroke(duck, 'eye', [(y + side * 18, 44), (y - side * 16, 27), (y + side * 18, 10)], 6.5)
        elif kind == 'heart':
            part = Model()
            tile(part, 'heart', heart(0, 0, 27), 0, 14, 4)
            duck.lay(part, 0, (0, -14, side * 24), (face_x(y, 28) - 6, y, 30))
        elif kind == 'wink' and side > 0:
            stroke(duck, 'eye', [(y - 20, 24), (y - 7, 33), (y + 7, 33), (y + 20, 24)], 6.5)
        else:
            tall = 15 if kind in ('sad', 'angry') else 21
            duck.ball('eye', (face_x(y, 26), y, 26), (9, 14, tall))
            duck.ball('down', (face_x(y, 26) + 8, y + 4, 33), (4, 5, 6), 1)


def head(kind='open', gape=0., tuft=True):
    duck = Icon()
    duck.ball('down', (0, 0, 0), HEAD, 3)
    duck.ball('down', (4, 0, -34), (80, 100, 60), 3)
    if tuft:
        for y, z, r in ((-22, 122, 12), (4, 136, 14), (30, 118, 11)):
            curve(duck, 'down', [(0, y * .35, 78), (0, y * .7, 100), (-6, y * 1.2, z)], [r, r * .9, 1.5], 7)
    eyes(duck, kind)
    bill(duck, gape)
    return duck


def wing(length=120, width=46, fingers=3):
    """Points along +z from the shoulder at 0, fingers at the tip, flat along x"""
    part = Model()
    outline = [(-width * .45, 0), (-width * .8, length * .4), (-width, length * .72)]
    for i in range(fingers):
        y = -width + 2 * width * (i + .5) / fingers
        outline += [(y - width * .16, length * (1.02 + .1 * (i == 1))), (y + width * .16, length * (1.02 + .1 * (i == 1)))]
        if i < fingers - 1:
            outline.append((y + width / fingers, length * .84))
    outline += [(width, length * .72), (width * .8, length * .4), (width * .45, 0)]
    tile(part, 'down', outline, -9, 11, 7)
    return part


def note(size=1.):
    part = Model()
    for y in (-26, 30):
        tile(part, 'gold', circle(y, -36, 19, 15, 10), 0, 16, 4)
        tile(part, 'gold', [(y + 8, -36), (y + 19, -36), (y + 19, 44), (y + 8, 44)], 0, 14, 3)
    tile(part, 'gold', [(-18, 28), (49, 40), (49, 62), (-18, 50)], 0, 16, 3)
    part.verts = [tuple(Vector(v) * size) for v in part.verts]
    return part


def Emote_Quack():
    icon = Icon()
    icon.lay(head('open', 46), 0, (0, 0, 34))
    for turn, length in ((38, 44), (8, 56), (-22, 44)):
        a = radians(turn - 8)
        ray = Model()
        side = Vector((-sin(a), cos(a)))
        along = Vector((cos(a), sin(a)))
        foot = Vector((60, -40)) + along * 88
        tile(ray, 'gold', [tuple(foot + side * w + along * d) for d, w in ((0, 6), (length, 12), (length, -12), (0, -6))], 90, 104, 3)
        icon.lay(ray, 0)
    return icon


def Emote_Wave():
    icon = Icon()
    icon.lay(head('happy'), 0, (0, 0, -16), (0, -20, 0))
    icon.lay(wing(150, 44), 8, (-32, 0, 0), (70, 62, -92))
    for r in (0, 1):
        arc = Model()
        curve(arc, 'gold', [(70, 104 + (62 + 24 * r) * cos(a), 34 + (62 + 24 * r) * sin(a)) for a in [radians(-24 + 15 * i) for i in range(4)]], [6.5] * 4, 6)
        icon.lay(arc, 0)
    return icon


def Emote_Dance():
    icon = Icon()
    body = Icon()
    body.lay(head('happy', 30), 0, (10, 0, 0), (0, 14, 92), .82)
    torso = Model()
    torso.ball('down', (0, 0, 0), (66, 80, 62), 3)
    body.lay(torso, 0, (0, 0, 0), (-8, 0, -20))
    body.lay(wing(100, 32), 0, (62, 0, 0), (34, -56, -8))
    body.lay(wing(104, 32), 0, (-28, 0, 0), (34, 60, -14))
    for side, foot in ((-1, (44, -52, -106)), (1, (48, 66, -84))):
        leg = Model()
        curve(leg, 'bill', [(0, side * 28, -66), (12, foot[1] * .85, foot[2] + 22), (24, foot[1], foot[2])], [10, 9, 9], 6)
        web = [(-32, -10), (-24, 6), (0, 16), (24, 6), (32, -10), (12, -6), (0, -13), (-12, -6)]
        tile(leg, 'bill', [(foot[1] + y * 1.1, foot[2] + z) for y, z in web], 26, 46, 4)
        body.lay(leg, 6)
    icon.lay(body, 0, (-12, 0, 0))
    icon.lay(note(.95), 0, (10, 0, 0), (40, -122, 104))
    return icon


def Emote_Laugh():
    icon = Icon()
    icon.lay(head('squeeze', 58), 0, (0, -16, 0))
    for side in (-1, 1):
        # Tears of joy fly off sideways
        drop = Model()
        tile(drop, 'tear', [(0, 40), (17, 6), (18, -10), (9, -22), (-9, -22), (-18, -10), (-17, 6)], 0, 18, 5)
        icon.lay(drop, 7, (side * 58, 0, 0), (74, side * 98, 26), 1.15)
    return icon


def Emote_Cry():
    icon = Icon()
    duck = head('sad', 0)
    for side in (-1, 1):
        stroke(duck, 'eye', [(side * 64, 44), (side * 42, 58), (side * 22, 72)], 7, 4)
        stream = Model()
        rows = [(14, 15), (-10, 21), (-50, 23), (-96, 28), (-112, 22)]
        stream.loft('tear', [[(face_x(side * 47, max(z, -60)) + 16 * sin(tau * i / 8) + 5, side * 47 + side * (14 - z) * .13 + w * cos(tau * i / 8), z) for i in range(8)] for z, w in rows])
        duck.lay(stream, 6)
    icon.lay(duck, 0, (0, 8, 0))
    return icon


def Emote_Angry():
    icon = Icon()
    duck = head('angry', 0, False)
    # The head heats up from the top
    for i, (face, slot) in enumerate(zip(duck.faces, duck.slots)):
        z = sum(duck.verts[v][2] for v in face) / len(face)
        if slot == 'down' and z > -18:
            duck.slots[i] = 'rage' if z > 8 else 'blush'
    for side in (-1, 1):
        brow = Model()
        tile(brow, 'eye', [(side * y, z) for y, z in ((6, 22), (70, 58), (74, 76), (62, 80), (6, 44))], 0, 20, 4)
        duck.lay(brow, 0, (0, -8, side * 22), (84, 0, 0))
        puff = Model()
        for y, z, r in ((104, 74, 24), (126, 94, 18), (100, 98, 17)):
            puff.ball('cream', (0, side * y, z), (r, r, r), 2)
        icon.lay(puff, 0, at=(-10, 0, 0))
    # Flames for a tuft
    for y, z, r in ((-34, 134, 17), (0, 164, 21), (34, 134, 17)):
        curve(duck, 'orange', [(0, y * .7, 66), (4, y * 1.1, 100), (0, y * .9, z)], [r, r, 1.5], 7)
    icon.lay(duck, 0, (0, 14, 0))
    return icon


def Emote_ThumbsUp():
    icon = Icon()
    icon.lay(head('wink', 0), 0, (0, 0, -10), (0, -44, 34), .95)
    hand = Icon()
    fist = Model()
    tile(fist, 'down', [(-52, -44), (-52, 26), (-34, 40), (-30, 78), (-16, 108), (4, 112), (16, 98), (12, 66), (6, 40), (50, 40), (62, 28), (60, -40), (44, -54), (-36, -54)], 0, 44, 10)
    hand.lay(fist, 9)
    for z in (14, -10, -34):
        # Finger gaps
        hand.rod('shade', (44, 14, z), (44, 58, z), 4.5, 6)
    cuff = Model()
    tile(cuff, 'gold', [(-84, -54), (-84, 30), (-56, 34), (-56, -58)], 2, 52, 7)
    hand.lay(cuff, 8)
    icon.lay(hand, 0, (8, 0, 0), (150, 84, -66), 1.)
    return icon


def Emote_Heart():
    icon = Icon()
    icon.lay(head('heart'), 0, (0, 0, 0), (0, -16, -16))
    big = Model()
    tile(big, 'heart', heart(0, 0, 46), 0, 30, 9)
    icon.lay(big, 8, (12, 0, 0), (100, 92, 92))
    return icon


# ---------------------------------------------------------------------------
# Pings and events
# ---------------------------------------------------------------------------
def Ping_Go():
    icon = Icon()
    for color, r, x in (('gold', 96, 0), ('cream', 62, 12)):
        tile(icon, color, circle(0, -104, r, r * .32, 24), x, x + 14, 3)
    arrow = Model()
    emblem(arrow, [(-44, 126), (44, 126), (44, 22), (94, 22), (0, -88), (-94, 22), (-44, 22)], 60, 15)
    icon.lay(arrow, 11)
    return icon


def Ping_Danger():
    icon = Icon()
    tile(icon, 'gold', star(0, 0, 134, 92, 9, .17), 0, 20, 6)
    for shape in ([(-15, -20), (15, -20), (27, 86), (-27, 86)], circle(0, -58, 23, n=12)):
        tile(icon, 'eye', offset(shape, 11), 14, 26, 2)
        tile(icon, 'cream', shape, 20, 40, 5)
    return icon


def Ping_Loot():
    icon = Icon()
    # A cut gem
    top, mid, tip = 74, 26, -106
    outer = [(-70, top), (70, top), (118, mid), (0, tip), (-118, mid)]
    tile(icon, 'gold', offset(outer[::-1], 12), 0, 14, 4)
    facets = [('cream', [(-34, top), (34, top), (52, mid), (0, mid + 6), (-52, mid)], 0), ('gold', [(-70, top), (-34, top), (-52, mid), (-118, mid)], 0),
              ('ivory', [(70, top), (34, top), (52, mid), (118, mid)], 0), ('ivory', [(-118, mid), (-52, mid), (0, tip)], 0),
              ('cream', [(-52, mid), (52, mid), (0, tip)], 0), ('gold', [(118, mid), (52, mid), (0, tip)], 0)]
    for color, shape, _ in facets:
        if sum(a[0] * b[1] - b[0] * a[1] for a, b in zip(shape, shape[1:] + shape[:1])) < 0:
            shape = shape[::-1]
        tile(icon, color, offset(shape, -3.5), 12, 30, 3)
    return icon


def Ping_Interact():
    icon = Icon()
    emblem(icon, star(-12, -10, 128, 40, 4), rim=17)
    small = Model()
    tile(small, 'gold', star(88, 88, 50, 15, 4), 0, 26, 4)
    icon.lay(small, 0)
    return icon


def Ping_Help():
    icon = Icon()
    a, b = 40, 112
    emblem(icon, [(-a, -b), (a, -b), (a, -a), (b, -a), (b, a), (a, a), (a, b), (-a, b), (-a, a), (-b, a), (-b, -a), (-a, -a)], rim=17)
    return icon


def Event_CursedTrove():
    icon = Icon()
    tile(icon, 'gold', [(-104, -96), (104, -96), (112, -4), (-112, -4)], 0, 26, 7)
    tile(icon, 'cream', [(-84, -80), (84, -80), (90, -18), (-90, -18)], 22, 34, 5)
    lid = Model()
    tile(lid, 'gold', [(-116, 16), (116, 16)] + circle(0, 22, 112, 70, 11, radians(8), radians(172)), 0, 32, 7)
    tile(lid, 'cream', [(-88, 36), (88, 36)] + circle(0, 40, 86, 36, 9, radians(8), radians(172)), 28, 40, 5)
    icon.lay(lid, 0)
    dark = Model()
    tile(dark, 'purple', [(-104, -14), (104, -14), (108, 26), (-108, 26)], -8, 8, 2)
    icon.lay(dark, 0)
    for side in (-1, 1):
        horn = Model()
        curve(horn, 'cream', [(8, side * 74, 74), (10, side * 106, 98), (12, side * 112, 128), (14, side * 92, 154)], [21, 18, 12, 1.5], 8)
        icon.lay(horn, 6)
        for y in (24, 66):
            tile(icon, 'cream', [(side * (y - 13), 20), (side * (y + 13), 20), (side * y, -22)], 32, 46, 4)
        # It looks back at you
        tile(icon, 'purple', [(side * y, z) for y, z in ((12, 48), (24, 40), (52, 44), (66, 68))], 32, 46, 3)
    tile(icon, 'gold', [(-17, -78), (17, -78), (17, -44), (-17, -44)], 30, 42, 4)
    tile(icon, 'eye', circle(0, -61, 7, n=8), 38, 46, 1)
    return icon


def Event_RivalDuck():
    icon = Icon()
    duck = Icon()
    duck.ball('cream', (0, 0, 0), HEAD, 3)
    duck.ball('cream', (4, 0, -34), (80, 100, 60), 3)
    for y, z, r in ((-22, 122, 12), (4, 136, 14), (30, 118, 11)):
        curve(duck, 'cream', [(0, y * .35, 78), (0, y * .7, 100), (-6, y * 1.2, z)], [r, r * .9, 1.5], 7)
    # Bandit mask, knotted at the side
    band = Model()
    rows = [[(1.05 * HEAD[0] * cos(a) * c, 1.05 * HEAD[1] * sin(a) * c, z) for a in [tau * i / 28 for i in range(28)]] for z, c in ((-3, 1.), (24, .985), (54, .82))]
    band.loft('ink', rows)
    duck.lay(band, 0)
    for side in (-1, 1):
        slit = Model()
        tile(slit, 'cream', [(side * y, z) for y, z in ((12, 18), (20, 33), (68, 50), (63, 24), (38, 14))], 0, 10, 3)
        duck.lay(slit, 0, (0, -8, side * 24), (97, 0, 0))
    bill(duck, 0)
    duck.slots = [{'bill': 'gold', 'billdark': 'golddark'}.get(slot, slot) for slot in duck.slots]
    for z, turn in ((44, 24), (10, -6)):
        tail = Model()
        tile(tail, 'ink', [(0, -9), (0, 9), (58, 20), (50, 0), (58, -20)], 0, 14, 3)
        tail.verts = [(x, -y, z) for x, y, z in tail.verts]
        duck.lay(tail, 0, (-turn, 0, 0), (0, -92, z))
    icon.lay(duck, 0, (0, 0, 12))
    return icon


def Event_Trial():
    icon = Icon()
    icon.ring('gold', (0, 0, 112), 22, 9, 16)
    icon.lathe('cream', [(16, 100), (46, 92), (64, 66), (69, 20), (82, -26), (108, -56), (108, -64)], n=20)
    icon.lathe('gold', [(68, 22), (75, 20), (80, 0), (75, -2)], n=20)
    icon.lathe('gold', [(108, -52), (118, -56), (118, -76), (106, -80)], n=20)
    icon.ball('gold', (0, 0, -92), (26, 28, 26), 2)
    for side in (-1, 1):
        wave = Model()
        curve(wave, 'gold', [(0, side * (62 + 84 * cos(a)), 26 + 84 * sin(a)) for a in [radians(-28 + 17 * i) for i in range(5)]], [8] * 5, 6)
        icon.lay(wave, 0)
    icon.verts = [tuple(Matrix.Rotation(radians(9), 3, 'X') @ Vector(v)) for v in icon.verts]
    return icon


# Outline width in pixels at 256
ICONS = {build: 11 for build in (Emote_Quack, Emote_Wave, Emote_Dance, Emote_Laugh, Emote_Cry, Emote_Angry, Emote_ThumbsUp, Emote_Heart)}
ICONS.update({build: 9 for build in (Ping_Go, Ping_Danger, Ping_Loot, Ping_Interact, Ping_Help, Event_CursedTrove, Event_RivalDuck, Event_Trial)})


def place(model, slot=None, grow=0.):
    mesh = bpy.data.meshes.new('Icon')
    mesh.from_pydata([Vector(v) / 100 for v in model.verts], [], model.faces)
    names = [slot] * len(model.faces) if slot else model.slots
    order = list(dict.fromkeys(names))
    for name in order:
        mesh.materials.append(material(name))
    for poly, name in zip(mesh.polygons, names):
        poly.material_index = order.index(name)
    bm = bmesh.new()
    bm.from_mesh(mesh)
    bmesh.ops.recalc_face_normals(bm, faces=list(bm.faces))
    if grow:
        bm.normal_update()
        for vert, normal in [(v, v.normal.copy()) for v in bm.verts]:
            vert.co += normal * grow / 100
    bm.to_mesh(mesh)
    bm.free()
    obj = bpy.data.objects.new('Icon', mesh)
    bpy.context.scene.collection.objects.link(obj)
    if slot == 'hull':
        obj.visible_shadow = obj.visible_diffuse = obj.visible_glossy = False
    return obj


def outline(path, width):
    """Adds the dark line around the whole shape, then shrinks the picture"""
    image = bpy.data.images.load(str(path))
    size = SIZE * SCALE
    pixels = np.empty(size * size * 4, np.float32)
    image.pixels.foreach_get(pixels)
    bpy.data.images.remove(image)
    pixels = pixels.reshape(size, size, 4)
    alpha = pixels[..., 3]
    reach = width * SCALE
    spread = np.zeros_like(alpha)
    padded = np.pad(alpha, reach)
    for dy in range(-reach, reach + 1):
        half = int(sqrt(reach * reach - dy * dy))
        rows = padded[reach + dy:reach + dy + size]
        total = np.cumsum(np.pad(rows, ((0, 0), (1, 0))), axis=1)
        hit = total[:, reach + half + 1:reach + half + 1 + size] - total[:, reach - half:reach - half + size]
        spread = np.maximum(spread, np.minimum(1, hit))
    out = np.empty_like(pixels)
    out[..., 3] = np.maximum(alpha, spread)
    out[..., :3] = pixels[..., :3] * alpha[..., None] + np.array(INK, np.float32) * (1 - alpha[..., None])
    weight = out[..., 3:]
    small = np.concatenate([out[..., :3] * weight, weight], axis=2).reshape(SIZE, SCALE, SIZE, SCALE, 4).mean(axis=(1, 3))
    # Clear texels keep the outline color, so filtering never shows a pale fringe.
    small[..., :3] = np.where(small[..., 3:] > .002, small[..., :3] / np.maximum(small[..., 3:], .002), np.array(INK, np.float32))
    result = bpy.data.images.new('Out', SIZE, SIZE, alpha=True)
    result.pixels.foreach_set(np.clip(small, 0, 1).astype(np.float32).ravel())
    result.filepath_raw, result.file_format = str(path), 'PNG'
    result.save()
    bpy.data.images.remove(result)


def studio():
    scene = bpy.context.scene
    scene.render.engine = 'CYCLES'
    scene.cycles.device = 'CPU'
    scene.cycles.samples = 20
    scene.cycles.use_denoising = False
    scene.cycles.max_bounces = 2
    scene.cycles.transparent_max_bounces = 24
    scene.render.resolution_x = scene.render.resolution_y = SIZE * SCALE
    scene.render.image_settings.color_mode = 'RGBA'
    scene.render.film_transparent = True
    scene.view_settings.view_transform = 'Standard'
    scene.world = bpy.data.worlds.new('Studio')
    scene.world.color = (.42, .46, .58)
    for at, power, size in (((4, -3, 5), 215, 3), ((3, 4, 0), 45, 4)):
        bpy.ops.object.light_add(type='AREA', location=at)
        light = bpy.context.object
        light.rotation_euler = (-Vector(at)).to_track_quat('-Z', 'Y').to_euler()
        light.data.energy, light.data.size = power, size
    scene.camera = bpy.data.objects.new('Camera', bpy.data.cameras.new('Camera'))
    scene.collection.objects.link(scene.camera)
    scene.camera.data.type = 'ORTHO'
    scene.camera.rotation_euler = (pi / 2, 0, pi / 2)


def main():
    options = dict(arg.removeprefix('--').split('=', 1) for arg in sys.argv if arg.startswith('--') and '=' in arg)
    bpy.ops.wm.read_factory_settings(use_empty=True)
    studio()
    scene = bpy.context.scene
    for build, width in ICONS.items():
        if 'only' in options and build.__name__ not in options['only'].split(','):
            continue
        icon = build()
        objects = [place(icon)] + [place(part, 'hull', grow) for part, grow in icon.lines]
        ys, zs = [[v[i] / 100 for v in icon.verts] for i in (1, 2)]
        scene.camera.location = (20, (min(ys) + max(ys)) / 2, (min(zs) + max(zs)) / 2)
        # Room for the outline and two clear pixels
        scene.camera.data.ortho_scale = max(max(ys) - min(ys), max(zs) - min(zs)) * SIZE / (SIZE - 2 * width - 6)
        path = UI / f'T_UI_{build.__name__}.png'
        scene.render.filepath = str(path)
        bpy.ops.render.render(write_still=True)
        outline(path, width)
        for obj in objects:
            bpy.data.objects.remove(obj, do_unlink=True)
        print('ICON', build.__name__, flush=True)


if __name__ == '__main__':
    main()
