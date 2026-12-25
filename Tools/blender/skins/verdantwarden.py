"""Bramble's skins."""
import random
import sys
from math import cos, pi, radians, sin, tau
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from skinlib import b, build, main  # noqa: E402
import bmesh  # noqa: E402
from mathutils import Euler, Vector  # noqa: E402

CAP = ("GiantMushroomCap", "MushroomSpot", "Antler", "SporePod")
TANK = ("BioTank", "TankValve", "TankCageBar", "BrassAlchemyPipe")


def fringe(rows, mat, count, x=0.0):
    """Ragged skirt of straw or bark: rows are (z, radius, tooth), and odd points reach a tooth further out and down."""
    lofts = []
    for z, r, tooth in rows:
        lofts.append([Vector((x + (r + tooth * (i % 2)) * cos(i * tau / count), (r + tooth * (i % 2)) * 1.08 * sin(i * tau / count),
                              z - tooth * .7 * (i % 2))) for i in range(count)])
    return b.add_loft(lofts, mat, smooth=False, name="Fringe")


def leaf(at, tip, width, mat):
    at, tip = Vector(at), Vector(tip)
    return b.add_ribbon([at, at.lerp(tip, .45) + Vector((0, 0, .025)), tip], [width * .35, width, width * .1],
                        [.012, .03, .008], mat, normal_hint=(-.3, .5, .8), name="Leaf")


class Pumpkin:
    def __init__(self, center, rx, ry, rz, ribs=10, depth=.17, rot=(0, 0, 0)):
        self.c, self.r, self.ribs, self.depth = Vector(center), (rx, ry, rz), ribs, depth
        self.m = Euler(rot, "XYZ").to_matrix()

    def at(self, a, t, out=0.0):
        """Surface point at angle a and height t (-1 bottom, 1 top)."""
        rx, ry, rz = self.r
        squash = max(0., 1 - abs(t) ** 2.6) ** .5
        rib = 1 - self.depth * (1 - abs(cos(a * self.ribs / 2)) ** .8)
        dip = .16 * max(0., abs(t) - .8) / .2
        k = max(squash, .16) * rib
        return self.c + self.m @ Vector(((rx * k + out) * cos(a), (ry * k + out) * sin(a), rz * (t - dip * t)))

    def body(self, mat, inside=None, steps=(-1, -.86, -.55, -.15, .3, .66, .9, 1)):
        n = self.ribs * 2
        rows = [[self.at(i * tau / n, t) for i in range(n)] for t in steps]
        return b.add_loft(rows, mat, bands={"start": inside or mat}, smooth=False, name="Pumpkin")

    def carve(self, tris, mat, rim, yaw=0.0):
        """Glowing cut-outs. tris: triangles of (degrees, height), each wrapped on to the ribs, over a slightly larger dark rim."""
        for grow, out, m in ((1.22, .012, rim), (1.0, .022, mat)):
            for tri in tris:
                mid = [sum(p[k] for p in tri) / 3 for k in (0, 1)]
                pts = [[mid[k] + (p[k] - mid[k]) * grow for k in (0, 1)] for p in tri]
                bm = bmesh.new()
                n = 4
                grid = {}
                for i in range(n + 1):
                    for j in range(n + 1 - i):
                        w = (i / n, j / n, 1 - (i + j) / n)
                        a, t = (sum(w[q] * pts[q][k] for q in range(3)) for k in (0, 1))
                        grid[i, j] = bm.verts.new(self.at(radians(a + yaw), t, out))
                for i in range(n):
                    for j in range(n - i):
                        bm.faces.new((grid[i, j], grid[i + 1, j], grid[i, j + 1]))
                        if i + j < n - 1:
                            bm.faces.new((grid[i + 1, j], grid[i + 1, j + 1], grid[i, j + 1]))
                flip = (self.m @ Vector((cos(radians(mid[0] + yaw)), sin(radians(mid[0] + yaw)), 0)))
                bm.normal_update()
                if sum((f.normal.dot(flip) for f in bm.faces)) < 0:
                    bmesh.ops.reverse_faces(bm, faces=bm.faces[:])
                mesh = b.bpy.data.meshes.new("Carving")
                bm.to_mesh(mesh)
                bm.free()
                mesh.materials.append(m)
                obj = b.bpy.data.objects.new("Carving", mesh)
                b.bpy.context.collection.objects.link(obj)
                b.PARTS.append(obj)


