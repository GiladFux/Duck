"""Duck Haven, the shop stall and the special chests.

Run in background Blender with --factory-startup. Add -- --only=ShopStall,RaceGate to rebuild some of them,
and --preview=FOLDER to render a picture of each. Shapes are in centimetres, +X faces front.
"""
from math import atan2, cos, hypot, pi, sin, sqrt, tau
from pathlib import Path
import json
import random
import sys

import bmesh
import bpy
from mathutils import Matrix, Vector, noise

HERE = Path(__file__).resolve().parent
OUT = HERE.parents[1] / 'AssetsStaging' / 'Meshes'
COLORS = json.loads((HERE / 'loot_palette.json').read_text())
# Everything in a plain color shares one material, M_HavenPaint, so a whole village is one draw. The UVs pick
# the color. Tools/unreal/build_haven_materials.py reads the same two files in the same order.
HAVEN = json.loads((HERE / 'haven_palette.json').read_text())
# Preview colors of the other materials. The import binds the real ones.
WORLD = dict(EquipmentCrystal='53FCFF', LanternGlow='FFC24A', HavenGround='5FBF35', HavenRock='B59F7C', HavenHill='6FB548',
             HavenPaint='FFFFFF', HavenRoad='E8C27A', HavenWater='3FD0D8', HavenFall='BFF6FF')
PAINT = list(HAVEN) + list(COLORS)
one_material = True             # Off for previews, which show a color per material
materials = {}


def material(name):
    if name not in materials:
        prefix, palette = next((p, c) for p, c in (('M_Haven_', HAVEN), ('M_Loot_', COLORS), ('M_', WORLD)) if name in c)
        mat = bpy.data.materials.new(prefix + name)
        color = [(v / 255) ** 2.2 for v in bytes.fromhex(palette[name])]
        if name == 'HavenPaint':
            mat.name = 'M_HavenPaint'
        mat.use_nodes = True
        shader = mat.node_tree.nodes['Principled BSDF']
        shader.inputs['Base Color'].default_value = (*color, 1)
        shader.inputs['Roughness'].default_value = .6
        if name in ('EquipmentCrystal', 'LanternGlow'):
            shader.inputs['Emission Color'].default_value = (*color, 1)
            shader.inputs['Emission Strength'].default_value = 1.5
        materials[name] = mat
    return materials[name]


class Model:
    def __init__(self):
        self.verts, self.faces, self.slots = [], [], []

    def add(self, color, verts, faces):
        base = len(self.verts)
        self.verts.extend(tuple(v) for v in verts)
        for face in faces:
            self.faces.append([base + i for i in face])
            self.slots.append(color)

    def loft(self, color, rings, loop=False, caps=True):
        n = len(rings[0])
        faces = [] if loop or not caps else [tuple(range(n))[::-1], tuple(range(n * (len(rings) - 1), n * len(rings)))]
        for i in range(len(rings) if loop else len(rings) - 1):
            a, b = i * n, (i + 1) % len(rings) * n
            faces += [(a + j, a + (j + 1) % n, b + (j + 1) % n, b + j) for j in range(n)]
        self.add(color, [p for ring in rings for p in ring], faces)

    def lathe(self, color, sections, x=0, y=0, n=16, turn=0):
        """sections are (radius, z)"""
        self.loft(color, [[(x + r * cos(tau * i / n + turn), y + r * sin(tau * i / n + turn), z) for i in range(n)] for r, z in sections])

    def box(self, color, center, size, yaw=0):
        x, y, z = center
        w, d, h = (v / 2 for v in size)
        def spin(a, b):
            return x + a * cos(yaw) - b * sin(yaw), y + a * sin(yaw) + b * cos(yaw)
        self.loft(color, [[(*spin(a, b), z + e) for a, b in ((-w, -d), (w, -d), (w, d), (-w, d))] for e in (-h, h)])

    def rod(self, color, a, b, radius, n=8, end=None):
        axis = (Vector(b) - Vector(a)).normalized()
        u = axis.orthogonal().normalized()
        v = axis.cross(u)
        self.loft(color, [[Vector(p) + r * (u * cos(tau * i / n) + v * sin(tau * i / n)) for i in range(n)]
                          for p, r in ((a, radius), (b, radius if end is None else end))])

    def ball(self, color, center, radii, detail=2):
        bm = bmesh.new()
        bmesh.ops.create_icosphere(bm, subdivisions=detail, radius=1)
        bm.verts.index_update()
        self.add(color, [Vector(center) + Vector(radii) * v.co for v in bm.verts], [[v.index for v in f.verts] for f in bm.faces])
        bm.free()

    def join(self, other, yaw=0, x=0, y=0, z=0):
        """Adds another model, turned and moved"""
        base = len(self.verts)
        self.verts += [(x + vx * cos(yaw) - vy * sin(yaw), y + vx * sin(yaw) + vy * cos(yaw), z + vz) for vx, vy, vz in other.verts]
        self.faces += [[base + i for i in face] for face in other.faces]
        self.slots += other.slots

    def ring(self, color, center, radius, tube, n=20, stretch=1.):
        """An upright ring around the X axis"""
        x, y, z = center
        self.loft(color, [[(x + tube * sin(tau * j / 6), y + (radius * stretch + tube * cos(tau * j / 6)) * cos(tau * i / n),
                            z + (radius + tube * cos(tau * j / 6)) * sin(tau * i / n)) for j in range(6)] for i in range(n)], loop=True)

    def plate(self, color, outline, x0, x1):
        """An outline of (y, z) points extruded along X"""
        self.loft(color, [[(x, y, z) for y, z in outline] for x in (x0, x1)])

    def export(self, name, smooth=(), recalc=True, mirror=False):
        """smooth names the materials with smooth shading. Unreal's import mirrors Y, so the parts of the
        haven layout, which is written in Unreal coordinates, are exported with mirror=True."""
        full = 'SM_' + name
        mesh = bpy.data.meshes.new(full)
        painted = [one_material and slot in PAINT for slot in self.slots]
        slots = ['HavenPaint' if paint else slot for slot, paint in zip(self.slots, painted)]
        order = list(dict.fromkeys(slots))
        flip = -1 if mirror else 1
        mesh.from_pydata([(x / 100, flip * y / 100, z / 100) for x, y, z in self.verts], [],
                         [f[::-1] for f in self.faces] if mirror else self.faces)
        for slot in order:
            mesh.materials.append(material(slot))
        for poly, used, slot in zip(mesh.polygons, slots, self.slots):
            poly.material_index = order.index(used)
            poly.use_smooth = slot in smooth
        if recalc:
            bm = bmesh.new()
            bm.from_mesh(mesh)
            bmesh.ops.recalc_face_normals(bm, faces=list(bm.faces))
            bm.to_mesh(mesh)
            bm.free()
        obj = bpy.data.objects.new(full, mesh)
        bpy.context.scene.collection.objects.link(obj)
        bpy.ops.object.select_all(action='DESELECT')
        bpy.context.view_layer.objects.active = obj
        obj.select_set(True)
        bpy.ops.object.mode_set(mode='EDIT')
        bpy.ops.mesh.select_all(action='SELECT')
        bpy.ops.uv.smart_project(island_margin=.01)
        bpy.ops.object.mode_set(mode='OBJECT')
        uv = mesh.uv_layers.active.data
        for poly, slot, paint in zip(mesh.polygons, self.slots, painted):
            for loop in poly.loop_indices if paint else ():
                uv[loop].uv = ((PAINT.index(slot) + .5) / 32, .5)
        mesh.calc_loop_triangles()
        print('HAVEN', name, len(mesh.loop_triangles), 'tris', [tuple(round(v * 100) for v in (min(a), max(a))) for a in zip(*obj.bound_box)], flush=True)
        bpy.ops.export_scene.gltf(filepath=str(OUT / (full + '.glb')), use_selection=True, export_format='GLB', export_yup=True, export_animations=False)
        return obj


