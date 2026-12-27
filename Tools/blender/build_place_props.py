"""Scenery that gives every place on a map its reason: logs, ruins, camps, crystals, wrecks (Docs/MAPS.md).

  blender --background --factory-startup --python-exit-code 1 --python Tools/blender/build_place_props.py -- [stage number or SM_ name ...] [--sheet out.png]
Metres. The pivot is on the ground in the middle, 10-20 cm of foot go below Z = 0 so that a slope hides them,
long things lie along +X. Import with Tools/unreal/import_place_props.py.
"""
import math
import random
import sys
from pathlib import Path

import bmesh
import bpy
from mathutils import Euler, Vector

sys.path.insert(0, str(Path(__file__).resolve().parent))
from build_campaign_biome_assets import MATERIAL_DEFS, OUT_DIR, TAU, MeshBuilder, make_material  # noqa: E402

# Colours for the preview only. The engine binds the real materials by slot name.
for slot, colour in {
    "Bark": (.10, .06, .045), "BarkLight": (.30, .2, .13), "CutWood": (.55, .36, .18), "Moss": (.1, .17, .035),
    "Ashlar": (.3, .3, .3), "AshlarLight": (.46, .45, .42), "AshlarDark": (.14, .15, .17), "Castle": (.26, .27, .28),
    "Cliff": (.16, .2, .22), "HighlandsCrag": (.25, .27, .27), "Bronze": (.42, .25, .08), "Amber": (.9, .2, .015), "Russet": (.45, .04, .006),
    "Honey": (.95, .4, .04), "Pine": (.03, .09, .05), "Sage": (.12, .2, .09), "Ivy": (.05, .1, .025), "Fern": (.13, .27, .05),
    "IvyLight": (.18, .24, .05), "LanternGlow": (1, .5, .1), "Canvas": (.62, .47, .28), "CanvasDark": (.36, .1, .05),
    "Berry": (.6, .02, .03), "ToadCap": (.68, .09, .03), "ToadStem": (.75, .68, .52), "Char": (.03, .027, .025),
    "Bone": (.68, .6, .46), "LilyLeaf": (.06, .16, .16), "OldWood": (.2, .13, .09), "PaleBark": (.62, .62, .7), "Blossom": (.45, .2, .8), "BlossomLight": (.75, .5, 1),
    "Hedge": (.03, .07, .05), "HedgeLight": (.09, .16, .08), "HedgeCore": (.02, .05, .035), "MireTrim": (.36, .42, .5), "MoonGem": (.4, .25, .75),
    "MoonBridge": (.3, .28, .42), "Iron": (.12, .12, .14), "BoneDark": (.4, .33, .25), "CalderaCliff": (.09, .06, .06),
    "CalderaTrim": (.45, .25, .1), "CalderaAsh": (.2, .15, .13), "SpireWall": (.12, .11, .18), "SpireStone": (.27, .25, .34),
    "SpireGoldTrim": (.8, .52, .15), "BlackWater": (.01, .012, .03),
}.items():
    MATERIAL_DEFS["M_" + slot] = dict(rgba=(*colour, 1.), rough=.8)
LEAVES = {"Fern", "Amber", "Russet", "Honey", "Pine", "Sage", "Ivy", "IvyLight", "FrostPine", "LilyLeaf", "Blossom", "BlossomLight", "Hedge", "HedgeLight"}

sin, cos, pi = math.sin, math.cos, math.pi


def polar(a, r=1., z=0.):
    return Vector((cos(a) * r, sin(a) * r, z))


class Prop(MeshBuilder):
    """The faceted builder plus broken stone, boulders, bark, leaves and what settles on top of things."""

    def __init__(self, name, slots, seed):
        super().__init__(name, ["M_" + s for s in slots])
        self.rng = random.Random(seed)
        self.u = self.rng.uniform
        self.soft = {}

    def _slot(self, mat_name):
        return super()._slot(mat_name if mat_name.startswith("M_") else "M_" + mat_name)

    def stone(self, loc, size, mat, rot=(0, 0, 0), wear=.05, bevel=.035, taper=(1., 1.), top=None):
        """A cut block with worn, uneven corners."""
        verts = [self.bm.verts.new((0, 0, 0)) for _ in range(8)]
        turn = Euler(rot).to_matrix()
        for i, v in enumerate(verts):
            s = [1 if i & (1 << k) else -1 for k in range(3)]
            p = [s[k] * size[k] * .5 for k in range(3)]
            if s[2] > 0:
                p[0] *= taper[0]
                p[1] *= taper[1]
            # Most corners are nearly whole, a few have lost a good piece
            for k in range(3):
                p[k] -= s[k] * min(size) * wear * self.rng.random() ** 2.2 * 3.
            v.co = Vector(loc) + turn @ Vector(p)
        quads = [(0, 2, 3, 1), (4, 5, 7, 6), (0, 1, 5, 4), (2, 6, 7, 3), (0, 4, 6, 2), (1, 3, 7, 5)]
        faces = [self.bm.faces.new([verts[i] for i in q]) for q in quads]
        if bevel:
            edges = list({e for f in faces for e in f.edges})
            made = bmesh.ops.bevel(self.bm, geom=edges, offset=min(bevel, min(size) * .22), segments=1, affect="EDGES", profile=.5)
            faces = list({f for v in made["verts"] for f in v.link_faces} | set(made["faces"]))
        return self._dress(faces, mat, top)

    def _dress(self, faces, mat, top=None, threshold=.62):
        self._finish_solid(faces, self._slot(mat))
        if top:
            for f in faces:
                f.normal_update()
                if f.normal.z > threshold:
                    f.material_index = self._slot(top)
        return faces

    def hull(self, points, mat, top=None, threshold=.62):
        verts = [self.bm.verts.new(p) for p in points]
        made = bmesh.ops.convex_hull(self.bm, input=verts)
        faces = [g for g in made["geom"] if isinstance(g, bmesh.types.BMFace)]
        lost = [g for g in made["geom_interior"] + made["geom_unused"] if isinstance(g, bmesh.types.BMVert)]
        self._dress(faces, mat, top, threshold)
        for v in set(lost):
            if v.is_valid and not v.link_faces:
                self.bm.verts.remove(v)
        return faces

    def rock(self, loc, radii, mat, top=None, count=15, rot=None, threshold=.62):
        """A boulder with flat broken faces."""
        turn = Euler(rot or (self.u(-.3, .3), self.u(-.3, .3), self.u(0, TAU))).to_matrix()
        points = []
        for i in range(count):
            z = 1 - 2 * (i + .5) / count
            a = i * 2.39996 + self.u(-.35, .35)
            flat = math.sqrt(max(0, 1 - z * z))
            p = Vector((cos(a) * flat, sin(a) * flat, z)) * self.u(.84, 1.1)
            # Nearer to a box than to a ball
            p = Vector([math.copysign(abs(c) ** .78, c) * r for c, r in zip(p, radii)])
            points.append(Vector(loc) + turn @ p)
        return self.hull(points, mat, top, threshold)

    def bark(self, spine, radii, mat, sides=10, ridge=.09, seed=0., cap=(True, True)):
        """A trunk or bough. Furrows run along it, knots push them about."""
        spine = [Vector(p) for p in spine]
        up = (spine[1] - spine[0]).orthogonal().normalized()
        rings = []
        for i, (p, r) in enumerate(zip(spine, radii)):
            axis = (spine[min(i + 1, len(spine) - 1)] - spine[max(0, i - 1)]).normalized()
            side = axis.cross(up).normalized()
            up = side.cross(axis)
            ring = []
            for k in range(sides):
                a = TAU * k / sides
                f = 1 + ridge * (sin(5 * a + seed) + .6 * cos(8 * a - seed + .35 * i)) + ridge * .5 * self.u(-1, 1)
                ring.append(p + (up * cos(a) + side * sin(a)) * r * f)
            rings.append(ring)
        self.loft(rings, "M_" + mat, cap_start=cap[0], cap_end=cap[1])
        return rings

    def saddle(self, spine, radii, mat, lift=.06, half=1.1, ends=(0., 1.), steps=6, rough=.25):
        """Moss or snow lying along the back of a log: thick in the middle, ragged at the hem."""
        spine = [Vector(p) for p in spine]
        rows, n = [], len(spine)
        for i, (p, r) in enumerate(zip(spine, radii)):
            t = i / (n - 1)
            swell = max(0., sin(pi * min(1, max(0, t)))) ** .4
            left, right = -half * self.u(1 - rough, 1 + rough), half * self.u(1 - rough, 1 + rough)
            axis = (spine[min(i + 1, n - 1)] - spine[max(0, i - 1)]).normalized()
            side = Vector((-axis.y, axis.x, 0)).normalized()
            up = axis.cross(side).normalized()
            if up.z < 0:
                up = -up
            outer, inner = [], []
            for k in range(steps + 1):
                a = left + (right - left) * k / steps
                hem = sin(pi * k / steps) ** .6
                outer.append(p + (up * cos(a) + side * sin(a)) * (r * 1.02 + lift * swell * (.35 + hem)))
                inner.append(p + (up * cos(a) + side * sin(a)) * r * .8)
            rows.append(outer + inner[::-1])
        return self.loft(rows, "M_" + mat)

    def cushion(self, loc, size, mat, rot=(0, 0, 0), sides=8, droop=.3):
        """A flat pillow of moss or snow with an uneven rim, for the top of a block."""
        turn = Euler(rot).to_matrix()
        rim = [self.u(.86, 1.12) for _ in range(sides)]
        rings = []
        for z, r in ((-droop, .98), (.25, 1.04), (.8, .8), (1., .4)):
            ring = []
            for k in range(sides):
                a = TAU * (k + .5) / sides
                x, y = cos(a), sin(a)
                q = max(abs(x), abs(y)) ** .55
                p = Vector((x / q * size[0] * .5 * r * rim[k], y / q * size[1] * .5 * r * rim[k],
                            size[2] * (z + (self.u(-droop, 0) if z < 0 else self.u(-.07, .07)))))
                ring.append(Vector(loc) + turn @ p)
            rings.append(ring)
        return self.loft(rings, "M_" + mat)

    def leaf(self, base, along, across, length, width, mat, centre, fold=.12):
        """One folded leaf, four triangles. Light falls on it as on the whole crown round `centre`."""
        base, along = Vector(base), Vector(along).normalized()
        across = (Vector(across) - along * along.dot(Vector(across))).normalized()
        normal = along.cross(across).normalized()
        mid = base + along * length * .46
        points = [base, mid + across * width * .5 + normal * length * fold, base + along * length,
                  mid - across * width * .5 + normal * length * fold, mid]
        v = [self.bm.verts.new(p) for p in points]
        made = [self.bm.faces.new([v[i] for i in t]) for t in ((0, 1, 4), (1, 2, 4), (4, 2, 3), (0, 4, 3))]
        self._leafy(made, mat, centre)

    def tuft(self, base, along, across, length, width, mat, centre):
        """A cheaper leaf: a bent blade of two triangles."""
        base, along = Vector(base), Vector(along).normalized()
        across = (Vector(across) - along * along.dot(Vector(across))).normalized()
        mid = base + along * length * .42
        v = [self.bm.verts.new(p) for p in (base, mid + across * width * .5, base + along * length, mid - across * width * .5)]
        self._leafy([self.bm.faces.new((v[0], v[1], v[2])), self.bm.faces.new((v[0], v[2], v[3]))], mat, centre)

    def _leafy(self, faces, mat, centre):
        centre = Vector(centre)
        for f in faces:
            f.normal_update()
            f.material_index = self._slot(mat)
            out = f.calc_center_median() - centre
            if out.length > 1e-4 and f.normal.dot(out) < 0:
                f.normal_flip()
        layer = self.bm.verts.layers.float_vector.get("soft") or self.bm.verts.layers.float_vector.new("soft")
        for v in {v for f in faces for v in f.verts}:
            v[layer] = (v.co - centre).normalized() if (v.co - centre).length > 1e-4 else Vector((0, 0, 1))

    def crown(self, centre, radii, count, mats, length, width, droop=0., low=-.5, shape="leaf"):
        """Leaves on the shell of a rounded mass, pointing out and overlapping like shingles."""
        c = Vector(centre)
        for i in range(count):
            z = 1 - (1 - low) * (i + .5) / count
            a = i * 2.39996 + self.u(-.3, .3)
            flat = math.sqrt(max(0, 1 - z * z))
            d = Vector((cos(a) * flat, sin(a) * flat, z))
            p = c + Vector([d[k] * radii[k] for k in range(3)]) * self.u(.74, 1.)
            # Mostly along the shell, a little away from it: that closes the mass and still frays its outline
            along = Vector((self.u(-1, 1), self.u(-1, 1), self.u(-.8, .8) - droop))
            out = (along - d * along.dot(d)).normalized() + d * self.u(.15, .8)
            across = out.cross(d)
            size = self.u(.75, 1.25)
            light = z * .5 + self.u(-.45, .45)
            mat = mats[min(len(mats) - 1, max(0, int((light + .6) / 1.2 * len(mats))))]
            getattr(self, shape)(p, out, across, length * size, width * size, mat, c - Vector((0, 0, radii[2] * .4)))

    def ivy(self, spots, spread, count, face, mats=("Ivy", "IvyLight")):
        """Leaves that lie flat on a wall. `face` is the outward direction."""
        face = Vector(face).normalized()
        side = Vector((-face.y, face.x, 0))
        for spot in spots:
            for i in range(count):
                s = self.rng.gauss(0, .5) * spread[0]
                h = -abs(self.rng.gauss(0, .55)) * spread[1]
                p = Vector(spot) + side * s + Vector((0, 0, h)) + face * self.u(.015, .06)
                along = Vector((0, 0, -1)) + side * self.u(-.8, .8) + face * self.u(.05, .4)
                self.leaf(p, along, side, self.u(.17, .27), self.u(.14, .22), mats[0 if self.rng.random() < .6 else 1], p - face, fold=.1)

    def finish(self):
        """Triangles, normals, UVs, GLB. Keeps the pivot where the prop was built."""
        name = self.name
        bpy.ops.wm.read_factory_settings(use_empty=True)
        bmesh.ops.triangulate(self.bm, faces=list(self.bm.faces))
        bad = [f for f in self.bm.faces if f.calc_area() < 1e-7]
        if bad:
            bmesh.ops.delete(self.bm, geom=bad, context="FACES")
        loose = [v for v in self.bm.verts if not v.link_faces]
        if loose:
            bmesh.ops.delete(self.bm, geom=loose, context="VERTS")
        used = sorted({f.material_index for f in self.bm.faces})
        for f in self.bm.faces:
            f.smooth = False
            f.material_index = used.index(f.material_index)
        slots = [self.slot_order[i] for i in used]
        layer = self.bm.verts.layers.float_vector.get("soft")
        self.bm.verts.index_update()
        soft = {v.index: Vector(v[layer]) for v in self.bm.verts} if layer else {}
        mesh = bpy.data.meshes.new(name)
        self.bm.to_mesh(mesh)
        self.bm.free()
        if "soft" in mesh.attributes:
            mesh.attributes.remove(mesh.attributes["soft"])
        for slot in slots:
            mesh.materials.append(make_material(slot))
        obj = bpy.data.objects.new(name, mesh)
        bpy.context.scene.collection.objects.link(obj)
        bpy.context.view_layer.objects.active = obj
        obj.select_set(True)
        bpy.ops.object.mode_set(mode="EDIT")
        bpy.ops.mesh.select_all(action="SELECT")
        bpy.ops.uv.smart_project(angle_limit=math.radians(66), island_margin=.004)
        bpy.ops.object.mode_set(mode="OBJECT")
        mesh = obj.data
        if soft:
            normals = []
            for poly in mesh.polygons:
                leafy = slots[poly.material_index].removeprefix("M_") in LEAVES
                for i in poly.loop_indices:
                    n = soft[mesh.loops[i].vertex_index] if leafy else None
                    normals.append((n * .75 + poly.normal * .4).normalized() if n and n.length > .1 else poly.normal.copy())
            mesh.normals_split_custom_set(normals)
        path = OUT_DIR / f"{name}.glb"
        bpy.ops.export_scene.gltf(filepath=str(path), export_format="GLB", use_selection=True, export_yup=True, export_normals=True, export_apply=True)
        low = [round(min(v.co[k] for v in mesh.vertices), 2) for k in range(3)]
        high = [round(max(v.co[k] for v in mesh.vertices), 2) for k in range(3)]
        print("PLACE PROP", name, len(mesh.polygons), "tris", low, high, [s[2:] for s in slots], flush=True)
        return path


