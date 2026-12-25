"""Ricochet's skins."""
import sys
from math import cos, pi, radians, sin, tau
from pathlib import Path

import bpy
from mathutils import Euler, Vector

sys.path.insert(0, str(Path(__file__).resolve().parent))
from skinlib import b, build, main  # noqa: E402
from aegis import dome, eye, ring, rivets, rock, spike  # noqa: E402

HAT = ("OutlawHat", "HatSensorFin", "HatBandJewel")
FACE = ("CyberMonocle", "MonocleArm", "OutlawEyeL", "EyeGlintL", "OutlawBrowL")
BONE = ("f0e2c2", 0, .6, 0)
COAT = ("DusterTail", "SideFlap", "AsymPoncho", "HighTacticalCollar", "Bandolier", "CartBrass", "CartGlow", "BackBattery", "SleekPauldron", "HipHolster")


def star(center, normal, r, mat, thick=.022, points=5, inner=.45, name="Star"):
    """Badge star, raised to a ridge in the middle."""
    n, c = Vector(normal).normalized(), Vector(center)
    side = Vector((0, 0, 1)).cross(n).normalized()
    up = n.cross(side)
    rim = [c + (up * cos(i * pi / points) + side * sin(i * pi / points)) * r * (inner if i % 2 else 1) for i in range(points * 2)]
    return b.add_loft([[p - n * thick for p in rim], rim, [c + n * thick] * len(rim)], mat, cap_end=False, smooth=False, name=name)


def repaint(obj, **swaps):
    """Swap whole slots of one kept part: repaint(o, StriderTrim="StriderPlate")."""
    for i, mat in enumerate(obj.data.materials):
        new = swaps.get(mat.name.removeprefix("M_"))
        if new:
            obj.data.materials[i] = bpy.data.materials["M_" + new]


def tilted(pivot, roll, pitch, yaw):
    rot, at = Euler((radians(roll), radians(pitch), radians(yaw))).to_matrix(), Vector(pivot)
    return lambda x, y, z: at + rot @ Vector((x, y, z))


def face(rim, pupil, glint, brow=None, sides=(-1, 1)):
    for s in sides:
        eye(s, .272, .105, 1.215, .060, rim, pupil, glint, 24)
        b.add_box((.285, s * .105, 1.287), (.06, .13, .032), brow or pupil, rot=(s * radians(16), 0, s * radians(22)), bevel=.004, name="Brow")


def coat_skirt(mat, hem, top, bottom, flare, back=.0, split=50, lift=0.0, vent=0.0, segs=12):
    """Coat below the belt, open at the front by split degrees each way, trimmed at the hem and both front edges.
    vent cuts the back into two tails."""
    a = [radians(split + (360 - 2 * split) * i / segs) for i in range(segs + 1)]
    a[1:1], a[-1:-1] = [a[0] + .09], [a[-1] - .09]
    levels = [(0, .245, .255), (.45, .245 + flare * .5, .255 + flare * .40), (.88, .245 + flare * .95, .255 + flare * .72), (1, .245 + flare, .255 + flare * .78)]

    def at(t, rx, ry, ang, inset=0):
        rear = max(0, -cos(ang))
        z = top + (bottom - top) * t + lift * t * (1 - rear) + t * t * vent * max(0, 1 - abs(pi - ang) / .38)
        return (-.01 + (rx - inset) * cos(ang) - back * t * t * rear, (ry - inset) * sin(ang), z)
    rows = []
    for ang in a:
        rows.append([at(t, x, y, ang) for t, x, y in levels] + [at(t, x, y, ang, .022) for t, x, y in reversed(levels)])
    skirt = b.add_loft(rows, mat, smooth=False, name="CoatSkirt")
    skirt.data.materials.append(hem)
    n = len(rows[0])
    for poly in skirt.data.polygons:
        strip, level = divmod(poly.index - 1, n)
        if len(poly.vertices) == 4 and (level in (2, 3, 4) or strip in (0, len(rows) - 2)):
            poly.material_index = 1
    return skirt


