"""Sorrel, the Nine-Tailed Fox: every part of the first boss, with its pivot at the joint.
Run with Blender -b --factory-startup --python Tools/blender/build_fox.py [-- <folder for previews>]
Centimeters in this file, meters in the GLB, +X forward, +Y left. Import with Tools/unreal/import_fox.py.
Vertex colors hold the square root of the paint. On the flame slot they hold heat, "always lit" and a random value.
The joints below must match UDuckFoxRigComponent.
"""
import math
import random
import sys
from pathlib import Path
import bpy
import numpy as np
from mathutils import Matrix, Vector

OUT = Path(__file__).resolve().parents[2] / "AssetsStaging/Meshes"
PREVIEW = Path(sys.argv[sys.argv.index("--") + 1]) if "--" in sys.argv else None
rng = random.Random(9)
X, Y, Z = Vector((1, 0, 0)), Vector((0, 1, 0)), Vector((0, 0, 1))

SPINE, NECK, HEAD = Vector((-10, 0, 240)), Vector((98, 0, 262)), Vector((166, 0, 352))
JAW, EAR = Vector((38, 0, -20)), Vector((6, 17, 33))
SHOULDER, ELBOW, WRIST = Vector((84, 40, 226)), Vector((56, 46, 160)), Vector((78, 44, 52))
HIP, KNEE, HOCK = Vector((-112, 34, 236)), Vector((-84, 46, 152)), Vector((-140, 44, 76))
TAIL = Vector((-158, 0, 262))
SEGMENTS = (106, 120, 108)

RUST, DEEP, BRIGHT = (.40, .070, .014), (.135, .020, .008), (.72, .185, .030)
CREAM, SHADE, SNOW = (.70, .47, .25), (.27, .115, .045), (.88, .73, .52)
BLACK, INK, ASH = (.010, .008, .011), (.022, .017, .021), (.060, .045, .055)
GOLD, OLDGOLD, WHITE, RED = (.95, .55, .13), (.42, .19, .035), (.86, .82, .74), (.52, .035, .020)


def mix(a, b, t):
    t = min(1, max(0, t))
    return tuple(p + (q - p) * t for p, q in zip(a, b))


def step(a, b, x):
    t = min(1, max(0, (x - a) / (b - a)))
    return t * t * (3 - 2 * t)


class Loft:
    """A tube through (center, half width, top, bottom). Theta is 0 on top and pi/2 on the left."""

    def __init__(self, *rows, square=1.):
        self.rows = [np.array([*r[0], *r[1:]], float) for r in rows]
        self.square = square

    def row(self, u):
        n = len(self.rows)
        u = min(max(u, 0), n - 1.0001)
        i, f = int(u), u - int(u)
        a, b, c, d = (self.rows[min(max(k, 0), n - 1)] for k in (i - 1, i, i + 1, i + 2))
        # Reflect the ends, so the tangent there does not collapse
        a = 2 * b - c if i == 0 else a
        d = 2 * c - b if i + 2 > n - 1 else d
        return .5 * (2 * b + (c - a) * f + (2 * a - 5 * b + 4 * c - d) * f * f + (3 * b - a - 3 * c + d) * f ** 3)

    def at(self, u, theta):
        r = self.row(u)
        tangent = Vector((self.row(min(u + .05, len(self.rows) - 1)) - self.row(max(u - .05, 0)))[:3]).normalized()
        up = tangent.cross(Y).normalized()
        s, c = math.sin(theta), math.cos(theta)
        s, c = (math.copysign(abs(v) ** self.square, v) for v in (s, c))
        return Vector(r[:3]) + Y * (s * abs(r[3])) + up * (c * abs(r[4] if c > 0 else r[5]))

    def frame(self, u, theta):
        """Position, outward normal and the direction towards the end of the tube"""
        p = self.at(u, theta)
        e = .04
        top = len(self.rows) - 1
        along = self.at(min(u + e, top), theta) - self.at(max(u - e, 0), theta)
        around = self.at(u, theta + e) - self.at(u, theta - e)
        n = around.cross(along).normalized()
        center = Vector(self.row(u)[:3])
        return p, n if n.dot(p - center) > 0 else -n, along.normalized()

    def u_of_x(self, x):
        lo, hi = 0., len(self.rows) - 1.
        for _ in range(24):
            mid = (lo + hi) / 2
            lo, hi = (mid, hi) if self.row(mid)[0] < x else (lo, mid)
        return lo