# ------------------------------------------------------------------ shared set pieces

def lying_trunk(p, wood, cut, cover, seed, length=6., thick=.42, lift=.06):
    """A fallen trunk with its torn root plate at -X and a splintered end at +X."""
    n = 11
    spine, radii = [], []
    for i in range(n):
        t = i / (n - 1)
        spine.append(Vector((-length / 2 + .35 + (length - .95) * t, .16 * sin(t * 3.3 + .4) - .06, thick * .72 + .05 * sin(t * 5))))
        radii.append(thick * (1.12 - .34 * t) * (1.22 if i == 0 else 1))
    p.bark(spine, radii, wood, sides=11, seed=seed)
    # The break: long splinters round a pale heart
    end, r = spine[-1], radii[-1]
    for k in range(7):
        a = TAU * k / 7 + p.u(-.2, .2)
        root = end + Vector((-.12, cos(a) * r * .62, sin(a) * r * .62))
        reach = p.u(.25, .62) * (1.2 if sin(a) < 0 else .8)
        p.hull([root + Vector((0, cos(a + d) * r * .33, sin(a + d) * r * .33)) for d in (0, 2.1, 4.2)]
               + [root + Vector((reach, p.u(-.05, .05), p.u(-.05, .05))), root + Vector((reach * .55, cos(a) * .1, sin(a) * .1))], cut if k % 2 else wood)
    # Roots torn out of the ground
    foot = spine[0]
    p.rock(foot + Vector((-.05, 0, .06)), (.24, thick * 1.35, thick * 1.35), wood, count=16, rot=(0, 0, 0))
    for k in range(8):
        a = TAU * (k + .3) / 8 + p.u(-.2, .2)
        out = Vector((0, cos(a), sin(a)))
        reach = p.u(.42, .78) if sin(a) > -.35 else .34
        path = [foot + out * thick * .7, foot + out * (thick * .8 + reach * .5) + Vector((-.12, 0, .03)),
                foot + out * (thick * .8 + reach) + Vector((-.3 - p.u(0, .25), p.u(-.12, .12), p.u(-.05, .15)))]
        p.bark(path, [.17, .1, .025], wood, sides=5, seed=k)
    # Stubs of boughs
    for i, a, reach in ((4, .75, .75), (6, -1.0, .5), (8, .35, .42)):
        out = Vector((.55, sin(a), cos(a))).normalized()
        base = spine[i] + out * radii[i] * .5
        p.bark([base, base + out * reach * .6, base + out * reach + Vector((.08, 0, .06))], [.15, .11, .075], wood, sides=6, seed=i)
        p.rock(base + out * reach + Vector((.09, 0, .065)), (.05, .05, .05), cut, count=7)
    p.saddle(spine[1:9], radii[1:9], cover, lift=lift, half=.95)
    return spine, radii


def pick(p, main, *rare):
    """Mostly the first material, now and then one of the others."""
    r = p.rng.random()
    return rare[int(r / .3 * len(rare))] if r < .3 and rare else main


def course_wall(p, top_at, mats, length=6., depth=.62, course=.48, block=1.02, foot=-.18, gaps=(), wear=.05, bevel=.04, skew=.012):
    """Blocks in courses up to a broken line. `top_at(x)` gives the height, `gaps` are (x0, x1, z0, z1) openings."""
    tops = []
    z, row = foot, 0
    while z < 6:
        h = course * (1.0 + .16 * ((row * 7) % 3 - 1))
        x = -length / 2 - (block * .5 if row % 2 else 0)
        while x < length / 2 - .05:
            w = block * p.u(.8, 1.22)
            a, b = max(x, -length / 2), min(x + w, length / 2)
            x += w
            pieces = [(a, b)]
            for g0, g1, z0, z1 in gaps:
                if z + h * .5 > z0 and z + h * .5 < z1:
                    pieces = [q for s, e in pieces for q in ((s, min(e, g0)), (max(s, g1), e)) if q[1] - q[0] > .12]
            for s, e in pieces:
                if e - s < .16 or z + h * .55 > top_at((s + e) / 2):
                    continue
                ends = top_at((s + e) / 2) < z + h * 1.6
                size = (e - s - .012, depth * p.u(.94, 1.05), h - .012)
                loc = ((s + e) / 2, p.u(-1, 1) * .02, z + h / 2)
                tilt = skew * (3 if ends else 1)
                p.stone(loc, size, pick(p, *mats), rot=(p.u(-tilt, tilt), p.u(-tilt, tilt), p.u(-tilt, tilt)), wear=wear * (1.9 if ends else 1), bevel=bevel)
                if ends:
                    tops.append((loc[0], loc[1], z + h, size[0], size[1]))
        z += h
        row += 1
    return tops


# ------------------------------------------------------------------ stage 1, Gilded Highlands

def fallen_log():
    p = Prop("SM_FallenLog", ["BarkLight", "CutWood", "Moss", "ToadCap"], 11)
    spine, radii = lying_trunk(p, "BarkLight", "CutWood", "Moss", 1.3)
    # Shelf fungus on the shaded side
    for i, x in enumerate((-1.1, -.86, -.98, 1.0, 1.22)):
        z = .32 + .13 * (i % 3)
        r = p.u(.12, .2)
        rings = [[(x + cos(a) * r * k, -.33 - sin(a) * r * k * .9, z + dz) for a in (pi * j / 5 for j in range(6))] for dz, k in ((-.03, .55), (0, 1), (.05, .6))]
        p.loft(rings, "M_ToadCap")
    return p


def tree_stump():
    p = Prop("SM_TreeStump", ["BarkLight", "CutWood", "Moss", "ToadCap", "ToadStem"], 12)
    sides, roots = 15, 5
    rings = []
    for z, r, flare in ((-.18, .62, .34), (.05, .56, .26), (.26, .47, .12), (.5, .43, .05), (.72, .42, .03)):
        ring = []
        for k in range(sides):
            a = TAU * k / sides
            f = 1 + flare * cos(roots * a + .5) + .05 * sin(8 * a) + p.u(-.02, .02)
            lift = .1 * cos(a - .6) if z > .7 else 0
            ring.append((cos(a) * r * f, sin(a) * r * f, z + lift))
        rings.append(ring)
    p.loft(rings, "M_BarkLight")
    # The cut: a pale face inside a rim of bark, one ring of growth
    for r, dz, mat in ((.37, .02, "CutWood"), (.24, .035, "BarkLight"), (.2, .05, "CutWood")):
        p.loft([[(cos(a) * r, sin(a) * r, .66 + dz + .1 * cos(a - .6) * r / .42 + h) for a in (TAU * k / 13 for k in range(13))] for h in (0, .045)], "M_" + mat)
    for k in range(6):
        a = 2.3 + k * .17
        base = polar(a, .36, .63 + p.u(-.03, .03))
        p.hull([base + Vector(o) for o in ((.07, 0, 0), (-.07, .02, 0), (0, .07, 0), (0, -.07, 0))] + [base + Vector((0, 0, p.u(.08, .3)))], "CutWood" if k % 2 else "BarkLight")
    for k in range(roots):
        a = TAU * k / roots - .1 + p.u(-.1, .1)
        reach = p.u(.72, .86)
        p.bark([polar(a, .42, .24), polar(a, .6, .07), polar(a + .12, reach, -.12)], [.17, .13, .06], "BarkLight", sides=6, seed=k)
    for a, w in ((3.7, .7), (1.45, .55)):
        # Moss creeps up the bark on the damp side, thin as a rug
        rows = []
        for z, r, half in ((-.1, .66, .5), (.12, .56, .46), (.3, .475, .34), (.46, .45, .12)):
            arc = [a + w * half * 2 * (k / 5 - .5) + p.u(-.04, .04) for k in range(6)]
            rows.append([polar(b, r * (1 + .3 * max(0, .3 - z) * cos(roots * b + .5)) + .055 * sin(pi * (j + .6) / 6.2), z) for j, b in enumerate(arc)] + [polar(b, r * .8, z) for b in arc[::-1]])
        p.loft(rows, "M_Moss")
    for a, z, s in ((-1.0, .3, .15), (-.75, .43, .11), (-1.2, .5, .09)):
        c = polar(a, .47, z)
        p.profile_turn(c, [(-.02, s * .5), (0, s), (s * .35, s * .62), (s * .45, .02)], 8, "M_ToadCap")
    return p


def fern_clump():
    p = Prop("SM_FernClump", ["Fern", "Ivy"], 13)
    count = 13
    for i in range(count):
        a = i * 2.39996
        inner = i >= 9
        reach = p.u(.36, .5) if inner else p.u(.62, .84)
        height = p.u(.56, .66) if inner else p.u(.3, .46)
        d, side = polar(a), polar(a + pi / 2)
        lean = p.u(-.12, .12)
        def at(t):
            return d * (.05 + reach * t) + side * lean * t * t + Vector((0, 0, -.1 + (height + .1) * sin(min(1, t * 1.25) * pi / 2) - .75 * reach * max(0, t - .5) ** 1.6))
        steps = 11
        mat = "Fern" if inner or i % 3 else "Ivy"
        centre = (0, 0, -.7)
        for k in range(steps):
            t0, t1 = k / steps, (k + 1) / steps
            a0, a1 = at(t0), at(t1)
            w = .012 * (1 - t0)
            v = [self_v for self_v in (a0 - side * w, a0 + side * w, a1)]
            verts = [p.bm.verts.new(q) for q in v]
            p._leafy([p.bm.faces.new(verts)], mat, centre)
            if k == 0:
                continue
            size = .31 * reach / .7 * sin(pi * (.14 + .82 * t0)) ** .8
            for s in (-1, 1):
                along = side * s + d * .55 + Vector((0, 0, -.3))
                p.tuft(a0, along, d, size, .105 * reach / .7, mat, centre)
        p.tuft(at(.96), at(1) - at(.9), side, .1, .05, mat, centre)
    return p


