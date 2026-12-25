"""Ironbeak's skins, and the small sculpting helpers strider.py shares."""
import random
import sys
from math import cos, pi, radians, sin, tau
from pathlib import Path

import bmesh
import bpy
from mathutils import Matrix, Vector
from mathutils.bvhtree import BVHTree

sys.path.insert(0, str(Path(__file__).resolve().parent))
from skinlib import b, build, main, studio  # noqa: E402


def spike(p, d, length, r, mat, sides=5, name="Spike"):
    """Crystal or icicle: swells a third of the way along d, then runs to a point."""
    p, d = Vector(p), Vector(d).normalized() * length
    return b.add_tube([p, p + d * .34, p + d], [r * .78, r, 0], mat, segs=sides, cap_end=False, smooth=False, name=name)


def rock(center, size, mat, seed, points=16, name="Rock"):
    """Hull of jittered points on a boxy ellipsoid."""
    rnd = random.Random(seed)
    bm = bmesh.new()
    for i in range(points):
        z = 1 - 2 * (i + .5) / points
        a = i * pi * (3 - 5 ** .5) + rnd.uniform(-.35, .35)
        r = (1 - z * z) ** .5
        d = [c / abs(c) * abs(c) ** .7 if c else 0 for c in (r * cos(a), r * sin(a), z)]
        bm.verts.new([center[k] + size[k] * d[k] * rnd.uniform(.86, 1.08) for k in range(3)])
    hull = bmesh.ops.convex_hull(bm, input=bm.verts[:])
    bmesh.ops.delete(bm, geom=list({v for v in hull["geom_interior"] + hull["geom_unused"] if isinstance(v, bmesh.types.BMVert)}), context="VERTS")
    return b._register_bmesh(bm, name, mat)


def crack(obj, center, dirs, mat, width=.02, steps=3):
    """Glowing seam laid on obj where rays from outside towards center first meet it. dirs: the seam seen from center."""
    bm = bmesh.new()
    bm.from_mesh(obj.data)
    tree = BVHTree.FromBMesh(bm)
    bm.free()
    c, hits = Vector(center), []
    dirs = [Vector(d).normalized() for d in dirs]
    path = [dirs[i].lerp(dirs[i + 1], k / steps) for i in range(len(dirs) - 1) for k in range(steps)] + [dirs[-1]]
    for d in path:
        at, nrm, *_ = tree.ray_cast(c + d.normalized() * 2, -d)
        if at:
            hits.append((at, nrm))
    rows = []
    for i, (at, nrm) in enumerate(hits):
        along = hits[min(i + 1, len(hits) - 1)][0] - hits[max(i - 1, 0)][0]
        side = along.cross(nrm).normalized() * width * (.5 if i in (0, len(hits) - 1) else 1 if i % 2 else .72)
        rows.append([at + side + nrm * .002, at + nrm * .010, at - side + nrm * .002, at - nrm * .015])
    b.add_loft(rows, mat, smooth=False, name="Crack")


def dome(center, radius, opening, mat, inner, pitch=0, segs=14, wall=.03, stretch=1.0, bands=None, name="Dome"):
    """Helmet: a sphere with a hole facing +X, opening = half angle of the hole in degrees. Lined, so it is solid from every side."""
    c, rot = Vector(center), Matrix.Rotation(radians(-pitch), 3, "Y")
    rows = []
    n = 6
    angles = [(radius, 172 - (172 - opening) * i / n) for i in range(n + 1)]
    angles += [(radius - wall, opening + 1), (radius - wall, 78), (radius - wall, 100)]
    for r, deg in angles:
        x, y = r * cos(radians(deg)), r * sin(radians(deg))
        rows.append([c + rot @ v for v in b._ring((x, 0, 0), (0, y, 0), (0, 0, y * stretch), count=segs, phase=pi / segs)])
    return b.add_loft(rows, mat, bands={**(bands or {}), n + 1: inner, n + 2: inner}, cap_end=False, smooth=False, name=name)