class Part:
    built = {}

    def __init__(self, name, pivot=(0, 0, 0)):
        self.name, self.pivot = name, Vector(pivot)
        self.v, self.f, self.c, self.slot, self.smooth = [], [], [], [], []

    def add(self, points, faces, colors, slot="FoxFur", smooth=False):
        base = len(self.v)
        self.v += [Vector(p) for p in points]
        self.c += [colors] * len(points) if isinstance(colors, tuple) else colors
        for face in faces:
            self.f.append(tuple(base + i for i in face))
            self.slot.append(slot)
            self.smooth.append(smooth)

    def skin(self, loft, paint, nu=12, nt=14, slot="FoxFur", smooth=True):
        pts, col, faces = [], [], []
        top = len(loft.rows) - 1
        for i in range(nu + 1):
            u = top * i / nu
            for j in range(nt):
                a = math.tau * (j + .5) / nt
                pts.append(loft.at(u, a))
                col.append(paint(pts[-1], a))
        for i in range(nu):
            for j in range(nt):
                k = (j + 1) % nt
                faces.append((i * nt + j, i * nt + k, (i + 1) * nt + k, (i + 1) * nt + j))
        for i, u in ((0, 0), (nu, top)):
            pts.append(Vector(loft.row(u)[:3]))
            col.append(col[i * nt])
            hub = len(pts) - 1
            faces += [(hub, i * nt + (j + 1) % nt, i * nt + j) if i == 0 else (hub, i * nt + j, i * nt + (j + 1) % nt) for j in range(nt)]
        self.add(pts, faces, col, slot, smooth)

    def tuft(self, p, d, n, length, width, thick, root, tip, curl=0., slot="FoxFur", closed=True, steps=3, blunt=0.):
        """A sculpted lock of fur: a curved blade with a ridge. Curl bends it back towards the skin (negative) or away."""
        d = d.normalized()
        n = (n - d * n.dot(d)).normalized()
        side = n.cross(d)
        pts, col = [], []
        pos = Vector(p)
        for i in range(steps):
            t = i / steps
            w = width * (.62 + 1.5 * t - 1.9 * t * t + blunt * t)
            h = thick * (1 - .75 * t)
            pts += [pos - side * w - n * h * .5, pos + n * h, pos + side * w - n * h * .5]
            tone = mix(root, tip, t * 1.05)
            col += [mix(tone, (0, 0, 0), .25 * (1 - t)), tone, mix(tone, (0, 0, 0), .25 * (1 - t))]
            turn = curl * (.4 + t)
            d = (d + n * turn).normalized()
            n = (n - d * n.dot(d)).normalized()
            pos = pos + d * (length / steps)
        pts.append(pos)
        col.append(tip)
        faces = []
        for i in range(steps - 1):
            a = i * 3
            faces += [(a, a + 1, a + 4, a + 3), (a + 1, a + 2, a + 5, a + 4)]
            if closed:
                faces.append((a + 2, a, a + 3, a + 5))
        a, e = (steps - 1) * 3, steps * 3
        faces += [(a, a + 1, e), (a + 1, a + 2, e)]
        if closed:
            faces.append((a + 2, a, e))
        self.add(pts, faces, col, slot)

    def fur(self, loft, rows, count, length, width, look, lift=.28, back=True, thick=None, span=(0, math.tau), curl=-.10, sweep=0., closed=False, u0=.02, u1=.98):
        """Rows of locks that lie along the tube like roof tiles. look(p, theta) gives the root and tip paint and a size."""
        top = len(loft.rows) - 1
        for r in range(rows):
            u = top * (u0 + (u1 - u0) * (r + .5) / rows)
            for j in range(count):
                th = span[0] + (span[1] - span[0]) * (j + .5 * (r % 2) + rng.uniform(.05, .45)) / count
                p, n, along = loft.frame(min(max(u + rng.uniform(-.25, .25) * top / rows, 0), top), th)
                paint = look(p, th)
                if not paint:
                    continue
                root, tip, size = paint
                size *= rng.uniform(.82, 1.2)
                d = (-along if back else along) + Vector((0, 0, sweep)) + n * lift * rng.uniform(.75, 1.25)
                shade = rng.uniform(.80, 1.18)
                self.tuft(p - n * 1.5, d, n, length * size, width * size, (thick or width * .42) * size,
                          tuple(c * shade for c in root), tuple(c * shade for c in tip), curl, closed=closed)

    def ring(self, points, radius, color, slot, sides=5, closed=True, normals=None):
        """A tube through points"""
        pts, faces, col = [], [], []
        n = len(points)
        for i, p in enumerate(points):
            r = radius(i / max(n - 1, 1)) if callable(radius) else radius
            t = (points[(i + 1) % n] - points[i - 1]) if closed else (points[min(i + 1, n - 1)] - points[max(i - 1, 0)])
            t.normalize()
            up = normals[i] if normals else (Z if abs(t.z) < .9 else X)
            a = t.cross(up).normalized()
            b = a.cross(t)
            for j in range(sides):
                w = math.tau * (j + .5) / sides
                pts.append(p + a * math.cos(w) * r + b * math.sin(w) * r)
                col.append(color)
        for i in range(n if closed else n - 1):
            for j in range(sides):
                k, m = (j + 1) % sides, (i + 1) % n
                faces.append((i * sides + j, i * sides + k, m * sides + k, m * sides + j))
        if not closed:
            faces += [tuple(range(sides)), tuple(range((n - 1) * sides, n * sides))]
        self.add(pts, faces, col, slot, smooth=sides > 5)

    def spike(self, p, d, n, length, width, thick, color, tip=None, slot="FoxGold", curl=0., steps=4):
        """A closed curved blade with a diamond section, for claws, teeth and ornaments"""
        d = d.normalized()
        n = (n - d * n.dot(d)).normalized()
        side, pos, pts, col = n.cross(d), Vector(p), [], []
        for i in range(steps):
            t = i / steps
            s = (1 - t) ** .7
            pts += [pos + side * width * s, pos + n * thick * s, pos - side * width * s, pos - n * thick * s]
            col += [mix(color, tip or color, t)] * 4
            d = (d + n * curl).normalized()
            n = (n - d * n.dot(d)).normalized()
            pos = pos + d * (length / steps)
        pts.append(pos)
        col.append(tip or color)
        faces = [(3, 2, 1, 0)]
        for i in range(steps - 1):
            for j in range(4):
                k = (j + 1) % 4
                faces.append((i * 4 + j, i * 4 + k, i * 4 + 4 + k, i * 4 + 4 + j))
        a = (steps - 1) * 4
        faces += [(a + j, a + (j + 1) % 4, a + 4) for j in range(4)]
        self.add(pts, faces, col, slot)

    def blob(self, center, radii, color, slot="FoxFur", nu=6, nt=8, smooth=True, bottom=1.):
        pts, faces = [], []
        for i in range(nu + 1):
            a = math.pi * i / nu
            for j in range(nt):
                b = math.tau * j / nt
                z = math.cos(a)
                pts.append(Vector(center) + Vector((radii[0] * math.sin(a) * math.cos(b), radii[1] * math.sin(a) * math.sin(b), radii[2] * (z if z > 0 else z * bottom))))
        for i in range(nu):
            for j in range(nt):
                k = (j + 1) % nt
                faces.append((i * nt + j, (i + 1) * nt + j, (i + 1) * nt + k, i * nt + k))
        self.add(pts, faces, color, slot, smooth)

    def done(self):
        mesh = bpy.data.meshes.new("SM_Fox_" + self.name)
        mesh.from_pydata([(p - self.pivot) * .01 for p in self.v], [], self.f)
        names = list(dict.fromkeys(self.slot))
        for name in names:
            mesh.materials.append(MATS[name])
        for poly, slot, smooth in zip(mesh.polygons, self.slot, self.smooth):
            poly.material_index = names.index(slot)
            poly.use_smooth = smooth
        paint = mesh.color_attributes.new("Color", "FLOAT_COLOR", "CORNER")
        paint.data.foreach_set("color", [x for loop in mesh.loops for x in (*(math.sqrt(max(0, min(1, c))) for c in self.c[loop.vertex_index]), 1)])
        mesh.color_attributes.active_color = paint
        import bmesh
        bm = bmesh.new()
        bm.from_mesh(mesh)
        bmesh.ops.triangulate(bm, faces=list(bm.faces))
        bmesh.ops.dissolve_degenerate(bm, edges=list(bm.edges), dist=1e-5)
        bm.to_mesh(mesh)
        bm.free()
        obj = bpy.data.objects.new(mesh.name, mesh)
        bpy.context.collection.objects.link(obj)
        bpy.ops.object.select_all(action="DESELECT")
        bpy.context.view_layer.objects.active = obj
        obj.select_set(True)
        bpy.ops.object.mode_set(mode="EDIT")
        bpy.ops.mesh.select_all(action="SELECT")
        bpy.ops.uv.smart_project(island_margin=.004)
        bpy.ops.object.mode_set(mode="OBJECT")
        bpy.ops.export_scene.gltf(filepath=str(OUT / f"{mesh.name}.glb"), use_selection=True, export_format="GLB", export_yup=True,
                                  export_animations=False, export_vertex_color="ACTIVE", export_all_vertex_colors=False)
        print(f"FOX {mesh.name} tris {len(mesh.polygons)} size {[round(d * 100) for d in obj.dimensions]} slots {names}")
        Part.built[self.name] = obj
        return obj