def berry_bush():
    p = Prop("SM_BerryBush", ["Pine", "Ivy", "Fern", "BarkLight", "Berry"], 14)
    masses = [((0, .05, .66), (.62, .58, .52)), ((.52, -.2, .45), (.48, .46, .42)), ((-.55, .12, .48), (.46, .5, .42)), ((-.12, -.48, .4), (.5, .4, .38)), ((.2, .5, .42), (.46, .4, .38))]
    for i, (c, r) in enumerate(masses):
        # A dark heart, so that nobody looks through the bush
        p.rock(c, [v * .66 for v in r], "Pine", count=14)
        p.crown(c, r, 100 if i == 0 else 72, ("Pine", "Ivy", "Ivy", "Fern"), .23, .16, droop=.15, low=-.55)
        for k in range(8 if i == 0 else 5):
            a, z = p.u(0, TAU), p.u(-.1, .75)
            flat = math.sqrt(1 - z * z)
            q = Vector(c) + Vector((cos(a) * flat * r[0], sin(a) * flat * r[1], z * r[2])) * 1.05
            for j in range(3):
                p.jewel(q + Vector((p.u(-.06, .06), p.u(-.06, .06), p.u(-.07, .03))), (.042,) * 3, "M_Berry", sides=4)
    for k in range(5):
        a = TAU * k / 5 + .4
        p.bark([polar(a, .12, -.15), polar(a, .3, .2), polar(a, .45, .5)], [.05, .04, .02], "BarkLight", sides=5, seed=k)
    return p


def toadstool_ring():
    p = Prop("SM_ToadstoolRing", ["ToadCap", "ToadStem"], 15)
    for a, d, h, s in ((.2, .3, .68, .235), (1.35, .36, .4, .165), (2.3, .33, .25, .12), (3.0, .4, .5, .185), (3.9, .37, .2, .1), (4.6, .38, .34, .15), (5.5, .4, .16, .085)):
        foot = polar(a, d, -.12)
        lean = polar(a, h * .16)
        neck = foot + lean + Vector((0, 0, .12 + h * .8))
        p.tube([foot, foot + lean * .3 + Vector((0, 0, (h + .12) * .4)), neck], [s * .34, s * .22, s * .18], 6, "M_ToadStem")
        tilt = (-sin(a) * .16, cos(a) * .16, 0)
        p.profile_turn(neck, [(-s * .12, s * .9), (0, s), (s * .34, s * .86), (s * .66, s * .5), (s * .8, s * .08)], 9, "M_ToadCap", rot=tilt)
        p.profile_turn(neck, [(-s * .2, s * .26), (-s * .13, s * .84)], 9, "M_ToadStem", rot=tilt)
        if s > .11:
            turn = Euler(tilt).to_matrix()
            for k in range(6):
                b, q = k * 2.4, (.3 if k < 2 else .72)
                dot = Vector((cos(b) * s * q, sin(b) * s * q, s * (.76 if k < 2 else .5)))
                p.jewel(neck + turn @ dot, (s * .13, s * .13, s * .07), "M_ToadStem", sides=5)
    return p


def ruin_wall():
    p = Prop("SM_RuinWall", ["Ashlar", "AshlarLight", "AshlarDark", "Moss", "Ivy", "IvyLight"], 16)

    def top(x):
        if x < -.75:
            return 3.4 - .5 * (x > -1.5) - .25 * (x < -2.6)
        return max(.5, 2.75 - .78 * (math.floor((x + .75) / .62)) * .62) if x < 2.4 else .55

    window = (-.55, .62, 1.15, 2.5)
    tops = course_wall(p, top, ("Ashlar", "Ashlar", "AshlarLight", "AshlarDark"), course=.5, block=1.08, gaps=(window,), depth=.6)
    # Plinth and sill stand out from the wall
    for x, w in ((-2.25, 1.5), (-.72, 1.5), (.8, 1.48), (2.25, 1.35)):
        p.stone((x, 0, .02), (w, .9, .4), "AshlarDark", wear=.04, bevel=.06)
    p.stone((.04, 0, 1.12), (1.42, .8, .17), "AshlarLight", bevel=.04)
    # What is left of the pointed window: one jamb and the springing of its arch
    for k in range(4):
        a = .1 + k * .3
        p.stone((-.62 + .98 * (1 - cos(a)), 0, 2.02 + sin(a) * 1.0), (.26, .72, .36), "AshlarLight", rot=(0, a, 0), wear=.06, bevel=.04)
    p.stone((-.6, 0, 1.6), (.22, .72, .8), "AshlarLight", bevel=.04)
    p.stone((.7, 0, 1.55), (.3, .72, .66), "AshlarLight", bevel=.04, wear=.09)
    # A buttress carries the end that still stands
    p.stone((-2.62, 0, .85), (.62, .92, 1.5), "Ashlar", bevel=.06)
    p.stone((-2.62, 0, 1.86), (.54, .8, .56), "AshlarLight", taper=(1, .72), bevel=.06)
    for i, (x, y, z, w, d) in enumerate(tops):
        if i % 2 == 0:
            p.cushion((x, y, z - .03), (w * .9, d * .98, .12), "Moss", rot=(0, 0, p.u(-.1, .1)))
    p.ivy([(-1.35, -.32, 2.75), (-1.9, -.32, 2.3), (-1.55, -.32, 1.7)], (.75, .95), 17, (0, -1, 0))
    p.ivy([(-1.6, .32, 2.8)], (.6, 1.), 14, (0, 1, 0))
    return p


def column_drum(p, x, z, r, h, mat, rot, sides=22, broken=False):
    """One fluted drum, upright in its own frame."""
    rings = []
    for lz, f in ((0, .95), (.035, 1), (h - .035, 1), (h, .95)):
        ring = []
        for k in range(sides):
            a = TAU * k / sides
            q = r * f * (1 if k % 2 else .9)
            up = lz + (h * (.42 * cos(a - .7) + p.u(-.18, .12)) if broken and lz > h / 2 else 0)
            ring.append((cos(a) * q, sin(a) * q, up))
        rings.append(p._xform_pts(ring, (x[0], x[1], z), rot))
    p.loft(rings, "M_" + mat)


def broken_column(name, slots, seed, stone, light, dark, cover, r=.43, height=3.2):
    p = Prop(name, slots, seed)
    p.stone((0, 0, .02), (1.3, 1.3, .4), dark, bevel=.06, wear=.05)
    p.stone((0, 0, .3), (1.1, 1.1, .2), stone, bevel=.05, wear=.04)
    p.profile_turn((0, 0, .39), [(0, r * 1.12), (.06, r * 1.26), (.15, r * 1.24), (.2, r * 1.06)], 14, "M_" + light)
    z, i = .58, 0
    drums = (.86, .74)
    for h in drums:
        column_drum(p, (p.u(-.03, .03), p.u(-.03, .03)), z, r * (1 - .03 * i), h, (stone, light)[i % 2], (0, 0, p.u(0, .4)))
        z += h
        i += 1
    column_drum(p, (.05, -.03), z, r * .93, .72, stone, (.03, -.04, .3), broken=True)
    if cover:
        p.cushion((.38, .36, .37), (.5, .45, .14), cover)
        p.cushion((-.1, -.12, z + .45), (.62, .58, .14), cover, rot=(.32, .4, 0))
    return p, z


def ruin_column_broken():
    p, z = broken_column("SM_RuinColumnBroken", ["Ashlar", "AshlarLight", "AshlarDark", "Moss", "Ivy", "IvyLight"], 17, "Ashlar", "AshlarLight", "AshlarDark", "Moss")
    for k in range(34):
        t = k / 33
        a = 2.4 + t * 3.4
        q = polar(a + p.u(-.22, .22), .45, .45 + 2.05 * t + p.u(-.12, .12))
        out = polar(a)
        p.leaf(q, Vector((0, 0, -1)) + polar(a + pi / 2, p.u(-.8, .8)) + out * .3, polar(a + pi / 2), p.u(.17, .26), p.u(.14, .2), "Ivy" if k % 3 else "IvyLight", q - out)
    return p


def ruin_column_fallen():
    p = Prop("SM_RuinColumnFallen", ["Ashlar", "AshlarLight", "AshlarDark", "Moss"], 18)
    r = .43
    # It fell away from +X, broke at the joints, and every piece rolled a little
    x = -2.45
    for i, (h, y, yaw, dip) in enumerate(((1.35, .05, .05, .0), (1.2, -.1, -.1, .03), (.95, .17, .17, -.04))):
        rot = (0, pi / 2 + dip, yaw)
        column_drum(p, (x, y), r * .74 + .02, r * (1 - .02 * i), h, ("Ashlar", "AshlarLight", "Ashlar")[i], rot, broken=i == 0)
        x += h + (.06, .16, .2)[i]
        p.saddle([Vector((x - h * f, y + .04, r * .74)) for f in (.9, .7, .5, .3)], [r] * 4, "Moss", lift=.045, half=.75, steps=4)
    # The capital rolled furthest
    p.stone((2.05, .1, .36), (.36, .98, .98), "AshlarLight", rot=(.5, .12, .14), bevel=.06, wear=.07)
    p.profile_turn((1.62, .12, .37), [(0, r * .92), (.12, r * 1.02), (.26, r * 1.2)], 12, "M_Ashlar", rot=(0, pi / 2 + .12, .14))
    for x, y, s in ((-.95, -.56, .17), (.45, .6, .2), (1.2, -.5, .13), (2.4, -.48, .15)):
        p.rock((x, y, s * .4), (s, s * .8, s * .7), "AshlarDark", "Moss", count=11)
    return p


def standing_stone():
    p = Prop("SM_StandingStone", ["Cliff", "HighlandsCrag", "AshlarLight", "Moss"], 19)
    sides = [(-1, -.62), (-.45, -1), (.5, -.95), (1, -.4), (.92, .5), (.35, 1), (-.6, .92), (-1.02, .35)]
    rings = []
    for z, w, d, x, lean in ((-.2, .6, .4, 0, 0), (.35, .62, .41, .01, 0), (1.15, .56, .37, .05, 0), (2.0, .55, .34, .1, 0), (2.75, .46, .29, .17, .05), (3.18, .33, .22, .24, .16), (3.36, .14, .1, .3, .2)):
        rings.append([(x + px * w * p.u(.95, 1.05), py * d * p.u(.95, 1.05), z + px * lean * w * 1.2) for px, py in sides])
    p.loft(rings, "M_HighlandsCrag", mat_top="M_Moss", top_thresh=.5)
    # The old carving: ring and stem, cut on both faces
    for s in (-1, 1):
        c = Vector((.1, s * .335, 2.12))
        p.tube([c + Vector((cos(a) * .27, 0, sin(a) * .27)) for a in (TAU * k / 14 for k in range(14))], [.045] * 14, 4, "M_AshlarLight", loop=True)
        p.tube([c + Vector((cos(a) * .12, 0, sin(a) * .12)) for a in (TAU * k / 8 for k in range(8))], [.035] * 8, 4, "M_AshlarLight", loop=True)
        for x0, z0, x1, z1 in ((0, -.27, -.04, -1.12), (-.02, -.55, .2, -.36), (-.03, -.78, -.24, -.58)):
            p.tube([c + Vector((x0, 0, z0)), c + Vector((x1, s * .035, z1))], [.04, .035], 4, "M_AshlarLight")
    for a, s in ((.4, .3), (2.2, .24), (3.6, .34), (5.2, .22)):
        q = polar(a, .56)
        p.rock((q.x, q.y * .75, .04), (s, s * .8, s * .75), "Cliff", "Moss", count=12)
    p.cushion((-.3, -.38, .06), (.8, .45, .2), "Moss")
    return p