# ---------------------------------------------------------------------------
# Duck Haven, in Unreal coordinates around its center. ADuckHaven uses the same places and the same track formula.
# ---------------------------------------------------------------------------
WATER = -26                     # Water level in the garden
NEST = (-980, 0)                # Arrival
FOUNTAIN = (30, 190)
POOL, POND = (1010, -150, 280), (-900, 620, 215)
RIVER = [(1010, -150), (640, -330), (250, -470), (-150, -480), (-520, -620), (-900, -930), (-1250, -1180), (-1560, -1420)]


def polar(degrees, radius):
    return radius * cos(degrees * pi / 180), radius * sin(degrees * pi / 180)


ALTAR, BOARD, RIFT = polar(112, 1090), polar(72, 1130), polar(30, 1130)
SHOPS = [polar(-62, 1120), polar(-98, 1120)]
HOUSES = [(-80, 1330, 'red'), (92, 1330, 'teal'), (165, 1330, 'orange'), (-165, 1330, 'purple'), (-33, 1310, 'jade')]
BRIDGE = (50, -478)
FALL_ANGLE = -8.4


def smooth(t):
    t = min(1, max(0, t))
    return t * t * (3 - 2 * t)


def spline(points, steps):
    out = []
    for i in range(len(points) - 1):
        a, b, c, d = (Vector((*points[min(len(points) - 1, max(0, i + k))], 0)) for k in (-1, 0, 1, 2))
        for s in range(steps):
            t = s / steps
            out.append((b * 2 + (c - a) * t + (a * 2 - b * 5 + c * 4 - d) * t * t + (b * 3 - a - c * 3 + d) * t ** 3) / 2)
    return [(p.x, p.y) for p in out] + [points[-1]]


STREAM = spline(RIVER, 8)


def segment_distance(x, y, a, b):
    dx, dy = b[0] - a[0], b[1] - a[1]
    t = min(1, max(0, ((x - a[0]) * dx + (y - a[1]) * dy) / (dx * dx + dy * dy)))
    return hypot(x - a[0] - t * dx, y - a[1] - t * dy)


def shore(x, y):
    """Distance to the bank: negative in the river, the pool and the pond"""
    river = min(segment_distance(x, y, a, b) for a, b in zip(STREAM, STREAM[1:])) - 115
    return min([river] + [hypot(x - px, y - py) - r for px, py, r in (POOL, POND)])


def ground(x, y):
    return -85 * smooth((60 - shore(x, y)) / 150)


def track(angle):
    radius = 3680 + 260 * sin(5 * angle) + 150 * sin(3 * angle + 1.1)
    return radius, 70 * (1 - cos(4 * angle)) + 45 * (1 - cos(7 * angle))


# Ponds between the garden walls and the race track: angle, distance, radius
LAKES = [(18, 2950, 270), (100, 2920, 230), (160, 3010, 290), (232, 2960, 260), (305, 2930, 240)]


def field(x, y):
    """Height of the race grounds"""
    angle = atan2(y, x)
    height = track(angle)[1]
    for degrees, r, size in LAKES:
        px, py = polar(degrees, r)
        d = hypot(x - px, y - py) - size
        level = track(degrees * pi / 180)[1]
        height = height + (level - height) * smooth((260 - d) / 200)
        height -= 90 * smooth((50 - d) / 150)
    return height


def lathe_sheet(model, color, rows, closed=True):
    """Rows of points around the center, from the inside out"""
    n = len(rows[0])
    faces = [(i * n + j, (i + 1) * n + j, (i + 1) * n + (j + 1) % n, i * n + (j + 1) % n) for i in range(len(rows) - 1) for j in range(n if closed else n - 1)]
    model.add(color, [p for row in rows for p in row], faces)


def HavenIsland():
    model = Model()
    # Garden floor
    cell, count = 46, 71
    index, verts, faces = {}, [], []
    def corner(i, j):
        if (i, j) not in index:
            x, y = (i - count / 2) * cell, (j - count / 2) * cell
            index[i, j] = len(verts)
            verts.append((x, y, ground(x, y)))
        return index[i, j]
    for i in range(count):
        for j in range(count):
            if hypot((i + .5 - count / 2) * cell, (j + .5 - count / 2) * cell) < 1610:
                faces.append([corner(i, j), corner(i + 1, j), corner(i + 1, j + 1), corner(i, j + 1)])
    model.add('HavenGround', verts, faces)

    # Cliffs with two green ledges close the garden. Their outside is a hill inside the race track.
    profile = [(-150, 1492), (0, 1494), (130, 1508), (255, 1535), (292, 1562), (302, 1672), (335, 1690), (500, 1712), (635, 1750), (668, 1782),
               (680, 1890), (715, 1908), (850, 1938), (905, 1985), (930, 2090), (890, 2210), (690, 2320), (430, 2400), (190, 2460), (60, 2520), (0, 2600)]
    n = 132
    rows = []
    for z, r in profile:
        row = []
        for i in range(n):
            a = tau * i / n
            rocky = 0 if z <= -150 or r > 2430 else 1
            wobble = 95 * noise.noise((cos(a) * 4.2, sin(a) * 4.2, z / 300)) + 55 * noise.noise((cos(a) * 13, sin(a) * 13, z / 110))
            radius = r + rocky * max(-30, wobble) + (40 * sin(3 * a + 1) if r > 1650 else 0)
            lift = (0 if z <= 0 else 34 * noise.noise((cos(a) * 3, sin(a) * 3, z / 400 + 9)) + 60 * sin(2 * a + .5) * smooth((z - 300) / 600))
            x, y = radius * cos(a), radius * sin(a)
            height = z + lift if r < 2430 else field(x, y) + z
            row.append((x, y, height))
        rows.append(row)
    crest = next(i for i, (_, r) in enumerate(profile) if r > 2000)
    lathe_sheet(model, 'HavenRock', rows[:crest + 1])
    lathe_sheet(model, 'HavenHill', rows[crest:])

    # A giant duck looks over the wall. The waterfall comes out of its bill.
    a = FALL_ANGLE * pi / 180
    head = Model()
    head.ball('yellow', (1690, 0, 640), (330, 345, 330), 3)
    head.ball('yellow', (1640, 0, 455), (260, 330, 200), 3)
    for side in (-1, 1):
        head.ball('white', (1418, side * 168, 740), (52, 66, 82), 2)
        head.ball('black', (1392, side * 164, 736), (42, 48, 62), 2)
        head.ball('white', (1364, side * 146, 762), (14, 15, 18), 1)
        head.ball('lotus', (1408, side * 232, 612), (40, 44, 30), 2)
    head.ball('orange', (1370, 0, 600), (235, 205, 48), 3)
    head.ball('orange', (1385, 0, 520), (200, 175, 38), 3)
    head.ball('red', (1400, 0, 560), (150, 150, 34), 2)
    for lean, tall in ((-.45, 120), (0, 170), (.45, 130)):
        head.rod('yellow', (1690, 0, 930), (1650 - 60 * abs(lean), 200 * lean, 960 + tall), 46, 8, 8)
    model.join(head, a)
    return model.export('HavenIsland', smooth=('HavenGround', 'HavenHill', 'yellow', 'orange', 'white', 'black', 'lotus', 'red'), recalc=False, mirror=True)