def material(name, rough, metal=0., glow=0.):
    mat = bpy.data.materials.new("M_" + name)
    mat.use_nodes = True
    nodes, links = mat.node_tree.nodes, mat.node_tree.links
    shader = nodes["Principled BSDF"]
    shader.inputs["Roughness"].default_value, shader.inputs["Metallic"].default_value = rough, metal
    color, square = nodes.new("ShaderNodeVertexColor"), nodes.new("ShaderNodeVectorMath")
    color.layer_name = "Color"
    square.operation = "MULTIPLY"
    links.new(color.outputs[0], square.inputs[0])
    links.new(color.outputs[0], square.inputs[1])
    if glow:
        # The preview shows amber where it is lit
        ramp, split = nodes.new("ShaderNodeValToRGB"), nodes.new("ShaderNodeSeparateColor")
        ramp.color_ramp.elements[0].color, ramp.color_ramp.elements[1].color = (.9, .18, .02, 1), (1, .72, .3, 1)
        links.new(square.outputs[0], split.inputs[0])
        links.new(split.outputs[0], ramp.inputs[0])
        links.new(ramp.outputs[0], shader.inputs["Emission Color"])
        shader.inputs["Base Color"].default_value = (0, 0, 0, 1)
        shader.inputs["Emission Strength"].default_value = glow
    else:
        links.new(square.outputs[0], shader.inputs["Base Color"])
    return mat


bpy.ops.wm.read_factory_settings(use_empty=True)
MATS = {"FoxFur": material("FoxFur", .75), "FoxMask": material("FoxMask", .28), "FoxGold": material("FoxGold", .3, .85), "FoxFlame": material("FoxFlame", .5, 0, 3.)}


# --- Paint -------------------------------------------------------------------
def coat(p, theta, belly=.42):
    """Rust back with a dark line along the spine, cream belly"""
    c = math.cos(theta)
    if c < -belly:
        return SHADE, CREAM, 1.
    line = step(.90, .99, c)
    side = step(-belly, -belly + .35, c)
    return mix(mix(SHADE, DEEP, side), INK, line * .7), mix(mix(CREAM, mix(RUST, BRIGHT, .35), side), DEEP, line * .8), 1.


def under(look, dark=.55):
    return lambda p, a: tuple(c * dark for c in mix(*look(p, a)[:2], .35))


# --- Body --------------------------------------------------------------------
hips = Loft((Vector((-168, 0, 252)), 14, 14, 16), (Vector((-154, 0, 248)), 31, 32, 36), (Vector((-122, 0, 243)), 43, 47, 48), (Vector((-80, 0, 240)), 41, 47, 42),
            (Vector((-36, 0, 240)), 36, 43, 38), (Vector((4, 0, 240)), 34, 42, 40), (Vector((20, 0, 240)), 22, 26, 26))
part = Part("Hips", SPINE)
part.skin(hips, under(coat), 11, 14)
part.fur(hips, 9, 13, 44, 12, coat, .22, closed=False, u0=.08, u1=.97)
part.done()

chest = Loft((Vector((-46, 0, 242)), 26, 30, 26), (Vector((-26, 0, 241)), 37, 43, 40), (Vector((8, 0, 239)), 42, 49, 52), (Vector((48, 0, 236)), 48, 57, 66),
             (Vector((84, 0, 238)), 49, 62, 70), (Vector((112, 0, 246)), 40, 54, 56), (Vector((134, 0, 256)), 24, 32, 34))


def bib(p, theta):
    root, tip, size = coat(p, theta, .55 - .35 * step(70, 120, p.x))
    return root, tip, size * (1 + .25 * step(60, 110, p.x))


part = Part("Chest", SPINE)
part.skin(chest, under(bib), 11, 16)
part.fur(chest, 9, 14, 46, 12.5, bib, .22, closed=False, u0=.04, u1=.92)
# Withers: a crest of longer locks where the shoulder blades meet
for i in range(9):
    for s in (-1, 0, 1):
        p, n, along = chest.frame(3.1 + i * .22, s * .20 + rng.uniform(-.05, .05))
        part.tuft(p - n * 2, -along + n * .55, n, 40 + 10 * math.sin(i / 8 * math.pi), 9, 6, INK, mix(DEEP, RUST, .4 + .3 * abs(s)), -.10)
part.done()