def camp_tent():
    p = Prop("SM_CampTent", ["Canvas", "CanvasDark", "BarkLight", "CutWood", "Bronze"], 20)
    back, front, ridge, wide = -1.45, 1.3, 2.0, 1.12
    n = 8

    def sheet(s, x0, x1, mat, lift=0., t0=0., t1=1.):
        """One side of the roof, 4 cm thick, sagging between ridge and pegs."""
        rows = []
        for i in range(n + 1):
            x = x0 + (x1 - x0) * i / n
            f = (x - back) / (front - back)
            peak = ridge - .16 * sin(pi * min(1, max(0, f))) - .22 * (1 - f)
            row = []
            for k in range(6):
                t = t0 + (t1 - t0) * k / 5
                sag = .13 * sin(pi * t) * (1 + .3 * sin(5 * f + k))
                hem = .05 * sin(f * pi * 4) * t
                row.append(Vector((x + .06 * t * (1 if f > .5 else -1), s * (wide * t ** .92 + .0) * (1 - .1 * (1 - f)), peak * (1 - t) + .03 * t - sag * .7 + hem + lift)))
            under = [q + Vector((0, -s * .03, -.04)) for q in row]
            rows.append(row + under[::-1])
        p.loft(rows, "M_" + mat)

    for s in (-1, 1):
        sheet(s, back, front, "Canvas")
        sheet(s, -.62, -.2, "CanvasDark", lift=.02)
        sheet(s, front - .16, front + .05, "CanvasDark", lift=.022)
    p.tube([(back - .1, 0, ridge - .2), (0, 0, ridge - .14), (front + .32, 0, ridge + .02)], [.05, .055, .05], 6, "M_BarkLight")
    for x, z in ((front + .1, ridge), (back, ridge - .2)):
        for s in (-1, 1):
            p.tube([(x + .02 * s, s * wide * .98, -.15), (x, -s * .1, z + .2)], [.055, .04], 6, "M_BarkLight")
    # The back is laced shut
    p.loft([[(back - .02 - d, -wide * .86, .0), (back - .02 - d, wide * .86, .0), (back - .05 - d, .03, ridge - .3), (back - .05 - d, -.03, ridge - .3)] for d in (0, .04)], "M_Canvas")
    for s in (-1, 1):
        for x in (back + .1, front - .05):
            peg = Vector((x + (.24 if x > 0 else -.12), s * 1.62, 0))
            p.tube([(x, s * wide * .97, .1), peg + Vector((0, 0, .1))], [.014, .014], 4, "M_CutWood")
            p.prism(peg + Vector((0, s * .02, .03)), .03, .035, .32, 5, "M_BarkLight", rot=(-s * .35, 0, 0), bevel=0)
    # Bedroll, blanket and a chest somebody left behind
    p.stone((-.15, -.42, .06), (1.9, .62, .12), "CanvasDark", bevel=.04, wear=.02)
    p.tube([(-1.02, -.74, .2), (-1.02, -.1, .2)], [.15, .15], 9, "M_Canvas")
    p.stone((-.75, .5, .2), (.62, .42, .42), "BarkLight", rot=(0, 0, .2), bevel=.04)
    p.stone((-.75, .5, .2), (.1, .46, .46), "Bronze", rot=(0, 0, .2), bevel=.02)
    return p


def camp_fire():
    p = Prop("SM_CampFire", ["Cliff", "HighlandsCrag", "Char", "BarkLight", "LanternGlow"], 21)
    for k in range(10):
        a = TAU * k / 10 + p.u(-.1, .1)
        s = p.u(.15, .21)
        q = polar(a, .64, .07)
        p.rock(q, (s, s * .85, s * .9), "Cliff" if k % 3 else "HighlandsCrag", count=12)
    p.profile_turn((0, 0, -.12), [(0, .55), (.14, .52), (.19, .25), (.2, .04)], 11, "M_Char")
    for k in range(6):
        a = TAU * k / 6 + p.u(-.15, .15)
        foot, tip = polar(a, .48, .1), polar(a + pi + .5, .09, .43 + .05 * (k % 2))
        mid = foot.lerp(tip, .55)
        p.bark([foot, mid], [.075, .07], "BarkLight", sides=6, seed=k)
        p.bark([mid, tip], [.072, .045], "Char", sides=6, seed=k)
    for k in range(9):
        a = k * 2.4
        p.rock(polar(a, .06 + .03 * k, .12), (.07, .06, .05), "LanternGlow", count=8)
    for a, r, h in ((.5, .07, .4), (2.6, .1, .32), (4.4, .09, .26)):
        b = polar(a, r, .1)
        p.loft([[b + polar(a + TAU * j / 5, w, z) + polar(a, bend) for j in range(5)] for z, w, bend in ((0, .05, 0), (h * .35, .085, .01), (h * .7, .045, .04), (h, .004, .02))], "M_LanternGlow")
    return p


# ------------------------------------------------------------------ stage 2, Frostbound Mire

def ice_shards():
    p = Prop("SM_IceShards", ["FrostIce", "FrostGlow", "FrostSnow", "FrostStone"], 31)
    # One great shard leads, the others lean away from it like a hand
    p.crystal((0, .05, -.15), (.1, .05, 1), 2.4, .4, 6, "M_FrostIce", seed=3, mid_ratio=.76)
    for k, (a, d, lean, h, r) in enumerate(((.3, .42, .38, 1.75, .28), (1.5, .4, .5, 1.3, .24), (2.7, .46, .42, 1.55, .27), (3.9, .44, .62, 1.05, .2),
                                            (4.9, .5, .45, 1.4, .24), (.95, .75, .85, .8, .16), (3.3, .8, .9, .72, .15), (5.5, .8, .8, .85, .17))):
        q = polar(a, d, -.15)
        p.crystal(q, (cos(a) * lean, sin(a) * lean, 1), h, r, 5 + k % 2, "M_FrostIce", seed=k + 9, mid_ratio=p.u(.64, .8))
    for a, d, h in ((2.1, .62, .55), (4.4, .68, .5), (.0, .74, .45)):
        p.crystal(polar(a, d, -.05), (cos(a) * .7, sin(a) * .7, 1), h, .085, 5, "M_FrostGlow", seed=int(h * 100))
    for k in range(5):
        a = TAU * k / 5 + .5
        p.rock(polar(a, .92, .02), (.3, .24, .17), "FrostStone", "FrostSnow", count=11, threshold=.55)
    p.cushion((0, 0, .02), (2.1, 1.95, .24), "FrostSnow", sides=11)
    return p


def snow_bush():
    p = Prop("SM_SnowBush", ["FrostPine", "FrostSnow", "FrostBark"], 32)
    for i, (c, r) in enumerate((((0, 0, .4), (.52, .5, .4)), ((.42, -.18, .28), (.36, .36, .28)), ((-.4, .2, .28), (.38, .38, .27)), ((.05, .45, .25), (.36, .3, .25)))):
        p.rock(c, [v * .74 for v in r], "FrostPine", count=13)
        p.crown(c, r, 58 if i == 0 else 40, ("FrostPine",), .24, .13, low=-.5)
        p.cushion((c[0] * .95, c[1] * .95, c[2] + r[2] * .52), (r[0] * 1.45, r[1] * 1.4, r[2] * .66), "FrostSnow", sides=9, droop=.45)
    for a, h in ((.7, .92), (2.6, .82), (4.3, .88), (5.4, .7)):
        # Dead twigs reach through the snow
        q = polar(a, .3, .3)
        tip = polar(a + .2, .55, h)
        p.tube([q, q.lerp(tip, .6) + Vector((0, 0, .06)), tip], [.026, .018, .006], 4, "M_FrostBark")
        p.tube([q.lerp(tip, .6), polar(a - .35, .6, h - .08)], [.014, .005], 4, "M_FrostBark")
    p.cushion((0, 0, -.05), (1.5, 1.4, .16), "FrostSnow", sides=10)
    return p


def icicles(p, spots, mat="FrostIce"):
    """Hanging points: (place, length, radius)."""
    for q, h, r in spots:
        q = Vector(q)
        p.loft([[q + polar(TAU * k / 5 + h, r * f, -h * t) for k in range(5)] for t, f in ((0, 1), (.35, .72), (1, .05))], "M_" + mat)


def snow_log():
    p = Prop("SM_SnowLog", ["FrostBark", "CutWood", "FrostSnow", "FrostIce"], 33)
    spine, radii = lying_trunk(p, "FrostBark", "CutWood", "FrostSnow", 4.1, lift=.16)
    icicles(p, [((x, -.34 - .04 * (i % 2), .36), .2 + .07 * (i % 3), .035) for i, x in enumerate((-1.9, -1.72, -1.5, -.4, -.22, .8, .95, 1.2))])
    for x, y, w in ((-1.6, .42, 1.5), (.9, .44, 1.7), (-.3, -.46, 1.3)):
        p.cushion((x, y, -.06), (w, .55, .24), "FrostSnow", sides=9)
    return p


def stone_cairn():
    p = Prop("SM_StoneCairn", ["FrostStone", "FrostSnow", "FrostBark", "CanvasDark"], 34)
    z = -.18
    for i, (w, h) in enumerate(((.68, .5), (.57, .36), (.48, .38), (.37, .28), (.31, .32), (.2, .25))):
        o = polar(i * 2.3, .05 * (i > 0))
        p.rock((o.x, o.y, z + h * .5), (w, w * p.u(.8, .95), h * .62), "FrostStone", "FrostSnow", count=26, rot=(p.u(-.07, .07), p.u(-.07, .07), p.u(0, TAU)), threshold=.8)
        z += h * .9
    for k in range(6):
        a = TAU * k / 6 + p.u(-.2, .2)
        s = p.u(.13, .22)
        p.rock(polar(a, .62, .02), (s, s * .85, s * .75), "FrostStone", "FrostSnow", count=11)
    # A stick with strips of cloth: somebody passed here
    foot, tip = Vector((.3, .05, .0)), Vector((.5, .16, 1.86))
    p.tube([foot, foot.lerp(tip, .5) + Vector((.02, 0, 0)), tip], [.035, .03, .022], 5, "M_FrostBark")
    for k, (t, reach) in enumerate(((.97, .5), (.9, .38), (.82, .44))):
        q = foot.lerp(tip, t)
        rows = [[q + Vector((reach * f, .07 * sin(f * 5 + k), -.16 * f * f - s * .1 + .02 * sin(f * 7))) + Vector((0, d, 0)) for s, d in ((0, 0), (1, 0), (1, .015), (0, .015))] for f in (0, .3, .6, 1)]
        p.loft(rows, "M_CanvasDark")
    return p


def frozen_boat():
    p = Prop("SM_FrozenBoat", ["BarkLight", "FrostBark", "FrostSnow", "FrostIce", "CanvasDark"], 35)
    roll, pitch = Euler((.24, 0, 0)).to_matrix(), Euler((0, -.075, 0)).to_matrix()

    def place(v):
        return pitch @ (roll @ Vector(v)) + Vector((0, 0, .1))

    def hull(t, u):
        """t from stern -1 to bow 1, u from keel 0 to gunwale 1."""
        beam = .98 * (1 - abs(t) ** 2.6 * (1. if t > 0 else .45)) + .02
        keel = -.12 + .75 * max(0, t - .55) ** 1.5 * 2.2
        rail = .86 + .5 * max(0, t) ** 2.2 + .16 * t * t
        y = beam * sin(u * pi / 2) ** .8
        return Vector((t * 2.85 + .16 * max(0, t) * u, y, keel + (rail - keel) * u ** 1.35))

    strakes = 5
    for s in (-1, 1):
        for k in range(strakes):
            u0, u1 = k / strakes, (k + 1.12) / strakes
            # Two boards are stove in on the high side, one has sprung on the other
            spans = [(-1, 1)]
            if s > 0 and k in (2, 3):
                spans = [(-1, -.28 + .12 * (k == 3)), (.3 + .1 * (k == 2), 1)]
            if s < 0 and k == 4:
                spans = [(-1, .12), (.5, 1)]
            for a, b in spans:
                n = max(3, int((b - a) * 6))
                rows = []
                for i in range(n + 1):
                    t = a + (b - a) * i / n
                    lo, hi = hull(t, u0), hull(t, min(u1, 1.02))
                    out = Vector((0, .035 + .012 * k, 0))
                    q = [lo + out, hi + out * 1.4, hi, lo]
                    rows.append([place((v.x, v.y * s, v.z)) for v in q])
                p.loft(rows, "M_BarkLight" if (k + (s > 0)) % 3 else "M_FrostBark")
    # Keel, stem and stern post
    keel = [place(hull(t, 0) + Vector((0, 0, -.03))) for t in (-1, -.5, 0, .5, .75, .95)] + [place((3.02, 0, 1.0)), place((2.94, 0, 1.66)), place((2.72, 0, 1.78))]
    p.tube(keel, [.07, .08, .08, .08, .085, .09, .09, .08, .05], 5, "M_FrostBark")
    p.tube([place((-2.86, 0, -.1)), place((-2.93, 0, 1.16))], [.08, .07], 5, "M_FrostBark")
    for i, t in enumerate((-.78, -.52, -.26, 0, .26, .52, .74)):
        for s in (-1, 1):
            top = 1.12 if not (i in (2, 3) and s > 0) else .85
            path = [hull(t, u) for u in (.02, .35, .7, 1)]
            path[-1].z *= top
            p.tube([place((v.x, (v.y - .05) * s, v.z + .02)) for v in path], [.05, .05, .045, .04], 4, "M_FrostBark")
    for t in (-.42, .34):
        w = hull(t, .72)
        p.box(place((w.x, 0, w.z)), (.3, w.y * 2 - .04, .055), "M_BarkLight", rot=(.24, -.075, 0), bevel=.01)
    # A snapped mast with a rag of sail
    p.bark([place((.35, 0, .0)), place((.42, .02, .8)), place((.52, .05, 1.42))], [.09, .085, .07], "BarkLight", sides=7)
    for k in range(4):
        q = place((.52, .05, 1.38)) + polar(k * 1.7, .035)
        p.hull([q + polar(b, .03) for b in (0, 2, 4)] + [q + Vector((.02, 0, p.u(.12, .34)))], "BarkLight")
    # Snow drifted in, the mire froze round the hull
    p.cushion(place((-1.4, -.06, .3)), (1.9, 1.15, .32), "FrostSnow", sides=10, rot=(.2, 0, 0))
    p.cushion(place((1.55, 0, .52)), (1.3, .9, .28), "FrostSnow", sides=9)
    for x, y, w in ((-1.5, .95, 1.9), (.7, 1.0, 1.8), (-.6, -.95, 2.1), (1.9, -.6, 1.4)):
        p.cushion((x, y, -.07), (w, .62, .3), "FrostSnow", sides=9)
    icicles(p, [(place((x, -hull(x / 2.85, 1).y - .06, hull(x / 2.85, 1).z - .1)), .16 + .06 * (i % 3), .03) for i, x in enumerate((-2.2, -1.9, -1.1, -.8, 1.7, 1.95))])
    for a, d, s in ((.35, 2.4, .5), (2.75, 2.5, .55), (3.6, 2.5, .5), (5.6, 1.7, .42), (1.5, .95, .5), (4.6, 1.02, .45)):
        q = polar(a, d, -.08)
        p.rock((q.x, q.y * .9, q.z), (s, s * .7, .2), "FrostIce", count=10, rot=(p.u(-.25, .25), p.u(-.25, .25), a))
    return p