def highnoon():
    def add(m):
        plate, trim, accent, down = m("StriderPlate"), m("StriderTrim"), m("StriderAccent"), m("StriderDown")
        light, cloth, leather, bone = m("StriderLight"), m("StriderCloth"), m("PortraitLeather"), m("StriderBone", *BONE)
        coat_skirt(plate, trim, .53, .25, .17, back=.13, split=62, lift=.06)
        # Dark neckerchief, knotted at the back
        b.add_shell([(.93, .03, .27, .29), (.99, .03, .27, .285), (1.055, .025, .225, .235)], leather, count=10, smooth=False, name="Neckerchief")
        b.add_loft([[(.24, -.17, .99), (.24, .17, .99), (.25, .17, .97), (.25, -.17, .97)], [(.36, -.10, .90), (.36, .10, .90), (.35, .10, .88), (.35, -.10, .88)],
                    [(.405, -.005, .78), (.405, .005, .78), (.395, .005, .775), (.395, -.005, .775)]], leather, smooth=False, name="NeckerPoint")
        rock((-.27, 0, .99), (.05, .06, .05), leather, 3, 10, "Knot")
        for s in (-1, 1):
            b.add_ribbon([(-.28, s * .02, .98), (-.36, s * .08, .92), (-.40, s * .12, .82)], [.05, .08, .07], [.02, .018, .014], leather, (1, 0, .3), tip_point=True, name="KnotTail")
            # Low-slung holsters
            b.add_box((.02, s * .275, .44), (.13, .06, .16), accent, rot=(s * radians(6), radians(8), 0), bevel=.01, taper_bot=(.7, .8), name="Holster")
            b.add_box((.02, s * .31, .49), (.05, .02, .04), trim, bevel=.004, name="HolsterStud")
        # Cartridges all the way round the belt that crosses his chest
        line = [Vector(p) for p in ((.30, .20, .885), (.375, .06, .785), (.365, -.09, .665), (.285, -.225, .56), (-.22, -.265, .565), (-.39, -.10, .685), (-.40, .08, .805), (-.29, .235, .915))]
        for i, (p, q) in enumerate(zip(line, line[1:])):
            if i == 3:
                continue
            for t in (.2, .6):
                c = p.lerp(q, t)
                out = Vector((c.x, c.y, 0)).normalized() * .022
                b.add_cyl(c + out - Vector((0, 0, .034)), c + out + Vector((0, 0, .022)), .017, .017, trim, segs=6, name="Shell")
                b.add_cyl(c + out + Vector((0, 0, .022)), c + out + Vector((0, 0, .052)), .015, .005, bone, segs=6, name="ShellTip")
        star((.405, .125, .825), (1, .12, .38), .105, light, name="SheriffStar")
        ring((.402, .125, .824), (1, .12, .38), .098, trim, .012, 10, 4, name="StarRing")
        face(bone, leather, down)

        # Tall bone cattleman: brim rolled hard at the sides, dipped front and back, one deep crease along the crown
        h = tilted((.03, 0, 1.36), 6, -6, -4)
        n, rows = 16, []
        for r, z in ((.225, .02), (.36, -.005), (.50, .035), (.505, .010), (.36, -.03), (.225, -.005)):
            k = max(0, (r - .22) / .28)
            row = []
            for i in range(n):
                a = i * tau / n
                c, s = cos(a), sin(a)
                row.append(h(r * 1.12 * c, r * (.94 - .12 * k * s * s) * s, z + (.19 * abs(s) ** 2.5 - .075 * c * c) * k))
            rows.append(row)
        b.add_loft(rows, accent, bands={2: trim}, smooth=False, name="CattlemanBrim")
        rows = []
        for z, rx, ry, dent in ((.0, .235, .215, 0), (.075, .228, .208, 0), (.23, .215, .175, 0), (.33, .195, .125, 0), (.355, .165, .075, 0), (.30, .13, .022, 1)):
            rows.append([h(rx * cos(i * tau / 12), ry * sin(i * tau / 12), z + (.045 * cos(i * tau / 12) if z > .2 else 0)) for i in range(12)])
        b.add_loft(rows, accent, bands={0: cloth}, smooth=False, name="CattlemanCrown")
        star(h(.246, 0, .045), (1, 0, .1), .046, trim, .014, name="HatStar")
        for k, dy in ((1.0, 0), (.72, .05)):
            b.add_ribbon([h(-.05, .215, .04), h(-.12, .255 + dy, .19 * k + .03), h(-.24, .27 + dy, .34 * k + .03)], [.045, .085, .02], [.016, .014, .008], cloth if k == 1 else trim,
                         (0, 1, 0), tip_point=True, name="HatFeather")

    def move(o):
        if o.name.startswith("AsymPoncho"):
            b.make_mat("StriderBone", *BONE)
            repaint(o, StriderTrim="StriderBone", StriderLight="StriderTrim")
        if o.name.startswith("OutlawTorso"):
            repaint(o, StriderTrim="StriderAccent")
            for v in o.data.vertices:
                if v.co.z > .8:
                    v.co.x *= .86
                    v.co.y *= .86

    build("Strider_HighNoon", {
        "StriderPlate": ("8e2a22", .05, .55, 0), "StriderTrim": ("e3b04b", .8, .28, 0), "StriderAccent": ("3a2019", .04, .6, 0),
        "StriderDown": ("efe0c6", 0, .55, 0), "StriderLight": ("ffc23c", .3, .25, .8), "StriderCloth": ("a32a1c", 0, .7, 0)},
        drop=HAT + FACE + ("DusterTail", "SideFlap", "HighTacticalCollar", "CartBrass", "CartGlow", "BackBattery", "HipHolster", "SleekPauldron"),
        add=add, move=move, weapon={
        "WepGold": ("e3b04b", .8, .28, 0), "WepGunmetal": ("3a2019", .3, .5, 0), "WepSteel": ("f0e2c2", .2, .4, 0),
        "WepGlowEmber": ("ffc23c", .05, .2, 1.4), "WepGlowCyan": ("ffc23c", .05, .2, 1.4)})


