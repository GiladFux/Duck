"""Floors, walls, landmarks and moving pieces of the five boss arenas.

  blender -b --factory-startup --python-exit-code 1 --python Tools/blender/build_arenas.py -- [name without SM_Arena_ ...]
Metres, in the axes of the engine: +X is the exit, +Y the right hand of a hero who comes in. Zero is the floor of the arena.
Colours come from arena_palette.py, one material for all. Slots: Paint is solid, Soft is walked through, Cloth moves in the wind.
Import with Tools/unreal/import_arenas.py.
"""
import math
import random
import sys
from pathlib import Path

import bmesh
import bpy
from mathutils import Euler, Matrix, Vector

sys.path.insert(0, str(Path(__file__).resolve().parent))
from arena_palette import PALETTE, ROOM  # noqa: E402
from build_campaign_biome_assets import OUT_DIR, TAU  # noqa: E402
from build_place_props import Prop  # noqa: E402

sin, cos, pi = math.sin, math.cos, math.pi
NAMES = list(PALETTE)
SLOTS = ("Paint", "Soft", "Cloth", "Leaves", "Ice", "Dial")
RADIUS = 57.6


class Arena(Prop):
    """Every solid gets a tone of its own and grows from dark feet to a bright head. Steep edges between faces catch light."""

    def __init__(self, name, seed=1):
        super().__init__("SM_Arena_" + name, NAMES, seed)
        self.tone = self.bm.faces.layers.float.new("tone")
        self.kind = self.bm.faces.layers.int.new("kind")
        self.slot = 0
        self.spread = .07
        self.fade = (0., 0., 1.)		# from height, to height, brightness of the feet

    def _finish_solid(self, faces, mat_idx):
        super()._finish_solid(faces, mat_idx)
        tone = 1. + self.u(-self.spread, self.spread)
        for f in faces:
            f[self.tone] = tone
            f[self.kind] = self.slot
        return faces

    def bright(self, faces, by):
        for f in faces:
            f[self.tone] *= by
        return faces

    def flat(self, points, mat, up=True):
        """One open face"""
        f = self.bm.faces.new([self.bm.verts.new(p) for p in points])
        f.material_index = self._slot(mat)
        f[self.tone] = 1. + self.u(-self.spread, self.spread)
        f[self.kind] = self.slot
        f.normal_update()
        if (f.normal.z < 0) == up:
            f.normal_flip()
        return f

    def slab(self, columns, half, mat, place=None):
        """A wall from columns (x, low, high): arches, gables and broken tops. half is half its thickness."""
        place = place or (lambda p: p)
        rings = [[place(Vector(p)) for p in ((x, -half, low), (x, half, low), (x, half, high), (x, -half, high))] for x, low, high in columns]
        return self.loft(rings, "M_" + mat)

    def tile(self, points, mat, gap=.05, bevel=.07, depth=.05, top=0.):
        """A flagstone: flat top, chamfered edge down into the joint. points run round a convex outline."""
        points = [Vector((p[0], p[1], 0)) for p in points]
        middle = sum(points, Vector()) / len(points)

        def inset(by):
            out, n = [], len(points)
            for i, p in enumerate(points):
                a, b = (p - points[i - 1]), (points[(i + 1) % n] - p)
                if a.length < 1e-4 or b.length < 1e-4:
                    out.append(p.copy())
                    continue
                na, nb = Vector((-a.y, a.x, 0)).normalized(), Vector((-b.y, b.x, 0)).normalized()
                if na.dot(middle - p) < 0:
                    na, nb = -na, -nb
                m = (na + nb).normalized()
                out.append(p + m * min(by / max(.35, m.dot(na)), (middle - p).length * .8))
            return out
        outer = [self.bm.verts.new((p.x, p.y, top - depth)) for p in inset(gap)]
        inner = [self.bm.verts.new((p.x, p.y, top)) for p in inset(gap + bevel)]
        faces = [self.bm.faces.new(inner)]
        faces += [self.bm.faces.new((outer[i], outer[(i + 1) % len(outer)], inner[(i + 1) % len(inner)], inner[i])) for i in range(len(outer))]
        self._finish_solid(faces, self._slot(mat))
        for f in faces:
            f.normal_update()
            if f.normal.z < 0:
                f.normal_flip()
        self.bright(faces[1:], 1.22)
        return faces

    def export(self):
        bm, palette = self.bm, ROOM
        bmesh.ops.triangulate(bm, faces=[f for f in bm.faces if len(f.verts) > 4])
        uv = bm.loops.layers.uv.new("UVMap")
        low, high, feet = self.fade
        used = sorted({f[self.kind] for f in bm.faces})
        for f in bm.faces:
            f.smooth = False
            f.normal_update()
            index = (f.material_index + .5) / palette
            for loop in f.loops:
                tone = f[self.tone]
                if high > low:
                    tone *= feet + (1 - feet) * min(1., max(0., (loop.vert.co.z - low) / (high - low)))
                tone *= 1. + .06 * f.normal.z
                loop[uv].uv = (index, 1. - min(.99, tone * .5))
            f.material_index = used.index(f[self.kind])
        # The importer mirrors Y, so mirror it here as well
        for v in bm.verts:
            v.co.y = -v.co.y
        bmesh.ops.reverse_faces(bm, faces=list(bm.faces))
        bpy.ops.wm.read_factory_settings(use_empty=True)
        mesh = bpy.data.meshes.new(self.name)
        bm.to_mesh(mesh)
        for kind in used:
            mesh.materials.append(bpy.data.materials.new(SLOTS[kind]))
        obj = bpy.data.objects.new(self.name, mesh)
        bpy.context.scene.collection.objects.link(obj)
        bpy.context.view_layer.objects.active = obj
        obj.select_set(True)
        bpy.ops.export_scene.gltf(filepath=str(OUT_DIR / f"{self.name}.glb"), export_format="GLB", use_selection=True, export_yup=True, export_normals=True, export_apply=True)
        print(f"ARENA MESH {self.name} {sum(len(p.vertices) - 2 for p in mesh.polygons)} triangles {[SLOTS[k] for k in used]}")
        bm.free()


def clip(points, radius=RADIUS, sides=96):
    """What is left of a convex outline inside a circle"""
    for k in range(sides):
        a = TAU * (k + .5) / sides
        n, limit = Vector((cos(a), sin(a))), radius
        out = []
        for i, p in enumerate(points):
            q = points[(i + 1) % len(points)]
            dp, dq = n.dot(Vector(p[:2])) - limit, n.dot(Vector(q[:2])) - limit
            if dp <= 0:
                out.append(p)
            if (dp < 0 < dq) or (dq < 0 < dp):
                t = dp / (dp - dq)
                out.append((p[0] + (q[0] - p[0]) * t, p[1] + (q[1] - p[1]) * t))
        points = out
        if len(points) < 3:
            return []
    return points


def area(points):
    return abs(sum(p[0] * q[1] - q[0] * p[1] for p, q in zip(points, points[1:] + points[:1]))) / 2


def disc(p, radius, z, mat, sides=64, slot=0):
    p.slot = slot
    p.flat([(cos(TAU * k / sides) * radius, sin(TAU * k / sides) * radius, z) for k in range(sides)], mat)
    p.slot = 0


def arc(start, end, steps):
    return [start + (end - start) * i / steps for i in range(steps + 1)]


# ---------------------------------------------------------------------------- 5 The hall of the crow king

CAGE = Vector((47.1, 0., 8.6))


def hall_floor():
    """Flagstones that run out from under the cage like the rays of its light."""
    p = Arena("HallFloor", 5)
    p.spread = .045
    disc(p, RADIUS + .6, -.05, "HallGrout", 96)
    edges = [7.2, 9.6, 12.6, 16.2, 20.4, 25.2, 30.6, 36.6, 43., 49.6, 56.4, 63.4, 70.6, 78., 85.6, 93.4, 101.4, 109.]
    rays = 32
    for ring in range(len(edges) - 1):
        r0, r1 = edges[ring], edges[ring + 1]
        parts = 1 if r0 < 12 else 2 if r0 < 36 else 4
        for ray in range(rays):
            for part in range(parts):
                a0, a1 = TAU * (ray + part / parts) / rays, TAU * (ray + (part + 1) / parts) / rays
                inner = [(CAGE.x + cos(a) * r0, sin(a) * r0) for a in arc(a0, a1, 1)]
                outer = [(CAGE.x + cos(a) * r1, sin(a) * r1) for a in arc(a1, a0, 1)]
                shape = clip(inner + outer)
                if len(shape) < 3 or area(shape) < 1.:
                    continue
                # The light grows weaker on its way through the hall
                lit = ray % 2 == 0
                faces = p.tile(shape, "HallLight" if lit else "HallPale")
                p.bright(faces, 1.12 - .0035 * r0 if lit else 1. - .001 * r0)
    # Two thin golden bands, one round the place under the cage and one round the middle of the fight
    for centre, radius, width, count in ((CAGE.x, 7., .34, 48), (0., 13., .26, 72)):
        for k in range(count):
            a0, a1 = TAU * k / count, TAU * (k + 1) / count
            p.flat([(centre + cos(a) * r, sin(a) * r, .012) for a, r in ((a0, radius), (a1, radius), (a1, radius + width), (a0, radius + width))], "Gold")
    crow_crest(p)
    carpet(p)
    # A worn kerb at the rim and the rock below it
    for k in range(72):
        a = TAU * (k + .5) / 72
        if p.rng.random() < .12:
            continue
        p.stone(polar3(a, 58.5, .18), (1.5, 4.9, p.u(.9, 1.5)), "HallStone", rot=(0, 0, a), bevel=.14)
    rings = [[polar3(TAU * k / 48, r, z) for k in range(48)] for r, z in ((59.4, -.1), (58.8, -3.), (53., -9.), (55., -16.))]
    p.loft(rings, "M_HallDark", cap_start=False, cap_end=False)
    p.export()


def crow_crest(p):
    """The crest of the king in the middle of the fight: a crow with open wings under a crown, laid in gold"""
    def leaf(a, b, width, mat="GoldDark"):
        a, b = Vector((*a, .013)), Vector((*b, .013))
        side = (b - a).cross(Vector((0, 0, 1))).normalized() * width
        p.flat([a - side * .35, a.lerp(b, .6) - side, b, a.lerp(b, .6) + side, a + side * .35], mat)
    for s in (-1, 1):
        for k in range(8):
            a = math.radians(14 + 15 * k)
            root = (1.2 - .5 * k, s * (1.5 + .35 * k))
            leaf(root, (root[0] + cos(a) * (10.2 - .75 * k), s * (abs(root[1]) + sin(a) * (9.4 - .5 * k))), .62 - .03 * k, "GoldDark")
        leaf((3.2, s * .9), (6.6, s * 2.1), .42, "Gold")
        leaf((-3.4, s * .6), (-9.6, s * 2.3), .6)
    leaf((-3.2, 0), (-11., 0), .7, "Gold")
    leaf((-4.2, 0), (3.2, 0), .9, "CrowBlack")
    leaf((2.6, 0), (6.4, 0), .85, "CrowBlack")
    leaf((3.4, 0), (8.2, 0), .5, "Gold")


def carpet(p):
    """From the way in to the steps of the throne, worn and torn, with a break round the crest"""
    for start, end in ((-34., -14.), (14., 33.6)):
        steps = 10
        for k in range(steps):
            x0, x1 = (start + (end - start) * t / steps for t in (k, k + 1))
            worn = p.u(-.12, .12)
            for y0, y1, mat in ((-3.1, 3.1, "Carpet" if k % 2 else "CarpetDark"), (-3.55, -3.1, "Gold"), (3.1, 3.55, "Gold")):
                p.flat([(x0, y0 + worn, .016), (x1, y0 + worn, .016), (x1, y1 + worn, .016), (x0, y1 + worn, .016)], mat)
        for k in range(9):
            y = -3.2 + .8 * k
            edge, way = (start, -1) if start < 0 else (end, 1)
            p.flat([(edge, y - .3, .016), (edge, y + .3, .016), (edge + way * p.u(.5, 1.5), y, .016)], "GoldDark")


def polar3(a, r, z=0.):
    return Vector((cos(a) * r, sin(a) * r, z))


def window_wall(name, seed, broken):
    """One bay: two buttresses and a pointed window between them, open to the sky. Its foot is at the rim, +X looks into the hall."""
    p = Arena(name, seed)
    p.fade = (0., 20., .62)
    half, high = 10.9, 21.

    def place(v):
        return Vector((v.y, v.x, v.z))
    # The pointed head of the window is two arcs that meet
    def arch(x):
        x = abs(x)
        return 10. + math.sqrt(max(0., 13.2 ** 2 - (x + 13.2 - 7.) ** 2)) * .98

    def crown(x):
        if not broken:
            return high + (1.2 if abs(x) < 1.6 else 0.)
        return 19.5 - 9. * max(0., min(1., (x + 2.) / 6.)) + 1.1 * sin(x * 2.3) if x < 5 else 11. + 1.3 * sin(x * 3.1)
    xs = [-10.4, -8.6, -7.001]
    p.slab([(x, -1., crown(x)) for x in xs], .9, "HallStone", place)
    p.slab([(-x, -1., crown(-x)) for x in reversed(xs)], .9, "HallStone", place)
    span = [-7 + i for i in range(15)]
    if broken:
        left = [x for x in span if x <= 1]
        p.slab([(x, arch(x), max(arch(x) + .5, crown(x))) for x in left], .9, "HallStone", place)
    else:
        p.slab([(x, arch(x), crown(x)) for x in span], .9, "HallStone", place)
    p.slab([(x, -1., 2.6) for x in span[::7]], 1., "HallStone", place)
    p.stone((.25, 0, 2.75), (2.9, 14.4, .5), "HallTrim", bevel=.1)
    # A light frame follows the arch, a shaft stands in the middle
    frame = [x for x in span if not broken or x <= 1]
    for a, b in zip(frame, frame[1:]):
        pa, pb = Vector((.85, a, arch(a))), Vector((.85, b, arch(b)))
        p.tube([pa, pb], [.34, .34], 5, "M_HallTrim")
    for s in (-1, 1):
        if broken and s > 0:
            continue
        p.stone((.85, s * 7.05, 6.3), (.7, .7, 7.6), "HallTrim", bevel=.1)
    if not broken:
        p.stone((0, 0, 8.), (.8, .7, 10.6), "HallTrim", bevel=.1)
        # A crow's eye of glass
        for k in range(8):
            a0, a1 = TAU * k / 8, TAU * (k + 1) / 8
            p.tube([(0, cos(a0) * 2.1, 15.4 + sin(a0) * 2.1), (0, cos(a1) * 2.1, 15.4 + sin(a1) * 2.1)], [.3, .3], 5, "M_HallTrim")
        p.hull([(x, cos(TAU * k / 8) * 1.9, 15.4 + sin(TAU * k / 8) * 1.9) for k in range(8) for x in (-.12, .12)], "Violet")
    # Buttresses that step back as they rise, with a little roof on top
    for s in (-1, 1):
        tall = high + 3.5 if not (broken and s > 0) else 9.5
        y = s * 10.4
        p.stone((.4, y, 2.5), (4.6, 2.9, 7.), "HallDark", bevel=.2)
        p.stone((.2, y, (6. + tall) / 2), (3.2, 2.2, tall - 6.), "HallStone", bevel=.18)
        p.stone((.3, y, 6.2), (4.9, 3.1, .6), "HallTrim", bevel=.12)
        if tall > 12:
            p.stone((.2, y, tall), (3.7, 2.7, .6), "HallTrim", bevel=.12)
            p.hull([(.2 + dx, y + dy, tall + .3) for dx in (-1.5, 1.5) for dy in (-1.1, 1.1)] + [(.2, y, tall + 5.2)], "HallDark")
            p.rock((.2, y, tall + 5.3), (.42, .42, .6), "Gold", count=9)
    p.export()


def feather(p, root, tip, width, thick, normal, mat, edge=None, bend=0., quill=None):
    """A giant blunt feather: widest past the middle, with a ridge along its quill."""
    root, tip, normal = Vector(root), Vector(tip), Vector(normal).normalized()
    along = tip - root
    side = along.cross(normal).normalized()
    rings = []
    for t, w in ((0., .42), (.18, .8), (.45, 1.), (.72, .98), (.9, .66), (1., .12)):
        c = root + along * t + normal * bend * sin(pi * t)
        rings.append([c - side * width * w * .5, c + normal * thick, c + side * width * w * .5, c - normal * thick * .6])
    faces = p.loft(rings, "M_" + mat)
    if edge:
        # One half of the vane is lighter, which draws the feather from afar
        for f in faces:
            f.normal_update()
            if (f.calc_center_median() - root).dot(side) > 0 and f.normal.dot(normal) > .1:
                f.material_index = p._slot(edge)
    if quill:
        p.tube([root + normal * thick, root + along * .5 + normal * (bend + thick), root + along * .86 + normal * (bend * .6 + thick * .8)], [width * .05, width * .04, width * .02], 4, "M_" + quill)
    return faces


