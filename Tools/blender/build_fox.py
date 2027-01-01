"""Sorrel, the Nine-Tailed Fox: every part of the first boss, with its pivot at the joint.
Chunky and faceted like the heroes: few big shapes, flat colours, no fur. She wears the white mask and the red cord of a shrine fox.
Run with Blender -b --factory-startup --python Tools/blender/build_fox.py [-- <folder for previews>]
Centimeters in this file, meters in the GLB, +X forward, +Y left. Import with Tools/unreal/import_fox.py.
Vertex colors hold the square root of the paint. On the flame slot they hold heat, "always lit" and a random value.
The joints below must match UDuckFoxRigComponent. Both parts at a joint end in a dome around it, so that no bend opens a gap.
"""
import math
import sys
from pathlib import Path
import bmesh
import bpy
from mathutils import Matrix, Vector

OUT = Path(__file__).resolve().parents[2] / "AssetsStaging/Meshes"
PREVIEW = Path(sys.argv[sys.argv.index("--") + 1]) if "--" in sys.argv else None
X, Y, Z = Vector((1, 0, 0)), Vector((0, 1, 0)), Vector((0, 0, 1))

SPINE, NECK, HEAD = Vector((-10, 0, 240)), Vector((98, 0, 262)), Vector((166, 0, 352))
JAW, EAR = Vector((38, 0, -20)), Vector((6, 17, 33))
SHOULDER, ELBOW, WRIST = Vector((84, 40, 226)), Vector((56, 46, 160)), Vector((78, 44, 52))
HIP, KNEE, HOCK = Vector((-112, 34, 236)), Vector((-84, 46, 152)), Vector((-140, 44, 76))
TAIL = Vector((-158, 0, 262))
SEGMENTS = (106, 120, 108)

COAT, DEEP, LIGHT = (.64, .150, .022), (.33, .055, .012), (.80, .26, .050)
CREAM, SHADE, SOCK, TOE = (.88, .69, .45), (.62, .42, .24), (.050, .026, .032), (.10, .055, .06)
WHITE, BONE, RED, BLACK, TONGUE = (.90, .86, .78), (.88, .80, .62), (.60, .030, .018), (.012, .009, .012), (.62, .12, .12)
TEAL = (.02, .30, .26)
GOLD, OLDGOLD = (.95, .55, .13), (.50, .24, .05)


def tone(color, p):
    """Dark at the feet, bright at the head"""
    k = .62 + .62 * min(1, max(0, (p.z - 60) / 300))
    return tuple(c * k for c in color)


class Loft:
    """A tube through rows of (center, half width, top, bottom). Theta is 0 on top and pi/2 on the left."""

    def __init__(self, *rows):
        self.rows = [(Vector(r[0]), r[1], r[2], r[3] if len(r) > 3 else r[2]) for r in rows]
        self.ups = []
        for i in range(len(rows)):
            along = (self.rows[min(i + 1, len(rows) - 1)][0] - self.rows[max(i - 1, 0)][0]).normalized()
            self.ups.append(along.cross(Y).normalized())

    def at(self, u, theta):
        i = min(max(int(u), 0), len(self.rows) - 2)
        points = []
        for k in (i, i + 1):
            c, wide, top, low = self.rows[k]
            points.append(c + Y * math.sin(theta) * wide + self.ups[k] * math.cos(theta) * (top if math.cos(theta) > 0 else low))
        return points[0].lerp(points[1], u - i)

    def frame(self, u, theta):
        """Position, outward normal and the direction towards the end of the tube"""
        last = len(self.rows) - 1
        along = self.at(min(u + .1, last), theta) - self.at(max(u - .1, 0), theta)
        n = (self.at(u, theta + .05) - self.at(u, theta - .05)).cross(along).normalized()
        p = self.at(u, theta)
        i = min(int(u), last - 1)
        return p, n if n.dot(p - self.rows[i][0].lerp(self.rows[i + 1][0], u - i)) > 0 else -n, along.normalized()

    def u_of_x(self, x):
        for i, (a, b) in enumerate(zip(self.rows, self.rows[1:])):
            if x <= b[0].x:
                return i + max(0, (x - a[0].x) / (b[0].x - a[0].x))
        return len(self.rows) - 1