def corsair():
    def add(m):
        plate, trim, accent, down = m("StriderPlate"), m("StriderTrim"), m("StriderAccent"), m("StriderDown")
        light, cloth, leather = m("StriderLight"), m("StriderCloth"), m("PortraitLeather")
        red, bone = m("StriderSash", "a8242c", 0, .65, 0), m("StriderBone", "f2ead6", 0, .55, 0)
        # Long coat over a cream waistcoat
        coat_skirt(plate, trim, .55, .215, .20, back=.22, split=48, lift=.07, vent=.15)
        rows = []
        for z, x, rx, ry in ((.55, 0, .262, .262), (.72, .01, .284, .324), (.88, .03, .264, .314), (.955, .04, .20, .22)):
            arc = [radians(-36 + 72 * i / 4) for i in range(5)]
            rows.append([Vector((x + rx * cos(a), ry * sin(a), z)) for a in arc] + [Vector((x + (rx - .04) * cos(a), (ry - .04) * sin(a), z)) for a in reversed(arc)])
        b.add_loft(rows, bone, smooth=False, name="Waistcoat")
        for s in (-1, 1):
            edge = [(.02 + .27 * cos(radians(38)), s * .27 * sin(radians(38)), .55), (.245, s * .208, .72), (.255, s * .200, .87), (.215, s * .150, .96)]
            b.add_tube(edge, [(.026, .020)] * 4, trim, segs=4, smooth=False, name="Braid")
            for z, x in ((.64, .283), (.73, .300), (.82, .294)):
                b.add_prism((x, s * .065, z), .018, .018, .018, trim, name="Button")
                b.add_tube([(x - .012, s * .10, z), (x - .055, s * .19, z + .012)], [.011, .011], trim, segs=4, name="Frog")
            # Epaulettes with bullion fringe
            b.add_shell([(.835, -.01, .150, .125), (.868, -.01, .158, .132), (.905, -.01, .105, .085)], trim, bands={1: plate}, y=s * .345, count=10, smooth=False, name="Epaulette")
            for i in range(7):
                a = radians(-81 + 27 * i)
                p = Vector((-.01 + .135 * sin(a), s * (.345 + .112 * cos(a)), .845))
                b.add_cyl(p, p + Vector((.012 * sin(a), s * .018 * cos(a), -.085)), .018, .022, trim, segs=4, smooth=False, name="Fringe")
            b.add_tube([(-.262, s * .10, .90), (-.282, s * .085, .74), (-.275, s * .075, .60)], [.013] * 3, trim, segs=4, name="BackBraid")
            for z in (.62, .56):
                b.add_prism((-.275, s * .135, z), .02, .02, .02, trim, name="Button")
        # Stand collar, open at the throat
        rows = []
        for i in range(11):
            a = radians(42 + 276 * i / 10)
            rows.append([Vector((.02 + r * cos(a), r * 1.06 * sin(a), z + .05 * max(0, -cos(a)) * k)) for z, r, k in ((.90, .245, 0), (1.01, .275, 1), (1.045, .285, 1), (1.045, .262, 1), (.90, .215, 0))])
        collar = b.add_loft(rows, plate, smooth=False, name="StandCollar")
        collar.data.materials.append(trim)
        for poly in collar.data.polygons:
            if len(poly.vertices) == 4 and poly.center.z > 1.02:
                poly.material_index = 1
        rock((.225, 0, .965), (.05, .075, .045), down, 3, 12, "Cravat")
        b.add_box((.275, 0, .895), (.03, .11, .13), down, rot=(0, radians(-8), 0), bevel=.006, taper_top=(1, .55), name="Jabot")
        b.add_prism((.275, 0, .965), .024, .028, .028, light, name="CravatPin")
        # Crimson sash, knotted on the hip
        b.add_shell([(.475, -.005, .268, .27), (.52, -.005, .278, .28), (.575, 0, .272, .276)], red, count=12, smooth=False, name="Sash")
        rock((.12, .27, .52), (.05, .04, .05), red, 8, 10, "SashKnot")
        for dx, l in ((.05, .22), (-.03, .17)):
            b.add_ribbon([(.13, .29, .51), (.14 + dx, .335, .51 - l * .5), (.13 + dx * 1.6, .35, .51 - l)], [.05, .085, .075], [.018, .014, .010], red, (0, 1, .2), name="SashTail")
        b.add_box((.283, 0, .52), (.03, .13, .10), trim, bevel=.008, name="SashBuckle")
        b.add_box((.297, 0, .52), (.02, .07, .05), leather, bevel=.004, name="BuckleGap")

        # Near eye open, far eye patched
        face(bone, leather, down, sides=(-1,))
        b.add_jewel(.270, .108, 1.215, .074, leather, leather, yaw=radians(24), count=7, name="Eyepatch")
        b.add_torus((.065, 0, 1.225), .232, .013, leather, rot=(radians(14), 0, 0), major_segs=14, minor_segs=4, scale=(1, .97, 1), name="PatchCord")

        # Tricorn: flat front flap with the skull, corners out over both shoulders and one behind
        h = tilted((.02, 0, 1.36), 5, -7, 0)
        corners, per, rim = [radians(-62), radians(62), radians(180)], 6, []
        for j, a0 in enumerate(corners):
            a1 = corners[(j + 1) % 3]
            p, q = Vector((cos(a0), sin(a0), 0)) * .50, Vector((cos(a1), sin(a1), 0)) * .50
            out = ((p + q) * .5).normalized()
            for i in range(per):
                k = sin(pi * i / per) ** .8
                rim.append((p.lerp(q, i / per), out, k))
        inner = [h(*(q.normalized() * .20).xy, .012) for q, _, _ in rim]
        rows = [inner, [h(*(q * .97 + o * .085 * k).xy, -.02 + .03 * (1 - k)) for q, o, k in rim], [h(*(q + o * .10 * k).xy, .035 + .19 * k) for q, o, k in rim],
                [h(*(q + o * .10 * k).xy, .060 + .20 * k) for q, o, k in rim], [h(*(q * .97 + o * .075 * k).xy, .055 + .20 * k) for q, o, k in rim],
                [h(*(q * .93 + o * .055 * k).xy, .03) for q, o, k in rim], [h(*(q.normalized() * .20).xy, .03) for q, _, _ in rim]]
        b.add_loft(rows, accent, bands={2: trim, 3: trim}, cap_start=False, cap_end=False, smooth=False, name="Tricorn")
        b.add_loft([[h(r * cos(i * tau / 12), r * .95 * sin(i * tau / 12), z) for i in range(12)] for z, r in ((-.02, .226), (.10, .222), (.20, .175), (.235, .07))],
                   accent, smooth=False, name="TricornCrown")
        # Duck skull and crossbones
        fx = .345
        rock(h(fx, 0, .150), (.026, .058, .052), bone, 6, 14, "DuckSkull")
        b.add_box(h(fx + .022, 0, .098), (.05, .098, .026), bone, bevel=.006, taper_top=(.8, .72), name="SkullBill")
        for s in (-1, 1):
            b.add_prism(h(fx + .026, s * .025, .155), .012, .017, .019, leather, sides=6, name="SkullEye")
            b.add_cyl(h(fx - .008, -s * .105, .075), h(fx - .008, s * .105, .205), .012, .012, bone, segs=5, name="Crossbone")
            for e in (-1, 1):
                b.add_prism(h(fx - .008, e * s * .11, .14 + e * .068), .021, .021, .021, bone, name="BoneEnd")
        # Plume
        for dy, k, mat in ((0, 1.0, bone), (.035, .72, red)):
            pts = [(-.10, .27, .10), (-.12, .29, .22), (-.18, .31, .33), (-.28, .32, .41), (-.40, .32, .43), (-.51, .31, .38), (-.58, .30, .30)]
            b.add_ribbon([h(-.10 + (x + .10) * k, y + dy, .10 + (z - .10) * k) for x, y, z in pts],
                         [.05, .13, .19, .21, .19, .13, .05], [.02, .026, .026, .026, .022, .018, .01], mat, (0, 1, .1), tip_point=True, name="Plume")
        star(h(-.19, .335, .12), (-.5, .86, .1), .06, light, .016, 8, .7, name="Cockade")

        # First mate: a crab on the left epaulette
        crab = m("StriderCrab", "e8542e", 0, .5, 0)
        c = Vector((.0, .385, .945))
        rock(c, (.070, .095, .045), crab, 12, 14, "CrabShell")
        for s in (-1, 1):
            b.add_tube([c + Vector((.04, s * .075, 0)), c + Vector((.09, s * .125, .02)), c + Vector((.125, s * .105, .055))], [.014, .016, .018], crab, segs=5, name="CrabArm")
            claw = c + Vector((.13, s * .10, .06))
            spike(claw, (.35, s * .35, 1), .095, .030, crab, 4, "CrabClaw")
            spike(claw, (.75, -s * .45, .7), .075, .022, crab, 4, "CrabClaw")
            b.add_cyl(c + Vector((.045, s * .030, .03)), c + Vector((.060, s * .036, .088)), .008, .008, crab, segs=4, name="CrabStalk")
            b.add_prism(c + Vector((.064, s * .037, .10)), .018, .018, .018, leather, sides=6, name="CrabEye")
            for dx in (-.045, -.01, .025):
                spike(c + Vector((dx, s * .08, 0)), (dx * 4, s * 1, -.6), .075, .013, crab, 4, "CrabLeg")

    def move(o):
        if o.name.startswith("OutlawTorso"):
            repaint(o, StriderTrim="StriderPlate")

    build("Strider_Corsair", {
        "StriderPlate": ("22365f", .1, .55, 0), "StriderTrim": ("eab84a", .8, .28, 0), "StriderAccent": ("1a1b26", .05, .6, 0),
        "StriderDown": ("f4efe4", 0, .55, 0), "StriderLight": ("22d6c0", .1, .2, 1.0), "StriderCloth": ("16213a", 0, .7, 0)},
        drop=HAT + FACE + COAT + ("OutlawBuckle", "BuckleCore"), add=add, move=move, weapon={
        "WepGold": ("eab84a", .8, .28, 0), "WepGunmetal": ("4a2a1a", .1, .55, 0), "WepSteel": ("22365f", .4, .4, 0),
        "WepGlowEmber": ("22d6c0", .05, .2, 1.4), "WepGlowCyan": ("22d6c0", .05, .2, 1.4)})


