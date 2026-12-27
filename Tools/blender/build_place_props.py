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
from mathutils import Euler, Vector, noise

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
    "Bone": (.68, .6, .46), "PaleBark": (.62, .62, .7), "Blossom": (.45, .2, .8), "BlossomLight": (.75, .5, 1),
    "Hedge": (.03, .07, .05), "HedgeLight": (.09, .16, .08), "ForgeIron": (.12, .1, .1), "Water": (.05, .1, .2),
}.items():
    MATERIAL_DEFS["M_" + slot] = dict(rgba=(*colour, 1.), rough=.8)
LEAVES = {"Fern", "Amber", "Russet", "Honey", "Pine", "Sage", "Ivy", "IvyLight", "FrostPine", "Blossom", "BlossomLight", "Hedge", "HedgeLight"}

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


STAGES = {
    1: (fallen_log, tree_stump, fern_clump, berry_bush, toadstool_ring, ruin_wall, ruin_column_broken, ruin_column_fallen, standing_stone, camp_tent, camp_fire),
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
