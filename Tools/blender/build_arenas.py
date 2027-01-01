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
from arena_palette import PALETTE  # noqa: E402
from build_campaign_biome_assets import OUT_DIR, TAU  # noqa: E402
from build_place_props import Prop  # noqa: E402

sin, cos, pi = math.sin, math.cos, math.pi
NAMES = list(PALETTE)
SLOTS = ("Paint", "Soft", "Cloth")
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
        bm, palette = self.bm, len(NAMES)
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
    # A worn kerb at the rim and the rock below it
    for k in range(72):
        a = TAU * (k + .5) / 72
        if p.rng.random() < .12:
            continue
        p.stone(polar3(a, 58.5, .18), (1.5, 4.9, p.u(.9, 1.5)), "HallStone", rot=(0, 0, a), bevel=.14)
    rings = [[polar3(TAU * k / 48, r, z) for k in range(48)] for r, z in ((59.4, -.1), (58.8, -3.), (53., -9.), (55., -16.))]
    p.loft(rings, "M_HallDark", cap_start=False, cap_end=False)
    p.export()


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
            drop = -9. * t * (1. - (.14 * (1 - abs(abs(y) * 2 - 1)) + .0) * 0) + (1.1 * (1 - abs(y)) if r == rows else 0.)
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


Arena.export_raw = export_raw

MESHES = {
    "HallFloor": hall_floor, "HallWall": lambda: window_wall("HallWall", 21, False), "HallWallBroken": lambda: window_wall("HallWallBroken", 22, True),
    "Crow": crow_colossus, "CrowWing": crow_wing, "HallSteps": hall_steps, "HallPier": hall_pier, "Chandelier": lambda: chandelier(False),
    "ChandelierFallen": lambda: chandelier(True), "HallChain": hall_chain, "HallRib": hall_rib, "HallBanner": hall_banner, "HallSpires": hall_spires,
    "StormRing": storm_ring, "CloudSea": cloud_sea,
}


def main():
    wanted = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    for name in wanted or MESHES:
        MESHES[name]()


if __name__ == "__main__":
    main()
