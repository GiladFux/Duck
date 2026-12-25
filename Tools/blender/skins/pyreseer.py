"""Pyre Seer's skins."""
import sys
from math import cos, pi, radians, sin, tau
from pathlib import Path

import bmesh
from mathutils import Matrix, Vector

sys.path.insert(0, str(Path(__file__).resolve().parent))
from skinlib import b, build, main  # noqa: E402


def plane(at, tilt=0.0, yaw=0.0):
    """Map (depth, side, up) to the world: depth faces the duck's front, a positive tilt leans the top back."""
    m = Matrix.Translation(Vector(at)) @ Matrix.Rotation(radians(yaw), 4, "Z") @ Matrix.Rotation(radians(-tilt), 4, "Y")
    return lambda d, y, z: m @ Vector((d, y, z))


def slab(pts, p, mat, t=0.02, bevel=0.0, name="Slab"):
    """Extrude a (side, up) outline by t about the plane p."""
    bm = bmesh.new()
    front, back = ([bm.verts.new(p(d, y, z)) for y, z in pts] for d in (t / 2, -t / 2))
    bm.faces.new(front)
    bm.faces.new(back[::-1])
    for i in range(len(pts)):
        j = (i + 1) % len(pts)
        bm.faces.new((front[i], back[i], back[j], front[j]))
    return b._register_bmesh(bm, name, mat, bevel=bevel)


def gem_slab(pts, p, mat, t=0.03, name="Star"):
    """Like slab, but both faces rise to a point in the middle."""
    bm = bmesh.new()
    rim = [bm.verts.new(p(0, y, z)) for y, z in pts]
    n = len(pts)
    cy, cz = sum(q[0] for q in pts) / n, sum(q[1] for q in pts) / n
    for d in (t, -t):
        c = bm.verts.new(p(d, cy, cz))
        for i in range(n):
            bm.faces.new((rim[i], rim[(i + 1) % n], c))
    return b._register_bmesh(bm, name, mat)


def star(r, points=4, inner=0.36, at=(0, 0), turn=0.0):
    return [(at[0] + (r if i % 2 == 0 else r * inner) * sin(i * pi / points + turn),
             at[1] + (r if i % 2 == 0 else r * inner) * cos(i * pi / points + turn)) for i in range(points * 2)]


def crescent(p, r, width, thick, mat, start, end, segs=16, bands=None, power=0.8, name="Crescent"):
    """Diamond-section arc that is widest in the middle and thins to both tips. Angles in degrees, 0 = +side, 90 = up."""
    rows = []
    for i in range(segs + 1):
        f = i / segs
        a = radians(start + (end - start) * f)
        k = max(0.03, sin(pi * f) ** power)
        w, t = width * k, thick * k
        rows.append([p(d, q * cos(a), q * sin(a)) for d, q in ((0, r), (t, r - w * .45), (0, r - w), (-t, r - w * .45))])
    return b.add_loft(rows, mat, bands=bands, smooth=False, name=name)


def ball(at, r, mat, detail=1, name="Pearl"):
    bm = bmesh.new()
    bmesh.ops.create_icosphere(bm, subdivisions=detail, radius=r, matrix=Matrix.Translation(Vector(at)))
    return b._register_bmesh(bm, name, mat, smooth=detail > 1, sharp_deg=60)


def cloth_grid(front, back, mat, bands=None, name="Cloth"):
    """Closed solid between two equal grids of points. bands: material by row gap. No long thin end caps, which triangulate badly."""
    bands = bands or {}
    mats = list(dict.fromkeys([mat, *bands.values()]))
    bm = bmesh.new()
    f, k = ([[bm.verts.new(q) for q in row] for row in grid] for grid in (front, back))
    last = len(f[0]) - 1

    def face(j, *vs):
        bm.faces.new(vs).material_index = mats.index(bands.get(j, mat))

    for j in range(len(f) - 1):
        for i in range(last):
            face(j, f[j][i], f[j][i + 1], f[j + 1][i + 1], f[j + 1][i])
            face(j, k[j][i + 1], k[j][i], k[j + 1][i], k[j + 1][i + 1])
        face(j, f[j][0], f[j + 1][0], k[j + 1][0], k[j][0])
        face(j, f[j + 1][last], f[j][last], k[j][last], k[j + 1][last])
    for i in range(last):
        face(0, f[0][i + 1], f[0][i], k[0][i], k[0][i + 1])
        face(len(f) - 2, f[-1][i], f[-1][i + 1], k[-1][i + 1], k[-1][i])
    return b._register_bmesh(bm, name, mats)