def dome(center, out, wide, top, low=None, first=True, steps=(25, 55, 80)):
    """Rows of a rounded end around a joint. Put them before the other rows (first) or behind them."""
    low = top if low is None else low
    reach = min(wide, top, low)
    rows = [(Vector(center) + Vector(out).normalized() * reach * math.sin(math.radians(a)), *(r * math.cos(math.radians(a)) for r in (wide, top, low))) for a in steps]
    return rows[::-1] if first else rows


class Part:
    built = {}

    def __init__(self, name, pivot=(0, 0, 0)):
        self.name, self.pivot = name, Vector(pivot)
        self.v, self.f, self.c, self.slot = [], [], [], []

    def add(self, points, faces, colors, slot="FoxFur"):
        """One color for all, or one per face. On the flame slot a list is one per point."""
        base = len(self.v)
        self.v += [Vector(p) for p in points]
        for i, face in enumerate(faces):
            self.f.append(tuple(base + k for k in face))
            self.c.append([colors] * len(face) if isinstance(colors, tuple) else [colors[k] for k in face] if slot == "FoxFlame" else [colors[i]] * len(face))
            self.slot.append(slot)

    def tube(self, loft, paint, sides=8, slot="FoxFur"):
        """paint is a color or paint(center of the face, theta, row)"""
        rows, faces, colors = len(loft.rows), [], []
        points = [loft.at(i, math.tau * (j + .5) / sides) for i in range(rows) for j in range(sides)]
        for i in range(rows - 1):
            for j in range(sides):
                k = (j + 1) % sides
                face = (i * sides + j, i * sides + k, (i + 1) * sides + k, (i + 1) * sides + j)
                faces.append(face)
                theta = math.remainder(math.tau * (j + 1) / sides, math.tau)
                colors.append(paint(sum((points[q] for q in face), Vector()) / 4, theta, i) if callable(paint) else paint)
        faces += [tuple(range(sides)), tuple(range((rows - 1) * sides, rows * sides))]
        # The ends take the color of the underside
        colors += [colors[sides // 2 - 1], colors[sides // 2 - 1 - sides]]
        self.add(points, faces, colors, slot)

    def lock(self, p, d, n, length, width, thick, color, under=None, curl=0., slot="FoxFur", at=.35):
        """One big wedge of fur: a closed blade with a ridge that is widest at a third and ends in a point"""
        d = d.normalized()
        n = (n - d * n.dot(d)).normalized()
        side = n.cross(d)
        p = Vector(p)
        mid = p + d * length * at + n * length * curl * .3
        tip = p + d * length + n * length * curl
        points = [p - side * width * .7, p + n * thick * .8, p + side * width * .7, p - n * thick * .5,
                  mid - side * width, mid + n * thick, mid + side * width, mid - n * thick * .6, tip]
        faces = [(0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7), (4, 5, 8), (5, 6, 8), (6, 7, 8), (7, 4, 8), (3, 2, 1, 0)]
        under = under or color
        self.add(points, faces, [color, color, under, under, color, color, under, under, under], slot)

    def spike(self, p, tip, wide, color, slot="FoxMask", sides=4, flat=1.):
        p, tip = Vector(p), Vector(tip)
        d = (tip - p).normalized()
        a = d.cross(Y if abs(d.y) < .8 else X).normalized()
        b = a.cross(d)
        ring = [p + (a * math.cos(w) + b * math.sin(w) * flat) * wide for w in (math.tau * j / sides for j in range(sides))]
        self.add(ring + [tip], [(j, (j + 1) % sides, sides) for j in range(sides)] + [tuple(range(sides))], color, slot)

    def ball(self, center, radii, paint, slot="FoxFur", rows=4, sides=8):
        points, faces, colors = [], [], []
        for i in range(rows + 1):
            a = math.pi * i / rows
            for j in range(sides):
                b = math.tau * (j + .5) / sides
                points.append(Vector(center) + Vector((radii[0] * math.sin(a) * math.cos(b), radii[1] * math.sin(a) * math.sin(b), radii[2] * math.cos(a))))
        for i in range(rows):
            for j in range(sides):
                k = (j + 1) % sides
                face = (i * sides + j, (i + 1) * sides + j, (i + 1) * sides + k, i * sides + k)
                faces.append(face)
                colors.append(paint(sum((points[q] for q in face), Vector()) / 4 - Vector(center)) if callable(paint) else paint)
        self.add(points, faces, [colors[0]] * len(points) if slot == "FoxFlame" else colors, slot)

    def ring(self, points, normals, wide, thick, color, slot):
        """A closed cord through points with a square section"""
        pts, faces, n = [], [], len(points)
        for i, p in enumerate(points):
            along = (points[(i + 1) % n] - points[i - 1]).normalized()
            out = (normals[i] - along * normals[i].dot(along)).normalized()
            side = along.cross(out)
            pts += [p + side * wide, p + out * thick, p - side * wide, p - out * thick]
        for i in range(n):
            for j in range(4):
                faces.append((i * 4 + j, i * 4 + (j + 1) % 4, ((i + 1) % n) * 4 + (j + 1) % 4, ((i + 1) % n) * 4 + j))
        self.add(pts, faces, color, slot)

    def done(self):
        mesh = bpy.data.meshes.new("SM_Fox_" + self.name)
        mesh.from_pydata([(p - self.pivot) * .01 for p in self.v], [], self.f)
        names = list(dict.fromkeys(self.slot))
        for name in names:
            mesh.materials.append(MATS[name])
        paint = mesh.color_attributes.new("Color", "FLOAT_COLOR", "CORNER")
        for poly, slot, colors in zip(mesh.polygons, self.slot, self.c):
            poly.material_index = names.index(slot)
            poly.use_smooth = slot == "FoxFlame"
            for loop, color in zip(poly.loop_indices, colors):
                paint.data[loop].color = (*(math.sqrt(max(0, min(1, c))) for c in color), 1)
        mesh.color_attributes.active_color = paint
        bm = bmesh.new()
        bm.from_mesh(mesh)
        bmesh.ops.recalc_face_normals(bm, faces=list(bm.faces))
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
        bpy.ops.uv.smart_project(island_margin=.01)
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


# --- Body --------------------------------------------------------------------
def coat(p, theta, row):
    """Rust with a dark stripe along the back and a cream belly"""
    c = math.cos(theta)
    return tone(CREAM, p + Z * 60) if c < -.55 else DEEP if c > .95 else tone(LIGHT if c > .5 else COAT, p)


WAIST = (41, 45, 43)
hips = Loft(*dome((-140, 0, 250), (-1, 0, .1), 40, 42, 42), ((-128, 0, 247), 47, 48, 48), ((-96, 0, 243), 50, 50, 46), ((-52, 0, 240), 45, 46, 42),
            ((-10, 0, 240), *WAIST), *dome(SPINE, X, *(r * .97 for r in WAIST), first=False))
part = Part("Hips", SPINE)
part.tube(hips, coat, 10)
part.done()

chest = Loft(*dome(SPINE, -X, *(r * .97 for r in WAIST)), ((-10, 0, 240), *WAIST), ((34, 0, 238), 52, 54, 58), ((76, 0, 238), 57, 62, 70),
             ((106, 0, 246), 50, 56, 60), ((130, 0, 256), 32, 36, 38), ((140, 0, 260), 12, 14, 14))


def bib(p, theta, row):
    return CREAM if math.cos(theta) < (-.55 if p.x < 50 else -.2 if p.x < 92 else .4) else coat(p, theta, row)


part = Part("Chest", SPINE)
part.tube(chest, bib, 10)
# Three big locks where the shoulder blades meet
for x, size in ((92, 1.), (62, .85), (34, .65)):
    p, n, along = chest.frame(chest.u_of_x(x), 0)
    part.lock(p - n * 9, -along + n * .55, n, 52 * size, 17 * size, 9 * size, DEEP, COAT, -.10)
part.done()

UP = (HEAD - NECK).normalized()
AHEAD = UP.cross(Y).normalized() * -1
neck = Loft(*dome(NECK, -UP, 46, 46, 50), (NECK, 48, 46, 52), (NECK + UP * 34, 45, 42, 48), (NECK + UP * 72, 36, 34, 36), (NECK + UP * 106, 30, 30, 30),
            *dome(NECK + UP * 106, UP, 29, 29, 29, first=False))
part = Part("Neck", NECK)
part.tube(neck, lambda p, a, i: CREAM if math.cos(a) < .2 else DEEP if math.cos(a) > .95 else tone(COAT, p), 10)
# A bib of five big locks hangs over the chest
for theta, length, wide, high in ((1.75, 62, 19, 50), (-1.75, 62, 19, 50), (2.45, 76, 22, 40), (-2.45, 76, 22, 40), (math.pi, 92, 25, 44)):
    p, n, along = neck.frame(3 + high / 34 if high <= 34 else 4 + (high - 34) / 38, theta)
    part.lock(p - n * 7, -along + n * .36 - Z * .15, n, length, wide, 10, CREAM, SHADE, -.10)
# The red cord of a shrine fox, with a bell
band, normals = [], []
for j in range(12):
    p, n, along = neck.frame(4.55, math.tau * (j + .5) / 12)
    band.append(p + n * 3)
    normals.append(n)
part.ring(band, normals, 8, 7, RED, "FoxMask")
p, n, along = neck.frame(4.55, math.pi)
bell = p + n * 15 - Z * 14
part.ball(bell, (14, 14, 14), GOLD, "FoxGold", 6, 10)
part.ring([bell + Vector((math.cos(w), math.sin(w), 0)) * 14 for w in (math.tau * j / 10 for j in range(10))],
          [Vector((math.cos(w), math.sin(w), 0)) for w in (math.tau * j / 10 for j in range(10))], 2.5, 2.5, OLDGOLD, "FoxGold")
part.ball(bell + Vector((9, 0, -8)), (5, 5, 5), BLACK, "FoxMask", 4, 6)
for s in (-1, 1):
    # Two ends of the knot, and the feathers of a duck that was not fast enough
    part.lock(p + n * 9 + Y * 5 * s, Vector((.25, .75 * s, -1)), n, 34, 7, 3.5, RED, None, 0, "FoxMask", .8)
for theta, turn, color, tip in ((1.15, .30, TEAL, WHITE), (1.42, -.02, WHITE, TEAL)):
    p, n, along = neck.frame(4.55, theta)
    root, d = p + n * 9, (n * .62 - along * .75 + Z * turn).normalized()
    part.lock(root, d, n, 46, 10, 3, color, None, .10, "FoxMask", .55)
    part.lock(root + d * 32 + n * 2.5, d, n, 20, 7, 2.5, tip, None, .10, "FoxMask", .3)
part.done()

# --- Head --------------------------------------------------------------------
skull = Loft(*dome((-2, 0, 4), -X, 33, 33, 31), ((4, 0, 6), 39, 37, 32), ((30, 0, 7), 44, 38, 31), ((54, 0, 1), 37, 30, 25), ((74, 0, -6), 25, 21, 13),
             ((100, 0, -11), 19, 16, 8), ((120, 0, -12), 15, 13, 7), ((130, 0, -12), 9, 8, 5))


def face(p, theta, row):
    c = math.cos(theta)
    return CREAM if c < (-.2 if p.x < 40 else .35) else DEEP if c > .95 and p.x < 10 else COAT


part = Part("Head")
part.tube(skull, face, 10)
part.ball((131, 0, -6), (9, 9.5, 7.5), BLACK, "FoxMask", 4, 8)
for s in (-1, 1):
    # Cheeks: three big locks that sweep back
    for x, theta, d, length, wide, color in ((36, 1.35, (-1, .62, .12), 58, 17, COAT), (40, 1.85, (-1, .70, -.30), 66, 19, CREAM), (46, 2.45, (-1, .42, -.72), 50, 17, CREAM)):
        p, n, along = skull.frame(skull.u_of_x(x), s * theta)
        part.lock(p - n * 8, Vector((d[0], d[1] * s, d[2])), n, length, wide, 9, color, DEEP if color == COAT else SHADE, .04)
    part.spike((112, 12.5 * s, -15), (114, 13 * s, -36), 4.6, BONE)
    part.spike((90, 16 * s, -15), (91, 16.5 * s, -26), 3.6, BONE)


def on_skull(x, theta, lift):
    p, n, _ = skull.frame(skull.u_of_x(x), theta)
    return p + n * lift


# The mask: a thick white shell in few planes, from the forehead to the nose, pulled out into a point above each cheek
LIFT = 5.5
OUTLINE = ((2, .42), (-8, .98), (20, 1.34), (46, 1.38), (70, 1.15), (98, .98), (121, .80))   # back edge, then along the side
ROWS = ((8, 0), (22, 0), (36, 0), (54, 0), (74, 0), (98, 0), (121, 0))
outer, inner = [], []
for i, ((x0, _), (x1, side)) in enumerate(zip(ROWS, OUTLINE)):
    for k in range(-3, 4):
        w = abs(k) / 3
        x, th = x0 + (x1 - x0) * w ** 1.6, math.copysign(side * w, k)
        ridge = 2.5 if k == 0 and i > 1 else 0
        outer.append(on_skull(x, th, LIFT + ridge))
        inner.append(on_skull(x, th, -2))
n, m = len(outer), 7
faces = [(i * m + j, i * m + j + 1, i * m + m + j + 1, i * m + m + j) for i in range(len(ROWS) - 1) for j in range(m - 1)]
edge = [(0, j) for j in range(m)] + [(i, m - 1) for i in range(1, len(ROWS))] + [(len(ROWS) - 1, j) for j in range(m - 2, -1, -1)] + [(i, 0) for i in range(len(ROWS) - 2, 0, -1)]
edge = [i * m + j for i, j in edge]
skirt = [(a, b, b + n, a + n) for a, b in zip(edge, edge[1:] + edge[:1])]
part.add(outer + inner, faces + [tuple(k + n for k in f) for f in faces] + skirt, [WHITE] * len(faces) * 2 + [WHITE] * len(skirt), "FoxMask")
# A gold edge that catches the light
center = lambda k: (outer[k] - on_skull(outer[k].x, 0, -30)).normalized()
part.ring([outer[k] - center(k) * 2 for k in edge], [center(k) for k in edge], 2.6, 2.6, GOLD, "FoxGold")


def decal(shape, lift, color, slot, hub=None):
    """A flat shape on the mask, given as (x, theta)"""
    middle = hub or (sum(p[0] for p in shape) / len(shape), sum(p[1] for p in shape) / len(shape))
    pts = [on_skull(x, th, LIFT + lift) for x, th in shape] + [on_skull(*middle, LIFT + lift + .6)]
    n = len(shape)
    part.add(pts, [(i, (i + 1) % n, n) for i in range(n)], [color] * (n + 1) if slot == "FoxFlame" else color, slot)


for s in (-1, 1):
    # Slanted eyes, wide and simple
    eye = ((75, .66), (58, .71), (36, .76), (24, .86), (44, 1.02), (62, .92))
    middle = (50, .82)
    grow = lambda k: [(middle[0] + (x - middle[0]) * k, s * (middle[1] + (th - middle[1]) * k)) for x, th in eye]
    decal(grow(1.32), 2.2, BLACK, "FoxMask", (50, s * .82))
    decal(grow(.92), 3.6, (.55, 1, .2), "FoxFlame", (50, s * .82))
    decal([(57, s * .74), (53, s * .84), (57, s * .95), (61, s * .84)], 4.8, BLACK, "FoxMask")
    # A heavy brow over it: sly, not startled
    points = []
    for x, th, wide in ((84, .60, .02), (70, .56, .12), (50, .60, .14), (28, .66, .12), (8, .76, .02)):
        points += [on_skull(x, s * (th - wide), LIFT - 1), on_skull(x, s * th, LIFT + 7.5), on_skull(x, s * (th + wide * .7), LIFT + 4), on_skull(x, s * (th + wide * .5), LIFT - 1)]
    part.add(points, [(i * 4 + k, i * 4 + (k + 1) % 4, i * 4 + 4 + (k + 1) % 4, i * 4 + 4 + k) for i in range(4) for k in range(4)] + [(0, 1, 2, 3), (16, 17, 18, 19)], RED, "FoxMask")
    # One brush stroke on each cheek
    decal([(88, s * .92), (66, s * 1.12), (34, s * 1.26), (12, s * 1.16), (36, s * 1.13), (66, s * 1.02)], 2.2, RED, "FoxMask", (50, s * 1.14))
decal([(50, 0), (36, .20), (16, .13), (10, 0), (16, -.13), (36, -.20)], 2.6, RED, "FoxMask", (32, 0))
part.done()

jaw = Loft(((-4, 0, -3), 12, 5, 8), ((12, 0, -3), 20, 6, 10), ((38, 0, -3), 17, 5, 9), ((66, 0, -2), 13, 4, 7), ((80, 0, -1), 7, 3, 4))
part = Part("Jaw")
part.tube(jaw, lambda p, a, i: TONGUE if math.cos(a) > .6 else CREAM, 8)
for s in (-1, 1):
    part.spike((70, 9 * s, 0), (71, 9.5 * s, 14), 3.6, BONE)
part.lock((4, 0, 3), Vector((1, 0, .03)), Z, 66, 8, 3, RED, None, 0, "FoxMask", .7)
part.lock((34, 0, -9), Vector((-.8, 0, -1)), -Z, 30, 12, 6, CREAM, SHADE)
part.done()

# Left ear: a big folded triangle, dark at the tip and cream inside. The pivot is its root.
part = Part("Ear")
across, ahead = Vector((-.35, .94, 0)), Vector((.94, .35, 0))
levels = []
for high, wide, deep, lean in ((-12, 22, 13, 0), (12, 29, 15, -2), (50, 19, 10, -10), (94, 1, 1, -24)):
    c = Vector((-4 + lean, 4 + high * .10, high))
    levels.append([c - across * wide + ahead * deep * .4, c - across * wide * .62 + ahead * deep * .1, c + across * wide * .62 + ahead * deep * .1, c + across * wide + ahead * deep * .4, c - ahead * deep])
points = [p for level in levels for p in level]
faces, colors = [], []
for i in range(3):
    for j in range(5):
        k = (j + 1) % 5
        faces.append((i * 5 + j, i * 5 + k, i * 5 + 5 + k, i * 5 + 5 + j))
        colors.append(SOCK if i == 2 else CREAM if j == 1 else LIGHT if j in (0, 2) else COAT)
part.add(points, faces + [(0, 1, 2, 3, 4), (15, 16, 17, 18, 19)], colors + [COAT, SOCK])
part.done()


# --- Legs, left side ---------------------------------------------------------
def limb(a, b, r0, rows, r1, paint, sides=8):
    """A bone between two joints. Rows are (share, width, front, back), the ends are domes of r0 and r1."""
    d = (b - a).normalized()
    return Loft(*dome(a, -d, *r0), (a, *r0), *((a.lerp(b, t), *size) for t, *size in rows), (b, *r1), *dome(b, d, *r1, first=False)), paint, sides


def paw(part, ankle, toe, r, wide):
    """A big dark mitten with three toes and short claws"""
    heel = toe + Vector((-10, 0, 15))
    part.tube(Loft(*dome(ankle, ankle - heel, r, r, r), (ankle, r, r, r), (ankle.lerp(heel, .6), r * 1.02, r, r), (heel, wide * .95, 15, 13), (toe + Vector((4, 0, 11)), wide, 11, 11),
                   (toe + Vector((15, 0, 9)), wide * .7, 7, 9)), SOCK, 8)
    for k in (-1, 0, 1):
        spot = toe + Vector((14 - 4 * abs(k), k * wide * .68, 9))
        part.ball(spot, (14, wide * .40, 9), TOE, rows=4, sides=6)
        part.spike(spot + Vector((9, 0, 0)), spot + Vector((24, 0, -7)), 4, BONE)


rust = lambda p, a, i: tone(COAT, p)
part = Part("LegFrontUpper", SHOULDER)
part.tube(*limb(SHOULDER, ELBOW, (23, 31, 30), ((.45, 23, 28, 27),), (18, 19, 19), rust))
part.lock(ELBOW + Vector((-6, 0, 20)), Vector((-.8, 0, -1)), -X, 40, 11, 7, COAT, DEEP)
part.done()


def socks(height):
    return lambda p, a, i: tuple(c * (.8 + p.z / 160) for c in SOCK) if p.z < height else tone(COAT, p)


part = Part("LegFrontLower", ELBOW)
part.tube(*limb(ELBOW, WRIST, (18.5, 19.5, 19.5), ((.40, 16.5, 17.5, 17.5), (.42, 18.5, 19.5, 19.5), (.72, 15.5, 16, 16)), (15.5, 16, 16), socks(114)))
part.done()
def anklet(part, center, r, up):
    """A gold ring in three steps that catch the light"""
    up = up.normalized()
    a = up.cross(Y).normalized()
    spokes = [a * math.cos(w) + Y * math.sin(w) for w in (math.tau * (j + .5) / 8 for j in range(8))]
    part.ring([center + d * r for d in spokes], spokes, 7, 4.5, GOLD, "FoxGold")
    for off in (-7, 7):
        part.ring([center + up * off + d * r for d in spokes], spokes, 2.5, 2.5, OLDGOLD, "FoxGold")


part = Part("PawFront", WRIST)
paw(part, WRIST, Vector((90, 44, 0)), 16, 22)
anklet(part, WRIST + Vector((2, 0, -8)), 16.5, WRIST - Vector((80, 44, 15)))
part.done()

part = Part("LegRearUpper", HIP)
part.tube(*limb(HIP, KNEE, (28, 42, 44), ((.40, 27, 37, 38), (.75, 22, 27, 27)), (19, 21, 21), rust))
part.done()
part = Part("LegRearLower", KNEE)
part.tube(*limb(KNEE, HOCK, (19.5, 21.5, 21.5), ((.45, 16.5, 17.5, 18.5), (.47, 18.5, 19.5, 20.5), (.78, 14.5, 15, 15.5)), (14.5, 15, 15), socks(117)))
part.lock(HOCK + Vector((-4, 0, 14)), Vector((-.9, 0, .5)), -X, 24, 8, 6, SOCK, None)
part.done()
part = Part("PawRear", HOCK)
paw(part, HOCK, Vector((-122, 44, 0)), 15, 21)
anklet(part, HOCK + Vector((3, 0, -16)), 15.5, HOCK - Vector((-132, 44, 15)))
part.done()


# --- Tail --------------------------------------------------------------------
# Three fat links along +X, and a flame. All nine tails share them.
a, b, c = SEGMENTS
R0, R1, R2 = 15, 26, 32


def link(r0, r1, length, *rows):
    return Loft(*dome((0, 0, 0), -X, r0, r0), (Vector(), r0, r0), *((Vector((x, 0, 0)), r, r) for x, r in rows), (Vector((length, 0, 0)), r1, r1), *dome((length, 0, 0), X, r1 * .97, r1 * .97, first=False))


fur = lambda p, theta, i: DEEP if math.cos(theta) > .9 or i < 2 else COAT
part = Part("TailRoot")
part.tube(link(R0, R1, a, (54, 20)), lambda p, a, i: tuple(c * (.55 + .5 * max(0, p.x) / 106) for c in COAT))
part.done()
part = Part("TailMid")
part.tube(link(R1, R2, b, (56, 36)), lambda p, a, i: DEEP if math.cos(a) > .9 else tuple(c * (1.02 + .25 * max(0, p.x) / 120) for c in COAT))
part.done()

# The cream tip begins in a zigzag, like a brush that was dipped
part = Part("TailTip")
sides, rings = 8, ((0, R2, R2), (16, 33, 33), (40, 33, 33), (74, 20, 20), (102, 2, 2))
start = Loft(*dome((0, 0, 0), -X, R2, R2), (Vector(), R2, R2), (Vector((8, 0, 0)), 33, 33))
part.tube(start, lambda p, a, i: fur(p, a, 9), sides)
points = []
for x, r, _ in ((8, 33, 0), (24, 34, 0), (44, 32, 0), (76, 19, 0), (104, 1.5, 0)):
    for j in range(sides):
        w = math.tau * (j + .5) / sides
        points.append(Vector((x + (12 if j % 2 else -8) * (x == 24), math.sin(w) * r, math.cos(w) * r)))
faces, colors = [], []
for i in range(4):
    for j in range(sides):
        k = (j + 1) % sides
        faces.append((i * sides + j, i * sides + k, (i + 1) * sides + k, (i + 1) * sides + j))
        colors.append(fur(None, math.remainder(math.tau * (j + 1) / sides, math.tau), 9) if i == 0 else CREAM)
faces.append(tuple(range(4 * sides, 5 * sides)))
part.add(points, faces, colors + [CREAM])
part.done()

# Foxfire: one big tongue and three small ones, in few planes
part = Part("Flame")
for j, (root, lean, length, wide) in enumerate(((Vector((-10, 0, 0)), Vector((0, 0, .10)), 84, 17), *((Vector((-8, 9 * math.cos(w), 9 * math.sin(w))), Vector((0, .42 * math.cos(w), .42 * math.sin(w))), 52, 11)
                                                 for w in (math.pi / 2, math.pi * 7 / 6, math.pi * 11 / 6)))):
    d = (X + lean).normalized()
    side = d.cross(Z).normalized()
    up = side.cross(d)
    rings = ((0, .35, .80), (.16, .95, .74), (.34, 1., .62), (.66, .52, .50), (1., .03, .38))
    points = [root + d * length * t + (side * math.cos(w) + up * math.sin(w)) * wide * r for t, r, _ in rings for w in (math.tau * k / 6 for k in range(6))]
    heat = [(h, 0, j / 4) for _, _, h in rings for _ in range(6)]
    faces = [(i * 6 + k, i * 6 + (k + 1) % 6, i * 6 + 6 + (k + 1) % 6, i * 6 + 6 + k) for i in range(4) for k in range(6)]
    part.add(points, faces + [tuple(range(6)), tuple(range(24, 30))], heat, "FoxFlame")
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
    # A hero and a miniboss beside her, for size and style
    for files, spot in (((f"SM_DuckHero_Aegis",), (1.2, 2.6)), (("SM_DuckMoonbladeMantis_Body", "SM_DuckMoonbladeMantis_PartL1", "SM_DuckMoonbladeMantis_PartR1"), (-.6, -4.2))):
        for file in files:
            bpy.ops.import_scene.gltf(filepath=str(OUT / f"{file}.glb"))
            for obj in bpy.context.selected_objects:
                if not obj.parent:
                    s = 1 if "Hero" in file else -1
                    joint = (.32, .24 if "L1" in file else -.24, 2.26) if "Part" in file else (0, 0, -min((obj.matrix_world @ Vector(c)).z for c in obj.bound_box) if s > 0 else 0)
                    obj.location = Vector((*spot, 0)) + Vector(joint)
    PREVIEW.mkdir(parents=True, exist_ok=True)
    for name, eye, at, lens in (("quarter", (8.5, 6.5, 3.4), (-.3, 0, 2.4), 38), ("side", (0, 13, 2.6), (-.4, 0, 2.4), 42), ("front", (12, 0, 2.6), (0, 0, 2.5), 48), ("back", (-10, -5, 4.2), (0, 0, 2.4), 38),
                                ("face", (5.2, 1.5, 4.0), (2.2, 0, 3.4), 60), ("legs", (4.5, 4.5, 1.6), (.1, 0, 1.1), 42), ("beside", (13, 3, 3.2), (-.5, -.6, 1.9), 34), ("far", (26, 14, 3), (0, 0, 2.3), 50)):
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