def ring(center, axis, r, mat, tube=.03, segs=14, minor=5, name="Ring"):
    """Torus around any axis."""
    rot = Vector((0, 0, 1)).rotation_difference(Vector(axis)).to_euler()
    return b.add_torus(center, r, tube, mat, rot=tuple(rot), major_segs=segs, minor_segs=minor, name=name)


def rivets(center, axis, r, count, mat, size=.016, phase=0.0):
    u, v = b._ortho_frame(Vector(axis))
    for p in b._ring(center, u * r, v * r, count=count, phase=phase):
        b.add_prism(p, size, size, size, mat, name="Rivet")


def eye(s, x, y, z, r, rim, pupil, glint, yaw=22):
    """Dark duck eye with a rim and a catch light."""
    b.add_jewel(x, s * y, z, r, rim, pupil, yaw=radians(s * yaw), count=8, name="Eye")
    b.add_prism((x + r * .52, s * y - r * .1, z + r * .3), r * .24, r * .24, r * .24, glint, name="EyeGlint")


def zoom(hero, lens):
    """Pull the portrait back for tall headgear."""
    studio.PORTRAIT_SPECS[hero]["lens"] = lens


def frostforged():
    zoom("Aegis", 51)

    def add(m):
        ice = m("AegisIce", "5cc4f2", .05, .1, .55)
        frost = m("AegisFrost", "f3faff", 0, .75, .05)
        for s in (-1, 1):
            # One tall crystal, smaller ones fanning away from it
            for x, y, dx, dy, h, r in ((-.05, .49, -.10, .34, .46, .062), (-.17, .47, -.50, .30, .30, .046), (.08, .48, .34, .30, .30, .048),
                                       (-.10, .56, -.15, .95, .28, .042), (.05, .56, .25, 1.0, .20, .036), (.13, .42, .7, .1, .15, .030)):
                spike((x, s * y, .985), (dx, s * dy, 1), h, r, ice, name="IceCrystal")
            b.add_box((-.02, s * .485, 1.01), (.37, .21, .055), frost, rot=(s * radians(-14), 0, 0), bevel=.014, taper_top=(.86, .8), name="FrostCap")
            for x, h in ((-.15, .14), (-.05, .09), (.06, .17), (.13, .08)):
                spike((x, s * .583, 1.0), (0, s * .10, -1), h, .036, frost, sides=4, name="FrostDrip")
            # Icicles, outboard of the wing and behind the gun hand
            for x, h in ((-.20, .08), (-.13, .12), (-.055, .09), (.02, .06)):
                spike((x, s * .515, .675), (0, s * .08, -1), h, .024, ice, name="Icicle")
            for x, z, h in ((.03, 1.475, .10), (-.05, 1.465, .16), (-.13, 1.45, .09)):
                spike((x, s * .258, z), (0, s * .05, -1), h, .02, ice, sides=4, name="CageIcicle")
            # The stacks froze solid and burst
            for dx, dy, h, r in ((-.25, .22, .26, .052), (-.9, .2, .15, .034), (.35, .8, .16, .034), (.2, -.5, .13, .03)):
                spike((-.505, s * .385, 1.65), (dx, s * dy, 1), h, r, ice, name="StackIce")
        rows = [[(.05 + r * cos(i * tau / 12), r * .96 * sin(i * tau / 12), z - (.05 if i % 3 == 0 else 0) * k) for i in range(12)]
                for z, r, k in ((1.318, .268, 1), (1.365, .235, 0), (1.415, .15, 0), (1.43, .05, 0))]
        b.add_loft(rows, frost, smooth=False, name="SnowCap")
        b.add_box((-.31, 0, 1.015), (.19, .40, .045), frost, bevel=.014, taper_top=(.8, .92), name="BackSnow")
        for y, h in ((-.15, .10), (-.04, .15), (.08, .08), (.16, .13)):
            spike((-.405, y, 1.005), (-.12, 0, -1), h, .03, frost, sides=4, name="BackDrip")

    build("Aegis_Frostforged", {
        "AegisPlate": ("3f86b8", .5, .3, 0), "AegisTrim": ("cfe2ee", .8, .24, 0), "AegisAccent": ("16233a", .7, .35, 0),
        "AegisDown": ("e4eef6", 0, .55, 0), "AegisLight": ("5fe0ff", .05, .12, 1.5)},
        drop=("ExhaustGlow", "HelmetCrest", "PauldronRail"), add=add, weapon={
        "WepGold": ("3f86b8", .5, .3, 0), "WepSteel": ("cfe2ee", .8, .24, 0), "WepGunmetal": ("16233a", .7, .35, 0),
        "WepGlowEmber": ("5fe0ff", .05, .12, 1.6), "WepGlowCyan": ("5fe0ff", .05, .12, 1.6)})