def frost_wall():
    p = Prop("SM_FrostWall", ["FrostStone", "MireTrim", "FrostSnow", "FrostIce"], 36)

    def top(x):
        # High at one end, breached in the middle, low again behind it
        if x < -1.0:
            return 3.2 - (.62 if -1.85 < x < -1.3 else 0)
        return .85 if x < .75 else 2.25 - .7 * (x > 2.2)

    tops = course_wall(p, top, ("FrostStone", "MireTrim"), course=.62, block=1.35, depth=.74, wear=.06, bevel=.05, skew=.014)
    for i, (x, y, z, w, d) in enumerate(tops):
        p.cushion((x, y, z - .02), (w * .97, d * 1.02, p.u(.15, .24)), "FrostSnow", sides=9, droop=.4)
    # Fallen blocks still in the breach
    p.stone((-.2, -.18, 1.0), (.85, .6, .5), "FrostStone", rot=(.3, .35, .4), wear=.09, bevel=.07)
    p.stone((.35, .22, .18), (.7, .55, .5), "MireTrim", rot=(-.3, .2, .9), wear=.09, bevel=.07)
    p.rock((.1, -.42, .08), (.3, .22, .22), "FrostStone", "FrostSnow")
    # Meltwater froze as it ran down the face
    for s in (-1, 1):
        for i, (x, h) in enumerate(((-2.8, 1.1), (-2.64, 2.0), (-2.5, 1.4), (-2.34, 2.3), (-2.18, .9), (-2.02, .6), (1.12, .6), (1.27, 1.1), (1.42, 1.5), (1.58, .8), (1.74, .5))):
            top_z = 2.95 if x < 0 else 2.12
            if s > 0 and i % 3:
                continue
            q = Vector((x, s * .36, top_z))
            p.loft([[q + Vector((cos(b) * r * 1.2, sin(b) * r * .8 + s * .02, -h * t)) for b in (TAU * k / 6 for k in range(5))] for t, r in ((0, .13), (.3, .1), (.75, .055), (1, .008))], "M_FrostIce")
    for x, w in ((-2.1, 1.9), (1.8, 2.2), (0, 1.4)):
        p.cushion((x, -.42, -.08), (w, .5, .3), "FrostSnow", sides=9)
        p.cushion((x + .2, .42, -.08), (w, .45, .26), "FrostSnow", sides=9)
    return p


# ------------------------------------------------------------------ stage 3, Moonlit Cliffs

def moon_crystals():
    p = Prop("SM_MoonCrystals", ["MoonGem", "MoonGlow", "MoonSlate"], 41)
    p.crystal((-.05, 0, -.18), (-.12, .06, 1), 2.8, .36, 7, "M_MoonGem", seed=5, mid_ratio=.82, asym=.2)
    for k, (a, d, lean, h, r) in enumerate(((.2, .4, .3, 1.95, .27), (1.4, .42, .55, 1.2, .2), (2.6, .5, .5, 1.5, .24), (3.8, .42, .4, 1.7, .22), (5.0, .5, .65, 1.1, .2), (5.7, .8, .9, .7, .13), (2.0, .82, .95, .75, .14))):
        p.crystal(polar(a, d, -.16), (cos(a) * lean, sin(a) * lean, 1), h, r, 6, "M_MoonGem", seed=k + 21, mid_ratio=p.u(.7, .86))
    for a, d, h in ((.8, .5, .85), (3.2, .62, .7), (4.4, .56, .95), (5.4, .55, .5)):
        p.crystal(polar(a, d, -.05), (cos(a) * .6, sin(a) * .6, 1), h, .075, 5, "M_MoonGlow", seed=int(h * 100))
    for k in range(7):
        a = TAU * k / 7 + p.u(-.2, .2)
        s = p.u(.22, .36)
        p.rock(polar(a, .86, .0), (s, s * .8, s * .75), "MoonSlate", count=12)
    return p


def bare_tree(p, wood, trunk, boughs, forks=3, sides=9):
    """trunk: (x, y, z, r) rows. boughs: (joint, direction, reach, end height). Returns the tips."""
    spine = [Vector(r[:3]) for r in trunk]
    p.bark(spine, [r[3] for r in trunk], wood, sides=sides, ridge=.1, seed=2.2)
    foot = trunk[0][3]
    for k in range(6):
        a = TAU * k / 6 + p.u(-.25, .25)
        reach = foot + p.u(.35, .7)
        p.bark([polar(a, foot * .6, .42), polar(a, foot * 1.15, .14), polar(a + p.u(-.2, .2), reach, -.16)], [foot * .42, foot * .32, .05], wood, sides=5, seed=k)
    tips = []
    for j, a, reach, high in boughs:
        base, r = spine[j], trunk[j][3]
        d, side = polar(a), polar(a + pi / 2)
        bend = p.u(-.25, .25) * reach
        path = []
        for t in (0, .22, .48, .75, 1):
            sag = -.16 * reach * sin(pi * t)
            path.append(base + d * reach * t + side * bend * sin(pi * t) + Vector((0, 0, (high - base.z) * t ** 1.25 + sag)))
        p.bark(path, [r * f for f in (.72, .55, .42, .27, .08)], wood, sides=6, seed=j)
        tips.append(path[-1])
        for k in range(forks):
            t = 2 + k % 2
            q = path[t].lerp(path[t + 1], p.u(0, .6))
            b = a + (1 if k % 2 else -1) * p.u(.55, 1.15)
            long = reach * p.u(.3, .48)
            tip = q + polar(b, long, long * p.u(.25, .75))
            mid = q.lerp(tip, .5) + Vector((0, 0, -.07 * long)) + side * p.u(-.05, .05)
            p.bark([q, mid, tip], [r * .25, r * .17, .012], wood, sides=4, seed=k)
            tips.append(tip)
    return tips


def pale_tree():
    p = Prop("SM_PaleTree", ["PaleBark", "Blossom", "BlossomLight"], 42)
    trunk = [(0, 0, -.18, .42), (.02, 0, .3, .33), (.12, -.05, 1.0, .27), (.02, .06, 1.8, .24), (-.2, .1, 2.6, .215), (-.18, -.02, 3.4, .18), (.08, -.1, 4.15, .145), (.22, 0, 4.9, .11), (.1, .1, 5.6, .075), (.06, .06, 6.25, .035)]
    boughs = [(3, .4, 1.95, 3.7), (4, 2.6, 2.15, 4.2), (4, 4.6, 1.9, 4.0), (5, 1.4, 1.8, 4.9), (5, 5.7, 2.0, 4.8), (6, 3.5, 1.6, 5.4), (7, .5, 1.3, 6.0), (8, 2.4, .95, 6.45)]
    tips = bare_tree(p, "PaleBark", trunk, boughs, forks=2)
    for i, tip in enumerate(tips + [Vector((.06, .06, 6.35))]):
        r = p.u(.36, .52) * (1.15 if i % 3 == 0 else .9)
        p.crown(tip + Vector((0, 0, .06)), (r * 1.25, r * 1.25, r * .72), 66 if i % 3 == 0 else 50, ("Blossom", "Blossom", "BlossomLight"), .27, .19, droop=.1, low=-.75, shape="tuft")
    return p


def moon_lily():
    p = Prop("SM_MoonLily", ["LilyLeaf", "BlossomLight", "Blossom", "MoonGlow"], 43)
    for k in range(9):
        a = k * 2.4
        d, side = polar(a), polar(a + pi / 2)
        reach = p.u(.32, .5)
        # Broad leaves that arch to the ground
        rows = [d * reach * t + Vector((0, 0, -.08 + .3 * sin(pi * min(1, t * .95 + .06)))) for t in (0, .35, .7, 1)]
        w = (.025, .085, .07, .0)
        verts = [[p.bm.verts.new(q - side * h), p.bm.verts.new(q + Vector((0, 0, -.025))), p.bm.verts.new(q + side * h)] for q, h in zip(rows[:3], w)]
        end = p.bm.verts.new(rows[3])
        faces = [p.bm.faces.new((A[i], A[i + 1], B[i + 1], B[i])) for A, B in zip(verts, verts[1:]) for i in (0, 1)]
        faces += [p.bm.faces.new((verts[-1][i], verts[-1][i + 1], end)) for i in (0, 1)]
        p._leafy(faces, "LilyLeaf", (0, 0, -.5))
    for a, d, h, s in ((.4, .16, .43, .21), (2.5, .22, .34, .17), (4.5, .2, .27, .15)):
        foot, head = polar(a, d * .3, -.08), polar(a, d, h)
        p.tube([foot, foot.lerp(head, .6) + polar(a, -.02), head], [.018, .015, .02], 4, "M_LilyLeaf")
        for ring, n, lift, size in ((0, 6, .35, 1.), (1, 5, 1.1, .72)):
            for k in range(n):
                b = TAU * (k + ring * .5) / n
                along = polar(b, 1, lift)
                p.leaf(head, along, polar(b + pi / 2), s * size, s * .62 * size, "BlossomLight" if ring else "Blossom", head - Vector((0, 0, .3)), fold=.16)
        p.jewel(head + Vector((0, 0, s * .3)), (s * .2, s * .2, s * .34), "M_MoonGlow", sides=5)
    return p


def moon_wall():
    p = Prop("SM_MoonWall", ["MoonSlate", "MoonBridge", "MoonTrim", "MoonGlow"], 44)
    centre, r = Vector((-1.15, 0, 1.72)), .78

    def top(x):
        if x < .1:
            return 3.2 - .55 * (x < -2.35)
        return 2.7 - 1.0 * (x > .75) - .6 * (x > 1.65)

    gaps = []
    for k in range(6):
        z0, z1 = centre.z - r + 2 * r * k / 6, centre.z - r + 2 * r * (k + 1) / 6
        half = math.sqrt(max(.02, r * r - ((z0 + z1) / 2 - centre.z) ** 2))
        gaps.append((centre.x - half - .08, centre.x + half + .08, z0, z1))
    tops = course_wall(p, top, ("MoonSlate", "MoonSlate", "MoonBridge"), course=.45, block=1.3, depth=.56, gaps=gaps, wear=.035, bevel=.03)
    # The moon window: a ring of cut stones, two of them gone
    n = 16
    for k in range(n):
        if k in (2, 3):
            continue
        a0, a1 = TAU * k / n + .012, TAU * (k + 1) / n - .012
        rows = []
        for a in (a0, (a0 + a1) / 2, a1):
            rows.append([centre + Vector((cos(a) * q, y, sin(a) * q)) for q, y in ((r - .04, -.36), (r + .2, -.36), (r + .2, .36), (r - .04, .36))])
        p.loft(rows, "M_MoonTrim" if k % 4 == 0 else "M_MoonBridge")
    # A band along the wall and the plinth under it
    for x, w in ((-2.2, 1.55), (-.72, 1.38), (.72, 1.45), (2.2, 1.5)):
        p.stone((x, 0, .02), (w, .86, .4), "MoonBridge", bevel=.05, wear=.04)
        for s in (-1, 1):
            p.box((x, s * .435, .12), (w * .55, .02, .045), "M_MoonGlow", bevel=0)
    p.box((1.05, 0, .78), (1.7, .64, .09), "M_MoonTrim", bevel=.02)
    p.box((-2.55, 0, 2.62), (.86, .64, .09), "M_MoonTrim", bevel=.02)
    # Slabs that slid off the low end
    p.stone((2.5, -.1, .78), (.9, .5, .3), "MoonSlate", rot=(.1, .5, .3), wear=.08)
    p.rock((2.2, .4, .05), (.26, .2, .2), "MoonSlate")
    return p