def harvest_king():
    def add(m):
        skin = m("VerdantWardenPumpkin", "d95f10", 0, .5, 0)
        vine = m("VerdantWardenVine", "56702a", 0, .7, 0)
        straw = m("VerdantWardenStraw", "e6bd62", 0, .8, 0)
        light, gold, bark, dark = m("VerdantWardenLight"), m("VerdantWardenTrim"), m("VerdantWardenAccent"), m("PortraitLeather")
        hat = Pumpkin((.02, 0, 1.47), .46, .53, .25, rot=(radians(-5), radians(-5), 0))
        hat.body(skin, dark)
        # A lopsided grin in front, a crescent and stars behind: the rear is what the player looks at.
        hat.carve([((13, -.02), (37, .10), (21, .52)), ((-13, -.02), (-37, .10), (-21, .52)),
                   ((-34, -.22), (-12, -.30), (-22, -.62)), ((-14, -.30), (14, -.30), (0, -.68)),
                   ((34, -.22), (12, -.30), (22, -.62))], light, dark)
        hat.carve([((-34, .45), (-8, .10), (-30, -.10)), ((34, .45), (8, .10), (30, -.10)), ((-20, -.28), (20, -.28), (0, -.62))],
                  light, dark, yaw=180)
        # Crown of gold points round a crooked stem
        top = hat.at(0, 1) * .5 + hat.at(pi, 1) * .5
        b.add_cyl(top + Vector((0, 0, -.05)), top + Vector((0, 0, .06)), .17, .185, gold, segs=10, smooth=False, name="Crown")
        for i in range(5):
            a = i * tau / 5
            d = Vector((cos(a), sin(a), 0))
            b.add_cyl(top + d * .155 + Vector((0, 0, .04)), top + d * .205 + Vector((0, 0, .20)), .062, .004, gold, segs=4, smooth=False, name="CrownPoint")
        b.add_tube([top + Vector(p) for p in ((0, 0, 0), (0, 0, .12), (-.03, .03, .22), (-.11, .07, .28))],
                   [.085, .06, .05, .062], vine, segs=6, smooth=False, name="Stem")
        # Vine
        pts = [hat.at(radians(a), t, .02) for a, t in ((60, .92), (78, .62), (92, .25), (112, -.1), (128, -.45))]
        b.add_tube(pts + [pts[-1] + Vector((-.03, .02, -.14)), pts[-1] + Vector((.02, .05, -.25))],
                   [.03, .028, .026, .024, .022, .016, .006], vine, segs=5, name="Vine")
        for i, (dx, dy, dz) in ((1, (.14, .12, .10)), (2, (-.12, .16, .05)), (3, (.13, .15, -.02)), (5, (-.13, .08, -.05))):
            leaf(pts[min(i, 4)] + (Vector((-.03, .02, -.14)) if i == 5 else Vector()),
                 pts[min(i, 4)] + Vector((dx, dy, dz)), .20, vine)
        fringe([(.99, .20, 0), (.93, .30, .03), (.80, .40, .10), (.86, .25, 0)], straw, 26, x=.03)
        fringe([(.40, .345, 0), (.36, .36, .02), (.27, .37, .06), (.33, .30, 0)], straw, 26, x=-.01)
        gourd = Pumpkin((.0, .45, 1.03), .115, .115, .085, ribs=7)
        gourd.body(skin, steps=(-1, -.6, 0, .6, 1))
        b.add_tube([(0, .45, 1.09), (0, .45, 1.15), (.03, .47, 1.19)], [.025, .018, .016], vine, segs=5, name="Stem")

    build("VerdantWarden_HarvestKing", {
        "VerdantWardenPlate": ("7c3a1b", 0, .7, 0), "VerdantWardenTrim": ("d9a032", .8, .3, 0),
        "VerdantWardenAccent": ("43261a", 0, .8, 0), "VerdantWardenDown": ("f1e4c6", 0, .56, 0),
        "VerdantWardenLight": ("ffb60c", 0, .4, 1.7)}, drop=CAP + ("HipVial",), add=add, weapon={
        "WepGlowEmerald": ("ffb60c", .05, .3, 1.7)})