neck = Loft((NECK + Vector((-26, 0, -22)), 34, 36, 40), (NECK + Vector((2, 0, 0)), 45, 44, 52), (NECK + Vector((30, 0, 32)), 40, 36, 44), (NECK + Vector((50, 0, 62)), 32, 30, 34),
            (NECK + Vector((68, 0, 90)), 25, 26, 27), (NECK + Vector((78, 0, 104)), 14, 14, 15))


def mane(p, theta):
    c = math.cos(theta)
    if c < .12:
        return SHADE, SNOW if c < -.3 else CREAM, 1.12 + .22 * step(0, -1, c)
    line = step(.86, .98, c)
    return mix(DEEP, INK, line), mix(mix(CREAM, BRIGHT, step(.12, .40, c)), DEEP, line * .8), 1.


def throat(p, theta):
    # Short above the collar, or it would be buried
    root, tip, size = mane(p, theta)
    return root, tip, size * (1 - .42 * step(50, 64, (p - NECK).dot(Vector((.6, 0, .8)))))


part = Part("Neck", NECK)
part.skin(neck, under(mane), 9, 14)
part.fur(neck, 9, 13, 48, 12, throat, .42, curl=-.16, thick=6, closed=False, u0=.06, u1=.93)
# The bib hangs down over the chest in long pointed locks
for r in range(4):
    for j in range(7):
        th = math.pi + (j - 3 + rng.uniform(-.2, .2)) * .30
        p, n, along = neck.frame(1.0 + r * .72, th)
        part.tuft(p - n * 3, -along * .8 + n * .65 - Z * .45, n, 62 - r * 7, 12.5, 8, SHADE, SNOW, -.13)
# Collar: a gold ring with white plates, and a pendant that holds a flame
band, normals = [], []
for j in range(26):
    p, n, along = neck.frame(2.75 + .16 * math.cos(math.tau * j / 26), math.tau * j / 26)
    band.append(p + n * 13)
    normals.append(n)
part.ring(band, 5.0, GOLD, "FoxGold", 6, normals=normals)
for off in (-7.5, 7.5):
    part.ring([p + (Vector((.62, 0, .78))) * off for p in band], 2.2, OLDGOLD, "FoxGold", 4, normals=normals)
for j in range(1, 26, 2):
    p, n = band[j], normals[j]
    if n.x > -.3:
        down = Vector((-.60, 0, -.80))
        down = (down - n * down.dot(n)).normalized()
        big = 1 + .7 * step(.3, 1, n.x)
        part.spike(p + n * 2.5 + down * 3, down + n * .15, n, 20 * big, 6.4 * big, 2.4, WHITE, None, "FoxMask", .05)
        part.spike(p + n * 3.8 + down * 2, down + n * .15, n, 8 * big, 2.4, 2.0, GOLD, None, "FoxGold", .05)
front = min(band, key=lambda p: -p.x + p.z * .2)
gem = front + Vector((7, 0, -15))
for a in range(8):
    w = math.tau * a / 8
    part.spike(gem + Vector((2, 0, 0)), Vector((-.1, math.sin(w), math.cos(w))), X, 21 if a % 2 == 0 else 14, 5, 3, GOLD, None, "FoxGold")
part.blob(gem + Vector((4, 0, 0)), (5.5, 7.5, 7.5), (.75, 1, .3), "FoxFlame", 5, 8)
part.done()

# --- Head --------------------------------------------------------------------
skull = Loft((Vector((-20, 0, 2)), 14, 14, 14), (Vector((-8, 0, 6)), 27, 26, 24), (Vector((14, 0, 10)), 35, 31, 29), (Vector((36, 0, 7)), 35, 29, 27), (Vector((56, 0, 1)), 26, 23, 20),
             (Vector((74, 0, -6)), 17, 16, 9), (Vector((96, 0, -11)), 12.5, 11.5, 6), (Vector((118, 0, -13)), 10, 9, 6), (Vector((130, 0, -13)), 6, 6, 5))


def face(p, theta):
    c = math.cos(theta)
    low = step(.30, -.05, c - .25 * step(60, 110, p.x))
    return mix(DEEP, SHADE, low), mix(mix(RUST, BRIGHT, .5), SNOW, low), 1.


part = Part("Head")
part.skin(skull, lambda p, a: tuple(c * .8 for c in mix(*face(p, a)[:2], .6)), 15, 16)
part.fur(skull, 4, 14, 30, 8.5, lambda p, a: face(p, a) if p.x < -4 or abs(math.remainder(a, math.tau)) > 1.35 else None, .30, u0=.0, u1=.46, curl=-.12)
# Cheek ruffs sweep back in three fans, longest at the bottom
for s in (-1, 1):
    for r, (x, high, long, size) in enumerate(((22, 1.45, 58, 11), (32, 1.75, 54, 10.5), (42, 2.05, 44, 9.5), (12, 1.10, 46, 10))):
        for j in range(4):
            th = s * (high + (j - 1.5) * .24)
            p, n, along = skull.frame(skull.u_of_x(x - j * 2), th)
            d = Vector((-1, s * (.62 - .06 * r), -.30 - .13 * j + .25 * (r == 3)))
            part.tuft(p - n * 3, d, n, long * (1 - .10 * abs(j - 1.5)), size, 5.5, mix(SHADE, RUST, .5 if r in (0, 3) else 0),
                      SNOW if r in (1, 2) else BRIGHT if r == 3 else CREAM, .06)
    # Whisker pads and fangs
    part.blob((112, 6.5 * s, -17), (11, 5.2, 5), SNOW, nu=5, nt=8)
    part.spike(Vector((112, 7.2 * s, -19)), Vector((.12, .10 * s, -1)), X, 15, 2.6, 3.0, (.90, .84, .70), None, "FoxMask", -.09)
    for j in range(4):
        part.spike(Vector((101 - j * 7, 9.2 * s + j * 1.2 * s, -17)), Vector((0, .1 * s, -1)), X, 5, 1.7, 2, (.86, .78, .62), None, "FoxMask", steps=2)
part.blob((132, 0, -10), (6.5, 6.5, 5), BLACK, "FoxMask", 6, 8)