def crow_colossus():
    """The stone crow that stands behind the throne and holds the cage of the egg in its beak."""
    p = Arena("Crow", 7)
    p.fade = (-2., 24., .6)
    # Breast, shoulders, neck: a few broad lofts, bent forward over the hall
    sides = 10

    def ring(c, rx, ry, tilt=0.):
        out = []
        for k in range(sides):
            a = TAU * (k + .5) / sides
            v = Vector((cos(a) * rx, sin(a) * ry, 0))
            v.rotate(Euler((0, tilt, 0)))
            out.append(Vector(c) + v)
        return out
    p.loft([ring((66, 0, -4), 6., 9.), ring((65.5, 0, 4), 7.4, 11.), ring((64.5, 0, 12), 8.2, 12.5, -.1), ring((63.5, 0, 19), 7., 11., -.25),
            ring((63., 0, 25.), 5.8, 8., -.4), ring((62.6, 0, 31.), 5., 6.4, -.5)], "M_CrowBlack")
    # Breast feathers in rows, each row over the one below
    for row, (z, x, ry, count) in enumerate(((5.5, 58.2, 9.4, 7), (10., 56.9, 10.6, 8), (14.6, 56.4, 10.2, 7), (19., 56.8, 8.6, 6), (23.4, 57.6, 7., 5), (27.4, 58.2, 5.4, 4))):
        for k in range(count):
            y = ry * (2 * (k + .5) / count - 1)
            back = 5.2 * (y / (ry + 2.)) ** 2
            feather(p, (x + back + .9, y * .93, z + 2.6), (x + back - .5, y, z - 3.6), 3.4, .55, (-1, y * .05, .12), "CrowBlack", "CrowSheen" if (k + row) % 3 else "CrowEdge")
    # The head looks down into the hall
    # It is far too big for the body: that is what makes a crow of it
    big = 1.62
    head = Vector((CAGE.x + 10.5 * big, 0, 37.))
    p.loft([[head + big * Vector(v) for v in ring_] for ring_ in (
        [(3.6, 2.2, 1.4), (3.6, -2.2, 1.4), (3.2, -3.3, -1.2), (3., 0, -3.2), (3.2, 3.3, -1.2)],
        [(.4, 2.9, 3.1), (.4, -2.9, 3.1), (.2, -4.1, -.2), (0, 0, -3.9), (.2, 4.1, -.2)],
        [(-2.6, 2.5, 2.3), (-2.6, -2.5, 2.3), (-3., -3.3, -.6), (-3., 0, -3.6), (-3., 3.3, -.6)],
        [(-4.4, 1.5, .9), (-4.4, -1.5, .9), (-4.6, -1.9, -1.1), (-4.6, 0, -2.8), (-4.6, 1.9, -1.1)])], "M_CrowBlack")
    # A heavy beak with a hook, slightly open, chain in its tip
    upper = [(-4., 1.7, 1.1), (-7.6, 1.35, .2), (-9.6, .95, -1.7), (-10.5, .3, -4.4)]
    p.loft([[head + big * Vector(v) for v in ((x, -w, z - .55), (x - .1, 0, z + w * .75), (x, w, z - .55), (x + .5, 0, z - w * 1.1 - .4))] for x, w, z in upper], "M_GoldDark")
    lower = [(-3.8, 1.4, -2.1), (-6.8, 1., -3.), (-8.7, .4, -4.1)]
    p.loft([[head + big * Vector(v) for v in ((x, -w, z), (x, 0, z + .3), (x, w, z), (x + .3, 0, z - w * .9))] for x, w, z in lower], "M_GoldDark")
    for s in (-1, 1):
        # Brow and eye: the brow makes it grim
        p.hull([head + big * Vector(v) for v in ((-4.5, s * 1.3, .9), (-1., s * 4., 2.1), (.9, s * 4.2, 1.2), (-3.9, s * 2.5, .1), (-1.4, s * 3.4, 2.9), (-3.4, s * 1.8, 2.))], "CrowSheen")
        p.rock(head + big * Vector((-2.9, s * 3.05, -.1)), (1.7, 1.1, 1.2), "Amber", count=10, rot=(0, .25, s * -.5))
    # Crown
    for k in range(9):
        a = TAU * k / 9 + pi
        base = head + big * Vector((.4 + cos(a) * 2.7, sin(a) * 2.7, 2.7))
        top = base + Vector((cos(a) * 1.9, sin(a) * 1.9, 9. if k % 2 == 0 else 5.4))
        side = Vector((-sin(a), cos(a), 0))
        out = Vector((cos(a), sin(a), 0))
        p.hull([base - side * 1.6, base + side * 1.6, base + out * .7 + Vector((0, 0, 1.2)), base - out * .5, top], "Gold")
    for k in range(12):
        a0, a1 = TAU * k / 12, TAU * (k + 1) / 12
        p.tube([head + big * Vector((.4 + cos(a) * 2.8, sin(a) * 2.8, 2.7)) for a in (a0, a1)], [.8, .8], 5, "M_Gold")
    # Chain from the beak down to the cage
    tip = head + big * Vector((-10.5, 0, -4.9))
    links = 9
    for k in range(links):
        z = tip.z + (13.4 - tip.z) * (k + .5) / links
        tall = (tip.z - 13.4) / links * .62
        spin = pi / 2 * (k % 2)
        points = [Vector((CAGE.x + cos(t) * .75 * cos(spin), cos(t) * .75 * sin(spin), z + sin(t) * tall)) for t in [TAU * i / 8 for i in range(8)]]
        p.tube(points, [.24] * 8, 5, "M_Gold", loop=True)
    # Talons close on the steps of the throne
    for s in (-1, 1):
        for toe, way in enumerate((-.5, 0., .5)):
            a = pi + way
            root = Vector((59.5, s * 6.2, 3.4))
            mid = root + Vector((cos(a) * 2.6, sin(a) * 2.6, -.2))
            end = root + Vector((cos(a) * 4.5, sin(a) * 4.5, -2.9))
            p.tube([root, mid, end], [1.25, .95, .6], 6, "M_GoldDark")
            p.tube([end, end + Vector((cos(a) * 1.1, sin(a) * 1.1, -1.5))], [.6, .08], 6, "M_CrowBlack")
        p.tube([(62, s * 6.2, 9.), (60.4, s * 6.2, 3.2)], [2.3, 1.5], 8, "M_CrowBlack")
    p.export()


def crow_wing():
    """One wing, spread round the end of the hall like a curtain. The engine mirrors it for the other side."""
    p = Arena("CrowWing", 8)
    p.fade = (-4., 30., .55)
    count = 13
    bone = []
    for k in range(count + 1):
        t = k / count
        a = math.radians(9. + 56. * t)
        bone.append(polar3(a, 66. - 1.5 * sin(pi * t), 22. + 13. * sin(pi * min(1., t * 1.25)) ** .8 * (1 - .15 * t) - 6. * t))
    for k in range(count):
        t = (k + .5) / count
        root = bone[k].lerp(bone[k + 1], .5)
        a = math.atan2(root.y, root.x) + .035 + .05 * t
        inward = Vector((-cos(a), -sin(a), 0))
        # Long feathers hang free with their round tips above the floor, then come two shorter rows
        low = (1.2 if k % 2 else 2.6) + 13. * t ** 2
        twist = Vector((-cos(a + .22), -sin(a + .22), 0))
        feather(p, root + inward * .2, polar3(a + .03 * t, 64.5, low), 6.1 - 1.2 * t, .7, twist, "CrowBlack", "CrowSheen", bend=.9, quill="CrowEdge")
        for row, (drop, out, width) in enumerate(((.50, 1.2, 5.2), (.74, 2.1, 4.6))):
            # Thin plates that overlap like tiles, each tip lifted a little
            tip = polar3(a + .012 * (k % 2), 64.5, low + (root.z - low) * drop) + inward * (out + .9)
            feather(p, root + inward * out, tip, width - 1.2 * t, .45, twist, "CrowBlack" if row == 0 else "CrowSheen", "CrowSheen" if row == 0 else "CrowEdge", bend=.3)
    p.tube([b + Vector((-cos(math.atan2(b.y, b.x)), -sin(math.atan2(b.y, b.x)), 0)) * 1.3 for b in bone], [2.6] + [2.2 - 1.3 * k / count for k in range(count)], 7, "M_CrowBlack")
    # Golden rings on the arm
    for k in (3, 6, 9):
        b, d = bone[k], (bone[k + 1] - bone[k - 1]).normalized()
        b = b + Vector((-cos(math.atan2(b.y, b.x)), -sin(math.atan2(b.y, b.x)), 0)) * 1.3
        p.tube([b - d * .5, b + d * .5], [2.7 - .1 * k] * 2, 8, "M_Gold")
    p.export()


def hall_steps():
    """Three broad steps up to the place under the cage"""
    p = Arena("HallSteps", 9)
    p.spread = .03
    for i, (r, z) in enumerate(((11.6, .38), (10., .76), (8.4, 1.14))):
        shape = [(CAGE.x + 1.5 + cos(a) * r, sin(a) * r * 1.25) for a in arc(pi / 2 + .12, 3 * pi / 2 - .12, 14)] + [(57., -r * 1.25), (57., r * 1.25)]
        low = [Vector((x, y, z - .6)) for x, y in shape]
        top = [Vector((x, y, z)) for x, y in shape]
        edge = [Vector((CAGE.x + 1.5 + (v.x - CAGE.x - 1.5) * .985, v.y * .985, v.z)) for v in top]
        lip = [v - Vector((0, 0, .07)) for v in top]
        p.loft([low, lip, edge], "M_" + ("HallTrim" if i < 2 else "HallPale"))
    for k in range(18):
        a = TAU * k / 18
        b = TAU * (k + 1) / 18
        p.flat([(CAGE.x + cos(t) * r, sin(t) * r, 1.152) for t, r in ((a, 4.3), (b, 4.3), (b, 4.75), (a, 4.75))], "Gold")
    p.export()


def throne():
    """The seat of the king, under the cage. Blades fan out behind it and round the cage, so that the egg burns above his head.
    He looks along -X. Seat 3.25 m, foot of the seat 2 m (UDuckCrowBody sits by these numbers)."""
    p = Arena("Throne", 41)
    p.fade = (0., 9., .7)
    for x, wide, deep, low, top in ((-.5, 10.6, 8.6, .9, 1.44), (0., 8.8, 7.2, 1.3, 1.72), (.4, 7.4, 6., 1.6, 2.)):
        p.stone((x, 0, (low + top) / 2), (deep, wide, top - low), "HallDark", top="HallTrim", wear=.01, bevel=.08)
        p.stone((x - deep / 2 - .02, 0, top - .12), (.12, wide * .97, .1), "Gold", wear=0., bevel=.02)
    # Seat with a cushion, arms that end in the heads of crows
    p.stone((1.1, 0, 2.6), (2.5, 3.5, 1.2), "CrowBlack", wear=.01, bevel=.1)
    p.stone((-.13, 0, 2.5), (.14, 2.6, .6), "GoldDark", wear=0., bevel=.04)
    p.stone((1., 0, 3.2), (2.2, 3., .22), "Carpet", wear=.02, bevel=.1)
    for s in (-1, 1):
        p.stone((1.1, s * 1.95, 3.1), (2.5, .6, 1.9), "CrowBlack", wear=.01, bevel=.1)
        p.stone((.9, s * 1.95, 4.12), (2.9, .76, .24), "GoldDark", wear=0., bevel=.08)
        p.hull([(-.5, s * 1.95 + y, 4.1 + z) for y in (-.42, .42) for z in (-.3, .42)] + [(-1.2, s * 1.95 + y, 4.1 + z) for y in (-.3, .3) for z in (-.3, .3)], "CrowBlack")
        p.hull([(-1.1, s * 1.95 + y, 4.1 + z) for y in (-.26, .26) for z in (-.22, .2)] + [(-2.1, s * 1.95, 3.6), (-1.8, s * 1.95, 4.05)], "Gold")
        for side in (-1, 1):
            p.rock((-.95, s * 1.95 + side * .36, 4.24), (.16, .08, .12), "Blood", count=8, rot=(0, 0, 0))
        # Claws clutch the steps
        for k in range(3):
            y = s * (2.7 + .62 * k)
            p.tube([(-.4 - .3 * k, y, 2.5), (-2.3 - .2 * k, y + s * .15, 2.55), (-3.3 - .25 * k, y + s * .2, 1.9), (-3.7 - .25 * k, y + s * .2, 1.35)], [.5, .42, .32, .05], 6, "M_GoldDark")
    # Back: a slab with a burning crest
    p.slab([(-1.75, 2., 5.2), (-1.2, 2., 6.1), (0., 2., 6.5), (1.2, 2., 6.1), (1.75, 2., 5.2)], .3, "HallDark", lambda v: Vector((2.5 + v.y, v.x, v.z)))
    for s in (-1, 1):
        p.tube([(2.15, s * 1.72, 3.2), (2.15, s * 1.72, 5.2), (2.15, s * 1.18, 6.1), (2.15, 0, 6.5)], [.13] * 4, 5, "M_Gold")
        for k in range(3):
            p.hull([(2.14, s * .25, 4.1 + .28 * k), (2.14, s * .4, 4.3 + .3 * k), (2.14, s * (1.35 - .1 * k), 4.75 + .42 * k), (2.06, s * .6, 4.4 + .32 * k)], "Blood")
    # Blades: short under the cage, long beside it
    count = 21
    for k in range(count):
        t = 2. * k / (count - 1) - 1.
        a = math.radians(96. * t)
        away = min(1., abs(t) / .42)
        length = (3.1 + 7.4 * away ** 1.5) * (1. - .42 * max(0., abs(t) - .5) * 2.) * (1. if k % 2 else .86)
        root = Vector((2.7 + .2 * (k % 2), 1.5 * sin(a), 3.6 + 1.1 * cos(a)))
        tip = root + Vector((.9 + .5 * (k % 2), sin(a) * length, cos(a) * length))
        feather(p, root, tip, 1.15 if k % 2 else .95, .17, (-1, 0, .1), "CrowBlack" if k % 2 else "CrowSheen", "CrowEdge" if k % 2 else "GoldDark", quill="Gold" if k % 2 else None)
    for s in (-1, 1):
        # Two great horns on the outside
        p.tube([(2.6, s * 2.2, 2.2), (2.5, s * 5.2, 3.2), (2.1, s * 7., 6.), (1.6, s * 6.9, 9.3), (1., s * 5.9, 11.6)], [.85, .75, .58, .34, .03], 7, "M_CrowBlack")
        for x, y, z, r in ((2.5, 5.2, 3.2, .82), (2.1, 7., 6., .66), (1.6, 6.9, 9.3, .42)):
            p.tube([(x, s * y - .1 * s, z - .16), (x, s * y + .05 * s, z + .2)], [r, r], 7, "M_Gold")
        # Candles on the steps
        for k in range(7):
            x, y = p.u(-3.9, -1.6), s * p.u(3.9, 5.1)
            tall = p.u(.25, .8)
            p.prism((x, y, 1.44 + tall / 2), .11, .1, tall, 6, "M_Cloud", bevel=.02)
            p.rock((x, y, 1.44 + tall + .14), (.06, .06, .16), "Flame", count=8, rot=(0, 0, 0))
    p.export()