def moon_column_broken():
    p = Prop("SM_MoonColumnBroken", ["MoonSlate", "MoonBridge", "MoonTrim", "MoonGlow"], 45)
    p.stone((0, 0, .02), (1.3, 1.3, .4), "MoonBridge", bevel=.07)
    p.prism((0, 0, .33), .56, .5, .24, 8, "M_MoonSlate", phase=pi / 8, bevel=.04)
    p.prism((0, 0, .5), .46, .46, .11, 8, "M_MoonTrim", phase=pi / 8, bevel=.02)
    p.prism((0, 0, 1.08), .4, .37, 1.06, 8, "M_MoonSlate", phase=pi / 8, bevel=.03)
    p.prism((.0, .0, 1.66), .41, .41, .1, 8, "M_MoonTrim", phase=pi / 8, bevel=.02)
    for k in range(8):
        # Runes, half of them dark by now
        if k % 3 != 1:
            a = TAU * k / 8
            q = polar(a, .362, 1.1)
            p.box(q, (.03, .06, .52 - .12 * (k % 2)), "M_MoonGlow", rot=(0, -.028, a), bevel=0)
    rings = []
    for z, r in ((1.71, .36), (2.2, .35), (2.5, .345)):
        ring = []
        for k in range(8):
            a = TAU * k / 8 + pi / 8
            up = .38 * cos(a - 2.2) + p.u(-.16, .16) if z > 2.4 else 0
            ring.append((cos(a) * r + .03, sin(a) * r, z + up))
        rings.append(ring)
    p.loft(rings, "M_MoonSlate")
    p.crystal((.05, 0, 2.3), (.1, -.1, 1), .55, .1, 5, "M_MoonGlow", seed=4)
    p.stone((.52, -.42, .36), (.42, .34, .36), "MoonSlate", rot=(.5, .3, .8), wear=.1)
    p.rock((-.5, .48, .28), (.16, .14, .14), "MoonBridge")
    return p


# ------------------------------------------------------------------ stage 4, Ashen Caldera

def charred_tree():
    p = Prop("SM_CharredTree", ["Char", "CalderaLava", "CalderaBasalt"], 51)
    trunk = [(0, 0, -.18, .5), (.03, 0, .3, .4), (.15, .06, 1.0, .33), (.3, 0, 1.7, .29), (.22, -.14, 2.4, .25), (.0, -.12, 3.1, .21), (-.2, 0, 3.8, .16), (-.12, .1, 4.5, .12), (.1, .08, 5.2, .08), (.16, .02, 6.0, .02)]
    bare_tree(p, "Char", trunk, [(3, .2, 1.9, 3.5), (4, 2.9, 1.8, 4.1), (4, 4.5, 1.35, 3.6), (5, 1.4, 1.5, 4.7), (6, 5.6, 1.4, 5.3), (7, 3.3, 1.0, 5.6)], forks=3)
    # The fire still sits in the cracks of the trunk
    spine = [Vector(r[:3]) for r in trunk]
    for k, (a, j0, j1) in enumerate(((.4, 0, 4), (2.5, 1, 5), (4.4, 0, 3), (5.5, 3, 6))):
        path, widths = [], []
        for j in range(j0, j1):
            for t in (0, .5):
                q, r = spine[j].lerp(spine[j + 1], t), trunk[j][3] + (trunk[j + 1][3] - trunk[j][3]) * t
                path.append(q + polar(a + .3 * sin(j * 2 + t * 5 + k), r * 1.0))
                widths.append(r * p.u(.1, .2))
        widths[0] = widths[-1] = .008
        p.tube(path, widths, 5, "M_CalderaLava")
    # A split where lightning went in
    for s in (-1, 1):
        q = spine[8] + Vector((0, s * .06, 0))
        p.hull([q + polar(b, .07) for b in (0, 2, 4)] + [q + Vector((-.12, s * .16, p.u(.4, .7)))], "Char")
    for k in range(5):
        a = TAU * k / 5 + .4
        p.rock(polar(a, .8, -.02), (p.u(.16, .28), .18, .15), "CalderaBasalt", count=11)
    return p


def obsidian_shards():
    p = Prop("SM_ObsidianShards", ["CalderaObsidian", "CalderaLava", "CalderaBasalt"], 52)
    # Thin glass blades thrown up in one direction, sharp on both edges
    for k, (x, y, h, w, lean, yaw) in enumerate(((0, 0, 2.55, .46, .34, .2), (.42, .28, 1.75, .36, .5, .7), (-.42, .16, 1.95, .38, .16, -.5), (.2, -.46, 1.45, .32, .55, -.3), (-.5, -.4, 1.15, .3, -.1, .9),
                                                 (.82, -.12, .95, .26, .8, .1), (-.86, .2, .8, .24, -.35, -.2), (.05, .72, .9, .26, .4, 1.3))):
        c, s = cos(yaw), sin(yaw)
        rings = []
        for t, f in ((0, .85), (.3, 1), (.62, .74), (.86, .36), (1, .02)):
            z = -.18 + (h + .18) * t
            o = lean * h * .45 * t ** 1.5
            ring = [(x + o + (c * a - s * b) * w * f, y + (s * a + c * b) * w * f, z + .1 * a * h * .3 * (t > .8))
                    for a, b in ((1, 0), (.25, .38), (-.5, .3), (-.95, -.02), (-.35, -.34), (.4, -.3))]
            rings.append([(v[0] + p.u(-.02, .02), v[1] + p.u(-.02, .02), v[2]) for v in ring])
        p.loft(rings, "M_CalderaObsidian")
    for k in range(14):
        a = TAU * k / 14 + p.u(-.15, .15)
        s = p.u(.18, .32)
        p.rock(polar(a, p.u(.68, .95), .0), (s, s * .8, s * .65), "CalderaBasalt" if k % 3 else "CalderaObsidian", count=11)
    p.cushion((0, 0, -.1), (1.5, 1.4, .16), "CalderaLava", sides=11)
    return p


def ember_vine():
    p = Prop("SM_EmberVine", ["Char", "CalderaLava", "Russet"], 53)
    for k in range(6):
        a = TAU * k / 6 + p.u(-.25, .25)
        reach, bend = p.u(.5, .72), p.u(-.9, .9)
        path = []
        for i in range(7):
            t = i / 6
            path.append(polar(a + bend * t, reach * t + .03, -.08 + (.13 + .3 * (k % 2)) * abs(sin(pi * t * 1.5)) * (1 - .3 * t) + .06 * t))
        p.tube(path, [.045, .042, .036, .032, .026, .018, .005], 5, "M_Char")
        for i in range(1, 6):
            q = path[i]
            out = polar(a + (1.4 if i % 2 else -1.4), .1, .1)
            p.hull([q + Vector(o) * .022 for o in ((1, 0, 0), (-1, 0, 0), (0, 1, 0), (0, -1, 0))] + [q + out], "Char")
            if i % 2 == k % 2:
                p.crystal(q, (out.x * -.6, out.y * -.6, .12), .13, .036, 5, "M_CalderaLava", seed=i)
            along = polar(a + bend * i / 6 + (1. if i % 2 else -1.), 1, .35)
            p.leaf(q, along, Vector((-along.y, along.x, 0)), .19, .1, "Russet", q - Vector((0, 0, .4)))
    return p


def forge_wall():
    p = Prop("SM_ForgeWall", ["CalderaBasalt", "CalderaCliff", "Iron", "CalderaLava", "CalderaTrim", "SpireGlow"], 54)
    mouth = Vector((-1.35, 0, .35))

    def top(x):
        if x < -.2:
            return 2.35
        return 2.1 - .5 * (x > .9) - .55 * (x > 1.9)

    gaps = [(-1.95, -.75, .3, 1.0), (-1.8, -.9, 1.0, 1.4)]
    course_wall(p, top, ("CalderaBasalt", "CalderaBasalt", "CalderaCliff"), course=.52, block=1.2, depth=.62, gaps=gaps, wear=.06, bevel=.05)
    # The furnace: a thick arch, embers behind it
    n = 7
    for k in range(n):
        a0, a1 = pi * k / n + .015, pi * (k + 1) / n - .015
        rows = [[mouth + Vector((cos(a) * q, y, .45 + sin(a) * q)) for q, y in ((.56, -.44), (.84, -.46), (.84, .46), (.56, .44))] for a in (a0, (a0 + a1) / 2, a1)]
        p.loft(rows, "M_CalderaTrim" if k == 3 else "M_CalderaCliff")
    for s in (-1, 1):
        p.stone(mouth + Vector((s * .7, 0, .1)), (.28, .9, .72), "CalderaCliff", bevel=.04)
    p.stone(mouth + Vector((0, 0, -.18)), (1.7, .94, .28), "CalderaBasalt", bevel=.04)
    p.box(mouth + Vector((0, 0, .5)), (1.1, .2, 1.0), "M_CalderaBasalt", bevel=0)
    for s in (-1, 1):
        for k in range(6):
            p.rock(mouth + Vector((-.42 + .17 * k, s * p.u(.16, .32), .03 + p.u(0, .06))), (.13, .11, p.u(.08, .16)), "SpireGlow" if k % 3 != 1 else "CalderaLava", count=9)
        for k in range(4):
            p.box(mouth + Vector((-.36 + .24 * k, s * .4, .42)), (.045, .045, .95), "M_Iron", bevel=0)
        p.box(mouth + Vector((0, s * .4, .5)), (1.1, .055, .06), "M_Iron", bevel=0)
    # A chimney, broken off
    for k, (z, w) in enumerate(((2.5, 1.0), (2.82, .9))):
        for x, y, sx, sy in ((-.34, 0, .28, 1), (.34, 0, .28, 1), (0, -.36, .44, .26), (0, .36, .44, .26)):
            if k and x < 0:
                continue
            p.stone(mouth + Vector((x * w, y * w, z - .35)), (sx * w, sy * w * .96, .34), "CalderaBasalt", wear=.05, bevel=.035)
    # Iron straps hold what is cracked, and the heat shows through
    for x, z, w in ((.45, 1.55, 1.7), (.85, .72, 2.5)):
        p.box((x, 0, z), (w, .7, .1), "M_Iron", bevel=.015)
        for i in range(3):
            for s in (-1, 1):
                p.jewel((x - w * .4 + w * .4 * i, s * .36, z), (.05, .035, .05), "M_CalderaTrim", sides=6)
    for s in (-1, 1):
        path = [(1.7, 1.28), (1.55, 1.08), (1.68, .92), (1.48, .62), (1.6, .4), (1.42, .12)]
        p.tube([(x, s * .315, z) for x, z in path], [.01, .035, .03, .045, .03, .008], 4, "M_CalderaLava")
    for x, y, s in ((2.72, -.32, .26), (2.45, .38, .2), (.3, -.45, .17)):
        p.rock((x, y, .06), (s, s * .85, s * .8), "CalderaBasalt", count=12)
    return p