def deepdiver():
    zoom("Aegis", 56)

    def add(m):
        brass, trim, accent, cloth = m("AegisPlate"), m("AegisTrim"), m("AegisAccent"), m("AegisCloth")
        light, leather, down = m("AegisLight"), m("PortraitLeather"), m("AegisDown")
        # Baggy canvas suit under a bolted corselet
        b.add_shell([(.40, -.01, .22, .26), (.50, .0, .26, .32), (.58, .01, .30, .35), (.70, .02, .30, .35), (.84, .01, .27, .36), (.94, .02, .20, .26)],
                    cloth, count=10, smooth=False, name="CanvasSuit")
        b.add_shell([(.76, .03, .315, .35), (.80, .03, .325, .36), (.90, .04, .29, .32), (.985, .05, .26, .28)], brass,
                    bands={0: trim}, count=12, smooth=False, name="Corselet")
        rivets((.03, 0, .83), (0, 0, 1), .335, 10, trim, .017, pi / 10)
        c = Vector((.06, 0, 1.185))
        dome(c, .355, 47, brass, accent, name="DiveHelmet")
        ring((c.x + .245, 0, c.z), (1, 0, 0), .262, trim, .032, 16, name="PortRim")
        rivets((c.x + .275, 0, c.z), (1, 0, 0), .262, 10, brass, .017, pi / 10)
        ring((c.x, 0, .965), (0, 0, 1), .27, trim, .034, 14, name="NeckRing")
        b.add_box((c.x - .05, 0, c.z + .345), (.34, .055, .05), trim, bevel=.01, taper_top=(.7, .7), name="HelmetSpine")
        for s in (-1, 1):
            # Barred side windows
            b.add_cyl((.02, s * .31, 1.20), (.02, s * .372, 1.20), .125, .115, trim, segs=10, name="SidePort")
            b.add_cyl((.02, s * .365, 1.20), (.02, s * .382, 1.20), .088, .080, light, segs=10, name="SideGlass")
            b.add_box((.02, s * .384, 1.20), (.020, .02, .19), trim, bevel=0, name="PortBar")
            b.add_box((.02, s * .384, 1.20), (.19, .02, .020), trim, bevel=0, name="PortBar")
            eye(s, .315, .112, 1.205, .062, trim, leather, down)
            b.add_box((.325, s * .112, 1.278), (.05, .13, .030), leather, rot=(s * radians(15), 0, s * radians(20)), bevel=.005, name="Brow")
            # Riveted shoulder domes keep the wide Ironbeak outline
            b.add_shell([(.68, -.02, .21, .165), (.73, -.02, .225, .185), (.87, -.02, .205, .165), (.97, -.02, .125, .105), (1.01, -.02, .04, .04)],
                        brass, bands={0: trim}, y=s * .455, count=10, smooth=False, name="ShoulderDome")
            for a in (-60, -20, 20, 60):
                b.add_prism((-.02 + .222 * sin(radians(a)), s * (.455 + .18 * cos(radians(a))), .765), .015, .015, .015, trim, name="Rivet")
            # Tanks, valves, hoses
            b.add_shell([(.47, -.47, .09, .09), (.51, -.47, .122, .122), (.60, -.47, .122, .122), (.64, -.47, .122, .122), (1.00, -.47, .122, .122),
                         (1.04, -.47, .122, .122), (1.11, -.47, .122, .122), (1.18, -.47, .085, .085), (1.20, -.47, .035, .035)], brass,
                        bands={2: accent, 4: accent}, y=s * .15, count=10, name="AirTank")
            b.add_cyl((-.47, s * .15, 1.19), (-.47, s * .15, 1.27), .034, .034, trim, segs=6, name="TankValve")
            b.add_cyl((-.47, s * .15, 1.265), (-.47, s * .15, 1.295), .066, .066, m("AegisRed", "b5352a", .2, .45, 0), segs=8, name="ValveWheel")
            b.add_tube([(-.47, s * .16, 1.225), (-.44, s * .30, 1.235), (-.33, s * .40, 1.17), (-.12, s * .435, 1.075), (.10, s * .40, 1.02), (.235, s * .27, .945)],
                       [.032, .036, .036, .036, .036, .036], leather, segs=6, name="AirHose")
            b.add_cyl((.205, s * .30, .965), (.275, s * .235, .915), .052, .052, trim, segs=6, name="HoseNut")
            b.add_box((.21, s * .20, .435), (.10, .11, .13), accent, bevel=.012, name="LeadWeight")
            # Harness straps
            b.add_tube([(.285, s * .20, .77), (.325, s * .19, .62), (.27, s * .18, .47)], [(.036, .014)] * 3, leather, segs=4, name="Harness")
        b.add_box((-.60, 0, .82), (.03, .20, .10), trim, bevel=.008, name="TankClamp")
        b.add_cyl((-.60, 0, .82), (-.625, 0, .82), .052, .048, light, segs=8, name="RearGauge")
        # Lamp on the crown
        b.add_cyl((.16, 0, 1.575), (.27, 0, 1.560), .058, .078, brass, segs=8, name="LampHood")
        b.add_cyl((.262, 0, 1.562), (.285, 0, 1.558), .062, .054, light, segs=8, name="LampGlass")
        b.add_cyl((.20, 0, 1.49), (.20, 0, 1.56), .030, .026, trim, segs=6, name="LampStem")

    def move(o):
        if o.name.startswith("BackChassis"):
            o.data.materials[0] = bpy.data.materials["M_PortraitLeather"]
        if o.name.startswith("ChestCore"):
            o.data.transform(Matrix.Translation((.055, 0, -.045)))

    build("Aegis_DeepDiver", {
        "AegisPlate": ("b87a32", .7, .32, 0), "AegisTrim": ("e8c478", .8, .26, 0), "AegisAccent": ("3a3f40", .5, .5, 0),
        "AegisCloth": ("5f6f5e", 0, .85, 0), "AegisDown": ("f3e6c4", 0, .56, 0), "AegisLight": ("2fe6b0", .05, .14, 1.3),
        "PortraitLeather": ("3b2418", .04, .6, 0)},
        drop=("HardHatCap", "HelmetCrest", "Goggle", "Ear", "RollCage", "CageBeacon", "Exhaust", "Plasma", "Tank", "PowerCable", "MechPauldron",
              "Pauldron", "MechTorso", "LowerChassis", "ChestBumper", "ChestHood", "BumperCheek", "ChestBolt", "MechCollar", "BackTopHood", "HipPiston"),
        add=add, move=move, weapon={
        "WepGold": ("b87a32", .7, .32, 0), "WepSteel": ("e8c478", .8, .26, 0), "WepGunmetal": ("3a3f40", .5, .5, 0),
        "WepGlowEmber": ("2fe6b0", .05, .14, 1.4), "WepGlowCyan": ("2fe6b0", .05, .14, 1.4)})