# The mask: porcelain that follows the skull, swept back into points above the cheeks
MASK_IN, MASK_OUT = 1.0, 5.0


def on_mask(s, w):
    """s runs from the back edge to the nose, w across from -1 to 1"""
    back = 20 - 30 * abs(w) ** 2.4 - 16 * max(0, 1 - abs(w) * 3.2)
    x = back + (117 - back) * s
    wide = .74 + .66 * math.sin(math.pi * min(1, s * 1.15 + .10)) ** 1.0 - .42 * step(.45, .8, s)
    wide += .30 * step(.35, 0, s) * abs(w)
    return x, w * wide


def on_skull(x, theta, lift):
    p, n, _ = skull.frame(skull.u_of_x(x), theta)
    return p + n * lift, n


nu, nt = 16, 14
points, colors, rim, rim_n = [], [], [], []
for i in range(nu + 1):
    for j in range(nt + 1):
        w = 2 * j / nt - 1
        edge = 1 if i in (0, nu) or j in (0, nt) else 0
        x, th = on_mask(i / nu, w)
        ridge = 2.2 * max(0, 1 - abs(w) * 4) * step(.2, .5, i / nu)
        p, n = on_skull(x, th, MASK_OUT - edge * 1.2 + ridge)
        points.append(p)
        blush = step(.55, 1., abs(w)) * step(.55, .2, i / nu)
        colors.append(mix(WHITE, (.62, .50, .36), blush * .5 + .25 * edge))
grid = lambda i, j: i * (nt + 1) + j
faces = [(grid(i, j), grid(i + 1, j), grid(i + 1, j + 1), grid(i, j + 1)) for i in range(nu) for j in range(nt)]
part.add(points, faces, colors, "FoxMask", True)
border = [(0, j) for j in range(nt)] + [(i, nt) for i in range(nu)] + [(nu, j) for j in range(nt, 0, -1)] + [(i, 0) for i in range(nu, 0, -1)]
for i, j in border:
    p, n = on_skull(*on_mask(i / nu, 2 * j / nt - 1), MASK_OUT - 1.6)
    rim.append(p)
    rim_n.append(n)
part.ring(rim, 1.7, GOLD, "FoxGold", 5, normals=rim_n)


def decal(shape, lift, color, slot, hub=None):
    """A flat shape on the mask, given as (x, theta)"""
    pts = [on_skull(x, th, lift)[0] for x, th in shape]
    middle = hub or (sum(p[0] for p in shape) / len(shape), sum(p[1] for p in shape) / len(shape))
    pts.append(on_skull(*middle, lift + .8)[0])
    n = len(shape)
    part.add(pts, [(i, (i + 1) % n, n) for i in range(n)], color, slot)


def almond(s, grow, tall=1.):
    """The eye slants from the nose up to the back"""
    out = []
    for k in range(14):
        a = math.tau * k / 14
        e, f = math.cos(a), math.sin(a)
        f *= (1 - .45 * abs(e)) * (.75 if f > 0 else 1.05)
        x, th = 51 + (15 + grow) * e, .80 - .15 * e
        out.append((x, s * (th - (.150 * tall + grow * .016) * f)))
    return out


for s in (-1, 1):
    decal(almond(s, 3.4), MASK_OUT + 1.5, BLACK, "FoxMask")
    decal(almond(s, 0), MASK_OUT + 2.9, (.55, 1, .2), "FoxFlame")
    slit = [(53 + 2.2 * math.cos(math.tau * k / 8), s * (.80 - .115 * math.sin(math.tau * k / 8))) for k in range(8)]
    decal(slit, MASK_OUT + 4.0, BLACK, "FoxMask")
    # Red brush strokes under the eye and on the brow
    decal([(76, s * .98), (56, s * 1.16), (38, s * 1.30), (10, s * 1.12), (36, s * 1.17), (56, s * 1.05)], MASK_OUT + 1.2, RED, "FoxMask", (46, s * 1.16))
    decal([(72, s * .38), (52, s * .52), (34, s * .66), (8, s * .84), (30, s * .52), (52, s * .38)], MASK_OUT + 1.2, RED, "FoxMask", (44, s * .52))
    decal([(100, s * .55), (88, s * .85), (78, s * .95), (88, s * .70)], MASK_OUT + 1.2, OLDGOLD, "FoxGold")
# Flame sign on the forehead
decal([(48, 0), (38, .16), (30, .13), (22, .20), (14, .06), (6, 0), (14, -.06), (22, -.20), (30, -.13), (38, -.16)], MASK_OUT + 1.3, RED, "FoxMask", (30, 0))
decal([(42, 0), (34, .07), (24, 0), (34, -.07)], MASK_OUT + 2.6, (.7, 1, .5), "FoxFlame")
# Crown of blades between the ears
for k in range(-3, 4):
    p, n = on_skull(9 - abs(k) * 2.5, k * .185, 2)
    d = Vector((-.62 - .05 * abs(k), k * .13, 1))
    high = (44, 32, 24, 15)[abs(k)]
    part.spike(p, d, X + Z * .4, high, 4.6 - .5 * abs(k), 2.0, GOLD, WHITE if k == 0 else GOLD, "FoxGold", -.10, 5)
band = [on_skull(11 - abs(k) * 1.4, k * .11, 3.5)[0] for k in range(-7, 8)]
part.ring(band, 2.8, GOLD, "FoxGold", 6, closed=False)
part.blob(on_skull(13, 0, 6.5)[0], (3.5, 4, 5), (.8, 1, .1), "FoxFlame", 5, 6)
part.done()