def beast_ribs():
    p = Prop("SM_BeastRibs", ["Bone", "BoneDark", "CalderaAsh"], 55)

    def back(x):
        """The spine: high at the shoulders, sinking into the ash at the tail."""
        t = (x + 4) / 8
        return -.1 + 3.75 * sin(min(1, t * 1.28) * pi / 2) ** 1.1 - .25 * max(0, t - .8) * 4

    # Vertebrae, two of them missing
    for i in range(15):
        x = -3.85 + i * .54
        if i in (7, 8):
            continue
        z, slope = back(x), math.atan2(back(x + .1) - back(x - .1), .2)
        r = .17 + .09 * sin(pi * min(1, (i + 2) / 13))
        p.prism((x, 0, z), r, r * .92, .44, 7, "M_Bone" if i % 3 else "M_BoneDark", rot=(0, pi / 2 - slope, 0), bevel=.05)
        if z > .3:
            tip = Vector((x - .22, p.u(-.05, .05), z + r + p.u(.22, .42)))
            p.hull([Vector((x + dx, dy, z + r * .6)) for dx in (-.14, .16) for dy in (-.06, .06)] + [tip + Vector((d, 0, 0)) for d in (-.05, .05)], "Bone")
    # Ribs come down on both sides. Nobody has to bend: the way through is 3 m wide
    for i, x in enumerate((-1.75, -.62, .5, 1.62, 2.74, 3.7)):
        high = back(x)
        wide = 1.5 + .45 * sin(pi * (i + 1.2) / 7)
        for s in (-1, 1):
            broken = (i, s) in ((2, 1), (4, -1))
            path, sizes = [], []
            n = 9
            for k in range(n + 1):
                t = k / n
                if broken and t > .5:
                    break
                a = pi * .5 * t * 1.16
                y = .1 + wide * sin(a) ** .85
                z = high - (high + .18) * (1 - cos(min(a, pi / 2 * 1.16)) / 1.0) ** 1.0 / (1 - cos(pi * .58))
                path.append(Vector((x + .55 * sin(pi * t) * -.5 + .28 * t, s * y, z)))
                sizes.append((.13 + .09 * sin(pi * min(1, t * 1.1)), .085 + .03 * sin(pi * t)))
            p.tube(path, sizes, 6, "M_Bone" if (i + (s > 0)) % 3 else "M_BoneDark")
            if broken:
                q, d = path[-1], (path[-1] - path[-2]).normalized()
                for b in (0, 2.1, 4.2):
                    o = Vector((cos(b), sin(b), 0)) * .07
                    p.hull([q + o + Vector(c) * .06 for c in ((1, 0, 0), (-1, 0, 0), (0, 1, 0), (0, -1, 0))] + [q + o + d * p.u(.15, .32)], "Bone")
                # The other half lies below
                p.tube([(x + .3, s * (wide + .1), .02), (x + .75, s * (wide + .42), .16), (x + 1.25, s * (wide + .35), .02)], [(.15, .1), (.19, .11), (.05, .04)], 6, "M_BoneDark")
            else:
                p.cushion((path[-1].x, path[-1].y, -.1), (.75, .6, .27), "CalderaAsh", sides=8)
    p.cushion((-3.3, 0, -.14), (1.7, 1.2, .42), "CalderaAsh", sides=10)
    return p


def forge_anvil():
    p = Prop("SM_ForgeAnvil", ["Iron", "CalderaBasalt", "CalderaTrim", "BarkLight", "CalderaLava"], 56)
    p.stone((0, 0, .2), (1.25, .95, .76), "CalderaBasalt", wear=.08, bevel=.07, taper=(.86, .86))
    p.box((0, 0, .5), (1.14, .86, .08), "M_CalderaTrim", bevel=.02)
    # Foot, waist, body with horn and heel
    rings = []
    for z, x0, x1, y in ((.57, -.46, .46, .3), (.67, -.44, .44, .28), (.76, -.27, .27, .17), (.9, -.24, .26, .16), (1.0, -.52, .5, .22), (1.06, -.6, .54, .25), (1.28, -.6, .54, .25), (1.3, -.57, .51, .23)):
        c = .06
        rings.append([(x1, y - c, z), (x1 - c, y, z), (x0 + c, y, z), (x0, y - c, z), (x0, -y + c, z), (x0 + c, -y, z), (x1 - c, -y, z), (x1, -y + c, z)])
    p.loft(rings, "M_Iron")
    p.loft([[(x, cos(TAU * k / 8) * r, z + sin(TAU * k / 8) * r * h) for k in range(8)] for x, r, z, h in ((.5, .2, 1.13, .75), (.68, .165, 1.16, .7), (.86, .1, 1.2, .7), (1.0, .02, 1.245, .7))], "M_Iron")
    p.box((-.72, 0, 1.22), (.3, .34, .15), "M_Iron", bevel=.025)
    # A blade left on it, still hot at the end, and the hammer at its foot
    p.box((-.1, -.02, 1.325), (.95, .1, .03), "M_Iron", rot=(0, 0, .35), bevel=.008)
    p.box((.38, .155, 1.325), (.26, .11, .035), "M_CalderaLava", rot=(0, 0, .35), bevel=.008)
    p.tube([(.42, -.72, -.05), (.3, -.5, .72)], [.035, .03], 6, "M_BarkLight")
    p.box((.43, -.74, .02), (.42, .2, .2), "M_Iron", rot=(-.28, .15, 0), bevel=.03)
    for a, s in ((1.2, .16), (3.4, .2), (5.6, .13)):
        p.rock(polar(a, .74, .02), (s, s * .8, s * .75), "CalderaBasalt", count=11)
    return p


# ------------------------------------------------------------------ stage 5, Malcor's Obsidian Spire

def spire_hedge():
    p = Prop("SM_SpireHedge", ["SpireWall", "SpireGoldTrim", "HedgeCore", "Hedge", "HedgeLight", "BarkLight"], 61)
    # The trough
    for s in (-1, 1):
        for x, w in ((-1.34, 1.3), (0, 1.36), (1.34, 1.3)):
            p.stone((x, s * .5, .1), (w - .015, .2, .56), "SpireWall", bevel=.035, wear=.05)
        p.box((0, s * .605, .27), (3.7, .02, .05), "M_SpireGoldTrim", bevel=0)
        p.stone((s * 1.92, 0, .13), (.17, 1.2, .62), "SpireWall", bevel=.035, wear=.05)
    p.box((0, 0, .18), (3.7, .86, .3), "M_BarkLight", bevel=0)
    # Clipped long ago: the box is still there, but it has grown shaggy and has a bare spot
    p.box((-.72, 0, .82), (2.05, .7, .98), "M_HedgeCore", bevel=.1)
    p.box((1.25, 0, .76), (1.05, .7, .86), "M_HedgeCore", bevel=.1)
    blocks = (((-.72, 0, .84), (1.13, .47, .6), 420), ((1.27, 0, .77), (.58, .46, .54), 240))
    for c, half, count in blocks:
        c = Vector(c)
        for i in range(count):
            q = [p.u(-1, 1) for _ in range(3)]
            area = (half[1] * half[2], half[0] * half[2], half[0] * half[1])
            pick_side = p.rng.random() * (area[0] * 2 + area[1] * 2 + area[2])
            axis = 0 if pick_side < area[0] * 2 else 1 if pick_side < area[0] * 2 + area[1] * 2 else 2
            q[axis] = 1 if axis == 2 or p.rng.random() < .5 else -1
            place = c + Vector([q[k] * half[k] * (.94 if k == axis else 1) for k in range(3)])
            d = Vector([1. * q[k] if k == axis else 0 for k in range(3)])
            along = Vector((p.u(-1, 1), p.u(-1, 1), p.u(-.6, 1)))
            along = (along - d * along.dot(d)).normalized() + d * p.u(.1, .6)
            size = p.u(.8, 1.25)
            p.tuft(place, along, along.cross(d), .2 * size, .15 * size, "HedgeLight" if p.rng.random() < .22 + .2 * q[2] else "Hedge", place - d * .6 - Vector((0, 0, .15)))
    for k in range(5):
        x = .5 + p.u(-.14, .14)
        p.tube([(x, p.u(-.25, .25), .25), (x + p.u(-.12, .12), p.u(-.3, .3), .75), (x + p.u(-.25, .25), p.u(-.35, .35), p.u(1., 1.4))], [.03, .022, .006], 4, "M_BarkLight")
    return p


def spire_statue():
    p = Prop("SM_SpireStatue", ["SpireStone", "SpireWall", "SpireGoldTrim", "SpireGlow"], 62)
    p.stone((0, 0, .02), (1.6, 1.6, .4), "SpireWall", bevel=.07)
    p.stone((0, 0, .58), (1.26, 1.26, .76), "SpireWall", bevel=.05, wear=.035)
    p.box((0, 0, 1.0), (1.36, 1.36, .1), "M_SpireGoldTrim", bevel=.03)
    p.stone((0, 0, 1.12), (1.2, 1.2, .16), "SpireWall", bevel=.04, wear=.06)
    # The robe falls in deep folds
    sides, rings = 18, []
    for z, rx, ry, fold, x in ((1.18, .46, .52, .13, 0), (1.5, .4, .46, .12, .01), (2.1, .31, .36, .08, 0), (2.5, .26, .32, .04, 0), (2.85, .3, .41, .02, .01), (3.12, .29, .45, 0, .01), (3.3, .18, .26, 0, .02)):
        rings.append([(x + cos(TAU * k / sides) * rx * (1 + fold * (1 if k % 2 else -1)), sin(TAU * k / sides) * ry * (1 + fold * (1 if k % 2 else -1)), z) for k in range(sides)])
    p.loft(rings, "M_SpireStone")
    p.box((0, 0, 2.48), (.56, .68, .09), "M_SpireGoldTrim", bevel=.02)
    for s in (-1, 1):
        # Shoulder plates like feathers, arms down to the hilt
        for k in range(3):
            p.blade([(0, s * (.34 + .02 * k), 3.26 - .09 * k), (.02, s * (.56 + .02 * k), 3.16 - .13 * k), (.02, s * (.66 + .02 * k), 2.92 - .15 * k)], [.4, .36, .1], [.05, .05, .02], (0, s * .5, 1), "M_SpireStone", edge_bias=0)
        p.tube([(.02, s * .46, 3.05), (.14, s * .5, 2.68), (.38, s * .1, 2.52)], [.12, .1, .075], 7, "M_SpireStone")
        p.rock((.41, s * .06, 2.52), (.09, .08, .1), "SpireStone", count=10)
        # Wings folded behind. The left one has broken off half way
        feathers = 6 if s > 0 else 3
        for k in range(feathers):
            low = 1.3 + .22 * k if s > 0 else 2.35 + .1 * k
            root = Vector((-.24, s * (.2 + .035 * k), 3.2 - .03 * k))
            p.blade([root, root + Vector((-.16, s * (.16 + .05 * k), -.12)), Vector((-.4, s * (.36 + .07 * k), (low + 3) / 2)), Vector((-.36 - .02 * k, s * (.3 + .085 * k), low))], [.12, .24, .26, .05], [.03, .045, .04, .015], (1, 0, 0), "M_SpireStone", edge_bias=0)
    # Hood and the head of a crow, looking down
    p.profile_turn((.02, 0, 3.28), [(0, .2), (.12, .24), (.32, .23), (.48, .16), (.58, .03)], 9, "M_SpireStone", scale_xy=(1.08, .92))
    p.loft([[(x, y * w, z + h * v) for y, v in ((1, 0), (.55, .8), (-.55, .8), (-1, 0), (-.5, -.7), (.5, -.7))] for x, w, z, h in ((.14, .13, 3.52, .13), (.32, .085, 3.49, .1), (.5, .045, 3.42, .06), (.62, .01, 3.33, .015))], "M_SpireStone")
    for s in (-1, 1):
        p.jewel((.225, s * .125, 3.58), (.035, .03, .035), "M_SpireGlow", sides=5)
    for k in range(5):
        # Crown of feathers
        a = pi + (k - 2) * .55
        q = Vector((.0, 0, 3.72)) + polar(a, .13)
        p.blade([q, q + polar(a, .05, .2), q + polar(a, .13, .36 - .05 * abs(k - 2))], [.1, .1, .02], [.025, .025, .01], polar(a), "M_SpireStone", edge_bias=0)
    # The sword stands on the plinth
    p.loft([[(.44 + a * w, b * w * 2.4, z) for a, b in ((.35, 0), (0, 1), (-.35, 0), (0, -1))] for z, w in ((1.19, .008), (1.36, .045), (2.36, .05))], "M_SpireStone")
    p.box((.44, 0, 2.38), (.09, .5, .07), "M_SpireGoldTrim", bevel=.02)
    p.tube([(.44, 0, 2.4), (.44, 0, 2.66)], [.03, .03], 6, "M_SpireStone")
    p.jewel((.44, 0, 2.7), (.055, .055, .06), "M_SpireGoldTrim", sides=6)
    p.rock((-.52, -.62, .3), (.17, .14, .13), "SpireStone", count=11)
    p.rock((.7, -.4, .27), (.12, .1, .09), "SpireStone", count=10)
    return p


def spire_rubble():
    p = Prop("SM_SpireRubble", ["SpireWall", "SpireStone", "SpireGoldTrim", "SpireObsidian"], 63)
    # What fell last lies on top, the small stuff ran out to the foot
    for x, y, z, sx, sy, sz, rx, ry, rz, mat in ((-.35, .05, .2, 1.1, .75, .55, .1, .12, .3, "SpireWall"), (.62, .12, .16, .95, .7, .52, -.12, -.2, -.5, "SpireWall"), (.12, -.28, .55, 1.0, .55, .5, .35, .25, .1, "SpireStone"),
                                                 (-.95, -.12, .1, .7, .6, .46, .2, -.35, .9, "SpireStone"), (.05, .22, .86, .75, .5, .42, -.35, .5, .8, "SpireWall"), (1.12, -.2, .06, .5, .45, .38, .3, .3, 1.2, "SpireStone")):
        p.stone((x, y, z), (sx, sy, sz), mat, rot=(rx, ry, rz), wear=.08, bevel=.05)
    # A length of moulding and a pinnacle that came down with it
    p.box((-.5, -.25, .72), (1.15, .2, .14), "M_SpireGoldTrim", rot=(.3, .55, .35), bevel=.03)
    q = Vector((.62, -.05, .55))
    d = Vector((.42, -.3, .62)).normalized()
    p.tube([q, q + d * .3, q + d * .36, q + d * .42, q + d * .95], [.17, .15, .21, .15, .01], 6, "M_SpireObsidian")
    for k in range(15):
        a = k * 2.4
        s = p.u(.09, .22)
        r = p.u(.75, 1.)
        p.rock((cos(a) * 1.35 * r, sin(a) * .62 * r, s * .25), (s, s * .85, s * .75), ("SpireWall", "SpireStone", "SpireObsidian")[k % 3], count=10)
    return p


