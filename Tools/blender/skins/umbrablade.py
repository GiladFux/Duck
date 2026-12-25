"""Umbra Blade's skins."""
import sys
from math import cos, pi, radians, sin, tau
from pathlib import Path

from mathutils import Vector

sys.path.insert(0, str(Path(__file__).resolve().parent))
from pyreseer import ball, cape, cloth_grid, crescent, gem_slab, plane, slab  # noqa: E402
from skinlib import b, build, main, studio  # noqa: E402

BLADES = ("FloatDagger", "FloatPhantom", "DaggerEnergy")


def frame(up, lens):
    """Aim the portrait higher and wider for tall headgear."""
    spec = studio.PORTRAIT_SPECS["UmbraBlade"]
    spec["target"], spec["lens"] = (.02, .02, up), lens


def rope(path, r, mats, turns, segs=5, name="Rope"):
    """Two strands wound round each other along path(f), which returns (point, side, up)."""
    n = int(turns * 6)
    for k, mat in enumerate(mats):
        pts = []
        for i in range(n + 1):
            at, u, v = path(i / n)
            a = tau * turns * i / n + pi * k
            pts.append(at + (u * cos(a) + v * sin(a)) * r * .62)
        b.add_tube(pts, [r * .72] * len(pts), mat, segs=segs, name=name)


def waist(z, x, rx, ry, dip=0.0):
    def at(f):
        a = tau * f
        out = Vector((cos(a), sin(a), 0))
        return Vector((x + rx * cos(a), ry * sin(a), z - dip * max(0, cos(a)))), out, Vector((0, 0, 1))
    return at