def crow_guard():
    """A crow of black stone that bows over the hall from its column. It looks along +X."""
    p = Arena("CrowGuard", 42)
    p.fade = (0., 15., .55)
    p.prism((0, 0, .1), 2.1, 1.95, .5, 8, "M_HallTrim", phase=pi / 8, bevel=.1)
    p.prism((0, 0, 4.2), 1.6, 1.25, 7.2, 8, "M_HallDark", phase=pi / 8, bevel=.1)
    # Filled, so that nobody finds room to stand inside
    for r in (1.2, .8, .4):
        p.prism((0, 0, 4.15), r, r, 7.7, 8, "M_HallDark", phase=pi / 8, bevel=0)
    for z, r in ((1.3, 1.75), (7.2, 1.45)):
        p.prism((0, 0, z), r, r, .36, 8, "M_GoldDark", phase=pi / 8, bevel=.07)
    p.prism((0, 0, 8.), 1.7, 2.1, .7, 8, "M_HallTrim", phase=pi / 8, bevel=.1)
    for k in range(4):
        p.stone(polar3(TAU * k / 4, 1.42, 4.2), (.16, .3, 3.4), "Violet", rot=(0, 0, TAU * k / 4), wear=0., bevel=.04)

    def ring(x, z, rx, ry, tilt):
        out = []
        for k in range(8):
            a = TAU * (k + .5) / 8
            v = Vector((cos(a) * rx, sin(a) * ry, 0))
            v.rotate(Euler((0, tilt, 0)))
            out.append(Vector((x, 0, z)) + v)
        return out
    p.loft([ring(-.3, 8.3, .9, 1., 0.), ring(-.2, 9.6, 1.5, 1.7, .2), ring(.3, 11.2, 1.5, 1.75, .5), ring(1.3, 12.5, 1., 1.2, .9), ring(2.3, 13., .7, .8, 1.3)], "M_CrowBlack")
    head = Vector((2.9, 0, 12.9))
    p.hull([head + Vector(v) for v in ((-1., .7, .7), (-1., -.7, .7), (.5, .6, .7), (.5, -.6, .7), (-.9, .85, -.3), (-.9, -.85, -.3), (.7, .55, -.4), (.7, -.55, -.4), (-.4, 0, -.9))], "CrowBlack")
    p.loft([[head + Vector(v) for v in ((x, -w, z), (x, 0, z + w), (x, w, z), (x, 0, z - w))] for x, w, z in ((.5, .5, 0.), (1.5, .36, -.35), (2.2, .2, -1.2), (2.2, .02, -2.1))], "M_GoldDark")
    for s in (-1, 1):
        p.rock(head + Vector((.35, s * .62, .2)), (.34, .16, .17), "Blood", count=9, rot=(0, .35, 0))
        p.hull([head + Vector((x, s * y, z)) for x, y, z in ((.9, .2, .5), (-.5, .95, .95), (-.6, .7, .5), (.8, .6, .32), (.1, .6, .9))], "CrowSheen")
        for k in range(5):
            feather(p, (.5 - .35 * k, s * (1.35 + .1 * k), 12. - .3 * k), (-1. - .5 * k, s * (2.3 - .12 * k), 6.6 + .55 * k), 1.15, .16, (.1, s, .25), "CrowBlack" if k % 2 else "CrowSheen", "CrowEdge")
        for k in range(3):
            y = s * (.55 + .4 * k)
            p.tube([(.5, y, 8.7), (1.7, y, 8.65), (2.2, y, 8.1), (2.1, y, 7.6)], [.3, .24, .17, .03], 5, "M_GoldDark")
    for k in range(5):
        a = TAU * k / 5
        p.hull([head + Vector((-.3 + cos(a + d) * .55, sin(a + d) * .55, .7)) for d in (-.35, .35)] + [head + Vector((-.3 + cos(a) * .4, sin(a) * .4, .7)), head + Vector((-.4 + cos(a) * .9, sin(a) * .9, 2.))], "Gold")
    p.export()


def hall_brazier():
    """Three talons hold a bowl of fire, 3 m high"""
    p = Arena("HallBrazier", 43)
    p.prism((0, 0, .12), 1.1, 1., .36, 6, "M_HallDark", bevel=.06)
    for k in range(3):
        a = TAU * k / 3
        p.tube([polar3(a, .75, .2), polar3(a, .28, 1.2), polar3(a, .75, 2.1), polar3(a, 1.15, 2.8), polar3(a, .95, 3.5)], [.16, .15, .15, .12, .02], 5, "M_GoldDark")
    p.profile_turn((0, 0, 0), ((1.75, .15), (1.9, .55), (2.3, .9), (2.5, .92), (2.42, .75)), 9, "M_CrowBlack")
    for k in range(7):
        a = TAU * k / 7
        p.rock(polar3(a, .45, 2.5), (.3, .3, .26), "Blood", count=9)
    for k in range(5):
        a = TAU * k / 5
        p.hull([polar3(a, .5, 2.45), polar3(a + .9, .45, 2.5), polar3(a + .4, .1, 2.45), polar3(a + .5, .3, 3.1 + .35 * (k % 3))], "Flame")
    p.export()


def hall_pier():
    """Where the king perches: the stump of a great pillar, 7 m high, with a flat head"""
    p = Arena("HallPier", 10)
    p.fade = (0., 7., .68)
    p.prism((0, 0, .1), 3.3, 3.15, .56, 8, "M_HallTrim", phase=pi / 8, bevel=.1)
    p.prism((0, 0, .55), 2.7, 2.5, .6, 8, "M_HallDark", phase=pi / 8, bevel=.12)
    for k in range(8):
        a = TAU * k / 8
        p.prism((cos(a) * 1.35, sin(a) * 1.35, 3.2), .62, .55, 5., 6, "M_HallStone", phase=a, bevel=.06)
    p.prism((0, 0, 3.2), 1.55, 1.45, 5., 8, "M_HallDark", phase=pi / 8, bevel=.05)
    p.prism((0, 0, 3.4), 2.08, 2.08, .5, 8, "M_Gold", phase=pi / 8, bevel=.1)
    p.profile_turn((0, 0, 0), ((5.4, 1.9), (5.9, 2.15), (6.35, 2.75), (6.6, 2.85), (6.86, 2.85), (7., 2.7)), 8, "M_HallTrim", phase=pi / 8)
    for k in range(4):
        a = TAU * k / 4 + pi / 4
        # Slits of light on all sides, and claws that hold the head
        p.stone(polar3(a, 1.86, 4.6), (.2, .34, 1.3), "Violet", rot=(0, 0, a), bevel=.05)
        b = TAU * k / 4
        p.tube([polar3(b, 1.9, 4.9), polar3(b, 2.7, 5.7), polar3(b, 3.05, 6.5), polar3(b, 2.75, 7.)], [.3, .34, .28, .1], 5, "M_GoldDark")
    p.export()


def chandelier(fallen):
    """A crown of iron and candles. Fallen it is a heap that gives cover."""
    p = Arena("ChandelierFallen" if fallen else "Chandelier", 11)
    turn = Matrix.Rotation(.2 if fallen else 0., 3, "X")

    def at(v, squash=1.):
        v = turn @ Vector(v)
        return v + Vector((0, 0, .55)) if fallen else v
    count = 12
    for radius, z, r in ((2.5, 0., .2), (1.5, .9, .16)):
        points = [at((cos(TAU * k / count) * radius, sin(TAU * k / count) * radius, z)) for k in range(count)]
        p.tube(points, [r] * count, 6, "M_Gold", loop=True)
    for k in range(8):
        a = TAU * k / 8
        foot = at(polar3(a, 2.5, .1))
        p.hull([foot + Vector((-sin(a) * s * .5, cos(a) * s * .5, 0)) for s in (-1, 1)] + [foot + Vector((cos(a) * .22, sin(a) * .22, .2)), at(polar3(a, 2.8, 1.25))], "Gold")
        p.tube([at(polar3(a, 2.5, 0.)), at(polar3(a, 1.5, .9))], [.09, .09], 4, "M_GoldDark")
        if not fallen:
            c = at(polar3(a + pi / 8, 2.5, .15))
            p.prism(c + Vector((0, 0, .35)), .17, .15, .7, 6, "M_HallLight", bevel=0)
            p.hull([c + Vector((0, 0, .68)), c + Vector((0, 0, 1.35))] + [c + Vector((cos(t) * .16, sin(t) * .16, .9)) for t in (0, 2.1, 4.2)], "Amber")
    if fallen:
        # Its weight broke the floor: the heap is solid, nobody slips into the ring
        p.loft([[at(polar3(TAU * k / 10, r, z)) for k in range(10)] for r, z in ((2.35, -1.1), (2.3, .1), (1.5, .95), (.5, 1.5))], "M_HallDark")
        for k in range(9):
            a = TAU * k / 9 + .2
            p.stone(polar3(a, p.u(2.2, 2.9), .12), (p.u(.7, 1.2), p.u(.6, 1.), p.u(.4, .7)), "HallPale", rot=(p.u(-.3, .3), p.u(-.3, .3), a), bevel=.08)
        for k in range(5):
            a = TAU * k / 5 + .5
            c = at(polar3(a, 1.1, 1.2))
            p.hull([c, c + Vector((.1, 0, .75))] + [c + Vector((cos(t) * .2, sin(t) * .2, .25)) for t in (0, 2.1, 4.2)], "Amber")
    else:
        for k in range(4):
            a = TAU * k / 4
            p.tube([polar3(a, 1.5, .9), (0, 0, 4.2)], [.07, .07], 4, "M_GoldDark")
        p.rock((0, 0, 4.2), (.4, .4, .5), "Gold", count=9)
    p.export()


def hall_chain():
    p = Arena("HallChain", 12)
    for k in range(20):
        spin = pi / 2 * (k % 2)
        p.tube([(cos(t) * .2 * cos(spin), cos(t) * .2 * sin(spin), .45 + k * .8 + sin(t) * .52) for t in [TAU * i / 6 for i in range(6)]], [.07] * 6, 4, "M_GoldDark", loop=True)
    p.export()


def hall_rib():
    """Half of an arch that once carried the roof. Its foot stands on the wall, its end hangs over the hall (+X)."""
    p = Arena("HallRib", 13)
    p.fade = (16., 34., .7)
    points = [(0., 16.), (1.2, 21.), (5., 26.), (11., 30.2), (19., 33.2), (28., 35.2), (37., 36.4)]
    rings = []
    for i, (x, z) in enumerate(points):
        a, b = points[max(0, i - 1)], points[min(len(points) - 1, i + 1)]
        d = Vector((b[0] - a[0], 0, b[1] - a[1])).normalized()
        n = Vector((-d.z, 0, d.x))
        c, w, h = Vector((x, 0, z)), .95 - .03 * i, 1.5 - .09 * i
        rings.append([c + n * h + Vector((0, -w * .6, 0)), c + n * h + Vector((0, w * .6, 0)), c + Vector((0, w, 0)), c - n * h + Vector((0, w * .5, 0)), c - n * h + Vector((0, -w * .5, 0)), c + Vector((0, -w, 0))])
    p.loft(rings, "M_HallStone")
    for i in (1, 3, 5):
        x, z = points[i]
        p.rock((x, 0, z), (1.1, 1.25, 1.5), "HallTrim", count=12)
    p.rock((37.6, 0, 36.3), (1.2, .9, 1.1), "HallDark", count=12)
    p.export()


def hall_banner():
    """Hangs from its upper edge, 9 m long, a crow's foot in gold on plum"""
    p = Arena("HallBanner", 14)
    p.spread = 0.
    p.fade = (-9., 0., .7)
    p.tube([(0, -2., 0), (0, 2., 0)], [.14, .14], 6, "M_Gold")
    p.slot = 2
    rows, half = 12, 1.7
    def width(t):
        return half * (1. - .12 * t)
    grid = []
    for r in range(rows + 1):
        t = r / rows
        line = []
        for c in range(5):
            y = (c / 2 - 1)
            # The lower hem is cut into two points
            drop = -9. * t + (1.1 * (1 - abs(y)) if r == rows else 0.)
            line.append(Vector((0, y * width(t), drop)))
        grid.append(line)
    for r in range(rows):
        for c in range(4):
            p.flat([grid[r][c], grid[r][c + 1], grid[r + 1][c + 1], grid[r + 1][c]], "Plum" if 1 <= c <= 2 else "PlumDark")
    for a, b in (((0, -2.2), (0, -6.4)), ((0, -4.1), (-1., -5.9)), ((0, -4.1), (1., -5.9))):
        d = Vector((0, b[0] - a[0], b[1] - a[1])).normalized()
        n = Vector((0, -d.z, d.y)) * .17
        steps = 4
        for i in range(steps):
            q = [Vector((-.05, a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t)) for t in (i / steps, (i + 1) / steps)]
            p.flat([q[0] - n, q[0] + n, q[1] + n, q[1] - n], "Gold")
    p.slot = 0
    p.export()


def hall_spires():
    """Crooked towers of the spire far outside, with a few lit windows. One piece of the skyline, 60 m wide."""
    p = Arena("HallSpires", 15)
    p.fade = (-30., 45., .55)
    for x, y, r, h, lean in ((0, 0, 6.5, 46, .03), (4, 15, 4.6, 30, -.05), (-3, -14, 5.2, 36, .06), (9, 27, 3.4, 20, .04), (5, -27, 3.6, 24, -.04)):
        z0 = -34.
        rings = [(z0, 1.35), (h * .3, 1.), (h * .55, .86), (h * .56, 1.12), (h * .62, 1.12), (h * .63, .7)]
        p.loft([[Vector((x + cos(TAU * k / 7) * r * s, y + lean * (z - z0) * 6 * .3 + sin(TAU * k / 7) * r * s, z)) for k in range(7)] for z, s in rings], "M_SpireFar")
        c = Vector((x, y + lean * (h * .63 - z0) * 1.8, h * .62))
        p.hull([c + Vector((cos(TAU * k / 7) * r * .98, sin(TAU * k / 7) * r * .98, 0)) for k in range(7)] + [c + Vector((0, lean * 30, h * .62))], "HallDark")
        for k in range(4):
            a = pi + p.u(-.7, .7)
            z = p.u(0., h * .5)
            p.stone((x + cos(a) * r * 1.02, y + lean * (z - z0) * 1.8 + sin(a) * r * 1.02, z), (.5, .8, 1.9), "Amber", rot=(0, 0, a), bevel=0)
    p.export()


def cloud_sea():
    """Banks of cloud far below the hall. They hide that there is nothing under it and catch the colour of the sky."""
    p = Arena("CloudSea", 17)
    p.fade = (-34., -6., .6)
    for ring, (r, count, size, z) in enumerate(((96., 22, 15., -27.), (135., 24, 22., -25.), (190., 26, 30., -24.), (265., 26, 42., -24.))):
        for k in range(count):
            a = TAU * (k + .5 * (ring % 2) + p.u(-.2, .2)) / count
            s = size * p.u(.75, 1.25)
            c = polar3(a, r * p.u(.94, 1.06), z)
            p.rock(c, (s * .8, s * 1.25, s * p.u(.34, .55)), "Cloud", count=14, rot=(0, 0, a))
    p.slot = 0
    p.flat([(cos(TAU * k / 32) * 330, sin(TAU * k / 32) * 330, -29.) for k in range(32)], "CloudLow")
    p.export()


def storm_ring():
    """Radius 10 m, scaled by the engine. U runs round it, V up."""
    p = Arena("StormRing", 16)
    sides, rows = 72, ((0., 1.), (2., 1.), (6., 1.02), (12., 1.08), (22., 1.22))
    made = []
    for k in range(sides):
        for i in range(len(rows) - 1):
            a0, a1 = TAU * k / sides, TAU * (k + 1) / sides
            (z0, r0), (z1, r1) = rows[i], rows[i + 1]
            f = p.bm.faces.new([p.bm.verts.new((cos(a) * r * 10, sin(a) * r * 10, z)) for a, r, z in ((a0, r0, z0), (a0, r1, z1), (a1, r1, z1), (a1, r0, z0))])
            made.append((f, ((k / sides, z0 / 22), (k / sides, z1 / 22), ((k + 1) / sides, z1 / 22), ((k + 1) / sides, z0 / 22))))
    p.export_raw(made)


def export_raw(self, made):
    """For shells with a shader of their own: keeps the texture coordinates as they are"""
    bm = self.bm
    uv = bm.loops.layers.uv.new("UVMap")
    for f, coords in made:
        for loop, (u, v) in zip(f.loops, coords):
            loop[uv].uv = (u, 1 - v)
    for v in bm.verts:
        v.co.y = -v.co.y
    bpy.ops.wm.read_factory_settings(use_empty=True)
    mesh = bpy.data.meshes.new(self.name)
    bm.to_mesh(mesh)
    mesh.materials.append(bpy.data.materials.new("Shell"))
    for polygon in mesh.polygons:
        polygon.use_smooth = True
    obj = bpy.data.objects.new(self.name, mesh)
    bpy.context.scene.collection.objects.link(obj)
    bpy.context.view_layer.objects.active = obj
    obj.select_set(True)
    bpy.ops.export_scene.gltf(filepath=str(OUT_DIR / f"{self.name}.glb"), export_format="GLB", use_selection=True, export_yup=True, export_normals=True, export_apply=True)
    print(f"ARENA MESH {self.name} {len(mesh.polygons) * 2} triangles ['Shell']")
    bm.free()