jaw = Loft((Vector((2, 0, -4)), 12, 5, 7), (Vector((22, 0, -5)), 14, 4.5, 7), (Vector((44, 0, -5)), 10, 4, 6), (Vector((66, 0, -4)), 8, 3.5, 5), (Vector((78, 0, -3)), 4.5, 2.5, 3))
part = Part("Jaw")
part.skin(jaw, lambda p, a: (.10, .012, .015) if math.cos(a) > .6 else mix(SHADE, SNOW, .7), 8, 10)
for s in (-1, 1):
    part.spike(Vector((70, 5.5 * s, -2)), Vector((.1, .12 * s, 1)), X, 11, 2.1, 2.5, (.90, .84, .70), None, "FoxMask", -.08)
    for j in range(4):
        part.spike(Vector((60 - j * 8, (7.2 + j) * s, -2)), Vector((0, .1 * s, 1)), X, 4.5, 1.6, 2, (.86, .78, .62), None, "FoxMask", steps=2)
    for j in range(4):
        part.tuft(Vector((18 + j * 9, 8 * s, -9)), Vector((-1, .28 * s, -.62)), Vector((0, .4 * s, -1)), 24 - j * 3, 6, 3, SHADE, SNOW, -.05)
part.spike(Vector((6, 0, -.5)), Vector((1, 0, .02)), Z, 62, 6, 1.6, (.45, .06, .06), (.60, .12, .10), "FoxMask", .01)
part.done()

# Left ear: a folded cup, black behind and cream inside. The pivot is its root.
part = Part("Ear")
HIGH = 66
outer, inner, side = [], [], 9
for i in range(8):
    t = i / 7
    wide = 21 * (1 - t) ** .72 * (1 + .55 * t)
    deep = 15 * (1 - t) ** .6
    center = Vector((-4 - 16 * t * t, 7 * t + 5 * t * t, HIGH * t - 5))
    for j in range(side):
        a = math.pi * (j / (side - 1)) - math.pi / 2
        # Opens forward and a little outwards
        across, ahead = Vector((-.35, .94, 0)), Vector((.94, .35, 0))
        q = center + across * wide * math.sin(a) - ahead * deep * (math.cos(a) - .25)
        outer.append(q)
        inner.append(q + ahead * (2.6 * (1 - t) + .4) * (.4 + math.cos(a)))
mesh_faces = [(i * side + j, i * side + j + 1, (i + 1) * side + j + 1, (i + 1) * side + j) for i in range(7) for j in range(side - 1)]
part.add(outer, mesh_faces, [mix(mix(DEEP, RUST, .5), BLACK, step(.15, .55, i / 7)) for i in range(8) for _ in range(side)], smooth=True)
part.add(inner, [f[::-1] for f in mesh_faces], [mix((.20, .075, .055), INK, step(.5, 1, i / 7)) for i in range(8) for _ in range(side)], smooth=True)
for i in range(6):
    for j in range(2):
        k = (1, side - 2)[j]
        p = inner[i * side + k]
        part.tuft(p, Vector((.30, (.55, -.35)[j], 1.2)), Vector((1, .3, 0)), 30 - 2.5 * i, 5.2, 2.6, SHADE, SNOW, -.04)
for i in range(9):
    a = math.pi * 2 * i / 9
    part.tuft(Vector((-6 + 10 * math.cos(a), 17 * math.sin(a), -9)), Vector((-.55 + .3 * math.cos(a), .4 * math.sin(a), 1)), Vector((math.cos(a), math.sin(a), 0)), 25, 7.5, 3.4, DEEP, BRIGHT, -.05)
for t in (.30, .42):
    # Two gold rings through the outer edge
    p = outer[int(t * 7 + .5) * side + side - 1]
    part.ring([p + Vector((math.cos(w) * 1.2, math.cos(w) * 4.5, math.sin(w) * 4.5)) for w in (math.tau * k / 8 for k in range(8))], 1.2, GOLD, "FoxGold", 4)
part.done()


# --- Legs, left side ---------------------------------------------------------
def between(a, b, *rows, ahead=()):
    """Loft along a bone. Rows are (share, width, front, back)"""
    out = []
    for i, (t, *size) in enumerate(rows):
        p = a.lerp(b, t)
        if i < len(ahead):
            p = p + X * ahead[i]
        out.append((p, *size))
    return Loft(*out)


def limb(dark_from, dark_to, shade=RUST):
    """Rust that ends in black stockings below a height"""
    def look(p, theta):
        inside = step(-.35, -.85, math.sin(theta))
        dark = step(dark_from, dark_to, p.z)
        root = mix(mix(DEEP, SHADE, inside), BLACK, dark)
        tip = mix(mix(mix(shade, BRIGHT, .4), CREAM, inside * .8), ASH, dark)
        return root, tip, 1 - .15 * dark
    return look


def feathers(part, a, b, count, back, length, look):
    """Long locks behind the leg"""
    for j in range(count):
        t = j / max(1, count - 1)
        for s in (-1, 1):
            p = a.lerp(b, .1 + .8 * t) - X * back + Y * 3 * s
            root, tip, size = look(p, 0)
            part.tuft(p, Vector((-.75, .18 * s, -1)), -X, length * (1 - .45 * t) * rng.uniform(.85, 1.15), 7.5, 4, root, tip, -.10)


def bangle(part, loft, u, lift, tilt=.12):
    band, normals = [], []
    for j in range(14):
        th = math.tau * j / 14
        p, n, _ = loft.frame(u + tilt * math.cos(th), th)
        band.append(p + n * lift)
        normals.append(n)
    axis = (loft.at(u + .1, 0) - loft.at(u - .1, 0)).normalized()
    part.ring(band, 2.7, GOLD, "FoxGold", 6, normals=normals)
    for off in (-5, 5):
        part.ring([p + axis * off for p in band], 1.4, OLDGOLD, "FoxGold", 4, normals=normals)
    for j in range(0, 14, 2):
        part.spike(band[j] + normals[j] * 1.5, axis, normals[j], 13, 3.2, 1.4, WHITE, None, "FoxMask", .03, 3)