def starmarshal():
    def add(m):
        plate, trim, accent = m("StriderPlate"), m("StriderTrim"), m("StriderAccent")
        light, leather, down = m("StriderLight"), m("PortraitLeather"), m("StriderDown")
        glass = m("StriderGlass", "bfeeff", .1, .08, .5)
        # Bubble helmet: white shell, orange rim, and only highlights where the glass would be
        c = Vector((.06, 0, 1.19))
        dome(c, .335, 51, plate, accent, name="Bubble")
        ring((c.x + .215, 0, c.z), (1, 0, 0), .268, trim, .028, 16, name="VisorRim")
        ring((c.x + .235, 0, c.z), (1, 0, 0), .243, light, .010, 16, 4, name="VisorGlow")
        arc = [radians(24 + 10 * i) for i in range(5)]
        b.add_tube([c + Vector((.262, .205 * cos(a), .205 * sin(a))) for a in arc], [.004, .012, .015, .012, .004], glass, segs=4, name="GlassGlint")
        ring((.04, 0, .955), (0, 0, 1), .245, trim, .034, 14, name="NeckRing")
        face(plate, leather, plate)
        # Marshal's hat, bolted to the helmet
        h = tilted((.03, 0, 1.495), 7, -6, -4)
        n, rows = 16, []
        for r, z in ((.19, .015), (.33, .0), (.46, .03), (.465, .0), (.33, -.03), (.19, -.02)):
            k = max(0, (r - .19) / .27)
            rows.append([h(r * 1.08 * cos(i * tau / n), r * .95 * sin(i * tau / n), z + (.13 * sin(i * tau / n) ** 2 - .03 * cos(i * tau / n) ** 2) * k) for i in range(n)])
        b.add_loft(rows, plate, bands={2: trim, 3: accent, 4: accent}, smooth=False, name="MarshalBrim")
        rows = []
        for z, rx, ry in ((-.03, .215, .20), (.015, .215, .20), (.075, .205, .19), (.20, .18, .145), (.235, .15, .09), (.20, .12, .025)):
            rows.append([h(rx * cos(i * tau / 12), ry * sin(i * tau / 12), z + (.025 * cos(i * tau / 12) if z > .1 else 0)) for i in range(12)])
        b.add_loft(rows, plate, bands={1: trim, 4: accent, "end": accent}, smooth=False, name="MarshalCrown")
        star(h(.232, 0, .055), (1, 0, .05), .062, light, .016, name="HatStar")
        # Suit: chest plate, badge, belt
        b.add_shell([(.62, .015, .290, .325), (.70, .02, .305, .340), (.86, .035, .285, .325), (.95, .04, .20, .22)], plate, bands={0: trim}, count=12, smooth=False, name="ChestPlate")
        star((.315, .085, .795), (1, .28, .12), .105, light, .024, name="MarshalStar")
        ring((.312, .084, .795), (1, .28, .12), .100, trim, .013, 12, 4, name="BadgeRing")
        b.add_box((.300, -.115, .775), (.05, .12, .10), accent, rot=(0, 0, radians(-22)), bevel=.008, name="ControlBox")
        for i, mat in enumerate((light, trim, plate)):
            b.add_box((.335 - i * .013, -.085 - i * .032, .79), (.02, .020, .035), mat, rot=(0, 0, radians(-22)), bevel=0, name="Switch")
        coat_skirt(plate, trim, .53, .29, .09, back=.0, split=62, lift=.02)
        for s in (-1, 1):
            b.add_shell([(.74, -.01, .150, .115), (.78, -.01, .168, .135), (.86, -.01, .150, .120), (.925, -.01, .08, .065)], plate, bands={0: trim}, y=s * .355, count=10, smooth=False, name="ShoulderPad")
            b.add_tube([(-.01, s * .47, .85), (-.01, s * .435, .915), (-.01, s * .36, .938)], [(.012, .03)] * 3, accent, segs=4, name="PadStripe")
            b.add_box((.0, s * .275, .45), (.14, .06, .13), accent, rot=(s * radians(6), 0, 0), bevel=.01, name="Holster")
            b.add_cyl((.05, s * .315, 1.19), (.05, s * .372, 1.19), .092, .076, trim, segs=8, name="EarPod")
            b.add_cyl((.05, s * .368, 1.19), (.05, s * .382, 1.19), .046, .040, light, segs=8, name="EarLight")
            # Thrusters
            y = s * .175
            b.add_shell([(.50, -.47, .095, .095), (.56, -.47, .125, .125), (.66, -.47, .130, .130), (.72, -.47, .130, .130), (.96, -.47, .120, .120), (.99, -.47, .120, .120), (1.09, -.47, .080, .080), (1.17, -.47, .012, .012)],
                        plate, bands={2: trim, 4: accent, 5: trim, 6: trim}, y=y, count=10, smooth=False, name="Thruster")
            b.add_shell([(.41, -.47, .118, .118), (.51, -.47, .070, .070)], accent, y=y, count=10, smooth=False, name="Nozzle")
            b.add_cyl((-.47, y, .400), (-.47, y, .415), .092, .092, light, segs=10, name="NozzleGlow")
            spike((-.47, y, .41), (-.10, 0, -1), .20, .068, light, 6, "Flame")
            for ang, reach in ((25, .30), (115, .22)):
                d = Vector((-sin(radians(ang)), s * cos(radians(ang)), 0))
                root = Vector((-.47, y, 0)) + d * .10
                t = d.cross(Vector((0, 0, 1))) * .014
                prof = [(0, .90), (reach * .62, .70), (reach, .44), (reach * .72, .46), (0, .58)]
                pts = [root + d * o + Vector((0, 0, z)) for o, z in prof]
                b.add_loft([[p - t for p in pts], [p + t for p in pts]], trim, smooth=False, name="Fin")
        b.add_box((-.36, 0, .77), (.20, .30, .36), accent, bevel=.02, taper_top=(.8, .85), name="PackCore")
        b.add_box((-.47, 0, .80), (.10, .11, .20), plate, bevel=.012, name="PackSpine")
        star((-.53, 0, .81), (-1, 0, 0), .06, light, .014, name="PackStar")
        b.add_tube([(-.40, .10, .93), (-.44, .29, 1.18), (-.47, .39, 1.50), (-.48, .42, 1.76)], [.022, .014, .011, .009], accent, segs=5, name="Antenna")
        b.add_prism((-.48, .42, 1.79), .038, .038, .046, light, sides=6, name="AntennaTip")

    def move(o):
        if o.name.startswith("OutlawTorso"):
            repaint(o, StriderTrim="StriderPlate")

    build("Strider_StarMarshal", {
        "StriderPlate": ("dfe4ee", .15, .38, 0), "StriderTrim": ("f0711c", .15, .4, 0), "StriderAccent": ("2a3348", .4, .45, 0),
        "StriderDown": ("f7dfa0", 0, .55, 0), "StriderLight": ("0f8cff", .05, .14, 1.3), "StriderCloth": ("2a3348", 0, .7, 0)},
        drop=HAT + FACE + COAT, add=add, move=move, weapon={
        "WepGold": ("f0711c", .15, .4, 0), "WepGunmetal": ("2a3348", .4, .45, 0), "WepSteel": ("dfe4ee", .15, .38, 0),
        "WepGlowEmber": ("0f8cff", .05, .14, 1.4), "WepGlowCyan": ("0f8cff", .05, .14, 1.4)})


SKINS = {"Strider_HighNoon": highnoon, "Strider_Corsair": corsair, "Strider_StarMarshal": starmarshal}

if __name__ == "__main__":
    main(SKINS)