def spire_wall_broken():
    p = Prop("SM_SpireWallBroken", ["SpireWall", "SpireStone", "SpireGoldTrim", "SpirePlum", "SpireObsidian"], 64)

    def top(x):
        if x < .5:
            return 2.95
        return 2.4 - .5 * math.floor(max(0, x - .5) / .62)

    tops = course_wall(p, top, ("SpireWall", "SpireWall", "SpireStone"), course=.5, block=1.12, depth=.56, gaps=((-.42, .22, .95, 2.2),), wear=.045, bevel=.035)
    for x, w in ((-2.2, 1.55), (-.7, 1.4), (.75, 1.45), (2.2, 1.45)):
        p.stone((x, 0, .02), (w, .88, .42), "SpireObsidian", bevel=.05, wear=.04)
    # A lancet, its point still whole
    for s in (-1, 1):
        p.stone((-.1 + s * .4, 0, 1.45), (.2, .72, .95), "SpireStone", bevel=.03)
        p.tube([(-.1 + s * .4, 0, 1.9), (-.1 + s * .33, 0, 2.2), (-.1, 0, 2.55)], [(.16, .36), (.16, .36), (.14, .36)], 4, "M_SpireStone")
    p.stone((-.1, 0, .93), (1.05, .78, .13), "SpireGoldTrim", bevel=.025, wear=.02)
    # Merlons like thorns, the crown of this keep
    for x, h, lean in ((-2.72, .62, 0), (-1.95, .55, .0), (-1.18, .34, .12)):
        p.prism((x, 0, 2.74 + h * .5), .27, .03 if h > .5 else .16, h + .1, 4, "M_SpireObsidian", rot=(0, lean, 0), phase=pi / 4, bevel=.02)
    p.box((-1.75, 0, 2.72), (2.4, .66, .1), "M_SpireGoldTrim", bevel=.02)
    # A torn banner on each face
    for s in (-1, 1):
        rows = []
        for i in range(7):
            t = i / 6
            z = 2.64 - 1.55 * t
            y = s * (.36 + .05 * sin(t * 6))
            w = .4 * (1 - .12 * t)
            rows.append([(-1.75 - w, y, z), (-1.75 - w * .3, y + s * .05, z - .1 * t), (-1.75 + w * .4, y, z + .25 * t * t), (-1.75 + w, y + s * .04, z - .05 * t),
                         (-1.75 + w, y - s * .025, z - .05 * t), (-1.75 + w * .4, y - s * .03, z + .25 * t * t), (-1.75 - w * .3, y + s * .02, z - .1 * t), (-1.75 - w, y - s * .025, z)])
        p.loft(rows, "M_SpirePlum")
        p.tube([(-2.25, s * .4, 2.64), (-1.25, s * .4, 2.64)], [.035, .035], 5, "M_SpireGoldTrim")
        p.jewel((-1.75, s * .44, 2.1), (.13, .03, .2), "M_SpireGoldTrim", sides=4)
    for x, y, s in ((2.55, -.42, .24), (1.85, .45, .2), (2.8, .2, .3)):
        p.rock((x, y, s * .6), (s, s * .85, s * .8), "SpireWall", count=12)
    return p


def spire_fountain():
    p = Prop("SM_SpireFountain", ["SpireWall", "SpireStone", "SpireGoldTrim", "BlackWater", "SpireObsidian"], 65)
    n = 8
    r = 2.0
    for k in range(n):
        a0, a1 = TAU * k / n + pi / 8, TAU * (k + 1) / n + pi / 8
        mid = (a0 + a1) / 2
        side = 2 * r * sin(pi / n)
        c = polar(mid, r * cos(pi / n))
        cracked = k == 5
        if not cracked:
            p.stone((c.x, c.y, .22), (.32, side * .97, .82), "SpireWall", rot=(0, 0, mid), bevel=.05, wear=.03)
            p.stone((c.x, c.y, .67), (.48, side * 1.06, .14), "SpireStone", rot=(0, 0, mid), bevel=.04, wear=.04)
            q = polar(mid, r * cos(pi / n) + .165, .3)
            p.box(q, (.03, side * .55, .06), "M_SpireGoldTrim", rot=(0, 0, mid), bevel=0)
        else:
            # Here the rim has burst
            p.stone((c.x, c.y, .0), (.32, side * .97, .4), "SpireWall", rot=(0, 0, mid), bevel=.05, wear=.1)
            o = polar(mid, 2.18, .05)
            p.stone(o, (.4, .9, .3), "SpireStone", rot=(.2, .3, mid + .4), bevel=.05, wear=.08)
        q = polar(a0, r + .02, .26)
        p.prism(q, .19, .15, .9, 6, "M_SpireObsidian", bevel=.03)
        if k != 5:
            p.jewel(q + Vector((0, 0, .6)), (.12, .12, .2), "M_SpireGoldTrim", sides=6)
    p.prism((0, 0, .12), 1.86, 1.86, .1, 16, "M_BlackWater", bevel=0)
    p.prism((0, 0, .0), 1.95, 1.95, .2, 8, "M_SpireWall", phase=pi / 8, bevel=0)
    # Stem, upper bowl, and three crows' necks that once gave water
    p.profile_turn((0, 0, .05), [(0, .5), (.25, .42), (.35, .24), (.8, .19), (1.0, .28), (1.08, .2)], 10, "M_SpireStone", flute=.06)
    p.profile_turn((0, 0, 1.1), [(0, .2), (.1, .55), (.26, .88), (.34, .92), (.35, .8), (.25, .7), (.2, .1)], 12, "M_SpireStone")
    p.ring_arc((0, 0, 1.44), .87, .045, 12, 4, "M_SpireGoldTrim")
    p.profile_turn((0, 0, 1.28), [(0, .2), (.3, .13), (.5, .17), (.62, .06)], 8, "M_SpireObsidian")
    for k in range(3):
        a = TAU * k / 3 + .4
        path = [polar(a, .1, 1.72), polar(a, .2, 2.02), polar(a, .12, 2.26), polar(a, .24, 2.38), polar(a, .5, 2.2)]
        if k == 1:
            path = path[:3]
        p.tube(path, [.1, .085, .08, .09, .012][:len(path)], 6, "M_SpireObsidian")
    for a, d, s in ((4.2, 2.35, .16), (5.2, 2.3, .12), (4.0, 1.2, .2)):
        p.rock(polar(a, d * .92, .05 if d > 2 else .2), (s, s * .8, s * .8), "SpireStone", count=11)
    return p


def crate(p, loc, size, yaw, wood, frame, rot=(0, 0)):
    turn = Euler((*rot, yaw)).to_matrix()
    h = size / 2
    p.box(loc, (size * .92,) * 3, "M_" + wood, rot=(*rot, yaw), bevel=0)
    for axis in range(3):
        for a in (-1, 1):
            for b in (-1, 1):
                o = [0, 0, 0]
                o[(axis + 1) % 3], o[(axis + 2) % 3] = a * (h - .045), b * (h - .045)
                s = [.1, .1, .1]
                s[axis] = size if axis == 2 else size - .19
                p.box(Vector(loc) + turn @ Vector(o), s, "M_" + frame, rot=(*rot, yaw), bevel=.012 if axis == 2 else 0)
    for face in (0, 1):
        # A brace across two of the sides
        for s in (-1, 1):
            o, d = [0, 0, 0], [0, 0, 0]
            o[face] = s * (h - .035)
            q = Vector(loc) + turn @ Vector(o)
            d[1 - face], d[2] = h * .76, h * .76
            along = turn @ Vector(d)
            p.tube([q - along, q + along], [.045, .045], 4, "M_" + frame)


def spire_crates():
    p = Prop("SM_SpireCrates", ["OldWood", "FrostBark", "Iron", "SpirePlum", "SpireGoldTrim"], 66)
    crate(p, (-.5, .1, .37), .98, .12, "OldWood", "FrostBark")
    crate(p, (.42, -.12, .27), .78, -.3, "OldWood", "FrostBark")
    crate(p, (-.4, .06, 1.22), .7, .5, "OldWood", "FrostBark")
    # A cask beside them
    q = Vector((.82, .48, -.1))
    p.profile_turn(q, [(0, .27), (.18, .325), (.45, .35), (.72, .325), (.9, .27)], 12, "M_OldWood")
    p.profile_turn(q + Vector((0, 0, .885)), [(0, .235), (.02, .235)], 12, "M_FrostBark")
    for z, r in ((.12, .322), (.3, .35), (.6, .35), (.78, .322)):
        p.profile_turn(q + Vector((0, 0, z - .03)), [(0, r), (.06, r)], 12, "M_Iron")
    # Malcor's cloth thrown over the lot
    rows = []
    for i in range(7):
        t = i / 6
        x = -.04 + .56 * t
        z = [1.12 + .47, 1.6, 1.22, .9, .7, .69, .3][i]
        x = [-.72, -.12, .0, .06, .22, .66, .86][i]
        w = .27 + .1 * t
        wave = [.03 * sin(k * 2.1 + i) for k in range(5)]
        top_row = [Vector((x + .3 * wave[k], .05 - .12 * t + w * (k / 2 - 1), z + .02 + abs(wave[k]))) for k in range(5)]
        rows.append(top_row + [v + Vector((-.02, 0, -.03)) for v in top_row[::-1]])
    p.loft(rows, "M_SpirePlum")
    p.box((.35, -.5, .12), (.5, .3, .08), "M_SpireGoldTrim", rot=(.9, 0, -.3), bevel=.02)
    return p


STAGES = {
    1: (fallen_log, tree_stump, fern_clump, berry_bush, toadstool_ring, ruin_wall, ruin_column_broken, ruin_column_fallen, standing_stone, camp_tent, camp_fire),
    2: (ice_shards, snow_bush, snow_log, stone_cairn, frozen_boat, frost_wall),
    3: (moon_crystals, pale_tree, moon_lily, moon_wall, moon_column_broken),
    4: (charred_tree, obsidian_shards, ember_vine, forge_wall, beast_ribs, forge_anvil),
    5: (spire_hedge, spire_statue, spire_rubble, spire_wall_broken, spire_fountain, spire_crates),
}


def sheet(paths, out, columns=4):
    """Every piece in a cell of its own, seen from a little above eye height and fitted to the cell."""
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    turn = Euler((math.radians(72), 0, math.radians(24)))
    right, up = (turn.to_matrix() @ Vector(v) for v in ((1, 0, 0), (0, 1, 0)))
    rows = math.ceil(len(paths) / columns)
    for i, path in enumerate(paths):
        bpy.ops.import_scene.gltf(filepath=str(path))
        obj = bpy.context.selected_objects[0]
        corners = [Vector(c) for c in obj.bound_box]
        spans = [[c.dot(axis) for c in corners] for axis in (right, up)]
        size = min(.94 / (max(spans[0]) - min(spans[0])), .7 / (max(spans[1]) - min(spans[1])))
        obj.scale = (size,) * 3
        middle = sum(corners, Vector()) / 8 * size
        obj.location = right * (i % columns + .5) - up * (i // columns + .5) * .75 - middle
    scene.world = bpy.data.worlds.new("Sky")
    scene.world.color = (.42, .5, .62)
    bpy.ops.object.light_add(type="SUN", rotation=(.75, .3, -.5))
    bpy.context.object.data.energy = 3.6
    bpy.ops.object.camera_add(rotation=turn, location=right * columns / 2 - up * rows * .375 + turn.to_matrix() @ Vector((0, 0, 20)))
    camera = scene.camera = bpy.context.object
    camera.data.type, camera.data.ortho_scale = "ORTHO", max(columns, rows * .75)
    scene.render.engine = "CYCLES"
    scene.cycles.samples = 24
    scene.cycles.use_denoising = False
    scene.render.resolution_x, scene.render.resolution_y = 480 * columns, 360 * rows
    scene.render.filepath = out
    bpy.ops.render.render(write_still=True)


if __name__ == "__main__":
    args = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    out = args[args.index("--sheet") + 1] if "--sheet" in args else None
    wanted = [a for a in args if a != "--sheet" and a != out]
    made = []
    for stage, builders in STAGES.items():
        for build in builders:
            name = "SM_" + "".join(w.capitalize() for w in build.__name__.split("_"))
            if not wanted or str(stage) in wanted or name in wanted:
                prop = build()
                assert prop.name == name, (prop.name, name)
                made.append(prop.finish())
    if out:
        sheet(made, out)