def crimson_oni():
    frame(1.34, 43)

    def add(m):
        gold, red, black, glow = (m("UmbraBlade" + s) for s in ("Trim", "Plate", "Cloth", "Light"))
        paper, straw, dark = m("UmbraBladePaper", "f6efe0", 0, .6, 0), m("UmbraBladeStraw", "d9bd86", 0, .7, 0), m("UmbraBladeStrawDark", "a98546", 0, .7, 0)

        # The mask sits on the brow, tipped back, so the duck's own face stays clear below it.
        c, tilt = Vector((.325, 0, 1.44)), 32
        p = plane(c, tilt)
        rows, cols = [], 6
        for z, w, d in ((-.150, .125, .015), (-.085, .205, .060), (.0, .235, .075), (.075, .240, .090), (.125, .215, .070), (.185, .140, .010)):
            rows.append([p(d * cos(pi * (i / cols - .5)) ** .7 if 0 < i < cols else -.02, w * sin(pi * (i / cols - .5)), z) for i in range(cols + 1)])
        back = [[p(-.075, (i / cols - .5) * 1.7 * w, z * .95) for i in range(cols + 1)]
                for z, w in ((-.150, .125), (-.085, .205), (0, .235), (.075, .24), (.125, .215), (.185, .14))]
        cloth_grid(rows, back, red, name="OniFace")
        for s in (-1, 1):
            # Heavy brow, sunken gold eye, cheek and fang.
            gem_slab([(s * .02, .055), (s * .05, .105), (s * .21, .165), (s * .19, .095)], lambda d, y, z: p(d + .085, y, z), black, .035, "OniBrow")
            gem_slab([(s * .045, .045), (s * .15, .085), (s * .165, .045), (s * .09, .015)], lambda d, y, z: p(d + .078, y, z), glow, .022, "OniGlare")
            gem_slab([(s * .06, -.01), (s * .17, .01), (s * .18, -.05), (s * .10, -.055)], lambda d, y, z: p(d + .06, y, z), red, .04, "OniCheek")
            gem_slab([(s * .075, -.125), (s * .115, -.115), (s * .10, -.015)], lambda d, y, z: p(d + .075, y, z), paper, .025, "OniFang")
            # Bull horns that rise from the mask: black root, red wrap, gold tip.
            pts = [p(.02, s * .15, .13), p(.05, s * .27, .20), p(.08, s * .37, .31), p(.13, s * .37, .43), p(.21, s * .30, .54)]
            b.add_tube(pts, [.062, .056, .044, .028, .005], black, segs=7, bands={2: gold, 3: gold}, name="BigHorn")
            b.add_torus(p(.045, s * .245, .185), .060, .014, gold, rot=(s * radians(-52), radians(-20), 0), major_segs=8, minor_segs=4, name="HornBand")
        gem_slab([(-.05, -.03), (0, .05), (.05, -.03), (0, -.05)], lambda d, y, z: p(d + .075, y, z), red, .055, "OniNose")
        slab([(-.13, -.055), (.13, -.055), (.085, -.115), (-.085, -.115)], lambda d, y, z: p(d + .05, y, z), black, .03, name="OniMouth")
        slab([(-.095, -.062), (.095, -.062), (.08, -.082), (-.08, -.082)], lambda d, y, z: p(d + .058, y, z), gold, .03, name="OniTeeth")
        gem_slab([(-.03, .11), (0, .20), (.03, .11), (0, .085)], lambda d, y, z: p(d + .07, y, z), gold, .03, "OniCrest")

        # Shrine rope round the waist, with zigzag paper charms, and a great knot behind.
        rope(waist(.545, .0, .262, .285, .02), .040, (straw, dark), 9)
        zig = [(-.035, 0), (.035, 0), (.035, -.055), (.062, -.055), (.062, -.115), (.028, -.115), (.028, -.175), (.050, -.175), (.0, -.245),
               (-.02, -.175), (-.032, -.175), (-.032, -.115), (0, -.115), (0, -.055), (-.035, -.055)]
        for deg, k in ((38, 1), (-38, 1), (90, .9), (142, 1), (218, 1)):
            a = radians(deg)
            q = plane((.315 * cos(a), .34 * sin(a), .53), -8, deg)
            slab([(y * k * 1.15, z * k) for y, z in zig], q, paper, .012, name="PaperCharm")
        for s in (-1, 1):
            loop = [Vector(q) for q in ((-.31, 0, .57), (-.35, s * .08, .66), (-.37, s * .16, .705), (-.37, s * .235, .68), (-.37, s * .25, .60), (-.36, s * .18, .545), (-.31, 0, .55))]
            b.add_tube(loop, [.030, .038, .042, .044, .042, .038, .030], straw, segs=6, name="Knot")
            b.add_tube([(-.32, s * .02, .55), (-.37, s * .07, .42), (-.39, s * .09, .33)], [.032, .030, .026], straw, segs=6, name="KnotTail")
            b.add_cyl((-.39, s * .09, .35), (-.41, s * .10, .25), .030, .060, gold, segs=6, name="Tassel")
        b.add_prism((-.335, 0, .56), .055, .055, .06, dark, sides=6, name="KnotHeart")

    build("UmbraBlade_CrimsonOni", {
        "UmbraBladePlate": ("9e1f28", .3, .24, 0), "UmbraBladeTrim": ("d9a441", .85, .28, 0), "UmbraBladeDown": ("f3ebe2", 0, .55, 0),
        "UmbraBladeLight": ("ff3010", .05, .3, .75), "UmbraBladeCloth": ("1b1318", .05, .6, 0), "PortraitLeather": ("120c10", .08, .45, 0)},
        drop=("OniHorn", "HornRune", "OniMask", "MaskBeak"), add=add,
        weapon={"WepSilver": ("d9a441", .85, .28, 0), "WepObsidian": ("5e1119", .4, .3, 0), "WepGlowVoid": ("ff3010", .05, .3, .8)})