# ---------------------------------------------------------------------------- 1 The garden of the shrine

def garden_floor():
    """Raked gravel in rings round a stone court, two paths, and moss down to the water."""
    p = Arena("GardenFloor", 31)
    p.spread = .035
    sides = 96
    disc(p, 50., -.07, "CourtGrout", 64)
    # The rake leaves a ridge and a furrow every metre and a half
    rings = [14.6 + .75 * i for i in range(46)]
    for i, (r0, r1) in enumerate(zip(rings, rings[1:])):
        z0, z1 = (-.06, 0.) if i % 2 == 0 else (0., -.06)
        for k in range(sides):
            a0, a1 = TAU * k / sides, TAU * (k + 1) / sides
            mid = (a0 + a1) / 2
            # Left out below the paths
            if abs(sin(mid)) * r1 < 2.6 or (abs(cos(mid)) * r1 < 1.6):
                continue
            p.flat([polar3(a0, r0, z0), polar3(a1, r0, z0), polar3(a1, r1, z1), polar3(a0, r1, z1)], "Gravel" if i % 2 == 0 else "GravelLow")
    # Paths of broad slabs
    def path(length, half, turn):
        x = 14.2
        while x < length:
            w = p.u(2.3, 3.2)
            cut = p.u(-.35, .35) * half
            for lo, hi in ((-half, cut), (cut, half)):
                q = [(x, lo), (x + w, lo), (x + w, hi), (x, hi)]
                p.tile([(cos(turn) * a - sin(turn) * b, sin(turn) * a + cos(turn) * b) for a, b in q], p.rng.choice(("CourtPale", "CourtLight", "CourtGrey")), gap=.07, bevel=.1)
            x += w
    for turn, half in ((0, 3.1), (pi, 3.1), (pi / 2, 2.1), (-pi / 2, 2.1)):
        path(49., half, turn)
    # The court in the middle
    for ring, (r0, r1, count) in enumerate(((3.2, 6.2, 12), (6.2, 9.4, 20), (9.4, 12.6, 28))):
        for k in range(count):
            a0, a1 = TAU * (k + .5 * (ring % 2)) / count, TAU * (k + 1 + .5 * (ring % 2)) / count
            p.tile([polar3(a, r0) for a in arc(a0, a1, 2)] + [polar3(a, r1) for a in arc(a1, a0, 2)], ("CourtLight", "CourtPale", "CourtLight")[ring] if k % 2 else "CourtPale", gap=.05)
    p.tile([polar3(TAU * k / 20, 3.2) for k in range(20)], "CourtLight")
    for k in range(40):
        a0, a1 = TAU * k / 40, TAU * (k + 1) / 40
        p.tile([polar3(a0, 12.6), polar3(a1, 12.6), polar3(a1, 14.3), polar3(a0, 14.3)], "CourtGrey", gap=.06, bevel=.12)
    # Three flames chase each other round the middle, the crest of the nine-tailed
    for k in range(3):
        turn = TAU * k / 3
        steps, outer, inner = 14, [], []
        for i in range(steps + 1):
            t = i / steps
            a = turn + 1.95 * t
            r, w = 6.4 + 1.9 * t, 1.75 * (1 - t) ** .8 * (1. if t > .12 else .55 + .45 * t / .12)
            outer.append(polar3(a, r + w, .012))
            inner.append(polar3(a, r - w, .012))
        for i in range(steps):
            p.flat([inner[i], inner[i + 1], outer[i + 1], outer[i]], "Vermilion")
    # Moss and grass, a little uneven, then the bank
    for k in range(sides):
        a0, a1 = TAU * k / sides, TAU * (k + 1) / sides
        for (r0, r1, mat) in ((49., 53.2, "MossTop"), (53.2, 58.4, "Grass")):
            p.flat([polar3(a0, r0, 0.), polar3(a1, r0, 0.), polar3(a1, r1, 0.), polar3(a0, r1, 0.)], mat)
    edge = [[polar3(TAU * k / sides, 58.4 + d + .7 * sin(k * 1.9) * (d > 0), z) for k in range(sides)] for d, z in ((0, 0.), (1.2, -.5), (2.6, -2.6))]
    p.loft(edge, "M_StoneDark", cap_start=False, cap_end=False)
    for k in range(60):
        a = TAU * (k + p.u(-.3, .3)) / 60
        if abs(cos(a)) > .992:
            continue
        s = p.u(.7, 1.7)
        p.rock(polar3(a, 59. + p.u(-.1, 1.), -.25), (s * 1.25, s, s * .8), p.rng.choice(("Stone", "StoneDark")), top="MossTop", count=12)
    p.export()


def torii():
    """The great gate that stands in the water. 31 m high: the sun and the moon stand in its frame."""
    p = Arena("Torii", 32)
    p.fade = (-2., 26., .7)
    for s in (-1, 1):
        def leg(z):
            return s * (14.6 - z * .055)
        p.loft([[Vector((cos(TAU * k / 10) * r, leg(z) + sin(TAU * k / 10) * r, z)) for k in range(10)] for z, r in ((-3., 2.0), (3.4, 1.9), (26., 1.5))], "M_Vermilion")
        p.prism((0, leg(1.2), .2), 2.7, 2.35, 4.4, 10, "M_Ink", bevel=.2)
        p.prism((0, leg(25.6), 25.7), 2.0, 2.0, 1.1, 10, "M_Ink", bevel=.15)
        # Wedges where the lower beam goes through
        p.stone((0, leg(20.6) + s * 2.3, 21.9), (1.3, 1.3, .8), "VermilionDark", bevel=.08)
    p.stone((0, 0, 20.6), (1.7, 34.5, 2.0), "Vermilion", bevel=.16)
    p.stone((0, 0, 23.9), (1.5, 2.9, 4.6), "Ink", bevel=.14)
    p.stone((-.85, 0, 23.9), (.3, 2.1, 3.7), "Gold", bevel=.08)
    # Two beams on top, bent upwards at their ends
    for low, high, half, wide, mat in ((26.2, 28.2, 19.5, 1.15, "Vermilion"), (28.2, 29.9, 22., 1.6, "Ink")):
        rings = []
        for i in range(13):
            t = i / 6 - 1
            lift = 2.4 * abs(t) ** 2.6
            lean = 1. + .05 * abs(t)
            rings.append([Vector((x * lean, t * half, z + lift)) for x, z in ((-wide, low), (wide, low), (wide * 1.12, high), (-wide * 1.12, high))])
        p.loft(rings, "M_" + mat)
    # A rope of straw with paper strips
    rope = [Vector((-1.2, -12.6 + 25.2 * i / 10, 19.4 - 3.4 * sin(pi * i / 10))) for i in range(11)]
    p.tube(rope, [.45 + .4 * sin(pi * i / 10) for i in range(11)], 7, "M_LeafGold")
    for i in (2, 4, 6, 8):
        q = rope[i] + Vector((-.3, 0, -.6))
        for n in range(3):
            o = .5 * (n % 2) - .25
            p.stone(q + Vector((0, o, -.55 - 1. * n)), (.08, .9, 1.05), "Plaster", bevel=0)
    p.export()


def crown_of_leaves(p, centre, size, mats, count=7):
    for i in range(count):
        a = i * 2.39996 + p.u(-.3, .3)
        t = i / max(1, count - 1)
        r = size * (.95 * (1 - t) ** .6 + .05)
        c = Vector(centre) + Vector((cos(a) * r, sin(a) * r, size * (.95 * t - .1)))
        s = size * p.u(.62, .8) * (1 - .25 * t)
        faces = p.rock(c, (s, s, s * .62), mats[0] if i % 3 else mats[-1], count=12)
        # The sun lies on top of every cushion of leaves
        for f in faces:
            f.normal_update()
            if f.normal.z > .6:
                f.material_index = p._slot(mats[1])


def maple(name, seed, mats, tall):
    p = Arena(name, seed)
    p.fade = (0., tall * 1.4, .62)
    p.slot = 0
    spine = [(0, 0, -1.), (.25, .1, tall * .25), (-.2, .25, tall * .5), (.35, -.1, tall * .8)]
    p.bark(spine, [1.15, .72, .56, .36], "Trunk", sides=8, ridge=.05)
    heads = []
    for k in range(4):
        a = TAU * k / 4 + p.u(-.4, .4)
        root = Vector(spine[2]).lerp(Vector(spine[3]), p.u(0, .6))
        tip = root + Vector((cos(a) * tall * .42, sin(a) * tall * .42, tall * p.u(.16, .34)))
        p.tube([root, root.lerp(tip, .5) + Vector((0, 0, .5)), tip], [.34, .24, .12], 6, "M_Trunk")
        heads.append((tip, tall * p.u(.24, .3)))
    heads.append((Vector((0, 0, tall * 1.02)), tall * .32))
    for c, s in heads:
        crown_of_leaves(p, c, s, mats)
    p.export()


def stone_lantern():
    """A lantern as tall as two ducks. Its paper glows when the evening comes."""
    p = Arena("Lantern", 35)
    p.fade = (0., 3.8, .72)
    p.prism((0, 0, .14), .98, .9, .5, 6, "M_StoneDark", bevel=.1)
    p.prism((0, 0, .52), .72, .6, .4, 6, "M_Stone", bevel=.08)
    p.profile_turn((0, 0, 0), ((.7, .42), (1.05, .34), (1.35, .4), (1.55, .34), (1.9, .44)), 8, "M_Stone")
    p.prism((0, 0, 2.05), .55, .82, .36, 6, "M_StoneDark", bevel=.07)
    p.prism((0, 0, 2.6), .52, .52, .78, 6, "M_Paper", bevel=0)
    for k in range(6):
        a = TAU * k / 6
        p.stone(polar3(a, .58, 2.6), (.16, .16, .82), "Stone", rot=(0, 0, a), bevel=.03)
    rings = []
    for z, r, lift in ((2.96, .62, 0.), (3.02, 1.22, .2), (3.16, 1.16, .2), (3.5, .45, 0.), (3.62, .2, 0.)):
        rings.append([Vector((cos(TAU * k / 12) * r * (1 if k % 2 == 0 else .9), sin(TAU * k / 12) * r * (1 if k % 2 == 0 else .9), z + (lift if k % 2 == 0 else 0))) for k in range(12)])
    p.loft(rings, "M_StoneDark")
    p.rock((0, 0, 3.82), (.2, .2, .3), "Stone", top="MossTop", count=10)
    p.export()


def garden_rocks():
    """Cover: three boulders in moss that grew together, 3 m high"""
    p = Arena("GardenRocks", 36)
    p.fade = (0., 3., .68)
    for at, size in (((0, 0, 1.15), (1.5, 1.25, 2.)), ((1.35, .75, .55), (1.05, 1., 1.15)), ((-1.1, -.95, .4), (1.15, .95, .85))):
        p.rock(at, size, "Stone", top="MossTop", count=17, threshold=.66)
    p.export()


def tea_deck():
    """A wooden terrace with a red rail. A broad step leads up to it, a second level lies on it."""
    p = Arena("TeaDeck", 37)
    p.spread = .05
    for x0, x1, y0, y1, z in ((-12.5, 12.5, -4.6, 4., .38), (-11.5, 11.5, -3.4, 4., .76), (-5.5, 5.5, .4, 4., 1.5), (-6.6, 6.6, -.7, 4., 1.13)):
        n = round((x1 - x0) / 1.25)
        for k in range(n):
            a, b = x0 + (x1 - x0) * k / n, x0 + (x1 - x0) * (k + 1) / n
            p.stone(((a + b) / 2, (y0 + y1) / 2, z - .3), (b - a - .03, y1 - y0, .6), "Wood", wear=0., bevel=.05)
        p.stone(((x0 + x1) / 2, y0 - .02, z - .34), (x1 - x0 + .1, .18, .5), "WoodDark", wear=0., bevel=.04)
    for k in range(9):
        x = -11.2 + 22.4 * k / 8
        p.stone((x, 3.75, 1.5), (.3, .3, 2.9), "Vermilion", bevel=.05)
        p.rock((x, 3.75, 3.05), (.24, .24, .28), "Gold", count=9)
    p.stone((0, 3.75, 2.5), (22.6, .24, .26), "Vermilion", bevel=.04)
    p.stone((0, 3.75, 1.4), (22.6, .12, 1.9), "VermilionDark", wear=0, bevel=.03)
    p.export()


def lantern_string(bare=False):
    """A pole and a cord of paper lanterns to the next one, 29 m along +Y"""
    p = Arena("LanternPole" if bare else "LanternString", 38)
    p.prism((0, 0, 3.6), .3, .22, 9.4, 7, "M_VermilionDark", bevel=.03)
    p.stone((0, 0, 8.1), (.3, 2.6, .26), "Ink", bevel=.05)
    p.rock((0, 0, 8.55), (.34, .34, .36), "Gold", count=9)
    if bare:
        return p.export()

    def cord(t):
        return Vector((0, 29. * t, 8. - 3.6 * sin(pi * t)))
    p.tube([cord(i / 12) for i in range(13)], [.045] * 13, 4, "M_Ink")
    for i in range(7):
        c = cord((i + .75) / 7.5)
        s = 1.15 if i % 2 else .92
        p.loft([[c + Vector((cos(TAU * k / 8) * r * s, sin(TAU * k / 8) * r * s, (z - .9) * s)) for k in range(8)] for z, r in ((-.55, .26), (-.3, .5), (.1, .58), (.5, .5), (.72, .26))], "M_Paper")
        for z in (-.6, .74):
            p.prism(c + Vector((0, 0, (z - .9) * s)), .28 * s, .28 * s, .14, 8, "M_Ink", bevel=0)
    p.export()


def pagoda():
    p = Arena("Pagoda", 39)
    p.fade = (0., 40., .7)
    z, w = 0., 7.
    p.stone((0, 0, -3.), (20, 20, 7), "StoneDark", bevel=.5)
    for tier in range(5):
        p.stone((0, 0, z + 3.), (w * 1.35, w * 1.35, 5.6), "Plaster", bevel=.1)
        for sx in (-1, 1):
            for sy in (-1, 1):
                p.stone((sx * w * .68, sy * w * .68, z + 3.), (.7, .7, 5.7), "Vermilion", bevel=.06)
        for turn in range(4):
            d = Vector((cos(turn * pi / 2), sin(turn * pi / 2), 0))
            p.stone(d * w * .69 + Vector((0, 0, z + 2.8)), (.35 if turn % 2 == 0 else w * .5, .35 if turn % 2 else w * .5, 3.), "Paper", bevel=0)
        # Roof with lifted corners
        ring = []
        for r, h, lift in ((w * 1.28, 5.4, 1.2), (w * 1.25, 6.1, 1.2), (w * .62, 7.6, 0.)):
            points = []
            for k in range(8):
                a = TAU * k / 8 + pi / 4
                corner = k % 2 == 0
                points.append(Vector((cos(a), sin(a), 0)) * r * (1.38 if corner else .97) + Vector((0, 0, z + h + (lift if corner else 0))))
            ring.append(points)
        p.loft(ring, "M_RoofTeal")
        z += 6.7
        w *= .86
    p.tube([(0, 0, z), (0, 0, z + 9.)], [.35, .1], 6, "M_Gold")
    for k in range(4):
        p.prism((0, 0, z + 2.5 + k * 1.3), 1. - .15 * k, 1. - .15 * k, .3, 8, "M_Gold", bevel=.05)
    p.export()


def autumn_hills():
    """Wooded hills all round the valley in two ranges, open towards the sun"""
    p = Arena("Hills", 40)
    p.fade = (-10., 75., .72)
    for reach, count, high, mats in ((178., 17, 34., ("HillFar", "LeafRed", "LeafOrange")), (285., 15, 74., ("HillFarther",))):
        for k in range(count):
            a = TAU * (k + .5) / count + p.u(-.06, .06)
            gap = abs(a if a < pi else a - TAU)
            h = high * p.u(.7, 1.15) * (.42 if gap < .36 else 1.)
            r = reach * p.u(.95, 1.1)
            s = reach * .24
            c = polar3(a, r)
            rings = []
            for z, w in ((-12., 1.15), (h * .25, .95), (h * .6, .62), (h * .88, .3), (h, .08)):
                rings.append([c + Vector((cos(a) * u - sin(a) * v, sin(a) * u + cos(a) * v, z + p.u(-.04, .04) * h)) for u, v in [(cos(TAU * i / 9) * s * w * .8 * p.u(.88, 1.12), sin(TAU * i / 9) * s * w * 1.25 * p.u(.88, 1.12)) for i in range(9)]])
            p.loft(rings, "M_" + mats[0])
            # Tree tops on the nearer hills
            if len(mats) > 1:
                for _ in range(46):
                    t, b = p.rng.random() ** .6, p.u(-pi / 2, pi / 2)
                    w = 1. - .88 * t
                    u, v = -cos(b) * s * w * .74, sin(b) * s * w * 1.1
                    size = p.u(2.6, 4.6)
                    p.rock(c + Vector((cos(a) * u - sin(a) * v, sin(a) * u + cos(a) * v, h * t * .95 + 1.)), (size, size, size * .85), p.rng.choice(mats[1:]), count=9)
    p.export()