def cape(rows, mat, a0, a1, cols=12, t=0.03, rag=0.0, bands=None, name="Cape"):
    """Open cloth around the body. Rows: (z, x, rx, ry), angles in degrees from the front; rag cuts points in the last row."""
    front, back = [], []
    for j, (z, x, rx, ry) in enumerate(rows):
        outer, inner = [], []
        for i in range(cols + 1):
            a = radians(a0 + (a1 - a0) * i / cols)
            dz = rag if j == len(rows) - 1 and i % 2 == 0 else 0.0
            outer.append((x + rx * cos(a), ry * sin(a), z + dz))
            inner.append((x + (rx - t) * cos(a), (ry - t) * sin(a), z + dz + t * .3))
        front.append(outer)
        back.append(inner)
    return cloth_grid(front, back, mat, bands, name)


def moon_oracle():
    def add(m):
        silver, indigo, night, pale, glow = (m("PyreSeer" + s) for s in ("Trim", "Plate", "Cloth", "Accent", "Light"))
        moon = m("PyreSeerMoon", "aebfeb", .1, .4, .22)
        crater = m("PyreSeerCrater", "7d8fc6", .1, .5, .05)
        p = plane((-.50, 0, 1.24), 8)
        crescent(p, .70, .30, .055, moon, -62, 178, 18, name="Moon")
        crescent(p, .735, .045, .03, silver, -66, 182, 18, name="MoonRim")
        # Craters on both faces, so the rear reads as a moon too.
        for a, r, s in ((48, .585, .05), (78, .57, .032), (22, .60, .036), (104, .60, .04)):
            c = radians(a)
            slab([(r * cos(c) + s * cos(k), r * sin(c) + s * sin(k)) for k in (i * tau / 7 for i in range(7))], p, crater, .115, name="Crater")
        # Stars hang on chains from the upper horn, over the staff side.
        for a, drop, s in ((172, .17, .062), (152, .30, .085), (131, .19, .055)):
            c = radians(a)
            top = p(0, .69 * cos(c), .69 * sin(c))
            end = top - Vector((0, 0, drop))
            b.add_cyl(top, end, .005, .005, silver, segs=3, name="StarChain")
            gem_slab(star(s), plane(end - Vector((0, 0, s))), glow, .022, name="HangStar")

        def phase(at, tilt, yaw, r, k):
            q = plane(at, tilt, yaw)
            ring = [(cos(i * tau / 10), sin(i * tau / 10)) for i in range(10)]
            slab([(r * y, r * z) for y, z in ring], q, silver, .022, name="PhaseRim")
            slab([(r * .82 * y, r * .82 * z) for y, z in ring], q, night, .030, name="PhaseDark")
            if k:
                side = 1 if k > 0 else -1
                half = [(side * cos(radians(d)), sin(radians(d))) for d in range(-90, 91, 30)]
                inner = [(side * cos(radians(d)) * (1 - 2 * abs(k)), sin(radians(d))) for d in range(60, -61, -30)]
                slab([(r * .8 * y, r * .8 * z) for y, z in half + inner], q, glow, .038, name="PhaseLit")

        # Tiara of phases, waxing to full above the brow and waning again.
        for i, k in enumerate((.3, .55, 1, -.55, -.3)):
            a = radians((i - 2) * 36)
            r = .058 + .026 * (i == 2) + .008 * (i in (1, 3))
            phase((.06 + .225 * cos(a), .225 * sin(a), 1.43 + r), 6, (i - 2) * 36, r, k)
        for z, x, r, k in ((.66, -.265, .058, .3), (.54, -.31, .072, .55), (.41, -.365, .06, 1)):
            phase((x, 0, z), 24, 180, r, k)
        q = plane((.275, 0, .79), -6)
        crescent(q, .115, .062, .03, glow, 150, 390, 12, name="Pendant")
        gem_slab(star(.042, at=(0, .028)), q, silver, .03, name="PendantStar")

    build("PyreSeer_MoonOracle", {
        "PyreSeerPlate": ("3a4c8c", .35, .36, 0), "PyreSeerTrim": ("b4c1d8", .85, .26, 0), "PyreSeerAccent": ("eef2ff", .1, .25, 0),
        "PyreSeerDown": ("e6ebf7", 0, .55, 0), "PyreSeerLight": ("a8c4ff", .05, .14, 1.5), "PyreSeerGlow2": ("6f9bff", .05, .14, 1.5),
        "PyreSeerCloth": ("171d45", .06, .55, 0), "PortraitLeather": ("10132a", .08, .42, 0)},
        drop=("Astrolabe", "HaloSpike", "OrbitStar", "StarCage", "SunCrown", "CrownWing", "CrownSunOrb", "ChestStarCore", "ChestRay", "ForeheadSun"),
        add=add, weapon={"WepGold": ("b4c1d8", .85, .26, 0), "WepGlowEmber": ("a8c4ff", .05, .14, 1.6), "WepGlowArcane": ("6f9bff", .05, .14, 1.5)})