def bee(at, yaw, pitch, amber, dark, wing, s=1.0):
    m = Euler((0, radians(pitch), radians(yaw)), "XYZ").to_matrix()
    at = Vector(at)
    rows = [b._ring(at + m @ Vector((x * s, 0, 0)), m @ Vector((0, r * s, 0)), m @ Vector((0, 0, r * .95 * s)), count=7)
            for x, r in ((-.115, .008), (-.075, .045), (-.035, .062), (.005, .064), (.045, .055), (.06, .046), (.10, .03))]
    b.add_loft(rows, amber, bands={0: dark, 2: dark, 4: dark, 5: dark, "end": dark}, smooth=False, name="Bee")
    for side in (-1, 1):
        b.add_ribbon([at + m @ (Vector(p) * s) for p in ((.01, side * .02, .05), (-.03, side * .09, .11), (-.06, side * .15, .13))],
                     [.03 * s, .085 * s, .04 * s], [.01, .012, .008], wing, normal_hint=m @ Vector((0, -side * .4, 1)), name="BeeWing")


def hive_keeper():
    def add(m):
        straw = m("VerdantWardenStraw", "d3a95c", 0, .8, 0)
        coil = m("VerdantWardenCoil", "7d4e1e", 0, .85, 0)
        honey_mat = m("VerdantWardenHoney", "e48800", 0, .4, .45)
        wing = m("VerdantWardenWing", "eef6fa", 0, .3, .25)
        plate, light, wood, dark = m("VerdantWardenPlate"), m("VerdantWardenLight"), m("VerdantWardenAccent"), m("PortraitLeather")
        # Bee-striped torso
        b.add_shell([(.23, -.02, .24, .26), (.33, -.02, .33, .32), (.43, -.01, .36, .35), (.55, .0, .37, .37), (.67, .02, .37, .38),
                     (.79, .04, .335, .355), (.92, .05, .23, .24)], plate, bands={0: dark, 2: dark, 4: dark}, count=10, smooth=False, name="Stripes")
        # Straw skep: fat coils with a dark groove between them
        prof = [(1.235, .0, .25, .25)]
        bands = {}
        for z, r in ((1.27, .47), (1.365, .445), (1.46, .405), (1.555, .345), (1.65, .265), (1.735, .16)):
            bands[len(prof)] = straw
            prof += [(z - .035, .0, r, r * 1.05), (z + .035, .0, r * .985, r * 1.035), (z + .048, .0, r * .87, r * .92)]
            bands[len(prof) - 2] = bands[len(prof) - 1] = coil
        prof.append((1.80, 0, .05, .05))
        skep = b.add_shell(prof, straw, bands=bands, count=14, smooth=False, name="Skep")
        tilt = Euler((radians(-5), radians(-5), 0)).to_matrix().to_4x4()
        pivot = b.Matrix.Translation((.02, 0, 1.27))
        place = pivot @ tilt @ b.Matrix.Translation((0, 0, -1.27))
        skep.data.transform(place)
        P = lambda *p: place @ Vector(p)  # noqa: E731
        for yaw in (0, pi):
            x = cos(yaw)
            b.add_cyl(P(x * .32, 0, 1.45), P(x * .49, 0, 1.42), .115, .105, wood, segs=8, smooth=False, name="Door")
            b.add_cyl(P(x * .40, 0, 1.44), P(x * .50, 0, 1.42), .075, .072, light, segs=8, smooth=False, name="DoorGlow")
        # Honey poured over the crown, running down in fat drips
        n = 20
        drips = [.02, .10, .20, .08, .01, .06, .15, .27, .12, .02, .05, .17, .09, .01, .10, .24, .10, .02, .13, .05]
        line = [(1.835, .05), (1.82, .13), (1.76, .235), (1.665, .325), (1.57, .40), (1.475, .455), (1.38, .49)]

        def honey(i, z, out=0.0):
            for (z0, r0), (z1, r1) in zip(line, line[1:]):
                if z >= z1:
                    break
            rad = r0 + (r1 - r0) * (z0 - z) / (z0 - z1) + out
            return P(rad * cos(i * tau / n), rad * 1.04 * sin(i * tau / n), z)

        ends = [1.70 - d for d in drips]
        b.add_loft([[honey(i, 1.835) for i in range(n)], [honey(i, 1.79) for i in range(n)], [honey(i, 1.73) for i in range(n)],
                    [honey(i, (1.73 + e) / 2) for i, e in enumerate(ends)], [honey(i, e, .012) for i, e in enumerate(ends)],
                    [honey(i, e - .02, -.05) for i, e in enumerate(ends)]], honey_mat, cap_end=False, smooth=False, name="Honey")
        # Honeycomb pauldrons
        for side in (-1, 1):
            m3 = Euler((side * radians(-38), 0, 0)).to_matrix()
            at = Vector((0, side * .43, .87))
            cells = [(0, 0)] + [(.128 * cos(i * tau / 6 + pi / 6), .128 * sin(i * tau / 6 + pi / 6)) for i in range(6)]
            for i, (x, y) in enumerate(cells):
                lift = .05 if i == 0 else 0
                p0, p1 = at + m3 @ Vector((x, y, -.07)), at + m3 @ Vector((x, y, .05 + lift))
                b.add_cyl(p0, p1, .072, .072, plate, segs=6, smooth=False, name="Cell")
                n = m3 @ Vector((0, 0, 1))
                b.add_cyl(p1 - n * .01, p1 + n * .012, .05, .046, light if i in (0, 2, 4) else dark, segs=6, smooth=False, name="CellFill")
        # Honey jar with a dipper
        b.add_shell([(.36, -.42, .15, .17), (.42, -.42, .20, .22), (.84, -.42, .20, .22), (.93, -.42, .14, .16), (.97, -.42, .14, .16)],
                    honey_mat, count=8, phase=pi / 8, smooth=False, name="Jar")
        b.add_shell([(.33, -.42, .19, .21), (.45, -.42, .222, .242)], wood, count=8, phase=pi / 8, smooth=False, name="JarBase")
        b.add_shell([(.82, -.42, .212, .232), (.86, -.42, .212, .232)], wood, count=8, phase=pi / 8, smooth=False, name="JarBand")
        b.add_shell([(.95, -.42, .18, .20), (1.03, -.42, .17, .19)], straw, count=8, phase=pi / 8, smooth=False, name="JarLid")
        for y, z in ((0, .72), (-.075, .59), (.075, .59)):
            b.add_cyl((-.59, y, z), (-.632, y, z), .072, .07, dark, segs=6, smooth=False, name="Label")
            b.add_cyl((-.61, y, z), (-.642, y, z), .05, .048, plate, segs=6, smooth=False, name="LabelCell")
        amber = plate
        bee(P(.12, .36, 1.70), 60, -20, amber, dark, wing, 1.25)
        bee(P(-.30, -.27, 1.72), 215, -20, amber, dark, wing, 1.25)
        bee(P(-.42, .30, 1.54), 120, -35, amber, dark, wing, 1.1)
        bee((.05, .47, 1.03), 20, -10, amber, dark, wing, 1.0)

    build("VerdantWarden_HiveKeeper", {
        "VerdantWardenPlate": ("f0b429", .05, .5, 0), "VerdantWardenTrim": ("f0c04a", .75, .3, 0),
        "VerdantWardenAccent": ("5a3519", 0, .75, 0), "VerdantWardenDown": ("f6ecd2", 0, .56, 0),
        "VerdantWardenLight": ("ffb010", 0, .3, 1.6)},
        drop=CAP + TANK + ("BarkPauldron", "BarkRim", "BrassManifold", "BarkTorso"), add=add, weapon={
        "WepGlowEmerald": ("ffb010", .05, .3, 1.6)})