def paw(part, ankle, toe, look, wide):
    """Foot from the ankle to the ground: four toes with claws"""
    loft = Loft((ankle + Z * 4, wide * .66, 9, 9), (ankle.lerp(toe, .45) + Z * 5, wide * .72, 9, 9), (toe + Vector((-8, 0, 13)), wide * .98, 11, 10), (toe + Vector((0, 0, 7)), wide * .85, 9, 7))
    part.skin(loft, under(look, .9), 7, 12)
    part.fur(loft, 4, 9, 19, 6, look, .22, u0=.0, u1=.80)
    for k in range(4):
        side = (k - 1.5) * wide * .52
        ahead = 8 - 4.5 * abs(k - 1.5)
        spot = toe + Vector((ahead, side, 0))
        part.blob(spot + Z * 7, (12.5, wide * .30, 8), mix(BLACK, ASH, .35), nu=6, nt=8, bottom=.82)
        part.tuft(spot + Vector((-8, 0, 12)), Vector((1, 0, .06)), Z, 17, 4.6, 3.2, INK, ASH, -.22)
        part.spike(spot + Vector((9, 0, 7)), Vector((1, 0, .05)), Z, 15, 2.2, 2.8, (.30, .22, .15), (.85, .72, .48), "FoxMask", -.22)


# Front leg. The shoulder reaches up beside the withers.
look = limb(150, 95)
upper = between(SHOULDER, ELBOW, (-.42, 12, 16, 16), (-.22, 20, 27, 25), (.18, 20, 27, 26), (.62, 15, 18, 20), (1., 11.5, 13, 14), (1.14, 7, 8, 8), ahead=(-4, -2, 0, 0, 0, 0))
part = Part("LegFrontUpper", SHOULDER)
part.skin(upper, under(look), 9, 12)
part.fur(upper, 7, 11, 33, 9.5, look, .22, back=False, u0=.04, u1=.86)
feathers(part, SHOULDER.lerp(ELBOW, .4), ELBOW, 4, 14, 36, look)
part.done()
lower = between(ELBOW, WRIST, (-.10, 8, 9, 9), (.04, 12, 13, 13), (.35, 10, 11.5, 11), (.72, 8, 8.5, 8.5), (1., 8.4, 9, 8.5), (1.07, 5, 5, 5))
part = Part("LegFrontLower", ELBOW)
part.skin(lower, under(look, .8), 8, 11)
part.fur(lower, 7, 8, 23, 6.5, look, .16, back=False, u0=.02, u1=.95)
feathers(part, ELBOW.lerp(WRIST, .02), ELBOW.lerp(WRIST, .62), 5, 8, 27, look)
bangle(part, lower, 3.0, 5)
part.done()
look = limb(500, 400)
part = Part("PawFront", WRIST)
paw(part, WRIST, Vector((90, 44, 0)), look, 14.5)
part.done()

# Rear leg
look = limb(120, 70)
upper = between(HIP, KNEE, (-.40, 15, 24, 30), (-.14, 24, 39, 44), (.24, 25, 38, 40), (.65, 18.5, 24, 24), (1., 12, 15, 15), (1.15, 6, 8, 8), ahead=(-4, -4, -3, 0, 0, 0))
part = Part("LegRearUpper", HIP)
part.skin(upper, under(look), 9, 13)
part.fur(upper, 7, 13, 37, 10.5, look, .22, back=False, u0=.04, u1=.86)
feathers(part, HIP.lerp(KNEE, .3) - X * 16, KNEE - X * 6, 4, 14, 38, look)
part.done()
lower = between(KNEE, HOCK, (-.10, 8, 9, 9), (.06, 13, 15, 16), (.38, 10.5, 12, 14), (.75, 7, 7.5, 9), (1., 7.6, 8, 10), (1.09, 4.5, 5, 5))
part = Part("LegRearLower", KNEE)
part.skin(lower, under(look, .8), 8, 11)
part.fur(lower, 6, 8, 25, 7, look, .16, back=False, u0=.02, u1=.93)
feathers(part, KNEE.lerp(HOCK, .1), KNEE.lerp(HOCK, .7), 4, 10, 28, look)
part.done()
look = limb(500, 400)
part = Part("PawRear", HOCK)
paw(part, HOCK, Vector((-122, 44, 0)), look, 13.5)
heel = Loft((HOCK + Vector((-2, 0, 6)), 6, 8, 9), (HOCK + Vector((3, 0, -12)), 7.6, 9, 9), (HOCK + Vector((9, 0, -34)), 7.6, 8, 8), (HOCK + Vector((13, 0, -52)), 7, 7, 7))
bangle(part, heel, 1.15, 4.5)
part.done()


# --- Tail --------------------------------------------------------------------
# Three links along +X, and a flame. All nine tails share them.
def plume(stages):
    def look(p, theta):
        for (x0, r0, t0), (x1, r1, t1) in zip(stages, stages[1:]):
            if p.x <= x1:
                k = (p.x - x0) / (x1 - x0)
                return mix(r0, r1, k), mix(t0, t1, k), 1.
        return stages[-1][1], stages[-1][2], 1.
    return look


a, b, c = SEGMENTS
links = (
    ("TailRoot", a, ((-10, 8), (4, 11), (50, 15), (94, 20), (119, 13)), ((-10, INK, DEEP), (40, DEEP, RUST), (121, DEEP, BRIGHT)), 6, 8, 37, 10.5),
    ("TailMid", b, ((-14, 12), (0, 20), (56, 27), (102, 29), (134, 18)), ((-14, DEEP, RUST), (55, DEEP, BRIGHT), (136, INK, mix(RUST, DEEP, .5))), 7, 9, 48, 14.5),
    ("TailTip", c, ((-14, 15), (0, 27), (32, 25), (68, 15), (92, 6), (101, 1)), ((-14, BLACK, INK), (18, BLACK, mix(INK, SHADE, .3)), (34, SHADE, CREAM), (101, CREAM, SNOW)), 6, 9, 50, 12.5),
)
for name, length, rings, stages, rows, count, long, wide in links:
    look = plume(stages)
    tube = Loft(*[(Vector((x, 0, 0)), r, r, r) for x, r in rings])
    part = Part(name)
    part.skin(tube, under(look, .7), 6, 9)
    part.fur(tube, rows, count, long, wide, look, .30, back=False, curl=-.16, thick=5, u0=.0, u1=.93)
    if name == "TailTip":
        # Strands of foxfire between the pale locks
        for j in range(7):
            p, n, along = tube.frame(1.5 + .32 * (j % 4), math.tau * j / 7 + .3)
            part.tuft(p, along + n * .34, n, 54, 4.6, 3, (.15, 0, j / 7), (1, 0, j / 7), -.17, "FoxFlame")
    part.done()