def sky_disc(name, mat, seed):
    """Sun and moon as in a woodcut. Seen from -X."""
    p = Arena(name, seed)
    p.spread = 0.
    p.loft([[(x, cos(TAU * k / 40) * 21, sin(TAU * k / 40) * 21) for k in range(40)] for x in (-.5, .5)], "M_" + mat)
    p.export()


def pond():
    """Still water round the garden, with lily pads and a few lotus flowers. The water has a shader of its own."""
    p = Arena("Lilies", 43)
    p.fade = (0., 0., 1.)
    for k in range(46):
        a = TAU * k / 46 + p.u(-.05, .05)
        c = polar3(a, p.u(63., 92.), -1.12)
        for n in range(p.rng.choice((2, 3, 4))):
            q = c + Vector((p.u(-2.6, 2.6), p.u(-2.6, 2.6), .015 * n))
            s, turn = p.u(.7, 1.5), p.u(0, TAU)
            p.flat([q + polar3(turn + TAU * i / 9, s) for i in range(9)], "Lily")
        if k % 4 == 0:
            for ring, (r, h, n) in enumerate(((.75, .35, 7), (.45, .6, 5))):
                for i in range(n):
                    b = TAU * i / n + ring * .4
                    o = c + polar3(b, r * .35, .1)
                    p.hull([o, o + polar3(b + 1.57, .2, .3), o + polar3(b - 1.57, .2, .3), o + polar3(b, .12, .25), c + polar3(b, r, h + .25)], "LotusPink")
    p.export()


def water():
    p = Arena("Water", 44)
    made, sides = [], 64
    for r0, r1 in ((56., 75.), (75., 120.), (120., 340.)):
        for k in range(sides):
            a0, a1 = TAU * k / sides, TAU * (k + 1) / sides
            f = p.bm.faces.new([p.bm.verts.new(polar3(a, r, -1.2)) for a, r in ((a0, r0), (a1, r0), (a1, r1), (a0, r1))])
            f.normal_update()
            if f.normal.z < 0:
                f.normal_flip()
            made.append((f, ((0, 0),) * 4))
    p.export_raw(made)


def red_bridge():
    """The way the party came: an arched bridge from the gate across the pond, 26 m along X"""
    p = Arena("Bridge", 45)
    def top(x):
        return 3.4 * cos(pi * x / 30.) - .2
    xs = [-13 + 2. * i for i in range(14)]
    for a, b in zip(xs, xs[1:]):
        m = (a + b) / 2
        tilt = -math.atan2(top(b) - top(a), b - a)
        p.stone((m, 0, top(m)), (2.05, 5.2, .4), "Wood", rot=(0, tilt, 0), wear=0, bevel=.05)
        for s in (-1, 1):
            p.stone((m, s * 2.6, top(m) + 1.35), (2.1, .26, .24), "Vermilion", rot=(0, tilt, 0), wear=0, bevel=.04)
            p.stone((m, s * 2.6, top(m) - .35), (2.1, .4, .6), "Vermilion", rot=(0, tilt, 0), wear=0, bevel=.05)
    for x in xs[::2]:
        for s in (-1, 1):
            p.stone((x, s * 2.6, top(x) + .7), (.36, .36, 2.), "Vermilion", wear=0, bevel=.05)
            p.rock((x, s * 2.6, top(x) + 1.85), (.27, .27, .34), "Gold", count=9)
    p.export()


def sky_lanterns():
    """Paper lanterns that rise over the pond when the night has come"""
    p = Arena("SkyLanterns", 46)
    for k in range(54):
        a = TAU * k / 54 + p.u(-.1, .1)
        r = p.u(64., 120.)
        c = polar3(a, r, p.u(3., 40.))
        s = p.u(.9, 1.5)
        p.loft([[c + Vector((cos(TAU * i / 6) * w * s, sin(TAU * i / 6) * w * s, z * s)) for i in range(6)] for z, w in ((0., .55), (1.3, .8), (1.75, .4))], "M_Paper")
    p.export()


def falling_leaves():
    """Flat leaves in a block of air, 100 m wide and 20 m high. The shader lets them sail down for ever."""
    p = Arena("LeafFall", 47)
    p.slot = 3
    p.spread = .45
    for k in range(300):
        # In the middle of a centimetre: the shader knows a leaf by its height
        c = Vector((p.u(-52, 52), p.u(-52, 52), (int(p.u(0, 2000)) + .5) / 100))
        turn, s = p.u(0, TAU), p.u(.13, .24)
        # Pointed like a maple leaf, and quite flat so that it never tears
        points = [c + polar3(turn + TAU * i / 10, s * (1. if i % 2 == 0 else .45)) for i in range(10)]
        for i in range(0, 10, 2):
            p.flat([c, points[i - 1], points[i], points[i + 1]], ("LeafRed", "LeafOrange", "LeafGold")[k % 3])
    p.export()


# ---------------------------------------------------------------------------- 2 The frozen keep

def board_floor():
    """A chessboard frozen into the lake: squares of stone with snow in the joints, and squares of clear ice"""
    p = Arena("BoardFloor", 51)
    p.spread = .05
    disc(p, 59., -.07, "BoardGrout", 96)
    side, half = 6., 10
    for i in range(-half, half):
        for k in range(-half, half):
            q = clip([(i * side, k * side), ((i + 1) * side, k * side), ((i + 1) * side, (k + 1) * side), (i * side, (k + 1) * side)], 51.6)
            if len(q) < 3 or area(q) < 1.2:
                continue
            if (i + k) % 2:
                p.tile(q, "BoardPale", gap=.06, bevel=.14)
            else:
                p.slot = 4
                f = p.tile(q, "IceBlue", gap=.06, bevel=.05)
                p.slot = 0
                for g in f[1:]:
                    g[p.kind] = 0
    # The frame of the board with a line of gold
    for k in range(48):
        a0, a1 = TAU * k / 48, TAU * (k + 1) / 48
        p.tile([polar3(a0, 51.7), polar3(a1, 51.7), polar3(a1, 55.), polar3(a0, 55.)], "BoardEdge", gap=.05, bevel=.14)
        p.tile([polar3(a0, 55.5), polar3(a1, 55.5), polar3(a1, 58.9), polar3(a0, 58.9)], "KeepStone", gap=.05, bevel=.14)
        p.flat([polar3(a0, 55.1, -.01), polar3(a1, 55.1, -.01), polar3(a1, 55.4, -.01), polar3(a0, 55.4, -.01)], "Gold")
    # A crown in gold round the middle of the board
    for k in range(48):
        a0, a1 = TAU * k / 48, TAU * (k + 1) / 48
        p.flat([polar3(a0, 5.35, .006), polar3(a1, 5.35, .006), polar3(a1, 5.6, .006), polar3(a0, 5.6, .006)], "Gold")
    for k in range(8):
        a = TAU * (k + .5) / 8
        p.flat([polar3(a - .13, 5.8, .006), polar3(a + .13, 5.8, .006), polar3(a, 7.1 if k % 2 else 6.6, .006)], "Gold")
    ring = [[polar3(TAU * k / 96, r, z) for k in range(96)] for r, z in ((58.9, 0.), (59.3, -.3), (59.6, -3.))]
    p.loft(ring, "M_KeepDark", cap_start=False, cap_end=False)
    p.export()


def ball(p, c, r, mat, tall=1., sides=10):
    c = Vector(c)
    return p.loft([[c + Vector((cos(TAU * k / sides) * r * sin(t), sin(TAU * k / sides) * r * sin(t), -cos(t) * r * tall)) for k in range(sides)] for t in (.35, .8, 1.25, 1.75, 2.25, 2.75)], "M_" + mat)


def duck_face(p, c, r, eye="EyeGlow", mat="Bill"):
    """Bill and stern eyes on a ball of radius r, looking along -X"""
    c = Vector(c)
    def at(x, y, z):
        return c + Vector((x, y, z)) * r
    for low, high, out in ((-.42, -.12, 1.62), (-.12, .16, 1.85)):
        p.hull([at(-.7, -.5, low), at(-.7, .5, low), at(-.7, -.42, high + .1), at(-.7, .42, high + .1), at(-out, -.46, low + .1), at(-out, .46, low + .1), at(-out - .12, -.3, (low + high) / 2), at(-out - .12, .3, (low + high) / 2),
                at(-out + .1, -.34, high - .03), at(-out + .1, .34, high - .03)], mat)
    for s in (-1, 1):
        p.stone(at(-.83, s * .47, .33), (.16 * r, .3 * r, .22 * r), eye, rot=(0, 0, s * -.5), bevel=0, wear=0)
        p.stone(at(-.87, s * .46, .52), (.3 * r, .46 * r, .12 * r), "Navy", rot=(s * -.42, 0, s * -.5), bevel=.02 * r, wear=0)


def snow_cap(p, c, r, thick, sides=10):
    c = Vector(c)
    p.loft([[c + Vector((cos(TAU * k / sides) * r * w, sin(TAU * k / sides) * r * w, z * thick)) for k in range(sides)] for z, w in ((-.3, 1.03), (.35, 1.05), (.8, .8), (1., .4))], "M_Snow")


def pawn(broken=False):
    """A pawn of the board, as tall as three heroes, with a bill. Broken: lies in the snow"""
    p = Arena("PawnBroken" if broken else "Pawn", 52)
    p.fade = (0., 4.2, .66)
    if not broken:
        p.prism((0, 0, .22), 1.3, 1.22, .6, 10, "M_KeepDark", bevel=.1)
        p.prism((0, 0, .66), 1.08, .98, .34, 10, "M_Gold", bevel=.07)
        p.profile_turn((0, 0, 0), ((.8, .98), (1.15, .78), (1.9, .54), (2.5, .48)), 10, "M_Ivory")
        p.prism((0, 0, 2.58), .82, .82, .22, 10, "M_Gold", bevel=.07)
        ball(p, (0, 0, 3.32), .84, "Ivory")
        duck_face(p, (0, 0, 3.3), .84, "Navy")
        snow_cap(p, (0, 0, 3.94), .5, .34)
        for k in range(5):
            p.rock(polar3(k * 1.31, 1.25, .1), (.5, .45, .28), "Snow", count=10)
    else:
        p.fade = (0., 1.6, .68)
        p.loft([[Vector((x, cos(TAU * k / 10) * r + x * .12, .62 + sin(TAU * k / 10) * r)) for k in range(10)] for x, r in ((-1.9, .55), (-1.2, .62), (-.5, .82), (-.1, 1.02))], "M_Ivory")
        p.loft([[Vector((x, cos(TAU * k / 10) * r + x * .12, .62 + sin(TAU * k / 10) * r)) for k in range(10)] for x, r in ((-.1, 1.1), (.2, 1.1))], "M_Gold")
        p.loft([[Vector((x, cos(TAU * k / 10) * r + x * .12, .62 + sin(TAU * k / 10) * r)) for k in range(10)] for x, r in ((.2, 1.22), (.75, 1.3))], "M_KeepDark")
        ball(p, (-3.3, .7, .66), .84, "Ivory")
        duck_face(p, (-3.3, .7, .66), .84, "Navy")
        for k in range(7):
            p.rock((p.u(-3., 1.), p.u(-1.4, 1.4), -.02), (.8, .6, .3), "Snow", count=10)
    p.export()


def chess_monarch(name, seed, body, edge, queen):
    """The king and the queen of the board stand in the ice of the lake, 36 m high"""
    p = Arena(name, seed)
    p.fade = (-2., 30., .55)
    k = 1. if not queen else .93
    p.prism((0, 0, .2), 8.4, 8., 3.6, 14, "M_" + body, bevel=.5)
    p.prism((0, 0, 2.6), 7.1, 6.6, 1.5, 14, "M_Gold", bevel=.3)
    waist = ((3.3, 6.5), (5.2, 5.2), (9., 3.7 * k), (14.5, 2.9 * k), (19., 2.8 * k), (21., 3.3 * k))
    p.profile_turn((0, 0, 0), waist, 14, "M_" + body)
    # Ribs run up the cloak and catch the light
    for i in range(7):
        a = TAU * i / 7
        p.tube([polar3(a, r * 1.01, z) for z, r in waist], [.5, .42, .34, .28, .26, .3], 5, "M_" + edge)
    for z, r, mat in ((21.3, 4.4, "Gold"), (22.2, 3.7, edge), (23., 4.1, "Gold")):
        p.prism((0, 0, z), r, r, .9, 14, "M_" + mat, bevel=.22)
    ball(p, (0, 0, 26.6), 3.9, body, sides=12)
    duck_face(p, (0, 0, 26.4), 3.9)
    # Crown
    p.profile_turn((0, 0, 0), ((29.1, 3.), (30.3, 3.3), (31., 3.5)), 14, "M_Gold")
    n = 9 if queen else 5
    for i in range(n):
        a = TAU * i / n + (0 if queen else pi)
        q = polar3(a, 3.2, 31.)
        out = polar3(a, .9 if queen else .25, 2.3 if queen else 2.9)
        t = Vector((-sin(a), cos(a), 0)) * (.8 if queen else 1.5)
        p.hull([q - t, q + t, q + polar3(a, .5) - t, q + polar3(a, .5) + t, q + out], "Gold")
        p.rock(q + out, (.5, .5, .55), "IceBlue", count=10)
    if queen:
        ball(p, (0, 0, 32.3), 1.5, "IceBlue")
    else:
        p.stone((0, 0, 34.2), (.9, 1.1, 5.6), "Gold", bevel=.16, wear=0)
        p.stone((0, 0, 35.), (.9, 3.6, 1.1), "Gold", bevel=.16, wear=0)
    # Snow on the shoulders and long icicles below the collar
    snow_cap(p, (0, 0, 29.3), 2.9, .9, 12)
    for i in range(22):
        a = TAU * i / 22 + p.u(-.08, .08)
        r, l = 4.1, p.u(1.2, 3.6)
        c = polar3(a, r, 21.1)
        p.hull([c + Vector((.26, 0, 0)), c + Vector((-.13, .22, 0)), c + Vector((-.13, -.22, 0)), c + Vector((0, 0, -l))], "IceBlue")
    for i in range(14):
        a, r = TAU * i / 14 + p.u(-.1, .1), p.u(8., 10.)
        s = p.u(1.6, 3.)
        p.rock(polar3(a, r, .2), (s * 1.3, s, s * .7), "Snow" if i % 3 else "IceBlue", count=12)
    p.export()


def rampart():
    """A piece of the wall round the board, 15.6 m along Y. The board lies towards -X."""
    p = Arena("Rampart", 55)
    p.fade = (-2., 3.4, .6)
    p.stone((.6, 0, -.4), (2.2, 15.9, 4.4), "KeepStone", bevel=.14, wear=0)
    p.stone((-.55, 0, -.9), (.6, 15.9, 1.9), "KeepDark", bevel=.1, wear=0)
    for i in range(5):
        y = -6.3 + 3.15 * i
        p.stone((.1, y, 2.45), (1.1, 1.75, 1.5), "KeepStone", bevel=.12, wear=.02)
        p.rock((.1, y, 3.2), (.85, 1.15, .32), "Snow", count=13)
    p.stone((1., 0, 1.86), (1.1, 15.7, .26), "Snow", bevel=.1, wear=0)
    for i in range(3):
        y = -5. + 5. * i
        p.stone((-.58, y, .55), (.14, 1.5, 1.9), "BannerRed" if i == 1 else "KeepDark", bevel=.03, wear=0)
        if i == 1:
            p.stone((-.68, y, .8), (.08, .7, .7), "Gold", rot=(pi / 4, 0, 0), bevel=.02, wear=0)
    p.export()