def blossom(at, r, mats, rng, flat=.72):
    """Faceted cloud: sunlit top, body, shaded underside."""
    top, mid, low = mats
    bm = bmesh.new()
    bmesh.ops.create_icosphere(bm, subdivisions=1, radius=1)
    turn = Euler((rng.uniform(0, 6), rng.uniform(0, 6), rng.uniform(0, 6))).to_matrix()
    for v in bm.verts:
        p = (turn @ v.co) * rng.uniform(.86, 1.12)
        v.co = Vector(at) + Vector((p.x * r, p.y * r, p.z * r * flat))
    bm.normal_update()
    for f in bm.faces:
        f.material_index = 0 if f.normal.z > .55 else 2 if f.normal.z < -.35 else 1
    return b._register_bmesh(bm, "Blossom", [top, mid, low])


def flower(at, out, r, petal, heart):
    out = Vector(out).normalized()
    u, v = b._ortho_frame(out)
    at = Vector(at)
    bm = bmesh.new()
    c = bm.verts.new(at)
    ring = []
    for i in range(10):
        a = i * tau / 10
        k = r if i % 2 == 0 else r * .5
        ring.append(bm.verts.new(at + (u * cos(a) + v * sin(a)) * k + out * (.35 * r if i % 2 == 0 else .12 * r)))
    back = bm.verts.new(at - out * r * .3)
    for i in range(10):
        bm.faces.new((c, ring[i], ring[(i + 1) % 10]))
        bm.faces.new((back, ring[(i + 1) % 10], ring[i]))
    b._register_bmesh(bm, "Flower", petal)
    b.add_prism(at + out * r * .1, r * .22, r * .22, r * .3, heart, sides=4, name="FlowerHeart")