def HavenTrack():
    """Meadow, kerb, road, kerb, meadow and beach around the garden"""
    model = Model()
    segments = 240
    bands = []
    def band(color, radius, rise=None):
        row = []
        for i in range(segments):
            a = tau * i / segments
            road, height = track(a)
            r = radius(a, road)
            x, y = r * cos(a), r * sin(a)
            row.append((x, y, field(x, y) if rise is None else height + rise(a)))
        bands.append((color, row))
    for t in range(11):
        band('HavenGround', lambda a, road, t=t: 2560 + (road - 360 - 2560) * t / 10)
    flat = lambda v: lambda a: v
    band('kerb', lambda a, road: road - 330, flat(6))
    band('HavenRoad', lambda a, road: road, flat(0))
    band('HavenRoad', lambda a, road: road + 330, flat(6))
    band('kerb', lambda a, road: road + 360, flat(6))
    band('HavenGround', lambda a, road: road + 520, lambda a: 8 + 14 * sin(9 * a))
    band('HavenGround', lambda a, road: road + 760, lambda a: 10 * sin(17 * a))
    band('HavenGround', lambda a, road: road + 960 + 50 * sin(13 * a), lambda a: -110)
    band('HavenGround', lambda a, road: road + 1250 + 90 * sin(11 * a), lambda a: -260 - track(a)[1])
    band('HavenGround', lambda a, road: road + 1700 + 90 * sin(7 * a), lambda a: -420 - track(a)[1])
    band('HavenGround', lambda a, road: road + 2300, lambda a: -900 - track(a)[1])
    for (_, inner), (color, outer) in zip(bands, bands[1:]):
        if color == 'kerb':
            for i in range(segments):
                j = (i + 1) % segments
                model.add('red' if i // 2 % 2 else 'white', [inner[i], outer[i], outer[j], inner[j]], [(0, 1, 2, 3)])
        else:
            lathe_sheet(model, color, [inner, outer])

    return model.export('HavenTrack', smooth=('HavenGround', 'HavenRoad'), recalc=False, mirror=True)


def HavenWater():
    model = Model()
    def disc(x, y, radius, z, n=40):
        model.add('HavenWater', [(x, y, z)] + [(x + radius * cos(tau * i / n), y + radius * sin(tau * i / n), z) for i in range(n)],
                  [(0, i + 1, (i + 1) % n + 1) for i in range(n)])
    disc(0, 0, 1540, WATER)
    for degrees, r, size in LAKES:
        disc(*polar(degrees, r), size + 40, track(degrees * pi / 180)[1] + WATER)
    ring = lambda r: [(r * cos(tau * i / 72), r * sin(tau * i / 72), -240) for i in range(72)]
    lathe_sheet(model, 'HavenWater', [ring(r) for r in (3700, 5200, 7500, 12000, 20000, 34000)])
    return model.export('HavenWater', recalc=False, mirror=True)


def HavenFalls():
    """The sheet of water from the bill down to the pool"""
    model = Model()
    a = FALL_ANGLE * pi / 180
    sheet = Model()
    path = [(1330, 556, 118), (1200, 550, 116), (1140, 530, 114), (1098, 480, 116), (1070, 390, 120), (1050, 270, 126), (1036, 130, 134), (1026, -40, 144)]
    rows = []
    for r, z, w in path:
        rows.append([(r - 26 * (1 - (2 * j / 8 - 1) ** 2), w * (2 * j / 8 - 1), z) for j in range(9)])
    lathe_sheet(sheet, 'HavenFall', rows, closed=False)
    model.join(sheet, a)
    return model.export('HavenFalls', smooth=('HavenFall',), recalc=False, mirror=True)


def HavenHorizon():
    """Round green hills far behind the lagoon"""
    model, rand = Model(), random.Random(8)
    for i in range(26):
        a = tau * (i + rand.uniform(-.3, .3)) / 26
        r = rand.uniform(19000, 25000)
        size = rand.uniform(2600, 5200)
        x, y = r * cos(a), r * sin(a)
        rows = []
        for t in range(7):
            k = t / 6
            rows.append([(x + size * cos(pi / 2 * k) * (1 + .12 * noise.noise((j, i, t))) * cos(tau * j / 14),
                          y + size * cos(pi / 2 * k) * (1 + .12 * noise.noise((j, i, t))) * sin(tau * j / 14),
                          -300 + size * .62 * sin(pi / 2 * k)) for j in range(14)])
        n = 14
        model.add('HavenGround', [p for row in rows for p in row],
                  [(s * n + j, s * n + (j + 1) % n, (s + 1) * n + (j + 1) % n, (s + 1) * n + j) for s in range(6) for j in range(n)])
    return model.export('HavenHorizon', smooth=('HavenGround',), recalc=False, mirror=True)


def footprint(model, color, x, y, yaw, size, z):
    outline = [(-.52, -.10), (-.52, .10), (-.10, .20), (.36, .60), (.40, .26), (.66, .06), (.66, -.06), (.40, -.26), (.36, -.60), (-.10, -.20)]
    model.loft(color, [[(x + size * (a * cos(yaw) - b * sin(yaw)), y + size * (a * sin(yaw) + b * cos(yaw)), z + e) for a, b in outline] for e in (-4, 3)])


def trail(model, points, size=62):
    """Webbed footprints in stone"""
    step, side, carry = 84, 1, 50
    for a, b in zip(points, points[1:]):
        length = hypot(b[0] - a[0], b[1] - a[1])
        yaw = atan2(b[1] - a[1], b[0] - a[0])
        while carry < length:
            x, y = a[0] + carry * cos(yaw) - side * 25 * sin(yaw), a[1] + carry * sin(yaw) + side * 25 * cos(yaw)
            footprint(model, 'straw', x, y, yaw + side * .12, size, ground(x, y))
            carry += step
            side = -side
        carry -= length


def house(color):
    """A round duck house. The door faces +X."""
    m = Model()
    m.lathe('stone', [(118, -20), (118, 14), (110, 18)], n=14)
    m.lathe('bark', [(104, 14), (112, 60), (108, 122), (98, 138)], n=14)
    for z in (44, 96):
        m.lathe('straw', [(113, z), (113, z + 7)], n=14)
    m.lathe(color, [(150, 122), (138, 142), (96, 190), (52, 232), (14, 252), (2, 256)], n=14)
    m.lathe('straw', [(153, 118), (153, 127)], n=14)
    # Round door with a ramp
    m.plate('straw', [(52 * cos(tau * i / 16), 62 + 52 * sin(tau * i / 16)) for i in range(16)], 96, 118)
    m.plate('black', [(42 * cos(tau * i / 16), 62 + 42 * sin(tau * i / 16)) for i in range(16)], 100, 120)
    m.loft('bark', [[(116, y, z) for y, z in ((-34, 14), (34, 14), (34, 20), (-34, 20))], [(190, y, z) for y, z in ((-38, -4), (38, -4), (38, 2), (-38, 2))]])
    # Duck weather vane
    m.rod('steel', (0, 0, 250), (0, 0, 300), 3, 5)
    small = Model()
    duck(small, 294, .42, 'yellow')
    m.join(small)
    return m


def HavenVillage():
    model = Model()
    for degrees, r, color in HOUSES:
        x, y = polar(degrees, r)
        model.join(house(color), (degrees + 180) * pi / 180, x, y, -2)

    # Plaza around the fountain
    fx, fy = FOUNTAIN
    model.lathe('stone', [(350, -12), (350, 2), (344, 5), (1, 5)], fx, fy, 32)
    model.lathe('straw', [(300, 4), (300, 6.5), (286, 6.5), (286, 4)], fx, fy, 32)
    for i in range(10):
        a = tau * i / 10
        footprint(model, 'orange', fx + 322 * cos(a), fy + 322 * sin(a), a + pi / 2, 38, 6)
    north, south = (BRIDGE[0], BRIDGE[1] + 250), (BRIDGE[0], BRIDGE[1] - 250)
    toward = lambda place, gap: (place[0] * (1 - gap / hypot(*place)), place[1] * (1 - gap / hypot(*place)))
    trail(model, [(NEST[0] + 270, NEST[1]), (-340, 130)])
    for place, gap in ((ALTAR, 230), (BOARD, 90), (RIFT, 260)):
        end = toward(place, gap)
        d = hypot(end[0] - fx, end[1] - fy)
        trail(model, [(fx + (end[0] - fx) * 360 / d, fy + (end[1] - fy) * 360 / d), end])
    trail(model, [(fx, fy - 360), north], 56)
    for place in SHOPS:
        trail(model, [south, toward(place, 170)])

    # Arched bridge over the river
    bx, by = BRIDGE
    arch = [(-250 + 500 * i / 12) for i in range(13)]
    rise = lambda t: 62 * (1 - (t / 250) ** 2)
    for t0, t1 in zip(arch, arch[1:]):
        model.loft('bark', [[(bx + sx * 92, by + t, rise(t) + e) for sx, e in ((-1, -9), (1, -9), (1, 3), (-1, 3))] for t in (t0 + 1.5, t1 - 1.5)])
        for sx in (-1, 1):
            model.rod('red', (bx + sx * 86, by + t0, rise(t0) + 74), (bx + sx * 86, by + t1, rise(t1) + 74), 6, 6)
    for t in (-250, -125, 0, 125, 250):
        for sx in (-1, 1):
            model.rod('red', (bx + sx * 86, by + t, rise(t) - 14), (bx + sx * 86, by + t, rise(t) + 78), 7, 6)
            if abs(t) == 250:
                post = Model()
                duck(post, 0, .3, 'yellow')
                model.join(post, pi / 2 if t < 0 else -pi / 2, bx + sx * 86, by + t, 76)

    # Stepping stones further down the river
    for i, (x, y) in enumerate(((-610, -560), (-650, -680), (-700, -800))):
        model.lathe('stone', [(52, -100), (56, -14), (48, -6), (1, -6)], x, y, 9, i)

    # The river leaves through an arch in the cliff.
    exit_yaw = atan2(RIVER[-1][1] - RIVER[-2][1], RIVER[-1][0] - RIVER[-2][0])
    ex, ey = 1500 * cos(atan2(-1390, -1500)), 1500 * sin(atan2(-1390, -1500))
    gate = Model()
    gate.plate('black', [(165 * cos(pi * i / 12), -90 + 230 * sin(pi * i / 12)) for i in range(13)], 0, 8)
    for i in range(9):
        t0, t1 = pi * i / 9 + .02, pi * (i + 1) / 9 - .02
        gate.loft('stone', [[(x, r * cos(t), -90 + r * 1.36 * sin(t)) for r, t in ((165, t0), (215, t0), (215, t1), (165, t1))] for x in (-40, 30)])
    model.join(gate, exit_yaw, ex, ey)

    # Lanterns
    for x, y in ((-560, 330), (-260, -210), (300, -700), (-420, -900), (720, 260), (-20, 760)):
        z = ground(x, y)
        model.lathe('stone', [(20, z - 10), (18, z + 14)], x, y, 8)
        model.rod('bark', (x, y, z + 10), (x, y, z + 190), 7, 6)
        model.lathe('LanternGlow', [(17, z + 192), (22, z + 208), (17, z + 226)], x, y, 8)
        model.lathe('red', [(30, z + 224), (12, z + 242), (1, z + 246)], x, y, 8)
    return model.export('HavenVillage', smooth=(), mirror=True)


def HavenGarden():
    """Everything without collision. HavenPlants is too small for shadows, HavenTrees stands in the garden and HavenGrove by the track."""
    model, trees, grove, rand = Model(), Model(), Model(), random.Random(21)
    keep = [(*NEST, 330), (*FOUNTAIN, 400), (*ALTAR, 290), (*BOARD, 230), (*RIFT, 360), (*SHOPS[0], 320), (*SHOPS[1], 320), (*BRIDGE, 200),
            (BRIDGE[0], BRIDGE[1] + 200, 150), (BRIDGE[0], BRIDGE[1] - 200, 150)] + [(*polar(d, r), 170) for d, r, _ in HOUSES]
    free = lambda x, y, gap=0: all(hypot(x - kx, y - ky) > r + gap for kx, ky, r in keep)

    def tuft(x, y, z, size):
        color = rand.choice(('leaf', 'lime', 'leaf', 'moss'))
        for _ in range(5):
            a, lean = rand.uniform(0, tau), rand.uniform(.2, .6) * size
            bx, by = x + rand.uniform(-9, 9), y + rand.uniform(-9, 9)
            model.rod(color, (bx, by, z - 4), (bx + lean * cos(a), by + lean * sin(a), z + size * rand.uniform(.7, 1.1)), 2.6, 3, .3)

    def flower(x, y, z):
        tall = rand.uniform(16, 30)
        color = rand.choice(('white', 'lotus', 'yellow', 'violet', 'white'))
        model.rod('leaf', (x, y, z - 3), (x, y, z + tall), 1.2, 3)
        for i in range(5):
            a = tau * i / 5
            model.rod(color, (x + 1.5 * cos(a), y + 1.5 * sin(a), z + tall), (x + 10 * cos(a), y + 10 * sin(a), z + tall + 1), 2, 4, 3.2)
        model.rod('orange', (x, y, z + tall - 1), (x, y, z + tall + 3), 3, 5, 1.6)

    def cattail(x, y, z):
        for _ in range(rand.randint(2, 4)):
            bx, by, tall, lean = x + rand.uniform(-16, 16), y + rand.uniform(-16, 16), rand.uniform(90, 150), rand.uniform(-9, 9)
            model.rod('leaf', (bx, by, z - 10), (bx + lean, by, z + tall), 1.8, 4)
            model.rod('bark', (bx + lean * .78, by, z + tall * .8), (bx + lean * .98, by, z + tall * .98), 5.2, 6, 4.6)
            for _ in range(2):
                a = rand.uniform(0, tau)
                model.rod('leaf', (bx, by, z - 8), (bx + 24 * cos(a), by + 24 * sin(a), z + tall * rand.uniform(.6, .85)), 3.4, 3, .3)

    def bush(x, y, z, size, model=trees):
        color = rand.choice(('leaf', 'moss', 'lime'))
        for _ in range(3):
            model.ball(color, (x + rand.uniform(-.6, .6) * size, y + rand.uniform(-.6, .6) * size, z + size * rand.uniform(.2, .5)), (size * .75, size * .75, size * .62), 2)

    def tree(x, y, z, size, model=trees):
        tall = rand.uniform(150, 230) * size
        model.rod('bark', (x, y, z - 30), (x + 14, y, z + tall), 19 * size, 7, 11 * size)
        color, top = rand.choice((('leaf', 'lime'), ('moss', 'leaf'), ('lime', 'leaf')))
        for i, (dx, dy, dz, r) in enumerate(((0, 0, 30, 118), (78, 22, 0, 84), (-66, 48, 8, 88), (-8, -78, -4, 80), (6, 8, 98, 78))):
            r *= size * rand.uniform(.9, 1.1)
            model.ball(top if i == 4 else color, (x + dx * size, y + dy * size, z + tall + dz * size), (r, r, r * .84), 2)

    # Garden floor
    placed = 0
    while placed < 330:
        x, y = polar(rand.uniform(0, 360), 1440 * rand.random() ** .5)
        bank = shore(x, y)
        if bank < 24 or not free(x, y):
            continue
        (flower if rand.random() < .34 else lambda *p: tuft(*p, rand.uniform(18, 34)))(x, y, ground(x, y))
        placed += 1
    for i in range(34):
        a = rand.uniform(0, 360)
        x, y = polar(a, rand.uniform(1400, 1470))
        if shore(x, y) > 40 and free(x, y, -60):
            bush(x, y, ground(x, y), rand.uniform(38, 70))
    placed = 0
    while placed < 74:
        x, y = polar(rand.uniform(0, 360), rand.uniform(300, 1440))
        if -26 < shore(x, y) < 14 and free(x, y, -40) and hypot(x + 650, y + 680) > 190:
            cattail(x, y, ground(x, y))
            placed += 1
    # Lily pads and lotus flowers
    placed = 0
    while placed < 46:
        x, y = polar(rand.uniform(0, 360), rand.uniform(300, 1400))
        fall = polar(FALL_ANGLE, 1035)
        if shore(x, y) < -52 and hypot(x - fall[0], y - fall[1]) > 210 and hypot(x - BRIDGE[0], y - BRIDGE[1]) > 130 and hypot(x + 650, y + 680) > 160:
            r, turn = rand.uniform(20, 38), rand.uniform(0, tau)
            rim = [(x, y)] + [(x + r * cos(turn + t * tau / 13), y + r * sin(turn + t * tau / 13)) for t in range(1, 13)]
            model.loft(rand.choice(('leaf', 'moss')), [[(px, py, WATER + e) for px, py in rim] for e in (.5, 3)])
            if rand.random() < .4:
                for ring, (count, reach, lift) in enumerate(((8, 15, 7), (6, 9, 13))):
                    for i in range(count):
                        a = tau * (i + ring / 2) / count
                        model.rod('lotus' if ring == 0 else 'white', (x + 3 * cos(a), y + 3 * sin(a), WATER + 4), (x + reach * cos(a), y + reach * sin(a), WATER + 4 + lift), 5, 4, .8)
                model.ball('yellow', (x, y, WATER + 9), (4, 4, 4), 1)
            placed += 1
    # Foam where the waterfall lands
    fx, fy = polar(FALL_ANGLE, 1032)
    for i in range(22):
        a = tau * i / 22
        r = rand.uniform(14, 30)
        model.ball('white', (fx + rand.uniform(34, 66) * cos(a), fy + 140 * sin(a) + rand.uniform(-14, 14), WATER + 2), (r, r, r * .7), 1)

    # The arrival nest
    nx, ny = NEST
    trees.lathe('straw', [(250, -3), (250, 2.5), (1, 3.5)], nx, ny, 24)
    for i in range(150):
        a, r = rand.uniform(0, tau), rand.uniform(244, 292)
        turn = a + pi / 2 + rand.uniform(-.35, .35)
        x, y, z, half = nx + r * cos(a), ny + r * sin(a), 30 * (1 - abs(r - 268) / 40) + rand.uniform(0, 8), rand.uniform(36, 64)
        if abs(a - pi) > 2.75 and rand.random() < .75:
            z *= .25       # The way out is worn down.
        trees.rod(rand.choice(('straw', 'bark', 'straw')), (x - half * cos(turn), y - half * sin(turn), z), (x + half * cos(turn), y + half * sin(turn), z + rand.uniform(-6, 9)), 5.5, 4, 3)

    def egg(x, y, z, size, color, spots=None):
        m = Model()
        m.lathe(color, [(.1, 0), (.62, .12), (.95, .42), (1., .75), (.86, 1.2), (.58, 1.62), (.26, 1.88), (.05, 1.95)], n=12)
        m.verts = [(vx * size, vy * size, vz * size) for vx, vy, vz in m.verts]
        for i in range(7 if spots else 0):
            a, h = i * 2.4, .4 + .19 * i
            w = sqrt(max(.05, 1 - ((h - .75) / 1.2) ** 2))
            m.ball(spots, (size * w * cos(a), size * w * sin(a), size * h), (size * .17,) * 3, 1)
        trees.join(m, rand.uniform(0, tau), x, y, z)
    for dx, dy, size, color, spots in ((-196, 90, 34, 'white', 'cyan'), (-216, 10, 40, 'white', 'orange'), (-190, -80, 32, 'white', 'lotus')):
        egg(nx + dx, ny + dy, 2, size, color, spots)
    for degrees, r, _ in HOUSES:
        x, y = polar(degrees + 6.5, r - 60)
        if shore(x, y) < 40:
            continue
        for i in range(12):
            a = tau * i / 12
            trees.rod('straw', (x + 30 * cos(a), y + 30 * sin(a), 3), (x + 30 * cos(a + .8), y + 30 * sin(a + .8), 12), 5, 4)
        for i in range(3):
            egg(x + 13 * cos(tau * i / 3), y + 13 * sin(tau * i / 3), 3, 12, 'gold' if i == 0 else 'white')

    # Trees and bushes on the ledges, vines down the cliffs
    for ledge, count, size in ((1622, 20, (.45, .62)), (1840, 24, (.6, .9)), (2070, 26, (.8, 1.25))):
        z = {1622: 296, 1840: 674, 2070: 920}[ledge]
        for i in range(count):
            a = 360 * (i + rand.uniform(-.3, .3)) / count
            if abs((a - FALL_ANGLE + 180) % 360 - 180) < (17 if ledge < 2000 else 12):
                continue
            x, y = polar(a, ledge + 20 * sin(3 * a * pi / 180 + 1))
            if rand.random() < (.45 if ledge == 1622 else .8):
                tree(x, y, z - 30, rand.uniform(*size))
            else:
                bush(x, y, z - 10, rand.uniform(50, 95))
    for i in range(64):
        a = rand.uniform(0, 360)
        if abs((a - FALL_ANGLE + 180) % 360 - 180) < 15:
            continue
        low = rand.random() < .5
        r, z = (1520, 300) if low else (1700, 680)
        x, y = polar(a, r)
        drop = rand.uniform(90, 210)
        for k in range(4):
            model.ball(rand.choice(('leaf', 'moss', 'lime')), (x - (4 + 6 * k) * cos(a * pi / 180), y - (4 + 6 * k) * sin(a * pi / 180), z - drop * k / 4), (22 - 3 * k, 22 - 3 * k, drop * .17), 1)

    # Race grounds
    placed = 0
    while placed < 46:
        a = rand.uniform(0, 360)
        road, height = track(a * pi / 180)
        r = rand.uniform(road + 560, road + 800) if rand.random() < .5 else rand.uniform(2560, road - 560)
        x, y = polar(a, r)
        if any(hypot(x - polar(d, q)[0], y - polar(d, q)[1]) < s + 130 for d, q, s in LAKES):
            continue
        (tree(x, y, field(x, y) if r < road else height, rand.uniform(.8, 1.3), grove) if rand.random() < .62 else bush(x, y, field(x, y) if r < road else height, rand.uniform(50, 100), grove))
        placed += 1
    placed = 0
    while placed < 300:
        a = rand.uniform(0, 360)
        road, height = track(a * pi / 180)
        r = rand.choice((rand.uniform(2600, road - 390), rand.uniform(road - 560, road - 390), rand.uniform(road + 390, road + 700)))
        x, y = polar(a, r)
        if any(hypot(x - polar(d, q)[0], y - polar(d, q)[1]) < s + 30 for d, q, s in LAKES):
            continue
        z = field(x, y) if r < road else height + 4
        (flower if rand.random() < .4 else lambda *p: tuft(*p, rand.uniform(24, 46)))(x, y, z)
        placed += 1
    for degrees, r, size in LAKES:
        px, py = polar(degrees, r)
        for i in range(9):
            a = tau * i / 9 + rand.uniform(-.2, .2)
            x, y = px + (size - 8) * cos(a), py + (size - 8) * sin(a)
            cattail(x, y, field(x, y))
    return [part.export(name, recalc=False, mirror=True) for name, part in (('HavenPlants', model), ('HavenTrees', trees), ('HavenGrove', grove))]


def RubberDuck():
    """Floats on every pond, from ducklings to the giants in the lagoon. 100 cm long, the water line is at 0."""
    model = Model()
    ball = lambda slot, center, radii, detail=3: model.ball(slot, center, radii, detail)
    ball('yellow', (0, 0, 14), (50, 36, 26))
    ball('yellow', (-40, 0, 28), (22, 18, 13), 2)
    ball('yellow', (-54, 0, 40), (11, 11, 8), 2)
    ball('yellow', (26, 0, 58), (25, 23, 23))
    ball('orange', (54, 0, 53), (17, 15, 5), 2)
    ball('orange', (50, 0, 48), (12, 11, 4), 2)
    for side in (-1, 1):
        ball('yellow', (-6, side * 32, 22), (28, 9, 15), 2)
        ball('white', (43, side * 13, 64), (6, 6, 7), 2)
        ball('black', (46.5, side * 14, 64), (4, 4, 5.4), 2)
        ball('white', (49.5, side * 13, 66.5), (1.3, 1.5, 1.8), 1)
    return model.export('RubberDuck', smooth=('yellow', 'orange', 'white', 'black'))


def duck(model, z, k=1., color='gold'):
    """A plump duck that looks along +X"""
    def at(x, y, h):
        return x * k, y * k, z + h * k
    def ball(slot, center, radii, detail=2):
        model.ball(slot, at(*center), [r * k for r in radii], detail)
    ball(color, (0, 0, 42), (72, 50, 42))
    ball(color, (-58, 0, 62), (34, 26, 18), 1)
    ball(color, (-80, 0, 78), (18, 16, 12), 1)
    for side in (-1, 1):
        ball('amber', (-8, side * 44, 50), (44, 12, 25))
        ball('ivory', (59, side * 21, 122), (7, 8, 9), 1)
        ball('ink', (64, side * 22, 122), (5, 5, 6), 1)
    ball(color, (36, 0, 84), (26, 24, 36))
    ball(color, (42, 0, 116), (36, 33, 33))
    ball('orange', (82, 0, 108), (25, 20, 7))
    ball('orange', (76, 0, 101), (18, 15, 5), 1)
    return at


def DuckFountain():
    model = Model()
    model.lathe('stone', [(230, 0), (230, 14), (212, 16), (206, 50), (216, 56), (216, 66), (190, 66), (184, 30), (0.5, 30)], n=24)
    model.lathe('cyan', [(186, 47), (186, 48), (0.5, 48)], n=24)
    for r, z, h in ((86, 30, 74), (70, 104, 30)):
        model.lathe('stone', [(r, z), (r, z + h * .7), (r + 14, z + h * .8), (r + 14, z + h)], n=12)
    model.lathe('gold', [(76, 134), (76, 142), (60, 148), (0.5, 148)], n=12)
    at = duck(model, 146, 1.15)
    # Crown
    for i in range(6):
        a = tau * i / 6
        model.rod('gold', at(42 + 17 * cos(a), 17 * sin(a), 146), at(42 + 23 * cos(a), 23 * sin(a), 170), 5, 5, .6)
        model.ball('red' if i % 2 else 'cyan', at(42 + 23 * cos(a), 23 * sin(a), 171), (5, 5, 5), 1)
    # Four spouts pour into the basin.
    for i in range(4):
        a = tau * (i + .5) / 4
        model.box('gold', (92 * cos(a), 92 * sin(a), 90), (26, 18, 14), a)
        arc = [(104 + 58 * t, 88 + 18 * t - 60 * t * t) for t in (0, .25, .5, .75, 1.)]
        for (r0, z0), (r1, z1) in zip(arc, arc[1:]):
            model.rod('cyan', (r0 * cos(a), r0 * sin(a), z0), (r1 * cos(a), r1 * sin(a), z1), 7, 6)
    for i in range(8):
        a = tau * i / 8
        model.ball('gold', (203 * cos(a), 203 * sin(a), 72), (13, 13, 11), 1)
    return model.export('DuckFountain')


def ShopStall():
    model = Model()
    model.box('wood', (18, 0, 47), (72, 410, 94))
    model.box('amber', (18, 0, 97), (92, 430, 8))
    for y in (-128, 0, 128):
        model.lathe('ink', [(35, 100), (35, 104), (30, 106)], 18, y, 12)
        model.lathe('gold', [(38, 100), (38, 102)], 18, y, 12)
        model.box('red', (55, y, 52), (4, 108, 66))
        model.box('gold', (58, y, 52), (3, 30, 30), 0)
    for y in (-206, 206):
        for x, top in ((62, 268), (-150, 318)):
            model.box('wood', (x, y, top / 2), (14, 14, top))
        model.rod('wood', (62, y, 262), (-150, y, 312), 6, 6)
    # Awning: striped cloth that hangs in scallops over the counter.
    stripes = 9
    width = 452 / stripes
    for i in range(stripes):
        y0 = -226 + i * width
        color = 'ivory' if i % 2 else 'red'
        slab = [[(x, y, z + e) for y, e in ((y0, 0), (y0 + width, 0), (y0 + width, 7), (y0, 7))] for x, z in ((96, 258), (-20, 292), (-168, 316))]
        model.loft(color, slab)
        drop = [(y0, 262)] + [(y0 + width * t, 236 - 16 * sin(pi * t)) for t in (0, .25, .5, .75, 1)] + [(y0 + width, 262)]
        model.plate(color, drop, 92, 97)
    model.box('gold', (95, 0, 264), (9, 460, 7))
    # Sign with a duck head
    model.box('wood', (100, 0, 310), (10, 128, 74))
    model.box('gold', (100, 0, 349), (14, 138, 7))
    model.box('gold', (100, 0, 271), (14, 138, 7))
    model.ball('gold', (108, -6, 312), (9, 25, 25))
    model.ball('orange', (111, 24, 307), (7, 17, 7), 1)
    model.ball('ink', (116, 1, 320), (4, 5, 5), 1)
    # Goods around the merchant
    for x, y, r in ((-120, 150, 32), (-128, -158, 30), (-60, 172, 24)):
        model.lathe('amber', [(r * .85, 0), (r, r * .8), (r, r * 1.4), (r * .85, r * 2.1)], x, y, 10)
        for z in (r * .5, r * 1.6):
            model.lathe('steel', [(r * 1.02, z), (r * 1.02, z + 6)], x, y, 10)
    for x, y, z, color in ((-70, -170, 22, 'jade'), (-94, -120, 18, 'violet')):
        model.ball(color, (x, y, z), (z * 1.1, z * 1.1, z), 2)
    for y in (-190, 190):
        model.rod('gold', (84, y, 262), (84, y, 226), 2, 5)
        model.lathe('gold', [(9, 224), (15, 218), (15, 196), (9, 190)], 84, y, 8)
        model.lathe('LanternGlow', [(17, 216), (17, 199)], 84, y, 8)
    return model.export('ShopStall')


def SacrificeAltar():
    model = Model()
    for r, z in ((210, 0), (176, 14)):
        model.lathe('stone', [(r, z), (r, z + 10), (r - 6, z + 14)], n=8, turn=pi / 8)
    model.lathe('purple', [(150, 28), (150, 29.5), (0.5, 29.5)], n=24)
    model.lathe('ink', [(132, 29), (132, 31), (0.5, 31)], n=24)
    # Table
    model.loft('stone', [[(x * w, y * d, z) for x, y in ((-1, -1), (1, -1), (1, 1), (-1, 1))] for w, d, z in ((40, 66, 28), (40, 66, 44), (30, 54, 54), (30, 54, 96), (46, 78, 108), (46, 78, 126))])
    model.box('gold', (0, 0, 118), (96, 160, 6))
    model.box('purple', (0, 0, 127), (70, 60, 3))
    model.box('gold', (32, 0, 76), (4, 40, 34))
    model.ball('violet', (35, 0, 76), (5, 12, 14), 1)
    # Bowl with an offering
    model.lathe('gold', [(14, 128), (10, 136), (30, 150), (34, 158), (30, 158), (8, 144)], n=14)
    model.ball('violet', (0, 0, 172), (15, 15, 25), 1)
    # A crystal for each rarity stands in a half circle behind the table.
    for i, color in enumerate(('steel', 'blue', 'purple', 'gold')):
        a = pi + (i - 1.5) * .62
        x, y = 138 * cos(a), 138 * sin(a)
        tall = 118 + 26 * (i in (1, 2))
        model.loft('stone', [[(x + r * sx, y + r * sy, z) for sx, sy in ((-1, -1), (1, -1), (1, 1), (-1, 1))] for r, z in ((24, 28), (24, 42), (17, 48), (17, tall), (25, tall + 8), (25, tall + 18))])
        model.lathe('gold', [(16, tall + 18), (11, tall + 26)], x, y, 6)
        model.lathe(color, [(3, tall + 26), (18, tall + 52), (15, tall + 74), (1, tall + 104)], x, y, 6)
    return model.export('SacrificeAltar')


def RaceBoard():
    model = Model()
    for y in (-118, 118):
        model.box('wood', (0, y, 130), (16, 16, 260))
        model.lathe('gold', [(13, 260), (13, 268), (3, 282)], 0, y, 8)
        model.lathe('stone', [(30, 0), (26, 22)], 0, y, 8)
    model.box('wood', (0, 0, 180), (12, 236, 128))
    model.box('ivory', (5, 0, 180), (10, 216, 108))
    for row in range(2):
        for i in range(12):
            if (row + i) % 2 == 0:
                model.box('ink', (11, -99 + 18 * i, 225 - 18 * row), (3, 18, 18))
    # Stopwatch
    model.ring('gold', (13, 0, 168), 30, 6)
    model.lathe('red', [(8, 200), (8, 210)], 13, 0, 8)
    model.rod('ink', (13, 0, 168), (13, 0, 190), 3, 5)
    model.rod('red', (15, 0, 168), (15, 17, 158), 2.5, 5)
    for i in range(4):
        a = tau * i / 4
        model.box('ink', (12, 22 * cos(a), 168 + 22 * sin(a)), (3, 5, 5))
    # Motion lines on both sides
    for i, (length, z) in enumerate(((40, 184), (54, 168), (34, 152))):
        for side in (-1, 1):
            model.box('orange' if i == 1 else 'red', (11, side * (46 + length / 2), z), (3, length, 7))
    for y, lean in ((-118, -1), (118, 1)):
        model.plate('red', [(y, 256), (y + lean * 74, 240), (y, 222)], -4, 0)
    return model.export('RaceBoard')


def RaceGate():
    model = Model()
    for side in (-1, 1):
        y = side * 345
        model.lathe('stone', [(46, -30), (46, 26), (34, 38)], 0, y, 8)
        for i in range(6):
            model.lathe('ivory' if i % 2 else 'red', [(19, 34 + i * 58), (19, 92 + i * 58)], 0, y, 10)
        model.lathe('gold', [(26, 382), (26, 396), (12, 410)], 0, y, 10)
        model.ball('gold', (0, y, 420), (19, 19, 19), 1)
        model.plate('orange', [(y + side * 17, 372), (y + side * 104, 346), (y + side * 17, 318)], -3, 3)
    # Bowed banner over the road
    top = lambda y: 392 - 46 * (y / 345) ** 2
    points = [-330 + 660 * i / 12 for i in range(13)]
    for i, (a, b) in enumerate(zip(points, points[1:])):
        for row in range(2):
            up, down = -34 * row, -34 * (row + 1)
            model.plate('ink' if (i + row) % 2 else 'ivory', [(a, top(a) + down), (b, top(b) + down), (b, top(b) + up), (a, top(a) + up)], -5, 5)
        model.plate('gold', [(a, top(a)), (b, top(b)), (b, top(b) + 9), (a, top(a) + 9)], -8, 8)
    duck(model, 398, .55)
    return model.export('RaceGate')


def RaceRing():
    """Glowing outline inside the gate that comes next"""
    model = Model()
    model.ring('EquipmentCrystal', (0, 0, 165), 150, 7, 28, 1.95)
    for i in range(3):
        x = 60 * i - 60
        model.loft('EquipmentCrystal', [[(x + a, side * b, 4 + e) for a, b in ((38, 0), (0, 95), (-26, 95), (12, 0))] for e in (0, 5)] if (side := 1) else [])
        model.loft('EquipmentCrystal', [[(x + a, -b, 4 + e) for a, b in ((38, 0), (0, 95), (-26, 95), (12, 0))] for e in (0, 5)])
    return model.export('RaceRing')


# ---------------------------------------------------------------------------
# Chests. Lids turn around a hinge at (-37, 0, 56), so their pivot sits there.
# ---------------------------------------------------------------------------
def rounded(x, y, c, z):
    return [(x, y - c, z), (x - c, y, z), (-x + c, y, z), (-x, y - c, z), (-x, -y + c, z), (-x + c, -y, z), (x - c, -y, z), (x, -y + c, z)]


def tub(model, wall, rim, floor, x=37, y=56, bow=0):
    """An open box from the ground to the hinge height"""
    model.loft(wall, [rounded(x - 5, y - 5, 9, 0), rounded(x - 1, y - 1, 9, 8), rounded(x - 1 + bow, y - 1 + bow, 9, 26), rounded(x - 1, y - 1, 9, 47)])
    model.loft(rim, [rounded(x - 1, y - 1, 9, 46), rounded(x + 2, y + 2, 9, 48), rounded(x + 2, y + 2, 9, 54), rounded(x, y, 9, 56),
                     rounded(x - 7, y - 7, 7, 56), rounded(x - 8, y - 8, 7, 48)], caps=False)
    model.loft(floor, [rounded(x - 8, y - 8, 7, 48), rounded(x - 8, y - 8, 7, 50)])


def lid(model):
    """Lids are modelled around the hinge height 0 and centred like the base. This moves the pivot to the hinge."""
    model.verts = [(x + 37, y, z) for x, y, z in model.verts]


def dome(model, color, y0, y1, height, x=39, base=3):
    arc = [(-x * cos(pi * i / 8), base + height * sin(pi * i / 8)) for i in range(9)]
    model.loft(color, [[(a, y, z) for a, z in arc] for y in (y0, y1)])


def TwinChest_Base():
    model = Model()
    tub(model, 'jade', 'gold', 'ink', y=62)
    for side in (-1, 1):
        for sign in (-1, 1):
            model.lathe('gold', [(6, 3), (6, 50)], sign * 34, side * 58, 6)
        model.plate('teal', [(side * 31 + a, 27 + b) for a, b in ((-21, -14), (21, -14), (21, 14), (-21, 14))], 36, 38.5)
        model.plate('gold', [(side * 31 + a, 27 + b) for a, b in ((0, -16), (13, 0), (0, 16), (-13, 0))], 38, 41)
        model.ball('jade', (41, side * 31, 27), (5, 8, 10), 1)
    model.box('gold', (0, 0, 27), (76, 9, 50))
    model.box('gold', (0, 0, 51), (64, 7, 10))
    return model.export('TwinChest_Base')


def TwinChest_Lid():
    model = Model()
    for side in (-1, 1):
        lo, hi = sorted((side * 5, side * 64))
        dome(model, 'jade', lo, hi, 25)
        for y in (side * 12, side * 57):
            dome(model, 'gold', y - 4, y + 4, 28, 41, 2)
        model.lathe('gold', [(15, 25), (15, 30), (11, 33)], 0, side * 34, 8)
        model.lathe('teal', [(11, 32), (12, 38), (1, 50)], 0, side * 34, 8)
        model.box('gold', (40, side * 34, 5), (6, 16, 18))
    dome(model, 'gold', -5, 5, 22, 38)
    lid(model)
    return model.export('TwinChest_Lid')


def CursedChest_Base():
    model = Model()
    tub(model, 'ink', 'red', 'red', bow=3)
    for side in (-1, 1):
        # Claw feet and bone corner spikes
        for sign in (-1, 1):
            model.rod('ivory', (sign * 33, side * 50, 10), (sign * 47, side * 64, 0), 8, 6, 2)
            model.rod('red', (sign * 36, side * 55, 38), (sign * 50, side * 74, 58), 6, 6, .5)
        for i in range(3):
            model.rod('ivory', (38, side * (10 + 17 * i), 52), (43, side * (10 + 17 * i), 70 - 3 * i), 5, 5, .5)
    # A glaring eye instead of a lock
    model.ball('ivory', (37, 0, 27), (9, 20, 13))
    model.ball('red', (42, 0, 27), (7, 9, 10))
    model.ball('ink', (46, 0, 27), (4, 3, 8), 1)
    for side in (-1, 1):
        model.plate('red', [(side * 4, 41), (side * 27, 50), (side * 25, 40), (side * 6, 35)], 36, 45)
    return model.export('CursedChest_Base')


def CursedChest_Lid():
    model = Model()
    dome(model, 'ink', -58, 58, 24)
    for y in (-54, -18, 18, 54):
        dome(model, 'red', y - 4, y + 4, 28, 41, 2)
        model.rod('ivory', (2, y, 28), (-8, y, 47 if abs(y) < 30 else 42), 6, 6, .5)
    for side in (-1, 1):
        # Horns
        model.rod('ivory', (14, side * 36, 24), (24, side * 50, 44), 9, 7, 6)
        model.rod('ivory', (24, side * 50, 44), (18, side * 58, 62), 6, 7, .6)
        for i in range(3):
            model.rod('ivory', (41, side * (18 + 17 * i), 5), (44, side * (18 + 17 * i), -12), 5, 5, .5)
    lid(model)
    return model.export('CursedChest_Lid')


def pips(model, spots, x, color='ivory'):
    for y, z in spots:
        model.ball(color, (x, y, z), (2.5, 6.5, 6.5), 1)


def GambleChest_Base():
    model = Model()
    tub(model, 'purple', 'gold', 'ink')
    for side in (-1, 1):
        # Two dice faces on the front and the back
        for sign in (-1, 1):
            face = [(side * 29 + a, 26 + b) for a, b in ((-20, -20), (20, -20), (20, 20), (-20, 20))]
            model.plate('pink' if side > 0 else 'violet', face, *sorted((sign * 34, sign * 39)))
            spots = [(-10, -10), (0, 0), (10, 10)] if side > 0 else [(a, b) for a in (-10, 10) for b in (-10, 0, 10)]
            pips(model, [(side * 29 + a, 26 + b) for a, b in spots], sign * 39.5)
        model.lathe('gold', [(11, 0), (11, 5), (7, 8)], 26, side * 44, 8)
        model.lathe('gold', [(11, 0), (11, 5), (7, 8)], -26, side * 44, 8)
    return model.export('GambleChest_Base')


def GambleChest_Lid():
    model = Model()
    model.loft('purple', [rounded(39, 58, 9, 0), rounded(39, 58, 9, 8), rounded(30, 48, 9, 20)])
    model.loft('gold', [rounded(41, 60, 9, 0), rounded(41, 60, 9, 5)])
    # A die balanced on one corner, over a coin
    model.lathe('gold', [(25, 19), (25, 24), (20, 26)], n=16)
    spin = Matrix.Rotation(.62, 3, 'X') @ Matrix.Rotation(.66, 3, 'Y')
    die = Model()
    die.box('ivory', (0, 0, 0), (31, 31, 31))
    for axis in range(3):
        for sign in (-1, 1):
            count = {(0, 1): 5, (0, -1): 2, (1, 1): 3, (1, -1): 4, (2, 1): 1, (2, -1): 6}[axis, sign]
            for a, b in {1: [(0, 0)], 2: [(-8, -8), (8, 8)], 3: [(-8, -8), (0, 0), (8, 8)], 4: [(a, b) for a in (-8, 8) for b in (-8, 8)],
                         5: [(a, b) for a in (-8, 8) for b in (-8, 8)] + [(0, 0)], 6: [(a, b) for a in (-8, 8) for b in (-9, 0, 9)]}[count]:
                spot, radii = [a, b], [3, 3]
                spot.insert(axis, sign * 15.5)
                radii.insert(axis, 1.2)
                die.ball('red' if count == 1 else 'ink', spot, radii, 1)
    die.verts = [tuple(spin @ Vector(v) + Vector((0, 0, 48))) for v in die.verts]
    model.join(die)
    model.box('gold', (41, 0, 2), (6, 20, 18))
    model.ball('pink', (44, 0, 1), (4, 6, 6), 1)
    lid(model)
    return model.export('GambleChest_Lid')


ALL = (HavenIsland, HavenTrack, HavenWater, HavenFalls, HavenHorizon, HavenVillage, HavenGarden, RubberDuck, DuckFountain, ShopStall, SacrificeAltar, RaceBoard, RaceGate, RaceRing, TwinChest_Base, TwinChest_Lid,
       CursedChest_Base, CursedChest_Lid, GambleChest_Base, GambleChest_Lid)


def preview(objects, target):
    scene = bpy.context.scene
    scene.render.engine = 'BLENDER_WORKBENCH'
    scene.display.shading.light = 'STUDIO'
    scene.display.shading.color_type = 'MATERIAL'
    scene.display.shading.show_cavity = True
    scene.render.resolution_x, scene.render.resolution_y = 900, 700
    for mat in materials.values():
        mat.diffuse_color = mat.node_tree.nodes['Principled BSDF'].inputs['Base Color'].default_value
    bpy.ops.object.camera_add()
    camera = scene.camera = bpy.context.object
    camera.data.type = 'ORTHO'
    camera.data.clip_end = 1000
    camera.rotation_euler = Vector((-1, -.55, -.5)).to_track_quat('-Z', 'Y').to_euler()
    basis = camera.rotation_euler.to_matrix()
    groups = {}
    for obj in objects:
        groups.setdefault(obj.name.removesuffix('_Base').removesuffix('_Lid'), []).append(obj)
        if obj.name.endswith('_Lid'):
            obj.location = (-.37, 0, .56)
        obj.hide_render = True
    bpy.context.view_layer.update()
    for name, group in groups.items():
        points = [basis.transposed() @ (obj.matrix_world @ v.co) for obj in group for v in obj.data.vertices]
        low, high = [Vector(op(p[i] for p in points) for i in range(3)) for op in (min, max)]
        camera.location = basis @ ((low + high) / 2 + Vector((0, 0, 300)))
        camera.data.ortho_scale = max(high.x - low.x, (high.y - low.y) * 9 / 7) * 1.1
        for obj in group:
            obj.hide_render = False
        scene.render.filepath = str(Path(target) / (name + '.png'))
        bpy.ops.render.render(write_still=True)
        for obj in group:
            obj.hide_render = True


if __name__ == '__main__':
    options = dict(arg.removeprefix('--').split('=', 1) for arg in sys.argv if arg.startswith('--') and '=' in arg)
    bpy.ops.wm.read_factory_settings(use_empty=True)
    chosen = options.get('only', '').split(',') if 'only' in options else [build.__name__ for build in ALL]
    one_material = 'preview' not in options
    built = []
    for build in ALL:
        if build.__name__ in chosen:
            result = build()
            built += result if isinstance(result, list) else [result]
    if 'preview' in options:
        preview(built, options['preview'])