def keep_tower():
    """A watch tower 24 m high. Its foot is its pivot: it falls over in one piece."""
    p = Arena("KeepTower", 56)
    p.fade = (-2., 22., .58)
    p.profile_turn((0, 0, 0), ((-3., 4.8), (2., 4.2), (4., 3.6), (16., 3.2), (17.4, 4.1), (20., 4.1)), 8, "M_KeepStone")
    p.prism((0, 0, 17.2), 4.35, 4.35, .7, 8, "M_Gold", bevel=.15)
    for k in range(8):
        a = TAU * (k + .5) / 8
        p.stone(polar3(a, 3.6, 20.7), (1.2, 1.7, 1.9), "KeepStone", rot=(0, 0, a), bevel=.14)
        p.rock(polar3(a, 3.6, 21.7), (.85, 1.1, .35), "Snow", count=11)
    for z in (6., 11.):
        for k in range(4):
            a = TAU * k / 4 + z
            p.stone(polar3(a, 3.45 - z * .012, z), (.5, .8, 2.2), "Navy", rot=(0, 0, a), bevel=.05)
    p.profile_turn((0, 0, 0), ((20., 2.6), (21., 2.7), (26.5, .15)), 8, "M_BannerRed")
    p.tube([(0, 0, 26.), (0, 0, 29.)], [.14, .08], 5, "M_Gold")
    for k in range(10):
        s = p.u(1., 2.)
        p.rock(polar3(TAU * k / 10, 4.6, -.2), (s * 1.2, s, s * .6), "Snow", count=10)
    p.export()


def ice_terrace():
    """Two broad steps of ice and snow: room above the waves on the ground"""
    p = Arena("IceTerrace", 57)
    p.fade = (0., 1.2, .75)
    for z, w, d, mat, turn in ((.16, 7.6, 3.9, "KeepStone", 0.), (.5, 5.7, 2.9, "IceBlue", .2)):
        q = []
        for k in range(12):
            a = TAU * k / 12 + turn
            q.append((cos(a) * w * p.u(.93, 1.05), sin(a) * d * p.u(.93, 1.05)))
        p.loft([[Vector((x * s, y * s, z + h)) for x, y in q] for h, s in ((-.6, 1.02), (.18, 1.), (.28, .96))], "M_" + mat)
    p.loft([[Vector((cos(TAU * k / 12) * 5.1 * s, sin(TAU * k / 12) * 2.5 * s, z)) for k in range(12)] for z, s in ((.7, 1.), (.84, .97), (.9, .85))], "M_Snow")
    p.export()


def frozen_peaks():
    """Sharp mountains round the lake in two ranges"""
    p = Arena("Peaks", 58)
    p.fade = (-10., 60., .74)
    for reach, count, high, mat in ((170., 19, 38., "PeakNear"), (290., 17, 92., "PeakFar")):
        for k in range(count):
            a = TAU * (k + .5) / count + p.u(-.07, .07)
            gap = abs(a if a < pi else a - TAU)
            h, s = high * p.u(.6, 1.15) * (.5 if gap < .3 else 1.75 if gap > 2.2 and reach > 200 else 1.), reach * .17
            c = polar3(a, reach * p.u(.95, 1.1))
            out = [(cos(TAU * i / 7) * p.u(.85, 1.2), sin(TAU * i / 7) * p.u(.85, 1.3)) for i in range(7)]
            lean = Vector((p.u(-.2, .2) * s, p.u(-.2, .2) * s, 0))
            def ring(t, w):
                return [c + lean * t + Vector((x * s * w, y * s * w, h * t + (.06 * h * (i % 2) if t > .5 else 0))) for i, (x, y) in enumerate(out)]
            p.loft([ring(-.3, 1.2), ring(.3, .78), ring(.6, .42)], "M_" + mat)
            p.loft([ring(.6, .43), ring(.82, .2), ring(1., .03)], "M_Snow")
    # Snow on the lake
    for k in range(40):
        a, r = p.u(0, TAU), p.u(72., 150.)
        s = p.u(4., 12.)
        p.rock(polar3(a, r, -1.3), (s, s * p.u(.5, 1.), .9), "SnowShade" if k % 3 else "Snow", count=12)
    p.export()


def frozen_lake():
    p = Arena("Lake", 59)
    p.slot = 4
    for r0, r1 in ((57., 90.), (90., 340.)):
        for k in range(48):
            a0, a1 = TAU * k / 48, TAU * (k + 1) / 48
            p.flat([polar3(a0, r0, -1.2), polar3(a1, r0, -1.2), polar3(a1, r1, -1.2), polar3(a0, r1, -1.2)], "IceBlue")
    p.export()


def ice_cracks():
    """Cracks that light up in the ice when the night comes. They spare the middle."""
    p = Arena("IceCracks", 60)
    p.spread = .0
    def crack(a, r, heading, length, width, depth):
        q = polar3(a, r)
        while length > 0:
            step = p.u(1.1, 2.6)
            heading += p.u(-.55, .55)
            n = q + polar3(heading, step)
            if n.length > 51. or n.length < 12.:
                return
            side = polar3(heading + pi / 2, 1.)
            thin = width * max(.25, min(1., length / 8))
            p.flat([q - side * thin, n - side * thin * .8, n + side * thin * .8, q + side * thin], "IceGlow").normal_update()
            if depth and p.u(0, 1) < .3:
                crack(math.atan2(n.y, n.x), n.length, heading + p.rng.choice((-.9, .9)), length * .5, width * .6, depth - 1)
            q, length = n, length - step
    for k in range(11):
        a = TAU * k / 11 + p.u(-.15, .15)
        crack(a, p.u(13., 20.), a + p.u(-.4, .4), 34., .075, 2)
    for v in p.bm.verts:
        v.co.z = .016
    p.export()


def flakes(name, seed, count):
    """Snow in a block of 104 x 104 x 20 m. Every flake is a tiny quad that its shader blows up and turns to the eye."""
    p = Arena(name, seed)
    made = []
    for _ in range(count):
        c = Vector([p.rng.randrange(-520, 520) * .1 + .05, p.rng.randrange(-520, 520) * .1 + .05, p.rng.randrange(0, 200) * .1 + .05])
        corners = ((-1, 0), (0, -1), (1, 0), (0, 1))
        f = p.bm.faces.new([p.bm.verts.new(c + Vector((x * .02, 0, y * .02))) for x, y in corners])
        made.append((f, [(x * .5 + .5, y * .5 + .5) for x, y in corners]))
    p.export_raw(made)


def aurora():
    """Curtains of light over the mountains behind the king and the queen"""
    p = Arena("Aurora", 63)
    made = []
    for band, (r, low, high) in enumerate(((255., 48., 150.), (300., 80., 215.))):
        steps = 60
        def at(t):
            a = (t - .5) * 2.7
            return polar3(a, r + 22 * sin(a * 7 + band * 2) + 9 * sin(a * 17))
        for i in range(steps):
            t0, t1 = i / steps, (i + 1) / steps
            f = p.bm.faces.new([p.bm.verts.new(at(t) + Vector((0, 0, z))) for t, z in ((t0, low), (t0, high), (t1, high), (t1, low))])
            made.append((f, ((t0 + band, 0), (t0 + band, 1), (t1 + band, 1), (t1 + band, 0))))
    p.export_raw(made)


# ---------------------------------------------------------------------------- 4 The lava forge

FORGE_BEAK_MOUTH_X = -5.6
FORGE_BEAK_LIP_X = -11.9
FORGE_BEAK_LIP_Z = 6.75
FORGE_BEAK_HALF_W = 2.85


def _ramp(d, flat, edge):
    if d <= flat:
        return 1.
    if d >= edge:
        return 0.
    return (edge - d) / (edge - flat)


def _forge_channel(x, y):
    r = math.hypot(x, y)
    ring1 = _ramp(abs(r - 15.), 1.2, 2.6)
    ring2 = _ramp(abs(r - 42.), 1.2, 2.6)
    d_diag = min(abs(x - y), abs(x + y)) / math.sqrt(2.)
    spoke = _ramp(d_diag, 1., 2.3) * _ramp(15. - r, 0., 1.2)
    bridge = max(_ramp(abs(y), 4.6, 6.), _ramp(abs(x), 3.6, 5.))
    return max(ring1, ring2, spoke), spoke, bridge


def _forge_z(x, y):
    r = math.hypot(x, y)
    raw_ch, spoke, bridge = _forge_channel(x, y)
    if r <= 57.5:
        return -.80 * raw_ch * (1. - bridge)
    # Outer beveled foundry curb strictly outside R = 57.5 m, with 4 diagonal lava sluice channels open to the moat
    if spoke > .02:
        curb = 0. if r <= 59. else -3. * min(1., (r - 59.) / .5)
        return min(curb, -.80 * spoke)
    if r <= 58.2:
        return .14 * (r - 57.5) / .7
    if r <= 59.0:
        return .14
    return .14 - 3.14 * min(1., (r - 59.0) / .5)