def tidecaller():
    def add(m):
        coral, teal, deep, cream, glow = (m("PyreSeer" + s) for s in ("Trim", "Plate", "Cloth", "Accent", "Light"))
        pearl = m("PyreSeerPearl", "fdeef0", .15, .12, .25)
        # Scallop shell: nine ribs that fan out behind the head, dished towards the front.
        ribs, p = 9, plane((-.36, 0, .84), 10)
        fronts, backs = [], []
        for f in (.10, .45, .74, .90, 1.0):
            front, back = [], []
            for i in range(ribs * 2 + 1):
                a = radians(-102 + 204 * i / (ribs * 2))
                ridge = i % 2
                r = f * (.80 + .20 * cos(a) ** 2) * (1.0 if ridge else (1.0 if f < .95 else .93))
                d = .13 * f * f + (.045 * f if ridge else 0)
                front.append(p(d, r * sin(a), r * cos(a)))
                back.append(p(d - .035, r * sin(a), r * cos(a)))
            fronts.append(front)
            backs.append(back)
        cloth_grid(fronts, backs, coral, {0: teal, 1: cream, 3: cream}, "Shell")
        for i in range(ribs):
            a = radians(-102 + 204 * (i * 2 + 1) / (ribs * 2))
            r = (.80 + .20 * cos(a) ** 2)
            ball(p(.16, r * sin(a), r * cos(a)), .036 if i % 2 else .046, pearl, 1, "RimPearl")

        # Coral crown with one great pearl.
        for s in (-1, 1):
            b.add_tube([(.12, s * .15, 1.38), (.13, s * .22, 1.50), (.09, s * .22, 1.62), (.10, s * .29, 1.74)],
                       [.034, .030, .024, .012], coral, segs=5, name="CoralAntler")
            for x0, y0, z0, x1, y1, z1 in ((.13, .22, 1.50, .16, .34, 1.58), (.09, .22, 1.62, .08, .13, 1.72), (.12, .16, 1.42, .16, .10, 1.53)):
                b.add_cyl((x0, s * y0, z0), (x1, s * y1, z1), .024, .011, coral, segs=5, name="CoralTwig")
        ball((.24, 0, 1.45), .062, pearl, 2, "CrownPearl")
        for s in (-1, 1):
            ball((.225, s * .10, 1.425), .034, pearl, 1, "CrownPearl")

        # Nautilus on the free shoulder, a plain wave plate on the staff side.
        q = plane((.02, .43, 1.0), 0, -8)
        pts, rad = [], []
        for i in range(22):
            f = i / 21
            a = radians(-30 - 560 * (1 - f))
            r = .018 + .125 * f ** 1.3
            pts.append(q(.10 * (1 - f), r * cos(a), r * sin(a)))
            rad.append((.014 + .085 * f ** 1.2))
        b.add_tube(pts, rad, teal, segs=7, bands={**{i: cream for i in range(1, 21, 3)}, "end": deep}, name="Nautilus")
        for s in (-1, 1):
            b.add_ribbon([(.02, s * .20, .92), (0, s * .36, .89), (-.03, s * .49, .79)], [.24, .28, .14], [.04, .035, .02], teal,
                         normal_hint=(0, s * .3, 1), bands={1: coral}, tip_point=True, name="WavePlate")

        # Breaking-wave overskirt and tentacles from under the hem.
        cape([(.64, 0, .235, .255), (.50, -.01, .285, .30), (.40, -.02, .33, .36)], teal, 32, 328, 14, .02, .085, bands={1: teal}, name="WaveSkirt")
        for i, deg in enumerate((30, 72, 112, 155, 205, 248, 288, 330)):
            a = radians(deg)
            u, w = Vector((cos(a), sin(a), 0)), Vector((-sin(a), cos(a), 0)) * (.05 if i % 2 else -.05)
            c = Vector((-.02, 0, 0))
            path = [c + u * r + Vector((0, 0, z)) + w * k for r, z, k in ((.25, .40, 0), (.35, .29, .2), (.44, .235, .7), (.52, .27, 1.2), (.50, .335, 1.6))]
            b.add_tube(path, [.055, .052, .040, .026, .010], deep if i % 2 else coral, segs=6, name="Tentacle")
        ball((.27, 0, .78), .075, pearl, 2, "ChestPearl")
        b.add_torus((.255, 0, .78), .085, .022, coral, rot=(0, radians(90), 0), major_segs=10, minor_segs=4, name="ChestPearlRing")

    build("PyreSeer_Tidecaller", {
        "PyreSeerPlate": ("157a80", .25, .30, 0), "PyreSeerTrim": ("ff8f7a", .12, .34, 0), "PyreSeerAccent": ("fbe9da", .08, .28, 0),
        "PyreSeerDown": ("eaf6f1", 0, .52, 0), "PyreSeerLight": ("8ffff0", .05, .14, 1.8), "PyreSeerGlow2": ("8ffff0", .05, .14, 1.8),
        "PyreSeerCloth": ("0c3a4c", .1, .42, 0), "PortraitLeather": ("0a2230", .08, .42, 0)},
        drop=("Astrolabe", "HaloSpike", "OrbitStar", "StarCage", "SunCrown", "CrownWing", "CrownSunOrb", "ChestStarCore", "ChestRay",
              "ForeheadSun", "Ceremonial", "CollarGold", "SolarMantle", "BackStole"),
        add=add, weapon={"WepGold": ("ff8f7a", .12, .34, 0), "WepGlowEmber": ("8ffff0", .05, .14, 1.9), "WepObsidian": ("0c3a4c", .3, .35, 0)})