def lantern(hook, length, cord, frame, light, s=1.0):
    hook = Vector(hook)
    z = hook.z - length
    b.add_cyl(hook, (hook.x, hook.y, z), .010, .010, cord, segs=4, name="Cord")
    b.add_shell([(z - .20 * s, hook.x, .05 * s, .05 * s), (z - .15 * s, hook.x, .085 * s, .085 * s), (z - .08 * s, hook.x, .085 * s, .085 * s),
                 (z - .03 * s, hook.x, .05 * s, .05 * s)], light, y=hook.y, count=7, smooth=False, name="LanternGlow")
    for lo, hi, r in ((-.235, -.19, .06), (-.04, .015, .07), (-.123, -.107, .093)):
        b.add_cyl((hook.x, hook.y, z + lo * s), (hook.x, hook.y, z + hi * s), r * s, r * s, frame, segs=7, smooth=False, name="LanternFrame")


def elder_blossom():
    def add(m):
        rng = random.Random(7)
        pinks = (m("VerdantWardenPetalLight", "ffd0e0", 0, .7, 0), m("VerdantWardenPetal", "ee86ab", 0, .7, 0),
                 m("VerdantWardenPetalDeep", "b84d7c", 0, .75, 0))
        moss = m("VerdantWardenMoss", "4a6330", 0, .85, 0)
        bark, dark, light, gold = m("VerdantWardenPlate"), m("VerdantWardenAccent"), m("VerdantWardenLight"), m("VerdantWardenTrim")
        # Trunk up the back, and boughs that carry the canopy
        b.add_tube([(-.34, 0, .30), (-.38, .02, .52), (-.40, -.02, .80), (-.36, .02, 1.08), (-.24, 0, 1.32), (-.14, .02, 1.52)],
                   [(.19, .16), (.155, .14), (.13, .125), (.135, .13), (.15, .14), (.12, .12)], dark, segs=8, smooth=False, name="Trunk")
        for s in (-1, 1):
            b.add_tube([(-.33, s * .10, .48), (-.36, s * .22, .36), (-.30, s * .30, .27)], [.07, .05, .02], dark, segs=5, smooth=False, name="Root")
            b.add_tube([(-.36, s * .06, 1.0), (-.26, s * .24, 1.10), (-.06, s * .40, 1.02), (.06, s * .48, .86), (.10, s * .47, .70)],
                       [.075, .075, .07, .05, .018], dark, segs=6, smooth=False, name="ShoulderRoot")
            b.add_tube([(-.34, s * .08, .88), (-.24, s * .30, .96), (-.12, s * .44, .86), (-.12, s * .50, .72)],
                       [.06, .06, .045, .015], dark, segs=5, smooth=False, name="ShoulderRoot")
        boughs = [((-.22, .02, 1.34), (-.12, .26, 1.44), (.02, .52, 1.60)), ((-.22, -.02, 1.34), (-.14, -.26, 1.46), (-.08, -.52, 1.62)),
                  ((-.20, 0, 1.40), (.04, .04, 1.52), (.26, .06, 1.62)), ((-.26, 0, 1.30), (-.42, .10, 1.44), (-.56, .20, 1.58)),
                  ((-.26, 0, 1.30), (-.42, -.12, 1.46), (-.54, -.24, 1.62))]
        for pts in boughs:
            b.add_tube(pts, [.085, .06, .035], dark, segs=5, smooth=False, name="Bough")
        # Bark hood gripping the head, so the tree grows out of him
        b.add_shell([(1.20, -.02, .245, .255), (1.27, 0, .235, .245), (1.34, -.03, .16, .17)], dark, count=9, smooth=False, name="Hood")
        for at, r in (((-.10, 0, 1.84), .30), ((.02, .50, 1.66), .27), ((-.10, -.50, 1.70), .26), ((.24, .05, 1.64), .235),
                      ((-.55, .22, 1.64), .25), ((-.52, -.26, 1.68), .24), ((-.02, .27, 1.77), .24), ((-.08, -.27, 1.80), .24), ((-.36, .02, 1.80), .24),
                      ((.20, .34, 1.58), .15), ((.16, -.32, 1.60), .15), ((-.30, .56, 1.60), .16), ((-.32, -.55, 1.64), .16), ((-.74, 0, 1.60), .15)):
            blossom(at, r, pinks, rng)
        for at, out in (((.30, -.18, 1.66), (1, -.6, .3)), ((.24, .30, 1.72), (1, .5, .5)), ((-.66, 0, 1.76), (-1, 0, .4)),
                        ((-.72, .30, 1.72), (-1, .4, .4)), ((-.46, -.44, 1.72), (-.8, -.7, .3))):
            flower(at, out, .10, pinks[0], light)
        lantern((.06, .60, 1.52), .16, dark, dark, light, 1.1)
        lantern((-.60, .38, 1.52), .08, dark, dark, light, 1.1)
        lantern((-.52, -.36, 1.54), .10, dark, dark, light, 1.0)
        # Moss on the shoulders and trunk, and a beard
        for at, size in (((-.04, .42, 1.06), (.24, .15, .06)), ((-.08, -.40, 1.06), (.22, .15, .06)), ((-.44, 0, .98), (.14, .22, .07))):
            b.add_box(at, size, moss, rot=(radians(-14 if at[1] > 0 else 14), 0, .2), bevel=.02, taper_top=(.7, .7), name="Moss")
        fringe([(.98, .19, 0), (.93, .27, .03), (.84, .31, .09), (.88, .22, 0)], moss, 18, x=.05)
        for s in (-1, 1):
            flower((.30, s * .20, .84), (1, s * .5, .4), .062, pinks[1], light)

    build("VerdantWarden_ElderBlossom", {
        "VerdantWardenPlate": ("8a6552", 0, .8, 0), "VerdantWardenTrim": ("e0b27a", .5, .4, 0),
        "VerdantWardenAccent": ("5a392e", 0, .85, 0), "VerdantWardenDown": ("f7ece6", 0, .56, 0),
        "VerdantWardenLight": ("ff4f92", 0, .2, 1.1)},
        drop=CAP + TANK + ("BarkPauldron", "BarkRim", "BrassManifold"), add=add, weapon={
        "WepGlowEmerald": ("ff4f92", .05, .14, 1.2), "WepIron": ("5a392e", .1, .7, 0)})


SKINS = {"VerdantWarden_HarvestKing": harvest_king, "VerdantWarden_HiveKeeper": hive_keeper, "VerdantWarden_ElderBlossom": elder_blossom}

if __name__ == "__main__":
    main(SKINS)