def forge_floor():
    """Forged basalt caldera floor with two sunken ring channels, four diagonal spokes, and four level iron-banded bridges."""
    p = Arena("ForgeFloor", 401)
    p.spread = .045
    p.slot = 0
    offsets = (0., .75, 1.5, 2.3, 3.1, 4.0, 5.0, 6.2, 7.5, 9.0, 10.8, 13.0, 15.5, 17.5, 19.5, 21.5,
               23.5, 25.5, 27.5, 29.5, 32.0, 34.2, 36.0, 37.5, 38.8, 40.0, 41.0, 41.9, 42.7, 43.5, 44.25)
    angles = [math.radians(sector * 45. + o) for sector in range(8) for o in offsets]
    radii = (0., 2.8, 5.4, 6.2, 9.2, 11.4, 12.4, 13.1, 13.8, 14.5, 15.0, 15.5, 16.2, 16.9, 17.6,
             19.5, 22.5, 25.5, 28.5, 31.5, 34.5, 37.5, 38.6, 39.4, 40.1, 40.8, 41.5, 42.0, 42.5, 43.2, 43.9, 44.6,
             47.4, 50.4, 53.4, 56.0, 57.0, 57.5, 58.2, 59.0, 59.5)
    n_a = len(angles)
    center = p.bm.verts.new((0., 0., _forge_z(0., 0.)))
    rings = []
    for r in radii[1:]:
        rings.append([p.bm.verts.new((cos(a) * r, sin(a) * r, _forge_z(cos(a) * r, sin(a) * r))) for a in angles])

    def pick_mat(cx, cy, cz, ri, ai):
        r = math.hypot(cx, cy)
        d_diag = min(abs(cx - cy), abs(cx + cy)) / math.sqrt(2.)
        if r >= 59.0:
            return "BasaltDark"
        if r >= 57.5:
            return "EmberGrout" if cz <= -.72 and d_diag <= .45 else ("BasaltDark" if cz < -.04 else ("ForgeIronEdge" if ai % 4 == 0 else "BasaltLight"))
        if r >= 57.0:
            return "EmberGrout" if cz <= -.72 and d_diag <= .45 else ("BasaltDark" if cz < -.04 else "ForgeIron")
        if cz <= -.72:
            if abs(r - 15.) <= .42 or abs(r - 42.) <= .42 or (r >= 14.5 and d_diag <= .42):
                return "EmberGrout"
            return "BasaltDark"
        if cz < -.035:
            return "ForgeIron" if cz > -.16 else "BasaltDark"
        # Bridges crossing inner and outer ring zones
        in_ring_band = (11.6 <= r <= 18.4) or (38.6 <= r <= 45.4)
        if in_ring_band and (abs(cy) <= 4.65 or abs(cx) <= 3.65):
            if (abs(cy) <= 4.65 and abs(cy) >= 4.15) or (abs(cx) <= 3.65 and abs(cx) >= 3.15):
                return "ForgeIron"
            return "BasaltLight"
        # Center foundry bronze medallion
        if 5.4 <= r <= 6.2:
            return "ForgeBronze"
        if r < 5.4:
            return "BasaltLight" if (ri + (ai // 15)) % 2 == 0 else "BasaltMid"
        # Main walkable faceted basalt flagstones
        if ai % 15 == 0 and (18.4 < r < 38.6 or r > 45.4):
            return "BasaltGrout"
        if (ri + (ai // 8)) % 3 == 0:
            return "BasaltDark"
        if (ri + (ai // 10)) % 5 == 0:
            return "BasaltLight"
        return "BasaltMid"

    def make_face(verts, ri, ai):
        f = p.bm.faces.new(verts)
        c = sum((v.co for v in verts), Vector()) / len(verts)
        f.material_index = p._slot(pick_mat(c.x, c.y, c.z, ri, ai))
        f[p.tone] = 1. + p.u(-p.spread, p.spread)
        f[p.kind] = 0
        f.normal_update()
        if f.normal.z < 0:
            f.normal_flip()

    # Center fan
    for ai in range(n_a):
        make_face((center, rings[0][ai], rings[0][(ai + 1) % n_a]), 0, ai)
    # Concentric watertight rings
    for ri in range(len(rings) - 1):
        r_in, r_out = rings[ri], rings[ri + 1]
        for ai in range(n_a):
            aj = (ai + 1) % n_a
            make_face((r_in[ai], r_out[ai], r_out[aj], r_in[aj]), ri + 1, ai)

    # Flush riveted iron & bronze bands along the four level bridges (<= 1.8 cm relief, 45 deg beveled edges)
    def flush_band(x0, x1, y0, y1, mat="ForgeIronEdge", h=.016):
        dx = min(.04, abs(x1 - x0) * .25)
        dy = min(.04, abs(y1 - y0) * .25)
        bot = [p.bm.verts.new((x, y, .001)) for x, y in ((x0, y0), (x1, y0), (x1, y1), (x0, y1))]
        top = [p.bm.verts.new((x, y, h)) for x, y in ((x0 + dx, y0 + dy), (x1 - dx, y0 + dy), (x1 - dx, y1 - dy), (x0 + dx, y1 - dy))]
        faces = [p.bm.faces.new(top)]
        faces += [p.bm.faces.new((bot[i], bot[(i + 1) % 4], top[(i + 1) % 4], top[i])) for i in range(4)]
        p._finish_solid(faces, p._slot(mat))
        for f in faces:
            f.normal_update()
            if f.normal.z < 0:
                f.normal_flip()

    for sign in (-1., 1.):
        for r0, r1 in ((11.8, 18.2), (38.8, 45.2)):
            # 0 and 180 degree bridges (|Y| <= 4.6)
            for y_side in (-4.42, 4.42):
                xa, xb = sorted((sign * r0, sign * r1))
                flush_band(xa, xb, y_side - .16, y_side + .16, "ForgeIronEdge", .016)
                for k in range(5):
                    rx = xa + (xb - xa) * (k + .5) / 5.
                    flush_band(rx - .12, rx + .12, y_side - .19, y_side + .19, "ForgeBronze", .018)
            # 90 and 270 degree bridges (|X| <= 3.6)
            for x_side in (-3.42, 3.42):
                ya, yb = sorted((sign * r0, sign * r1))
                flush_band(x_side - .16, x_side + .16, ya, yb, "ForgeIronEdge", .016)
                for k in range(5):
                    ry = ya + (yb - ya) * (k + .5) / 5.
                    flush_band(x_side - .19, x_side + .19, ry - .12, ry + .12, "ForgeBronze", .018)

    p.export()


def forge_lava():
    """Flat circular subdivided molten lava disc, radius 63 m at exact local Z = 0."""
    p = Arena("ForgeLava", 402)
    made, sides = [], 64
    radii = (0., 6., 12., 18., 24., 30., 36., 42., 48., 54., 60., 63.)
    center = p.bm.verts.new((0., 0., 0.))
    rings = [[p.bm.verts.new((cos(TAU * k / sides) * r, sin(TAU * k / sides) * r, 0.)) for k in range(sides)] for r in radii[1:]]

    def uv_at(v):
        return (v.co.x / 126. + .5, v.co.y / 126. + .5)

    def add_up_raw(verts):
        f = p.bm.faces.new(verts)
        f.normal_update()
        # export_raw mirrors Y without reversing faces, so face normal -Z in Blender exports as +Z upward in UE
        if f.normal.z > 0:
            f.normal_flip()
        made.append((f, [uv_at(v) for v in f.verts]))

    for k in range(sides):
        add_up_raw((center, rings[0][k], rings[0][(k + 1) % sides]))
    for ri in range(len(rings) - 1):
        for k in range(sides):
            kn = (k + 1) % sides
            add_up_raw((rings[ri][k], rings[ri + 1][k], rings[ri + 1][kn], rings[ri][kn]))
    p.export_raw(made)


def forge_island():
    """Walkable chunky faceted basalt island / forge dais, 7.2 x 5.4 m, flat top at +0.72 m with gentle ramps on +/-X."""
    p = Arena("ForgeIsland", 403)
    p.fade = (-.2, .85, .74)
    p.slot = 0

    def oct_ring(hx, hy, c, z):
        return [Vector((x, y, z)) for x, y in (
            (hx, hy - c), (hx - c, hy), (-hx + c, hy), (-hx, hy - c),
            (-hx, -hy + c), (-hx + c, -hy), (hx - c, -hy), (hx, -hy + c),
        )]

    # Watertight solid body: bottom at -0.20 m, gentle 1.5 m ramps on +/-X (slope 25.6 deg, Normal.Z = 0.90), steep beveled cliffs on +/-Y
    rings = [
        oct_ring(3.65, 2.75, .55, -.20),
        oct_ring(3.60, 2.70, .52, 0.),
        oct_ring(2.85, 2.55, .48, .36),
        oct_ring(2.10, 2.40, .44, .72),
    ]
    faces = p.loft(rings, "M_BasaltDark")
    for f in faces:
        f.normal_update()
        if f.normal.z > .96:
            f.material_index = p._slot("BasaltLight")
        elif f.normal.z > .82:
            f.material_index = p._slot("BasaltMid")
        elif f.normal.z < -.5:
            f.material_index = p._slot("BasaltDark")

    # Iron & bronze rune trim embedded cleanly along the +/-Y cliff faces (strictly below +0.72 m deck edge)
    for sy in (-1., 1.):
        p.stone((0., sy * 2.50, .54), (3.45, .18, .18), "ForgeIron", bevel=.03, wear=0)
        p.stone((0., sy * 2.56, .54), (2.85, .10, .09), "ForgeBronze", bevel=.02, wear=0)
        for sx in (-1.25, 0., 1.25):
            p.stone((sx, sy * 2.66, .24), (.52, .36, .74), "BasaltDark", bevel=.05, wear=.03, taper=(.85, .82))
            p.stone((sx, sy * 2.62, .56), (.22, .16, .14), "ForgeIronEdge", bevel=.02, wear=0)

    # Flush hammered bronze & ember forge seal inset on the flat top (+0.72 m, <= 1.2 cm relief)
    def top_plate(hx, hy, z0, z1, mat):
        c = min(hx, hy) * .35
        bot = [p.bm.verts.new(v) for v in oct_ring(hx, hy, c, z0)]
        top = [p.bm.verts.new(v) for v in oct_ring(hx - .04, hy - .04, c * .92, z1)]
        fs = [p.bm.faces.new(top)]
        fs += [p.bm.faces.new((bot[i], bot[(i + 1) % 8], top[(i + 1) % 8], top[i])) for i in range(8)]
        p._finish_solid(fs, p._slot(mat))
        for f in fs:
            f.normal_update()
            if f.normal.z < 0:
                f.normal_flip()

    top_plate(1.55, 1.75, .72, .728, "ForgeIron")
    top_plate(1.30, 1.50, .725, .732, "ForgeBronze")
    top_plate(.95, 1.12, .728, .735, "BasaltMid")
    top_plate(.42, .42, .732, .738, "EmberGrout")
    p.export()


def forge_anvil():
    """Chunky stylized giant iron blacksmith anvil on a dark basalt hearth block (~2.4 x 1.6 m base, ~2.15 m tall)."""
    p = Arena("ForgeAnvil", 404)
    p.fade = (0., 2.2, .72)
    p.slot = 0
    # Dark basalt plinth block (2.4 x 1.6 m, seated cleanly from -0.04 to +0.78 m)
    p.stone((0., 0., .37), (2.40, 1.60, .82), "BasaltDark", wear=.04, bevel=.09, taper=(.90, .88), top="BasaltMid")
    # Heavy iron corner straps and bronze collar plate
    for sx in (-1., 1.):
        for sy in (-1., 1.):
            p.stone((sx * 1.04, sy * .68, .38), (.24, .22, .78), "ForgeIron", bevel=.03, wear=0, taper=(.9, .9))
    p.stone((0., 0., .82), (2.06, 1.32, .12), "ForgeBronze", bevel=.03, wear=0)
    # Glowing hot ember hearth slot on both +/-Y faces of the basalt base
    for sy in (-1., 1.):
        p.stone((0., sy * .73, .36), (1.16, .20, .42), "ForgeIron", bevel=.03, wear=0)
        p.stone((0., sy * .76, .36), (.94, .12, .28), "EmberGlow", bevel=.02, wear=0)
        p.stone((0., sy * .78, .33), (.56, .10, .14), "MoltenHot", bevel=.01, wear=0)
        for bx in (-.30, 0., .30):
            p.stone((bx, sy * .81, .36), (.07, .08, .34), "ForgeIronEdge", bevel=.01, wear=0)
    # Giant forged iron anvil body (foot, sculpted waist, massive top face up to Z = 2.12 m)
    rings = []
    for z, x0, x1, y in (
        (.88, -.92, .92, .56),
        (1.06, -.86, .86, .52),
        (1.22, -.56, .56, .34),
        (1.48, -.54, .56, .33),
        (1.66, -1.04, .92, .42),
        (1.76, -1.16, .96, .47),
        (2.08, -1.16, .96, .47),
        (2.12, -1.10, .90, .43),
    ):
        c = .10
        rings.append([(x1, y - c, z), (x1 - c, y, z), (x0 + c, y, z), (x0, y - c, z),
                      (x0, -y + c, z), (x0 + c, -y, z), (x1 - c, -y, z), (x1, -y + c, z)])
    p.loft(rings, "M_ForgeIron")
    # Faceted tapered conical horn extending toward +X
    p.loft([[(x, cos(TAU * k / 8) * r, z + sin(TAU * k / 8) * r * .78) for k in range(8)]
            for x, r, z in ((.88, .36, 1.88), (1.18, .28, 1.92), (1.44, .16, 1.98), (1.62, .04, 2.04))], "M_ForgeIronEdge")
    # Heavy squared heel extending toward -X
    p.stone((-1.26, 0., 1.92), (.44, .68, .34), "ForgeIronEdge", bevel=.04, wear=0)
    # Waist iron rivet band
    p.stone((0., 0., 1.35), (1.18, .72, .12), "ForgeIronEdge", bevel=.025, wear=0)
    # Glowing freshly-forged hot billet bar resting on top of the anvil
    p.stone((-.12, -.03, 2.15), (1.28, .20, .06), "ForgeIron", rot=(0, 0, .28), bevel=.015, wear=0)
    p.stone((.28, .08, 2.155), (.56, .21, .065), "EmberGlow", rot=(0, 0, .28), bevel=.015, wear=0)
    p.stone((.46, .13, 2.16), (.22, .18, .06), "MoltenHot", rot=(0, 0, .28), bevel=.01, wear=0)
    p.export()


def forge_duck_head():
    """Colossal forged-iron duck head blast furnace (~20 m wide, ~24.5 m tall, facing -X, base at Z = 0)."""
    p = Arena("ForgeDuckHead", 405)
    p.fade = (0., 22., .58)
    p.slot = 0

    # 1. Massive volcanic basalt & armored iron pedestal / furnace neck (Z = 0..10.2 m)
    sides = 12
    def oval_ring(cx, z, rx, ry, tilt=0.):
        out = []
        for k in range(sides):
            a = TAU * (k + .5) / sides
            v = Vector((cos(a) * rx, sin(a) * ry, 0.))
            v.rotate(Euler((0., tilt, 0.)))
            out.append(Vector((cx, 0., z)) + v)
        return out

    p.loft([
        oval_ring(1.8, 0., 7.6, 10.2),
        oval_ring(1.6, 2.8, 7.2, 9.5),
        oval_ring(1.4, 6.2, 6.8, 8.6),
        oval_ring(1.2, 9.4, 6.6, 8.1),
    ], "M_BasaltDark")
    # Armored iron neck collar and heavy vertical exhaust buttress ribs
    p.loft([oval_ring(1.2, 8.6, 7.1, 8.6), oval_ring(1.1, 10.1, 7.3, 8.9), oval_ring(1.0, 10.6, 6.9, 8.4)], "M_ForgeIron")
    for k in range(8):
        a = TAU * (k + .5) / 8
        if cos(a) < -.55:
            continue
        c = Vector((1.4 + cos(a) * 7.2, sin(a) * 9.0, 4.6))
        p.stone(c, (1.4, 1.8, 9.2), "ForgeIron", rot=(0, 0, a), bevel=.16, wear=0, taper=(.82, .82))
        p.stone(c + Vector((cos(a) * .5, sin(a) * .6, .2)), (.45, .95, 5.2), "ForgeIronEdge", rot=(0, 0, a), bevel=.08, wear=0)
    # Glowing lower furnace slag grates flanking the neck base
    for sy in (-1., 1.):
        p.stone((-2.6, sy * 7.6, 3.8), (2.4, 1.2, 4.4), "ForgeIron", rot=(0, 0, sy * .42), bevel=.12, wear=0)
        p.stone((-2.9, sy * 7.9, 3.8), (1.8, .6, 3.4), "EmberGlow", rot=(0, 0, sy * .42), bevel=.06, wear=0)
        for gz in (2.8, 3.8, 4.8):
            p.stone((-3.1, sy * 8.1, gz), (2.0, .45, .28), "ForgeIronEdge", rot=(0, 0, sy * .42), bevel=.04, wear=0)

    # 2. Giant faceted armored iron duck skull (Z = 8.4..19.8 m)
    p.loft([
        oval_ring(1.0, 8.4, 6.6, 8.0),
        oval_ring(.8, 11.4, 7.2, 8.6),
        oval_ring(.6, 14.6, 7.1, 8.4),
        oval_ring(.9, 17.6, 6.2, 7.3),
        oval_ring(1.2, 19.6, 4.8, 5.8),
    ], "M_ForgeIron")
    # Overlapping faceted cheek armor plates & hammered bronze temple bands
    for sy in (-1., 1.):
        p.hull([
            (-3.2, sy * 6.8, 10.2), (3.8, sy * 7.6, 10.6), (5.2, sy * 7.0, 14.4),
            (-2.4, sy * 7.8, 14.8), (-4.2, sy * 6.2, 13.0), (1.2, sy * 9.3, 12.6),
        ], "ForgeIronEdge")
        p.stone((1.4, sy * 7.9, 16.4), (5.8, 1.1, .95), "ForgeBronze", rot=(0, .14, sy * -.12), bevel=.12, wear=0)
        p.stone((4.2, sy * 6.2, 13.6), (1.4, 1.2, 4.2), "EmberGlow", rot=(0, 0, sy * -.65), bevel=.08, wear=0)

    # 3. Fierce angled brows & blazing molten eye sockets (facing -X)
    for sy in (-1., 1.):
        # Recessed armored iron eye frame
        p.stone((-5.1, sy * 4.4, 14.9), (2.2, 3.1, 2.4), "BasaltDark", rot=(0, .12, sy * -.52), bevel=.14, wear=0)
        # Blazing molten eye crystal + white-hot vertical furnace iris
        p.stone((-5.6, sy * 4.5, 14.9), (1.3, 2.3, 1.55), "EmberGlow", rot=(0, .14, sy * -.52), bevel=.08, wear=0)
        p.stone((-6.05, sy * 4.55, 14.9), (.65, .95, 1.15), "MoltenHot", rot=(0, .14, sy * -.52), bevel=.05, wear=0)
        # Fierce scowling angular brow plates overhanging the eye
        p.hull([
            (-6.8, sy * 1.6, 15.6), (-7.2, sy * 3.8, 16.6), (-5.4, sy * 7.4, 17.8),
            (-3.2, sy * 6.8, 18.2), (-3.8, sy * 2.2, 16.8), (-6.2, sy * 5.2, 15.9),
        ], "ForgeIronEdge")
        p.stone((-5.9, sy * 4.2, 17.2), (1.1, 4.2, .52), "ForgeBronze", rot=(sy * -.34, .18, sy * -.45), bevel=.08, wear=0)
    # Central brow keystone
    p.stone((-6.3, 0., 15.7), (1.9, 2.6, 2.3), "ForgeBronze", rot=(0, .25, 0), bevel=.18, wear=0)

    # 4. Horned & crested foundry crown (Z = 18.6..24.6 m)
    p.loft([oval_ring(1.2, 18.8, 5.2, 6.2), oval_ring(1.2, 20.1, 5.5, 6.6), oval_ring(1.2, 20.5, 5.0, 6.0)], "M_ForgeBronze")
    # Five jagged crown spikes round the top crest
    for k in range(5):
        a = pi + (k - 2) * .48
        base = Vector((1.2 + cos(a) * 4.8, sin(a) * 5.8, 20.0))
        out = Vector((cos(a), sin(a), 0.)).normalized()
        side = Vector((-out.y, out.x, 0.))
        tall = 4.6 if k == 2 else (3.6 if k in (1, 3) else 2.8)
        tip = base + out * 1.6 + Vector((0., 0., tall))
        p.hull([base - side * 1.4, base + side * 1.4, base + out * 1.1, base - out * .7, tip], "ForgeIronEdge" if k % 2 == 0 else "ForgeBronze")
    # Two dramatic sweeping foundry anvil-horns on +/-Y
    for sy in (-1., 1.):
        horn_spine = [
            Vector((.8, sy * 5.6, 18.4)),
            Vector((.6, sy * 8.0, 19.6)),
            Vector((.2, sy * 9.5, 21.8)),
            Vector((-.4, sy * 9.1, 24.1)),
        ]
        p.tube(horn_spine, [1.55, 1.25, .88, .32], 6, "M_ForgeIronEdge")
        p.stone((.6, sy * 7.6, 19.4), (2.2, 1.2, 2.2), "ForgeBronze", rot=(sy * .4, 0, 0), bevel=.14, wear=0)
    # Glowing chimney-crown furnace vent inside the open crown top
    p.prism((1.2, 0., 19.8), 3.6, 4.3, 1.2, 10, "M_EmberGlow", bevel=.15)

    # 5. Massive open forged-iron duck bill (extending -X toward arena rim, Z = 5.4..12.5 m)
    # Upper bill vaulted iron roof (X = -4.0..-12.9 m, Z = 9.6..12.5 m)
    upper_rings = []
    for x, hw, z_bot, z_top in (
        (-3.8, 5.4, 9.7, 12.6),
        (-6.8, 5.2, 9.8, 12.3),
        (-9.8, 4.9, 9.9, 11.8),
        (-12.2, 4.5, 9.9, 11.3),
        (-13.0, 3.6, 10.0, 10.8),
    ):
        upper_rings.append([
            (x, -hw, z_bot), (x, -hw * .82, z_top - .3), (x, 0., z_top + .25),
            (x, hw * .82, z_top - .3), (x, hw, z_bot), (x, hw * .78, z_bot - .15),
            (x, 0., z_bot + .15), (x, -hw * .78, z_bot - .15),
        ])
    p.loft(upper_rings, "M_ForgeIron")
    # Bronze central beak ridge, iron bill rim, and blazing furnace nostril vents
    p.stone((-8.4, 0., 12.1), (8.2, 1.5, .75), "ForgeBronze", rot=(0, -.12, 0), bevel=.14, wear=0)
    p.stone((-12.4, 0., 10.5), (1.3, 8.6, .85), "ForgeIronEdge", bevel=.16, wear=0)
    for sy in (-1., 1.):
        p.stone((-9.4, sy * 2.2, 11.5), (1.9, 1.15, .65), "BasaltDark", rot=(0, -.14, sy * .15), bevel=.08, wear=0)
        p.stone((-9.5, sy * 2.2, 11.65), (1.3, .72, .42), "EmberGlow", rot=(0, -.14, sy * .15), bevel=.05, wear=0)

    # Lower bill / cast-iron molten pouring trough (X = -3.8..-12.3 m, Z = 5.4..8.4 m)
    # Bottom floor slab of lower bill
    lower_floor = []
    for x, hw, z_bot, z_top in (
        (-3.8, 5.0, 5.4, 7.05),
        (-7.4, 4.7, 5.5, 6.95),
        (-10.8, 4.4, 5.7, 6.75),
        (FORGE_BEAK_LIP_X - .35, 3.9, 5.9, FORGE_BEAK_LIP_Z - .15),
    ):
        lower_floor.append([
            (x, -hw, z_bot + .3), (x, -hw * .82, z_bot), (x, hw * .82, z_bot), (x, hw, z_bot + .3),
            (x, hw * .92, z_top), (x, -hw * .92, z_top),
        ])
    p.loft(lower_floor, "M_ForgeIron")
    # Raised cast-iron pouring gutter side rails on +/-Y (leaving center Y in [-2.9, +2.9] open for ForgePour!)
    for sy in (-1., 1.):
        rail_rings = []
        for x, y_in, y_out, z_top in (
            (-3.8, 3.15, 5.0, 8.6),
            (-7.4, 3.05, 4.7, 8.3),
            (-11.4, 2.95, 4.35, 7.9),
            (FORGE_BEAK_LIP_X - .25, 2.90, 3.95, 7.55),
        ):
            rail_rings.append([
                (x, sy * y_in, 6.6), (x, sy * y_out, 6.5),
                (x, sy * y_out, z_top), (x, sy * y_in, z_top),
            ])
        p.loft(rail_rings, "M_ForgeIronEdge")
        # Heavy bronze jaw hinge bolts
        p.stone((-4.2, sy * 5.2, 8.6), (2.0, 1.3, 2.2), "ForgeBronze", bevel=.16, wear=0)
    # Roaring molten furnace throat core inside the open duck maw
    p.stone((-4.7, 0., 8.5), (2.6, 6.2, 2.9), "EmberGlow", bevel=.18, wear=0)
    p.stone((-5.3, 0., 8.4), (1.8, 4.8, 1.9), "MoltenHot", bevel=.12, wear=0)
    # Radiant heat glow on trough interior floor
    p.flat([
        (FORGE_BEAK_MOUTH_X, -FORGE_BEAK_HALF_W, 7.08),
        (FORGE_BEAK_LIP_X + .1, -FORGE_BEAK_HALF_W, FORGE_BEAK_LIP_Z - .05),
        (FORGE_BEAK_LIP_X + .1, FORGE_BEAK_HALF_W, FORGE_BEAK_LIP_Z - .05),
        (FORGE_BEAK_MOUTH_X, FORGE_BEAK_HALF_W, 7.08),
    ], "EmberGlow")
    p.export()


def forge_pour():
    """Thick faceted glowing molten lava waterfall pouring out of ForgeDuckHead's open beak down to Z = -4.0 m."""
    p = Arena("ForgePour", 406)
    made = []
    # Path stations (x, z, half_width, thickness) from inside beak trough over lip and cascading down to Z = -4.0 m
    stations = [
        (FORGE_BEAK_MOUTH_X - .2, 7.22, FORGE_BEAK_HALF_W, .32),
        (-8.6, 7.08, FORGE_BEAK_HALF_W - .05, .36),
        (FORGE_BEAK_LIP_X + .2, 6.88, FORGE_BEAK_HALF_W - .10, .44),
        (FORGE_BEAK_LIP_X - .55, 6.45, 2.72, .56),
        (FORGE_BEAK_LIP_X - 1.15, 5.55, 2.65, .72),
        (FORGE_BEAK_LIP_X - 1.65, 4.25, 2.60, .82),
        (FORGE_BEAK_LIP_X - 2.05, 2.65, 2.62, .88),
        (FORGE_BEAK_LIP_X - 2.38, .90, 2.72, .94),
        (FORGE_BEAK_LIP_X - 2.65, -.85, 2.95, 1.04),
        (FORGE_BEAK_LIP_X - 2.88, -2.45, 3.30, 1.18),
        (FORGE_BEAK_LIP_X - 3.05, -4.00, 3.75, 1.35),
    ]
    # Build chunky closed 3D ribbon cross-section (14 perimeter points around each station)
    n_seg = 6
    rings = []
    for si, (cx, cz, hw, th) in enumerate(stations):
        if si < len(stations) - 1:
            dx = stations[si + 1][0] - cx
            dz = stations[si + 1][1] - cz
        else:
            dx = cx - stations[si - 1][0]
            dz = cz - stations[si - 1][1]
        l = max(1e-4, math.hypot(dx, dz))
        # Outward normal pointing forward/up (-dz, +dx) -> towards -X / +Z
        nx, nz = -dz / l, dx / l
        ring = []
        # Front/top face across width (-hw .. +hw)
        for i in range(n_seg + 1):
            u = i / n_seg
            y = -hw + 2. * hw * u
            ripple = .14 * sin(u * pi * 3. + si * .7) + .12 * sin(u * pi)
            ring.append(p.bm.verts.new((cx + nx * (th * .5 + ripple), y, cz + nz * (th * .5 + ripple))))
        # Back/bottom face across width (+hw .. -hw)
        for i in range(n_seg, -1, -1):
            u = i / n_seg
            y = -hw + 2. * hw * u
            ripple = .08 * cos(u * pi * 2. - si * .5)
            ring.append(p.bm.verts.new((cx - nx * (th * .5 + ripple), y, cz - nz * (th * .5 + ripple))))
        rings.append(ring)

    m = len(rings[0])
    for si in range(len(rings) - 1):
        v0, v1 = si / (len(rings) - 1), (si + 1) / (len(rings) - 1)
        for k in range(m):
            kn = (k + 1) % m
            u0, u1 = k / m, (k + 1) / m
            f = p.bm.faces.new((rings[si][k], rings[si][kn], rings[si + 1][kn], rings[si + 1][k]))
            made.append((f, ((u0, v0), (u1, v0), (u1, v1), (u0, v1))))
    p.export_raw(made)


def forge_pillar():
    """Tall riveted iron foundry chimney/smokestack (~3.8 m wide, ~18.2 m tall) with glowing mid-height slag vents."""
    p = Arena("ForgePillar", 407)
    p.fade = (-1., 18., .62)
    p.slot = 0
    # Heavy octagonal basalt & iron foundation plinth (rooted to -1.5 m for clean rim seating)
    p.profile_turn((0, 0, 0), ((-1.5, 2.15), (0., 2.05), (2.8, 1.85), (3.4, 1.68)), 8, "M_BasaltDark")
    for k in range(4):
        a = TAU * k / 4 + pi / 4
        p.stone(polar3(a, 1.82, 1.4), (.95, .85, 4.2), "ForgeIron", rot=(0, 0, a), bevel=.08, wear=0, taper=(.75, .75))
    # Tall tapered octagonal iron smokestack shaft (Z = 3.4..15.8 m)
    p.profile_turn((0, 0, 0), ((3.3, 1.65), (7.0, 1.52), (11.2, 1.40), (15.6, 1.28)), 8, "M_ForgeIron")
    # Protruding riveted iron & bronze collar bands
    for z, r, mat in ((3.5, 1.78, "ForgeBronze"), (6.8, 1.64, "ForgeIronEdge"), (11.1, 1.52, "ForgeIronEdge"), (15.2, 1.44, "ForgeBronze")):
        p.prism((0, 0, z), r, r, .48, 8, "M_" + mat, bevel=.08)
    # Four glowing slag furnace vents at mid-height (Z = 7.4..10.5 m)
    for k in range(4):
        a = TAU * k / 4
        p.stone(polar3(a, 1.48, 9.0), (.45, 1.05, 3.15), "ForgeIronEdge", rot=(0, 0, a), bevel=.06, wear=0)
        p.stone(polar3(a, 1.56, 9.0), (.32, .68, 2.55), "EmberGlow", rot=(0, 0, a), bevel=.03, wear=0)
        p.stone(polar3(a, 1.62, 9.0), (.20, .34, 1.85), "MoltenHot", rot=(0, 0, a), bevel=.02, wear=0)
        for lz in (8.1, 9.0, 9.9):
            p.stone(polar3(a, 1.66, lz), (.24, .82, .16), "ForgeIron", rot=(0, .35, a), bevel=.02, wear=0)
    # Flared iron foundry chimney crown + glowing exhaust throat (Z = 15.6..18.2 m)
    p.profile_turn((0, 0, 0), ((15.5, 1.32), (16.6, 1.76), (17.8, 1.72), (18.2, 1.45)), 8, "M_ForgeIron")
    p.prism((0, 0, 17.8), 1.28, 1.28, .55, 8, "M_EmberGlow", bevel=.08)
    for k in range(4):
        a = TAU * k / 4 + pi / 4
        p.hull([
            polar3(a, 1.25, 14.8), polar3(a, 1.95, 16.4), polar3(a, 1.88, 18.3),
            polar3(a, 1.28, 17.9), polar3(a + .14, 1.55, 16.8), polar3(a - .14, 1.55, 16.8),
        ], "ForgeIronEdge")
    p.export()


def forge_chain():
    """Chunky forged-iron hanging chain segment spanning 28 m along Y (Y in [-14, +14], sagging to Z = -4.5 m)."""
    p = Arena("ForgeChain", 408)
    p.fade = (-5., 1., .76)
    p.slot = 0
    span, sag = 28., 4.5

    def curve(t):
        u = 2. * t - 1.
        return Vector((0., span * .5 * u, -sag * (1. - u * u)))

    # Heavy shackle anchor cuffs at both ends (0, +/-14, 0)
    for sy in (-1., 1.):
        p.stone((0., sy * (span * .5), 0.), (1.05, .90, 1.05), "ForgeBronze", bevel=.12, wear=0)
    # 19 chunky interlocking alternating oval links following the catenary tangent
    links = 19
    for k in range(links):
        t0, t1 = (k + .5) / links, min(1., (k + .55) / links)
        c = curve(t0)
        tang = (curve(min(1., t0 + .02)) - curve(max(0., t0 - .02))).normalized()
        side_x = Vector((1., 0., 0.))
        side_z = tang.cross(side_x).normalized()
        a_axis = side_x if k % 2 == 0 else side_z
        # Oval ring along tang (+/-1.02 m) and a_axis (+/-0.46 m)
        pts = [c + tang * (cos(TAU * i / 8) * 1.04) + a_axis * (sin(TAU * i / 8) * .48) for i in range(8)]
        p.tube(pts, [.22] * 8, 5, "M_ForgeIron" if k % 2 == 0 else "M_ForgeIronEdge", loop=True)
    p.export()


def forge_crater():
    """Jagged volcanic caldera crater walls & glowing distant lava ridges (R = 62..210 m, peaks +25..+55 m, notch behind +X duck head)."""
    p = Arena("ForgeCrater", 409)
    p.fade = (-8., 54., .62)
    p.slot = 0

    # Inner jagged basalt crater cliffs (R = 88..114 m; pulled back to >= 114 m in +X duck-head cove so every vertex stays R >= 62 m)
    for k in range(20):
        a = TAU * (k + .5) / 20 + p.u(-.06, .06)
        gap = abs(a if a < pi else a - TAU)
        in_notch = gap < .36
        reach = p.u(116., 130.) if in_notch else p.u(90., 112.)
        h = p.u(11., 17.) if in_notch else p.u(24., 36.)
        s = reach * .18
        c = polar3(a, reach)
        out = [(cos(TAU * i / 7) * p.u(.82, 1.18), sin(TAU * i / 7) * p.u(.82, 1.20)) for i in range(7)]
        lean = Vector((cos(a) * -.10 * s, sin(a) * -.10 * s, 0.))
        def ring(t, w):
            return [c + lean * t + Vector((x * s * w, y * s * w, -8. + (h + 8.) * t + (.07 * h * (i % 2) if t > .45 else 0.))) for i, (x, y) in enumerate(out)]
        p.loft([ring(0., 1.18), ring(.38, .82), ring(.72, .46), ring(1., .10)], "M_CraterNear")
        # Glowing lava fissure cascades down every third non-notch inner cliff
        if not in_notch and k % 3 == 0:
            p.hull([
                c + polar3(a + pi, s * .68, -3.),
                c + polar3(a + pi, s * .40, h * .48),
                c + polar3(a + pi, s * .18, h * .82),
                c + polar3(a + pi + .16, s * .52, h * .25),
                c + polar3(a + pi - .16, s * .52, h * .25),
            ], "EmberGrout")

    # Outer towering caldera ridge & distant glowing lava ridges (R = 152..210 m, peaks +32..+55 m)
    for k in range(18):
        a = TAU * (k + .5) / 18 + p.u(-.07, .07)
        gap = abs(a if a < pi else a - TAU)
        in_notch = gap < .34
        reach = p.u(168., 210.) if not in_notch else p.u(188., 210.)
        h = p.u(18., 24.) if in_notch else p.u(34., 55.)
        s = reach * .20
        c = polar3(a, reach)
        out = [(cos(TAU * i / 7) * p.u(.84, 1.22), sin(TAU * i / 7) * p.u(.84, 1.24)) for i in range(7)]
        lean = Vector((p.u(-.16, .16) * s, p.u(-.16, .16) * s, 0.))
        def outer_ring(t, w):
            return [c + lean * t + Vector((x * s * w, y * s * w, -10. + (h + 10.) * t + (.08 * h * (i % 2) if t > .5 else 0.))) for i, (x, y) in enumerate(out)]
        p.loft([outer_ring(0., 1.22), outer_ring(.35, .82), outer_ring(.70, .42), outer_ring(1., .06)], "M_CraterFar")
        if k % 2 == 0 and not in_notch:
            p.hull([
                c + polar3(a + pi, s * .55, h * .18),
                c + polar3(a + pi, s * .25, h * .65),
                c + polar3(a + pi + .12, s * .38, h * .42),
                c + polar3(a + pi - .12, s * .38, h * .42),
            ], "EmberGlow")

    # Volcanic slag crags along the outer moat shoreline (R = 68..78 m, keeping +X duck-head cove completely clear)
    for k in range(28):
        a = TAU * k / 28 + p.u(-.06, .06)
        gap = abs(a if a < pi else a - TAU)
        if gap < .34:
            continue
        r = p.u(68., 78.)
        s = p.u(2.6, 4.8)
        p.rock(polar3(a, r, -1.6), (s, s * p.u(.6, 1.0), s * p.u(.55, 1.15)), "SlagDark" if k % 3 else "BasaltDark", count=10)
    p.export()


Arena.export_raw = export_raw

MESHES = {
    "HallFloor": hall_floor, "HallWall": lambda: window_wall("HallWall", 21, False), "HallWallBroken": lambda: window_wall("HallWallBroken", 22, True),
    "Crow": crow_colossus, "CrowWing": crow_wing, "HallSteps": hall_steps, "HallPier": hall_pier, "Throne": throne, "CrowGuard": crow_guard, "HallBrazier": hall_brazier, "Chandelier": lambda: chandelier(False),
    "ChandelierFallen": lambda: chandelier(True), "HallChain": hall_chain, "HallRib": hall_rib, "HallBanner": hall_banner, "HallSpires": hall_spires,
    "StormRing": storm_ring, "CloudSea": cloud_sea,
    "GardenFloor": garden_floor, "Torii": torii, "MapleRed": lambda: maple("MapleRed", 33, ("LeafRed", "LeafOrange", "VermilionDark"), 8.5), "MapleGold": lambda: maple("MapleGold", 34, ("LeafOrange", "LeafGold", "LeafRed"), 7.),
    "Lantern": stone_lantern, "GardenRocks": garden_rocks, "TeaDeck": tea_deck, "LanternString": lantern_string, "LanternPole": lambda: lantern_string(True), "Pagoda": pagoda, "Hills": autumn_hills,
    "SunDisc": lambda: sky_disc("SunDisc", "SunDisc", 41), "MoonDisc": lambda: sky_disc("MoonDisc", "MoonDisc", 42), "Lilies": pond, "Water": water, "Bridge": red_bridge,
    "SkyLanterns": sky_lanterns, "LeafFall": falling_leaves,
    "BoardFloor": board_floor, "Pawn": pawn, "PawnBroken": lambda: pawn(True), "IceKing": lambda: chess_monarch("IceKing", 53, "Navy", "NavyEdge", False), "IceQueen": lambda: chess_monarch("IceQueen", 54, "Ivory", "Snow", True),
    "Rampart": rampart, "KeepTower": keep_tower, "IceTerrace": ice_terrace, "Peaks": frozen_peaks, "Lake": frozen_lake, "IceCracks": ice_cracks,
    "SnowFall": lambda: flakes("SnowFall", 61, 900), "Blizzard": lambda: flakes("Blizzard", 62, 2600), "Aurora": aurora,
    "ForgeFloor": forge_floor, "ForgeLava": forge_lava, "ForgeIsland": forge_island, "ForgeAnvil": forge_anvil,
    "ForgeDuckHead": forge_duck_head, "ForgePour": forge_pour, "ForgePillar": forge_pillar, "ForgeChain": forge_chain,
    "ForgeCrater": forge_crater, "ForgeEmbers": lambda: flakes("ForgeEmbers", 404, 1400),
}


def main():
    wanted = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    for name in wanted or MESHES:
        MESHES[name]()


if __name__ == "__main__":
    main()