def snow_fox():
    frame(1.20, 50)

    def add(m):
        ice, white, pale, glow = (m("UmbraBlade" + s) for s in ("Trim", "Plate", "Cloth", "Light"))
        cord, bell, tip = m("UmbraBladeCord", "c4202c", .05, .45, 0), m("UmbraBladeBell", "e8b54a", .85, .25, 0), m("UmbraBladeTailTip", "3f9fe0", .05, .4, .25)
        fur = m("UmbraBladeDown")

        # Nine tails: five plump ones in a high fan, four short ones between and below.
        root = Vector((-.20, 0, .52))
        for i in range(9):
            big = i % 2 == 0
            a = radians((i - 4) * 22)
            k = 1.0 if big else .78
            side, up = sin(a), cos(a)
            back = .0 if big else -.10
            pts = [root + Vector((-d + back * f, side * r * .88, max(-.10, up * r - .02) + sag)) for d, r, sag, f in (
                (0, 0, 0, 0), (.16, .13 * k, -.04, .5), (.27, .36 * k, .0, 1), (.31, .60 * k, .05, 1), (.29, .80 * k, .11, 1), (.20, .93 * k, .19, 1))]
            b.add_tube(pts, [q * (1 if big else .85) for q in (.035, .075, .118, .125, .085, .008)], fur, segs=7, bands={3: tip, 4: tip}, sharp_deg=30, name="Tail")

        # Ears stand on the hood.
        for s in (-1, 1):
            base = Vector((.10, s * .175, 1.40))
            q = plane(base, 6, s * 22)
            lean = s * .07
            outer = [(-.105, -.03), (-.085, .13), (lean, .37), (.085, .13), (.105, -.03)]
            gem_slab(outer, q, white, .055, "Ear")
            gem_slab([(y * .62, z * .70 + .02) for y, z in outer], lambda d, y, z, q=q: q(d + .034, y, z), cord, .026, "EarInner")
            gem_slab([(lean * .62 - .045, .235), (lean, .385), (lean * .62 + .045, .235)], q, tip, .045, "EarTip")

        # Fox mask: white, pointed cheeks and red festival marks. It stops above the bill.
        for s in (-1, 1):
            q = plane((.345, s * .09, 1.20), 0, s * 24)
            gem_slab([(-s * .07, .02), (s * .02, .115), (s * .15, .13), (s * .20, .02), (s * .13, -.06), (s * .01, -.045)], lambda d, y, z, q=q: q(d - .012, y, z), white, .028, "FoxMask")
            gem_slab([(s * .015, .070), (s * .12, .115), (s * .10, .070)], lambda d, y, z, q=q: q(d + .012, y, z), cord, .018, "FoxMark")
            for z in (-.012, -.045):
                gem_slab([(s * .07, z - .008), (s * .165, z + .012), (s * .08, z + .012)], lambda d, y, zz, q=q: q(d + .008, y, zz), cord, .018, "Whisker")
        gem_slab([(-.028, .10), (0, .19), (.028, .10), (0, .05)], plane((.352, 0, 1.17), 12), cord, .025, "BrowFlame")

        # Fur collar, red cord, bell, and a bow behind.
        n = 11
        for i in range(n):
            a = tau * (i + .5) / n
            at = Vector((.08 + .22 * cos(a), .24 * sin(a), .955))
            b.add_prism(at, .085, .06, .075, fur, rot=(0, radians(28), a), sides=5, name="FurCollar")
        b.add_torus((.09, 0, .895), .262, .020, cord, rot=(0, radians(6), 0), major_segs=16, minor_segs=5, name="NeckCord")
        ball((.355, 0, .815), .062, bell, 2, "Bell")
        b.add_torus((.355, 0, .81), .062, .010, cord, major_segs=10, minor_segs=4, name="BellBand")
        for s in (-1, 1):
            b.add_tube([(.335, 0, .875), (.35, s * .07, .915), (.345, s * .135, .885), (.345, s * .09, .85), (.335, 0, .865)], [.012, .016, .018, .016, .012], cord, segs=5, name="BellBow")
            b.add_tube([(.335, s * .01, .86), (.345, s * .085, .75), (.325, s * .10, .66)], [.012, .013, .016], cord, segs=5, name="BellCord")
        # Layered robe: open in front, scalloped, with a red obi.
        cape([(.60, 0, .235, .255), (.44, -.01, .30, .315), (.28, -.02, .34, .36)], white, 22, 338, 14, .025, .06, bands={1: ice}, name="Robe")
        b.add_shell([(.535, .01, .245, .265), (.55, .01, .262, .282), (.63, .02, .268, .29), (.645, .02, .25, .275)], cord, count=12, smooth=False, name="Obi")
        for s in (-1, 1):
            b.add_ribbon([(.03, s * .22, .90), (.01, s * .37, .86), (-.02, s * .47, .74)], [.24, .27, .20], [.05, .045, .03], white,
                         normal_hint=(0, s * .4, 1), bands={1: pale}, tip_point=True, name="Sleeve")

    build("UmbraBlade_SnowFox", {
        "UmbraBladePlate": ("eef2f8", .05, .45, 0), "UmbraBladeTrim": ("8fb8dc", .3, .35, 0), "UmbraBladeDown": ("f4f7fc", 0, .6, 0),
        "UmbraBladeLight": ("6fd0ff", .05, .2, 1.2), "UmbraBladeCloth": ("b3cfe8", .02, .6, 0), "PortraitLeather": ("243250", .08, .5, 0)},
        drop=BLADES + ("ShadowRibbon", "OniHorn", "HornRune", "OniMask", "MaskBeak", "BonePauldron", "ShoulderBone", "ShoulderRune", "SleekPauldron",
                       "WaistTatter", "ChestWrap", "ChestVoid"), add=add,
        weapon={"WepSilver": ("eef2f8", .3, .3, 0), "WepObsidian": ("243250", .3, .35, 0), "WepGlowVoid": ("6fd0ff", .05, .2, 1.4)})