def calderatitan():
    zoom("Aegis", 47)

    def crater(p, d, height, r0, r1, rock_mat, lava, seed):
        """Snapped volcano cone with lava inside."""
        rnd = random.Random(seed)
        p, d = Vector(p), Vector(d).normalized()
        u, v = b._ortho_frame(d)
        jag = [rnd.uniform(-.06, .07) + (.05 if i % 2 else -.02) for i in range(9)]

        def row(h, r, k):
            return [q + d * jag[i] * k for i, q in enumerate(b._ring(p + d * h, u * r, v * r, count=9))]
        return b.add_loft([row(0, r0, 0), row(height * .55, (r0 + r1) * .52, .25), row(height, r1, 1), row(height - .01, r1 * .78, .9), row(height * .86, r1 * .70, 0)],
                   rock_mat, bands={3: lava, "end": lava}, smooth=False, name="Crater")

    def add(m):
        obsidian, basalt, lava, trim = m("AegisPlate"), m("AegisAccent"), m("AegisLight"), m("AegisTrim")
        hot = m("AegisCore", "ff7208", 0, .3, 1.0)
        torso = rock((0, 0, .69), (.31, .36, .31), obsidian, 4, 22, "TorsoRock")
        # Lava heart in a ring of broken plates
        rock((.255, 0, .73), (.085, .155, .145), hot, 2, 16, "LavaHeart")
        for a, k, mat in ((.35, 1.35, obsidian), (1.45, .95, basalt), (2.35, 1.5, obsidian), (3.6, 1.1, basalt), (4.45, 1.35, obsidian), (5.5, 1.0, basalt)):
            rock((.275, .185 * cos(a), .73 + .175 * sin(a)), (.075, .072 * k, .052 * k), mat, int(a * 10), 10, "HeartPlate")
        # Cooled crust floating on the heart
        for y, z, w, h in ((.105, .790, .075, .042), (-.110, .690, .075, .046)):
            rock((.335, y, z), (.022, w, h), obsidian, int(z * 1000), 8, "HeartCrust")
        for dirs in (((1, .55, -.1), (.8, .8, -.35), (.5, .9, -.5)), ((1, -.5, -.3), (.8, -.7, -.55), (.6, -.8, -.9)), ((1, .2, -.75), (.8, .3, -1), (.7, .1, -1.5)),
                     ((-.2, 1, -.2), (-.6, .9, -.5), (-.9, .6, -.3)), ((-.2, -1, -.2), (-.6, -.9, -.4), (-.9, -.6, -.6))):
            crack(torso, (0, 0, .71), dirs, lava, .017)
        for s in (-1, 1):
            c = Vector((-.04, s * .50, .93))
            pad = rock(c, (.25, .22, .22), obsidian, 7 if s > 0 else 11, 18, "PauldronRock")
            crack(pad, c, ((1, s * -.1, .4), (.9, s * .4, .1), (.8, s * .7, .3), (.4, s * 1, 0), (.1, s * 1, -.5)), lava, .021)
            crack(pad, c, ((-1, s * -.2, .5), (-.9, s * .3, .1), (-.5, s * .8, .25), (.0, s * 1, .1)), lava, .021)
            crack(pad, c, ((-.6, s * .7, .3), (-.8, s * .6, -.4)), lava, .016)
            # Shards broken upwards and out
            for x, y, dx, dy, h, r in ((-.06, .56, -.15, .55, .42, .085), (-.20, .50, -.6, .35, .32, .070), (.09, .54, .45, .5, .27, .064), (-.05, .66, -.1, 1.5, .20, .06)):
                spike((x, s * y, 1.02), (dx, s * dy, 1), h, r, basalt, name="Shard")
            rock((-.02, s * .27, .42), (.20, .13, .10), m("PortraitLeather"), 31 + s, 12, "HipRock")
            # Horns: out, forward, then up, cooling from lava at the tip
            b.add_tube([(.03, s * .17, 1.29), (.02, s * .30, 1.37), (.05, s * .42, 1.48), (.09, s * .45, 1.62), (.14, s * .40, 1.76), (.18, s * .33, 1.84)],
                       [.085, .078, .066, .050, .028, .004], trim, segs=6, bands={3: hot, 4: hot}, smooth=False, name="Horn")
            ring((.025, s * .245, 1.335), (0, s * .85, .5), .080, lava, .014, 8, 4, "HornSeam")
            # Glowing eyes under a heavy brow
            b.add_jewel(.305, s * .115, 1.175, .066, obsidian, hot, yaw=s * radians(22), count=6, name="EmberEye")
            b.add_box((.315, s * .115, 1.250), (.10, .175, .062), obsidian, rot=(s * radians(20), 0, s * radians(20)), bevel=.008, taper_top=(.7, .85), name="RockBrow")
            rock((.02, s * .235, 1.12), (.12, .055, .12), obsidian, 41 + s, 10, "CheekRock")
            c, d = Vector((-.35, s * .20, .84)), Vector((-.55, s * .42, 1)).normalized()
            cone = crater(c, d, .47, .185, .145, obsidian, hot, 50 + s)
            u = Vector((-1, 0, -.5))
            crack(cone, c + d * .30, (u + d * .85, u + d * .45 + Vector((0, .25, 0)), u + d * .1, u - d * .35 + Vector((0, .2, 0))), lava, .026)
            crack(cone, c + d * .30, (Vector((-.2, s, 0)) + d * .8, Vector((-.1, s, 0)) + d * .3, Vector((-.4, s, 0)) - d * .1), lava, .020)
        skull = rock((.03, 0, 1.325), (.26, .245, .095), obsidian, 13, 16, "SkullPlate")
        crack(skull, (.03, 0, 1.25), ((1, -.2, .6), (.6, .05, 1), (.1, -.15, 1), (-.5, .1, 1), (-1, 0, .5)), lava, .017)
        for x, h in ((.13, .16), (.02, .22), (-.10, .17)):
            spike((x, 0, 1.38), (-.35, 0, 1), h, .055, basalt, sides=4, name="CrestShard")
        back = rock((-.32, 0, .74), (.17, .30, .27), basalt, 5, 16, "BackRock")
        crack(back, (-.32, 0, .74), ((-.7, .1, 1.2), (-1, -.1, .5), (-1, .12, .05), (-1, -.15, -.45), (-.7, 0, -1.1)), lava, .028)
        crack(back, (-.32, 0, .74), ((-1, .10, .05), (-1, .45, .15), (-.8, .9, -.1)), lava, .020)
        crack(back, (-.32, 0, .74), ((-1, -.13, -.4), (-1, -.5, -.25), (-.8, -.9, -.4)), lava, .020)
        hips = rock((-.02, 0, .37), (.23, .25, .13), basalt, 17, 14, "PelvisRock")
        crack(hips, (-.02, 0, .37), ((1, .5, .6), (1, .15, .1), (1, .3, -.5)), lava, .015)
        rock((.02, 0, .955), (.25, .27, .06), basalt, 9, 14, "NeckRock")

    build("Aegis_CalderaTitan", {
        "AegisPlate": ("2b2226", .35, .34, 0), "AegisTrim": ("6b4a3d", .3, .5, 0), "AegisAccent": ("574644", .1, .7, 0),
        "AegisDown": ("7a6c69", 0, .7, 0), "AegisLight": ("ff3d06", 0, .3, 1.35), "AegisCloth": ("1c1518", 0, .8, 0),
        "PortraitBill": ("f08a24", .02, .4, 0), "PortraitLeather": ("3d2f30", .1, .6, 0)},
        drop=("HardHatCap", "HelmetCrest", "Goggle", "Ear", "RollCage", "CageBeacon", "Exhaust", "Plasma", "Tank", "PowerCable", "MechPauldron",
              "Pauldron", "MechTorso", "LowerChassis", "Chest", "BumperCheek", "MechCollar", "Back", "Hip", "PelvisBlock", "WaistBelt", "BeltBuckle"),
        add=add, weapon={
        "WepGold": ("6b4a3d", .3, .5, 0), "WepSteel": ("574644", .1, .7, 0), "WepGunmetal": ("2b2226", .35, .34, 0),
        "WepGlowEmber": ("ff3d06", 0, .3, 1.35), "WepGlowCyan": ("ff3d06", 0, .3, 1.35)})


SKINS = {"Aegis_Frostforged": frostforged, "Aegis_DeepDiver": deepdiver, "Aegis_CalderaTitan": calderatitan}

if __name__ == "__main__":
    main(SKINS)