part = Part("Flame")
part.blob((2, 0, 0), (17, 11, 11), (.95, 0, .5), "FoxFlame", 6, 8)
for j in range(11):
    big = j < 5
    w = math.tau * j / (5 if big else 6) + (0 if big else .5)
    n = Vector((0, math.cos(w), math.sin(w)))
    part.tuft(Vector((-8, 0, 0)) + n * (4 if big else 9), X + n * (.10 if big else .42), n, rng.uniform(58, 74) if big else rng.uniform(34, 46), 10 if big else 7, 5,
              (.95, 0, j / 11), (.05, 0, j / 11), -.11 if big else -.20, "FoxFlame", steps=5)
part.done()


# --- Preview -----------------------------------------------------------------
def previews():
    scene = bpy.context.scene

    def place(name, matrix):
        obj = Part.built[name].copy()
        bpy.context.collection.objects.link(obj)
        obj.matrix_world = Matrix.Diagonal((.01, .01, .01, 1)) @ matrix @ Matrix.Diagonal((100, 100, 100, 1))

    tilt = Matrix.Rotation(math.radians(9), 4, "Y")
    head = Matrix.Translation(HEAD) @ tilt
    for name, spot in (("Hips", SPINE), ("Chest", SPINE), ("Neck", NECK)):
        place(name, Matrix.Translation(spot))
    place("Head", head)
    place("Jaw", head @ Matrix.Translation(JAW) @ Matrix.Rotation(math.radians(8), 4, "Y"))
    for s in (1, -1):
        flip = Matrix.Diagonal((1, s, 1, 1))
        place("Ear", head @ flip @ Matrix.Translation(EAR) @ Matrix.Rotation(math.radians(-14), 4, "X"))
        for name, spot in (("LegFrontUpper", SHOULDER), ("LegFrontLower", ELBOW), ("PawFront", WRIST), ("LegRearUpper", HIP), ("LegRearLower", KNEE), ("PawRear", HOCK)):
            place(name, flip @ Matrix.Translation(spot))
    for i in range(9):
        side = (i - 4) / 4
        p = Vector(TAIL)
        yaw, pitch = side * 1.05, .95 - abs(side) * .72 + (.22 if i % 2 else 0)
        for k, (name, length) in enumerate(zip(("TailRoot", "TailMid", "TailTip", "Flame"), (*SEGMENTS, 0))):
            y, q = yaw * (.55 + .30 * k), pitch * (.35 + .42 * k)
            d = Vector((-math.cos(y) * math.cos(q), math.sin(y) * math.cos(q), math.sin(q)))
            place(name, Matrix.Translation(p) @ d.to_track_quat("X", "Z").to_matrix().to_4x4())
            p = p + d * length
    for obj in Part.built.values():
        obj.hide_render = True
    ground = bpy.data.meshes.new("Floor")
    ground.from_pydata([(-60, -60, 0), (60, -60, 0), (60, 60, 0), (-60, 60, 0)], [], [(0, 1, 2, 3)])
    mat = bpy.data.materials.new("Floor")
    mat.use_nodes = True
    mat.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (.10, .095, .09, 1)
    ground.materials.append(mat)
    bpy.context.collection.objects.link(bpy.data.objects.new("Floor", ground))
    for spot, power, size, color in (((8, -5, 9), 2600, 3, (1, .86, .66)), ((4, 9, 5), 900, 5, (.6, .75, 1)), ((-9, 2, 7), 2400, 3, (1, .7, .4))):
        lamp = bpy.data.objects.new("Lamp", bpy.data.lights.new("Lamp", "AREA"))
        lamp.data.energy, lamp.data.size, lamp.data.color, lamp.location = power, size, color, spot
        lamp.rotation_euler = (Vector((0, 0, 2)) - lamp.location).to_track_quat("-Z", "Y").to_euler()
        bpy.context.collection.objects.link(lamp)
    world = scene.world = bpy.data.worlds.new("World")
    world.use_nodes = True
    world.node_tree.nodes["Background"].inputs[0].default_value = (.42, .36, .30, 1)
    world.node_tree.nodes["Background"].inputs[1].default_value = .55
    camera = scene.camera = bpy.data.objects.new("Camera", bpy.data.cameras.new("Camera"))
    bpy.context.collection.objects.link(camera)
    scene.render.engine = "BLENDER_EEVEE_NEXT"
    scene.eevee.taa_render_samples = 24
    scene.view_settings.view_transform = "AgX"
    scene.render.resolution_x, scene.render.resolution_y = 1200, 800
    PREVIEW.mkdir(parents=True, exist_ok=True)
    for name, eye, at, lens in (("quarter", (8.5, 6.5, 3.4), (-.3, 0, 2.4), 38), ("side", (0, 13, 2.6), (-.4, 0, 2.4), 42), ("front", (12, 0, 2.6), (0, 0, 2.5), 48), ("back", (-10, -5, 4.2), (0, 0, 2.4), 38),
                                ("face", (5.2, 1.5, 4.0), (2.2, 0, 3.4), 60), ("legs", (4.5, 4.5, 1.6), (.1, 0, 1.1), 42), ("far", (26, 14, 3), (0, 0, 2.3), 50)):
        camera.location, camera.data.lens = eye, lens
        camera.rotation_euler = (Vector(at) - Vector(eye)).to_track_quat("-Z", "Y").to_euler()
        scene.render.filepath = str(PREVIEW / f"{name}.png")
        bpy.ops.render.render(write_still=True)


count = {name: len(obj.data.polygons) for name, obj in Part.built.items()}
twice = [name for name in count if name.startswith(("Leg", "Paw", "Ear"))]
nine = [name for name in count if name.startswith("Tail") or name == "Flame"]
print("FOX total", sum(n * (2 if k in twice else 9 if k in nine else 1) for k, n in count.items()))
if PREVIEW:
    previews()