def eclipse_sovereign():
    def add(m):
        gold, black, blood, glow = (m("PyreSeer" + s) for s in ("Trim", "Plate", "Cloth", "Light"))
        void = m("PyreSeerVoid", "060509", .2, .55, 0)
        ember = m("PyreSeerCorona", "7a0610", .05, .4, .35)
        c = Vector((-.52, 0, 1.36))
        p = plane(c, 6)
        ring = [(cos(i * tau / 24), sin(i * tau / 24)) for i in range(24)]
        slab([(.47 * y, .47 * z) for y, z in ring], p, void, .07, .012, name="DarkSun")
        b.add_torus(c, .475, .020, glow, rot=(0, radians(84), 0), major_segs=24, minor_segs=4, name="CoronaRing")
        # A sliver of light creeps round the rim, on both faces, to its brightest point.
        crescent(p, .468, .15, .062, ember, 30, 240, 16, power=.6, name="Sliver")
        hot = m("PyreSeerHot", "ffd2a0", .05, .2, 1.6)
        gem_slab(star(.15, 4, .24), plane(p(0, .47 * cos(radians(135)), .47 * sin(radians(135))), 6), hot, .085, name="DiamondRing")
        # Two layers of uneven flames; every edge leans the same way, so the corona seems to turn.
        lengths = (.70, .60, .66, .58, .73, .61, .64, .59)
        for i in range(24):
            a = i * tau / 24
            tip = lengths[i % 8] + .13 * abs(cos(a)) ** 2
            lean = .13
            tri = [(.47 * cos(a - .13), .47 * sin(a - .13)), (tip * cos(a + lean), tip * sin(a + lean)), (.47 * cos(a + .13), .47 * sin(a + .13))]
            gem_slab(tri, p, ember if i % 2 else glow, .022, name="Flame")

        # Tall crown: gold blades stand out against the black disc.
        b.add_shell([(1.36, .055, .235, .23), (1.44, .05, .245, .24), (1.46, .05, .225, .22)], black, bands={1: gold}, count=12, smooth=False, name="CrownBand")
        for i in range(9):
            a = radians((i - 4) * 32)
            h = (.46, .24, .34, .20, .26)[abs(i - 4)]
            u = Vector((cos(a), sin(a), 0))
            base = Vector((.05, 0, 1.43)) + u * .225
            q = plane(base, 4, (i - 4) * 32)
            gem_slab([(-.05, 0), (-.034, h * .45), (0, h), (.034, h * .45), (.05, 0)], q, gold, .024, name="CrownBlade")
        b.add_prism((.305, 0, 1.45), .03, .045, .07, glow, sides=4, name="CrownHeart")

        # Three tiers of mantle, then a torn cape.
        cape([(1.00, .02, .20, .20), (.90, 0, .34, .42), (.76, -.02, .42, .57)], black, 42, 318, 14, .035, .085, bands={1: black}, name="MantleLow")
        cape([(1.05, .02, .19, .19), (.97, 0, .30, .36), (.86, -.01, .36, .47)], blood, 46, 314, 12, .035, .07, name="MantleMid")
        cape([(1.10, .02, .19, .19), (1.03, .01, .26, .29), (.95, 0, .30, .37)], gold, 50, 310, 10, .03, .06, name="MantleTop")
        cape([(.90, -.02, .30, .30), (.60, -.10, .32, .36), (.36, -.18, .38, .46), (.24, -.22, .42, .50)], black, 118, 242, 12, .03, .12,
             bands={2: blood}, name="Cape")
        for s in (-1, 1):
            for x, y, z, l in ((.02, .40, .95, .24), (-.12, .36, .97, .18)):
                b.add_cyl((x, s * y, z), (x - .05, s * (y + l * .62), z + l), .034, .004, gold, segs=5, name="MantleSpike")

    build("PyreSeer_EclipseSovereign", {
        "PyreSeerPlate": ("17131f", .1, .6, 0), "PyreSeerTrim": ("c98a3c", .9, .26, 0), "PyreSeerAccent": ("2a2130", .5, .3, 0),
        "PyreSeerDown": ("d9d0cf", 0, .55, 0), "PyreSeerLight": ("f01505", .05, .35, .55), "PyreSeerGlow2": ("f01505", .05, .35, .55),
        "PyreSeerCloth": ("6e0f1b", .15, .45, 0), "PortraitLeather": ("0d0a12", .08, .42, 0)},
        drop=("Astrolabe", "HaloSpike", "OrbitStar", "StarCage", "Crown", "SunCrown", "ForeheadSun", "Ceremonial", "CollarGold", "SolarMantle", "BackStole"),
        add=add, weapon={"WepGold": ("c98a3c", .9, .26, 0), "WepObsidian": ("17131f", .1, .6, 0), "WepGlowEmber": ("f01505", .05, .35, .55),
                         "WepGlowArcane": ("f01505", .05, .35, .55)})


SKINS = {"PyreSeer_MoonOracle": moon_oracle, "PyreSeer_Tidecaller": tidecaller, "PyreSeer_EclipseSovereign": eclipse_sovereign}

if __name__ == "__main__":
    main(SKINS)