def gilded_reaper():
    frame(1.36, 42)

    def add(m):
        gold, obsidian, black, glow = (m("UmbraBlade" + s) for s in ("Trim", "Plate", "Cloth", "Light"))
        lapis = m("UmbraBladeLapis", "14504c", .3, .35, 0)

        # Striped nemes: snug over the skull, flaring wide behind the jaw and falling to the chest.
        n, stripes = 14, 9
        front, back = [], []
        for j in range(stripes + 1):
            f = j / stripes
            z = 1.44 - .56 * f
            flare = .245 + .155 * sin(pi * min(1, f * 1.25) ** 1.2 * .62) - .05 * max(0, f - .75)
            o, k = [], []
            for i in range(n + 1):
                a = radians(62 + 236 * i / n)
                edge = max(0, 1 - min(i, n - i) / 2)
                x = .10 + (.215 + .03 * f) * cos(a) + .05 * edge * f
                o.append((x, flare * sin(a), z))
                k.append((x * .94 + .01, (flare - .035) * sin(a), z + .004))
            front.append(o)
            back.append(k)
        cloth_grid(front, back, gold, {i: obsidian for i in range(1, stripes, 2)}, "Nemes")
        b.add_shell([(1.33, .13, .235, .235), (1.42, .11, .245, .25), (1.46, .10, .20, .22), (1.48, .10, .05, .06)], gold, count=12, smooth=False,
                    bands={0: obsidian}, name="NemesCap")
        b.add_shell([(1.315, .135, .238, .238), (1.35, .13, .252, .252), (1.365, .13, .235, .235)], gold, count=12, smooth=False, name="BrowBand")

        # Tall crown: dark bulb, gold collar, two feathers and a jade flame between them.
        b.add_shell([(1.43, .08, .17, .17), (1.49, .07, .19, .19), (1.51, .07, .165, .165), (1.66, .03, .175, .165), (1.82, -.02, .115, .105), (1.92, -.05, .045, .045),
                     (1.955, -.055, .065, .065), (2.01, -.065, .03, .03)], obsidian, bands={0: gold, 1: gold, 5: gold, 6: gold, "end": gold}, count=10, smooth=False, name="Atef")
        for s in (-1, 1):
            q = plane((.05, s * .15, 1.47), 9, s * 10)
            gem_slab([(-s * .02, 0), (s * .03, .16), (s * .055, .34), (s * .10, .50), (s * .185, .47), (s * .20, .30), (s * .15, .12), (s * .07, 0)], q, gold, .035, "Plume")
            gem_slab([(s * .06, .10), (s * .10, .36), (s * .145, .40), (s * .15, .27)], lambda d, y, z, q=q: q(d, y, z), glow, .046, "PlumeEye")
        # Rearing cobra on the brow.
        b.add_tube([(.355, 0, 1.36), (.41, 0, 1.42), (.385, 0, 1.49), (.41, 0, 1.55), (.46, 0, 1.55)], [.024, (.030, .030), (.05, .024), (.034, .024), .010], gold, segs=6, name="Cobra")
        b.add_prism((.395, 0, 1.445), .026, .024, .038, glow, sides=4, name="CobraJewel")

        # Ribcage over the obsidian chest.
        for i, z in enumerate((.87, .785, .70, .62)):
            for s in (-1, 1):
                w = (.27, .30, .285, .25)[i]
                pts = [(.04, s * w, z + .05), (.19, s * (w - .055), z + .03), (.295, s * .10, z - .01), (.31, s * .028, z - .035)]
                b.add_tube(pts, [.020, .027, .025, .012], gold, segs=5, name="Rib")
        b.add_tube([(.30, 0, .90), (.325, 0, .76), (.30, 0, .56)], [.022, .030, .012], gold, segs=5, name="Sternum")
        b.add_prism((.335, 0, .765), .032, .046, .07, glow, sides=6, name="SoulHeart")
        for a in (-1, 1):
            b.add_ribbon([(.05, a * .22, .93), (.02, a * .37, .90), (-.01, a * .49, .79)], [.26, .27, .12], [.05, .045, .02], gold,
                         normal_hint=(0, a * .4, 1), bands={1: obsidian}, tip_point=True, name="PauldronLow")
            b.add_ribbon([(.03, a * .23, .985), (.0, a * .36, .97), (-.02, a * .45, .90)], [.19, .20, .09], [.04, .035, .016], gold,
                         normal_hint=(0, a * .4, 1), tip_point=True, name="PauldronTop")

        # Apron and torn cloak.
        b.add_ribbon([(.25, 0, .56), (.31, 0, .42), (.32, 0, .27)], [.15, .19, .11], [.03, .026, .016], gold, normal_hint=(1, 0, .1), bands={1: lapis}, tip_point=True, name="Apron")
        cape([(.95, .0, .20, .26), (.72, -.08, .27, .35), (.48, -.17, .33, .42), (.30, -.24, .38, .47)], black, 104, 256, 14, .03, .15, name="Cloak")

        # Halo of six sickles, all swept the same way round a hub ring, with the jade edge inside the curve.
        c = Vector((-.50, 0, 1.18))
        p = plane(c, 5)
        b.add_torus(c, .33, .034, gold, rot=(0, radians(85), 0), major_segs=18, minor_segs=4, name="HaloRing")
        b.add_torus(c, .275, .012, glow, rot=(0, radians(85), 0), major_segs=18, minor_segs=4, name="HaloGlow")
        for i in range(6):
            a0 = radians(i * 60 + 14)
            mid = []
            for j in range(8):
                g = j / 7
                a, r = a0 + .72 * g ** 1.7, .33 + .46 * sin(g * pi * .5)
                mid.append(Vector((r * cos(a), r * sin(a))))
            spine, edge = [], []
            for j, q in enumerate(mid):
                g = j / 7
                t = (mid[min(j + 1, 7)] - mid[max(j - 1, 0)]).normalized()
                n = Vector((-t.y, t.x))
                w, d = .095 * (1 - g) ** .6 + .002, .032 * (1 - g) + .002
                spine.append([p(k, *(q + n * o)) for k, o in ((0, -w), (d, -w * .2), (0, w * .75), (-d, -w * .2))])
                edge.append([p(k, *(q + n * o)) for k, o in ((0, w * .5), (d * .5, w * .8), (0, w * 1.15), (-d * .5, w * .8))])
            b.add_loft(spine, gold, bands={0: obsidian, 1: obsidian}, smooth=False, name="HaloBlade")
            b.add_loft(edge, glow, smooth=False, name="HaloBladeEdge")

    build("UmbraBlade_GildedReaper", {
        "UmbraBladePlate": ("17151c", .5, .25, 0), "UmbraBladeTrim": ("d9a63a", .9, .25, 0), "UmbraBladeDown": ("e9e2d2", 0, .55, 0),
        "UmbraBladeLight": ("2fe8a4", .05, .2, 1.2), "UmbraBladeCloth": ("121016", .02, .7, 0), "PortraitLeather": ("0d0c10", .08, .5, 0)},
        drop=BLADES + ("ShadowRibbon", "OniHorn", "HornRune", "TatteredHood", "BonePauldron", "ShoulderBone", "ShoulderRune", "SleekPauldron",
                       "ChestWrap", "ChestVoid"), add=add,
        weapon={"WepSilver": ("d9a63a", .9, .25, 0), "WepGlowVoid": ("2fe8a4", .05, .2, 1.3), "WepObsidian": ("17151c", .5, .25, 0)})


SKINS = {"UmbraBlade_CrimsonOni": crimson_oni, "UmbraBlade_SnowFox": snow_fox, "UmbraBlade_GildedReaper": gilded_reaper}

if __name__ == "__main__":
    main(SKINS)
