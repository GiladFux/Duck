"""The Veil of the Eclipse: a tall swan priestess, one half day and one half night, with a sun and a moon that circle her.
Run with Blender -b --factory-startup --python Tools/blender/build_veil.py [-- <folder for previews>]
Built in cm, +X forward, +Y left, each part around its joint. Her right side is day, her left side night (+Y here, -Y in Unreal).
Cloth, ribbons and limbs hang down along -Z, the neck stands up along +Z.
Import with Tools/unreal/import_veil.py. Joints live in UDuckVeilBody (Source/Duck/Boss/DuckVeilBody.cpp).
"""
import json
import math
import sys
from pathlib import Path
import bmesh
import bpy
from mathutils import Matrix, Vector

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / "AssetsStaging/Meshes"
PREVIEW = Path(sys.argv[sys.argv.index("--") + 1]) if "--" in sys.argv else None
bpy.ops.wm.read_factory_settings(use_empty=True)
verts, faces, slots, palette, built, total = [], [], [], {}, {}, 0


def material(name, rgb, accent=None, glow=0., metal=.05, rough=.55):
    mat = bpy.data.materials.new("M_" + name)
    mat.use_nodes = True
    shader = mat.node_tree.nodes["Principled BSDF"].inputs
    shader["Base Color"].default_value = (*rgb, 1)
    shader["Roughness"].default_value, shader["Metallic"].default_value = rough, metal * .6
    if glow:
        shader["Emission Color"].default_value, shader["Emission Strength"].default_value = (*rgb, 1), min(glow, 2)
    palette[name] = dict(BaseColor=rgb, AccentColor=accent or rgb, EmissiveColor=rgb if glow else (0, 0, 0),
                         EmissiveIntensity=glow, Metallic=metal, Roughness=rough)
    return mat


# Day
ivory = material("VeilIvory", (.84, .76, .62), (1., .94, .82), glow=.16, rough=.6)
sand = material("VeilSand", (.66, .42, .18), (.86, .62, .30), glow=.10, rough=.6)
gold = material("VeilGold", (.86, .48, .07), (1., .74, .22), metal=.5, rough=.3)
sun = material("VeilSun", (1., .50, .05), (1., .72, .20), glow=2.1, rough=.2)
# Night
dusk = material("VeilDusk", (.25, .17, .72), (.44, .34, .98), glow=.20, rough=.5)
night = material("VeilNight", (.10, .065, .34), (.22, .16, .58), glow=.16, rough=.5)
lilac = material("VeilLilac", (.50, .34, .98), (.74, .58, 1.), glow=.35, rough=.5)
moon = material("VeilMoon", (.24, .09, .95), (.42, .22, 1.), glow=1.5, rough=.2)
# Both
bill = material("VeilBill", (.92, .27, .035), (1., .46, .10), rough=.35)
ink = material("VeilInk", (.014, .010, .025), (.04, .03, .07), rough=.35)

DAY, NIGHT = (ivory, sand, gold, sun), (dusk, night, lilac, moon)
half = lambda day, dark: lambda p: dark if p.y > 0 else day


def add(points, polygons, paint):
    """Paint is one material, one per face, or a choice by the middle of a face"""
    base = len(verts)
    points = [Vector(p) for p in points]
    verts.extend(p * .01 for p in points)
    for i, poly in enumerate(polygons):
        faces.append(tuple(base + v for v in poly))
        slots.append(paint(sum((points[v] for v in poly), Vector()) / len(poly)) if callable(paint) else paint[i] if isinstance(paint, (list, tuple)) else paint)


def loft(rows, paint, sides=8, axis=(0, 1, 0), turn=.5):
    """Rings along a line: x, y, z, half width along the axis, half depth across it. A list paints each segment."""
    axis = Vector(axis)
    points, polys, colors = [], [], []
    for i, (x, y, z, wide, deep) in enumerate(rows):
        here = Vector((x, y, z))
        ahead = (Vector(rows[min(i+1, len(rows)-1)][:3]) - Vector(rows[max(0, i-1)][:3])).normalized()
        across = ahead.cross(axis).normalized()
        side = across.cross(ahead)
        for j in range(sides):
            a = math.tau * (j + turn) / sides
            points.append(here + side*math.cos(a)*max(wide, .3) + across*math.sin(a)*max(deep, .3))
        if i:
            b = (i-1)*sides
            for j in range(sides):
                k = (j+1) % sides
                polys.append((b+j, b+k, b+sides+k, b+sides+j))
                one = paint[min(i-1, len(paint)-1)] if isinstance(paint, (list, tuple)) else paint
                colors.append(one(sum((points[v] for v in polys[-1]), Vector()) / 4) if callable(one) else one)
    end = len(points) - sides
    polys += [tuple(range(sides)), tuple(range(end, end+sides))]
    add(points, polys, colors + [colors[0], colors[-1]])


def spike(base, tip, wide, paint, deep=None, sides=4, axis=(0, 1, 0), bend=(0, 0, 0)):
    a, b = Vector(base), Vector(tip)
    m = a.lerp(b, .5) + Vector(bend)
    loft([(*a, wide, deep or wide), (*m, wide*.72, (deep or wide)*.72), (*b, 0, 0)], paint, sides, axis)


def placed(start, at, z, x):
    """Moves everything since start, so that its +Z points along z and its +X looks along x"""
    z = Vector(z).normalized()
    x = Vector(x)
    x = (x - z*x.dot(z)).normalized()
    turn = Matrix((x, z.cross(x), z)).transposed()
    for v in verts[start:]:
        v[:] = turn @ v + Vector(at) * .01


def plume(length, width, at, aim, face, paint, edge=None, thick=3.5, rib=None):
    """One big soft feather with a round end, in six planes a side. The edge colour dips its tip."""
    start = len(verts)
    w, l = width, length
    rows = ((0, .25), (.18, .72), (.48, 1.), (.76, .86), (.93, .48))
    points = [(0, s*w*r, l*t) for t, r in rows for s in (-1, 1)] + [(0, 0, l)]
    spine = [(s*thick*(1 - .7*t), 0, l*t) for t, _ in rows for s in (-1, 1)]
    points += spine
    polys, colors = [], []
    for i in range(4):
        for s in (0, 1):
            for f in (0, 1):
                polys.append((2*i+s, 2*i+2+s, 11+2*i+2+f, 11+2*i+f))
                colors.append(edge if edge and i == 3 else paint)
    for s in (0, 1):
        for f in (0, 1):
            polys.append((8+s, 10, 19+f))
            colors.append(edge or paint)
    for s in (0, 1):
        polys.append((s, 11, 12))
        colors.append(paint)
    add(points, polys, colors)
    if rib:
        loft([(0, 0, -1, thick+1.2, 1.6), (0, 0, l*.5, thick*.65+1.2, 1.3), (0, 0, l*.86, .8, .5)], rib, 4, (1, 0, 0), 0)
    placed(start, at, aim, face)


def mark():
    return len(verts), len(faces)


SWAP = {}


def mirror(start, other=None):
    """Copies to her left side, and turns day into night"""
    v0, f0 = start
    base = len(verts)
    verts.extend(Vector((v.x, -v.y, v.z)) for v in verts[v0:base])
    for poly, mat in list(zip(faces[f0:], slots[f0:])):
        faces.append(tuple(base + v - v0 for v in reversed(poly)))
        slots.append(SWAP.get(mat, mat))


SWAP.update({ivory: dusk, sand: night, sun: moon})


def export(name, bevel=0.):
    global total
    mesh = bpy.data.meshes.new("SM_Veil_" + name)
    mesh.from_pydata(verts, [], faces)
    mats = list(dict.fromkeys(slots))
    for mat in mats:
        mesh.materials.append(mat)
    for poly, mat in zip(mesh.polygons, slots):
        poly.material_index = mats.index(mat)
    bm = bmesh.new()
    bm.from_mesh(mesh)
    bmesh.ops.recalc_face_normals(bm, faces=list(bm.faces))
    if bevel:
        # A narrow facet on hard edges catches the light
        bmesh.ops.remove_doubles(bm, verts=list(bm.verts), dist=1e-5)
        hard = [e for e in bm.edges if len(e.link_faces) == 2 and e.calc_face_angle(0) > .8 and e.calc_length() > .05]
        bmesh.ops.bevel(bm, geom=hard, offset=bevel*.01, segments=1, affect="EDGES", clamp_overlap=True)
        bmesh.ops.recalc_face_normals(bm, faces=list(bm.faces))
    bmesh.ops.triangulate(bm, faces=list(bm.faces))
    bmesh.ops.dissolve_degenerate(bm, dist=1e-5, edges=list(bm.edges))
    bm.to_mesh(mesh)
    bm.free()
    obj = bpy.data.objects.new(mesh.name, mesh)
    bpy.context.collection.objects.link(obj)
    bpy.ops.object.select_all(action="DESELECT")
    bpy.context.view_layer.objects.active = obj
    obj.select_set(True)
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.uv.smart_project(island_margin=.012)
    bpy.ops.object.mode_set(mode="OBJECT")
    low, high = ([round(100*f(v[k] for v in verts), 1) for k in range(3)] for f in (min, max))
    print("MESH", mesh.name, "tris", len(mesh.polygons), "cm", low, high)
    total += len(mesh.polygons)
    bpy.ops.export_scene.gltf(filepath=str(OUT / (mesh.name + ".glb")), use_selection=True, export_format="GLB", export_yup=True)
    built[name] = obj
    verts.clear(), faces.clear(), slots.clear()


# --- Trunk ---------------------------------------------------------------------
# The waist, and a dark core that fills the gown
loft([(0, 0, -96, 33, 33), (0, 0, -60, 36, 36), (0, 0, -18, 31, 27), (0, 0, 6, 21, 17)], night, 8)
loft([(0, 0, -14, 31, 27), (0, 0, 4, 23, 19), (0, 0, 22, 19, 15), (0, 0, 40, 23, 17)], half(ivory, dusk), 10)
loft([(0, 0, -4, 28, 24), (0, 0, 3, 28.5, 24.5), (0, 0, 10, 24, 20)], gold, 10)
# Buckle: half a sun, half a moon
loft([(21, 0, 2, 13, 13), (27, 0, 2, 11, 11)], half(gold, lilac), 10)
loft([(26, 0, 2, 7.5, 7.5), (30, 0, 2, 5, 5)], half(sun, moon), 8)
for a in (-150, -120, -90, -60, -30):
    c, s = math.cos(math.radians(a)), math.sin(math.radians(a))
    spike((24, 11*s, 2+11*c), (24, 23*s, 2+23*c), 3.6, gold, 2, 4, (1, 0, 0))
export("Waist", .8)

# The breast of a swan, a collar that stands up like a fan, and gold on the shoulders
loft([(0, 0, -5, 22, 16), (3, 0, 14, 30, 24), (5, 0, 34, 35, 27), (0, 0, 52, 29, 20), (-1, 0, 64, 16, 13), (-1, 0, 72, 12, 11)], half(ivory, dusk), 10)
start = mark()
for k, (y, z, l) in enumerate(((-7, 44, 44), (-19, 46, 36), (-10, 30, 32))):
    plume(l, 11, (24 - abs(y)*.35, y, z), (.22, y*.012, -1), (1, y*.02, .1), ivory, sand if k == 2 else ivory, 4)
for a, l in ((176, 62), (146, 74), (112, 66), (80, 44)):
    c, s = math.cos(math.radians(a)), -math.sin(math.radians(a))
    plume(l, 15, (c*12 - 4, s*18, 54), (c*.55, s*1.05, 1.05), (-c, -s, .6), ivory, gold, 4)
loft([(0, -26, 55, 15, 14), (0, -38, 55, 15, 14), (0, -48, 49, 9, 9)], [gold, sand], 7, (1, 0, 0))
mirror(start)
loft([(0, 0, 60, 18, 15), (0, 0, 68, 16.5, 14)], gold, 10)
export("Chest", .8)

# --- Neck and head ----------------------------------------------------------------
NECK = (44, 42, 40)


def throat(length, r0, r1, rings):
    loft([(0, 0, -r0*.8, r0*.5, r0*.5), (0, 0, -r0*.35, r0*.92, r0*.92), (0, 0, r0*.2, r0, r0), (0, 0, length - r1*.3, r1*1.02, r1*1.02), (0, 0, length, r1, r1), (0, 0, length + r1*.6, r1*.7, r1*.7)], half(ivory, dusk), 10)
    for z in rings:
        r = r0 + (r1 - r0)*z/length + 1.6
        loft([(0, 0, z-3, r, r), (0, 0, z+3, r, r)], half(gold, lilac), 10)


throat(NECK[0], 17, 13.5, (14,))
export("NeckLow", .6)
throat(NECK[1], 13.5, 11.5, ())
export("NeckMid", .6)
throat(NECK[2], 11.5, 10, (20,))
export("NeckTop", .6)

# The neck ends below the skull, which looks along +X
loft([(-15, 0, 6, 5, 5), (-10, 0, 8, 12, 11), (2, 0, 9, 16, 15), (16, 0, 7, 13.5, 12.5), (26, 0, 3, 8, 7.5)], half(ivory, dusk), 10, (0, 1, 0))
# A long calm bill with a black knob, and a smile
loft([(20, 0, 2, 9.5, 7), (34, 0, -2, 8, 4.5), (52, 0, -7, 7.5, 3), (66, 0, -10, 6, 2.2), (72, 0, -11.5, 2.5, 1)], [ink, bill, bill, bill], 8, (0, 1, 0))
loft([(22, 0, 9, 5, 4.5), (28, 0, 8, 4.5, 4), (33, 0, 4, 2, 2)], ink, 7, (0, 1, 0))
# Two halves of a mask: the day is round and wide awake, the night is narrow
for s, plate, line, eye in ((-1, gold, sand, sun), (1, lilac, night, moon)):
    add([(25, s*3, 10), (20, s*11, 17), (8, s*17.5, 20), (-7, s*18.5, 15), (1, s*18, 4), (16, s*13.5, 2), (24, s*8, 3), (13, s*16.5, 11)],
        [(0, 1, 7), (1, 2, 7), (2, 3, 7), (3, 4, 7), (4, 5, 7), (5, 6, 7), (6, 0, 7), (6, 5, 4, 3, 2, 1, 0)], plate)
    # The eye looks out from under a heavy lid
    lid = [(23, s*12.4, 11.5), (14, s*17.4, 15.5), (3, s*19.2, 13.5), (8, s*18.6, 5), (18, s*15.2, 4)]
    add([Vector(p) + Vector((1.2, s*1.2, 0)) for p in lid] + [(13, s*14, 9)], [(k, (k+1) % 5, 5) for k in range(5)] + [(0, 1, 2, 3, 4)], eye)
    loft([(25, s*13, 11.4, .9, .9), (14, s*18.6, 16.5, 2.5, 2.5), (1, s*20.3, 14.4, 2, 2), (-9, s*20, 19, .4, .4)], ink, 5, (0, 0, 1))
# Her crown: rays on the side of the day, a horn of the moon on the side of the night
for k, (y, l) in enumerate(((-2, 46), (-9, 38), (-15, 28))):
    spike((-2, y, 20 - k*2.5), (-10, y*2.5 - 3, 22 - k*4 + l), 5, [gold, sun], 2.6, 4, (0, 1, 0))
loft([(-2, 4, 20, 4.5, 4.5), (-4, 16, 30, 6.5, 5), (-7, 22, 46, 5.5, 4), (-10, 17, 62, 3.5, 3), (-11, 7, 69, .3, .3)], [lilac, lilac, moon, moon], 6, (1, 0, 0))
loft([(6, 0, 19, 17, 3), (6, 0, 24, 15.5, 3)], half(gold, lilac), 10, (0, 1, 0))
export("Head", .5)
loft([(0, 0, 0, 7.5, 3.5), (20, 0, -3, 6.5, 2.6), (40, 0, -7, 5.8, 2), (47, 0, -8.5, 2, .8)], [ink, bill, bill], 8, (0, 1, 0))
export("Jaw", .5)


# --- Cloth ---------------------------------------------------------------------------
def strip(top, low, length, tail, paint, edge, lining, bend=7.):
    """A panel that hangs down with a fold in the middle and ends in a point with a broad hem"""
    rows = [(0, top), (-length*.5, (top+low)*.5), (-length, low)]
    points, polys, colors = [], [], []
    for z, w in rows:
        points += [(-bend*.5, -w, z), (bend*.6, -w*.42, z), (bend*.3, w*.1, z), (bend, w*.52, z), (-bend*.5, w, z), (-bend*.9, 0, z)]
    for k in range(2):
        for j in range(6):
            i = (j+1) % 6
            polys.append((k*6+j, k*6+i, k*6+6+i, k*6+6+j))
            colors.append(lining if j > 3 else paint)
    polys.append(tuple(range(6)))
    colors.append(paint)
    if tail:
        # The hem repeats the edge of the panel a little lower
        hem = len(points)
        points += [Vector(p) + Vector((1.5, 0, -11 - 3*(1 - abs(p[1])/low))) for p in points[12:18]] + [(0, 0, -length-tail)]
        for j in range(6):
            i = (j+1) % 6
            polys += [(12+j, 12+i, hem+i, hem+j), (hem+j, hem+i, hem+6)]
            colors += [edge, lining if j > 3 else paint]
    else:
        polys.append(tuple(range(12, 18)))
        colors.append(paint)
    add(points, polys, colors)


for name, (cloth, deep, trim, shine) in (("Day", DAY), ("Night", NIGHT)):
    strip(16, 33, 84, 0, cloth, trim, deep)
    plume(64, 16, (7, 0, -4), (.10, 0, -1), (1, 0, 0), cloth, trim, 3)
    export("GownUp" + name, .5)
    strip(34, 46, 54, 42, deep, trim, night, 11.)
    plume(62, 20, (9, 2, 8), (.05, 0, -1), (1, 0, 0), cloth, trim, 3)
    export("GownLow" + name, .5)
    # A swan's feather that hangs from the sleeve
    plume(138, 20, (0, 0, 4), (0, 0, -1), (1, 0, 0), cloth, trim, 4, deep)
    export("Plume" + name)
    strip(6.5, 6, 54, 0, trim, trim, deep, 2.5)
    export("Ribbon" + name)
    strip(6, 9, 42, 26, trim, shine, deep, 2.5)
    export("RibbonEnd" + name)
    # Sleeve and bracer
    loft([(0, 0, 9, 9, 9), (0, 0, -4, 12, 12), (0, 0, -30, 10, 10), (0, 0, -50, 8.5, 8.5), (0, 0, -55, 5, 5)], [cloth, cloth, deep, deep], 8, (1, 0, 0))
    plume(40, 12, (9, 0, 6), (.12, 0, -1), (1, 0, 0), cloth, trim, 3)
    export("ArmUpper" + name, .5)
    loft([(0, 0, 6, 6, 6), (0, 0, -3, 10, 10), (0, 0, -24, 8, 8), (0, 0, -40, 8.5, 8.5), (0, 0, -50, 5.5, 5.5)], [trim, cloth, trim, trim], 8, (1, 0, 0))
    loft([(0, 0, -25, 9.5, 9.5), (0, 0, -29, 9.5, 9.5)], shine, 8, (1, 0, 0))
    export("ArmLower" + name, .5)

# An open hand of three long feathers and a thumb, along -Z, palm toward +X
loft([(0, 0, 4, 5, 4.5), (1, 0, -7, 7, 5), (1, 0, -14, 6.5, 4)], ivory, 7)
for y, l in ((-5, 24), (0, 30), (5, 25)):
    loft([(1, y, -12, 3, 3), (3.5, y*1.5, -12 - l*.5, 2.6, 2.6), (2, y*1.7, -12 - l, .4, .4)], [ivory, gold], 5)
loft([(3, -6, -5, 2.6, 2.6), (10, -10, -12, 2.2, 2.2), (13, -9, -20, .4, .4)], [ivory, gold], 5)
export("Hand", .4)

# What paddles below: the calm is only above
loft([(0, 0, 42, 3.6, 3.6), (0, 0, 8, 3, 3), (1, 0, 0, 4.2, 4.2)], ink, 6)
add([(-5, 0, 2), (4, -4, 4), (4, 4, 4), (30, -16, -1), (35, 0, 1), (30, 16, -1), (24, -8, -2), (24, 8, -2), (3, 0, -4)],
    [(0, 1, 2), (1, 3, 6), (1, 6, 4, 2), (2, 4, 7), (2, 7, 5), (1, 6, 4), (0, 8, 3, 1), (0, 2, 5, 8), (8, 6, 3), (8, 4, 6), (8, 7, 4), (8, 5, 7)], ink)
export("Foot", .3)

# --- The dial behind her, the sun and the moon ---------------------------------------
# A ring in the plane across X, with a tick for each hour
R = 92
for k in range(24):
    a, b = math.tau*k/24, math.tau*(k+1)/24
    ring = []
    for w in (a, b):
        for r, x in ((R-4, 0), (R, 3.5), (R+4, 0), (R, -3.5)):
            ring.append((x, -math.sin(w)*r, math.cos(w)*r))
    add(ring, [(j, (j+1) % 4, 4+(j+1) % 4, 4+j) for j in range(4)], half(gold, lilac))
for k in range(12):
    a = math.tau*k/12
    c, s = math.cos(a), -math.sin(a)
    big = k % 3 == 0
    spike((0, s*(R-2), c*(R-2)), (0, s*(R + (30 if big else 15)), c*(R + (30 if big else 15))), 6 if big else 3.6, half(gold, lilac), 3, 4, (1, 0, 0))
    if big:
        spike((0, s*(R-2), c*(R-2)), (0, s*(R-20), c*(R-20)), 4, half(sun, moon), 2.5, 4, (1, 0, 0))
export("Dial", .5)


def face(x, y, z, size, mat, sleepy):
    """A small duck face: two eyes and a bill"""
    for s in (-1, 1):
        if sleepy:
            loft([(x, y + s*9*size - 4*size, z + 5*size, .8*size, 1*size), (x + 1, y + s*9*size, z + 2.5*size, 1.2*size, 1.4*size), (x, y + s*9*size + 4*size, z + 5*size, .8*size, 1*size)], ink, 4, (1, 0, 0))
        else:
            loft([(x - 2, y + s*9*size, z + 5*size, 3.4*size, 4*size), (x + 1.5, y + s*9*size, z + 5*size, 2.6*size, 3.2*size)], ink, 6, (0, 1, 0))
    loft([(x - 4, y, z - 4*size, 7*size, 3.6*size), (x + 7*size, y, z - 5.5*size, 7.5*size, 2.6*size), (x + 13*size, y, z - 6*size, 3.5*size, 1.2*size)], mat, 7, (0, 1, 0))


# The sun: an awake face in a wheel of rays
loft([(-9, 0, 0, 10, 10), (-5, 0, 0, 22, 22), (4, 0, 0, 22, 22), (9, 0, 0, 13, 13)], sun, 12, (0, 1, 0))
loft([(-4, 0, 0, 25.5, 25.5), (3, 0, 0, 25.5, 25.5)], gold, 12, (0, 1, 0))
for k in range(12):
    a = math.tau*(k+.5)/12
    c, s = math.cos(a), math.sin(a)
    l = 25 if k % 2 else 15
    spike((0, 23*s, 23*c), (0, (26+l)*s, (26+l)*c), 7, [gold, sun] if k % 2 else gold, 4, 4, (1, 0, 0))
face(9, 0, 1, 1., bill, False)
export("Sun", .4)
# The moon: a crescent that sleeps, with one star in its arms
outer, inner, points, polys = [], [], [], []
for k in range(13):
    a = math.radians(-125 + 250*k/12)
    t = math.sin(math.pi*k/12)
    o = Vector((0, 38*math.cos(a), 38*math.sin(a)))
    i = Vector((0, -15 + 31.5*math.cos(a*.824), 31.5*math.sin(a*.824))) if 0 < k < 12 else o
    m = (o + i)/2
    points += [o, m + Vector((8*t, 0, 0)), i, m - Vector((8*t, 0, 0))]
    if k:
        b = (k-1)*4
        polys += [(b+j, b+(j+1) % 4, b+4+(j+1) % 4, b+4+j) for j in range(4)]
points = [(p[0], -p[1], p[2]) for p in points]
add(points, polys, [moon if (i % 4) in (0, 1) else lilac for i in range(len(polys))])
face(7, -27, 1, .8, bill, True)
star = []
for k in range(10):
    a, r = math.tau*k/10, (11 if k % 2 == 0 else 4.6)
    star.append((0, 14 + r*math.sin(a), r*math.cos(a)))
add(star + [(5, 14, 0), (-5, 14, 0)], [(k, (k+1) % 10, 10) for k in range(10)] + [(k, (k+1) % 10, 11) for k in range(10)], moon)
export("Moon", .3)

# Flat signs for the marks on the floor, a metre from the middle to the tip. All glow in the colour of their mark.
disc = [(0, 0, 2)] + [(r*math.cos(math.tau*k/24), r*math.sin(math.tau*k/24), 2) for k in range(24) for r in (56,)]
add(disc, [(0, 1 + k, 1 + (k+1) % 24) for k in range(24)], sun)
for k in range(12):
    a = math.tau*k/12
    tip = 100 if k % 2 == 0 else 84
    c, s = math.cos(a), math.sin(a)
    add([(66*c - 11*s, 66*s + 11*c, -2), (66*c + 11*s, 66*s - 11*c, -2), (tip*c, tip*s, -2), (66*c - 11*s, 66*s + 11*c, 2), (66*c + 11*s, 66*s - 11*c, 2), (tip*c, tip*s, 2)],
        [(0, 1, 2), (3, 4, 5), (0, 1, 4, 3), (1, 2, 5, 4), (2, 0, 3, 5)], sun)
add([(x, y, z) for z in (-2, 2) for x, y in ((56*math.cos(math.tau*k/24), 56*math.sin(math.tau*k/24)) for k in range(24))], [(k, (k+1) % 24, 24 + (k+1) % 24, 24 + k) for k in range(24)], sun)
export("SignSun")
rim = [(100*math.cos(math.radians(a)), 100*math.sin(math.radians(a))) for a in range(52, 309, 16)]
hollow = [(38 + 80*math.cos(math.radians(a)), 80*math.sin(math.radians(a))) for a in [73 + (287 - 73)*k/16 for k in range(17)]]
hollow = [rim[0]] + hollow[1:-1] + [rim[-1]]
count = len(rim)
add([(x, y, z) for z in (-2, 2) for x, y in rim + hollow],
    [(base + k, base + k+1, base + count + k+1, base + count + k) for base in (0, 2*count) for k in range(count - 1)]
    + [(k, k+1, 2*count + k+1, 2*count + k) for k in range(count - 1)] + [(count + k, count + k+1, 3*count + k+1, 3*count + k) for k in range(count - 1)], moon)
export("SignMoon")

(OUT / "veil_palette.json").write_text(json.dumps(palette, indent=1))
print("TOTAL tris of the meshes", total)


# --- Preview ------------------------------------------------------------------------
def previews():
    """Her at rest, beside a hero and a miniboss. The joints are those of UDuckVeilBody."""
    scene = bpy.context.scene
    for obj in built.values():
        obj.hide_render = True
    size = .88

    def turn(pitch=0., yaw=0., roll=0.):
        return Matrix.Rotation(math.radians(yaw), 4, "Z") @ Matrix.Rotation(math.radians(pitch), 4, "Y") @ Matrix.Rotation(math.radians(roll), 4, "X")

    def put(name, parent, at, rot=Matrix(), scale=(1, 1, 1)):
        here = parent @ Matrix.Translation(Vector(at) * .01) @ rot
        obj = built[name].copy()
        bpy.context.collection.objects.link(obj)
        obj.hide_render = False
        obj.matrix_world = here @ Matrix.Diagonal((*scale, 1))
        return here

    waist = put("Waist", Matrix.Scale(size, 4), (0, 0, 218))
    chest = put("Chest", waist, (0, 0, 34))
    put("Dial", chest, (-36, 0, 78), turn(-6))
    low = put("NeckLow", chest, (-2, 0, 64), turn(36))
    mid = put("NeckMid", low, (0, 0, 44), turn(-60))
    top = put("NeckTop", mid, (0, 0, 42), turn(34))
    head = put("Head", top, (0, 0, 40), turn(0), (1.3, 1.3, 1.3))
    put("Jaw", head, (29, 0, -4), turn(3), (1.3, 1.3, 1.3))
    for s, side in ((-1, "Day"), (1, "Night")):
        upper = put("ArmUpper" + side, chest, (0, s*40, 52), turn(-14, 0, s*34), (1, -s, 1))
        fore = put("ArmLower" + side, upper, (0, 0, -50), turn(-52), (1, -s, 1))
        put("Hand", fore, (0, 0, -48), turn(-15), (1, -s, 1))
        for k in range(5):
            on, z = (upper, -14 - 20*k) if k < 2 else (fore, -4 - 15*(k-2))
            put("Plume" + side, on, (-6, 0, z), turn(4 + 9*k if k < 2 else 58 + 7*k), (.95, .95, .76 + .1*k))
        put("Foot", Matrix.Scale(size, 4), (-4 - s*7, s*11, 10), turn(12 - s*16))
    for k in range(8):
        a = math.radians(22.5 + 45*k)
        side = "Night" if math.sin(a) > 0 else "Day"
        up = put("GownUp" + side, waist, (27*math.cos(a), 28*math.sin(a), -4), turn(0, math.degrees(a)) @ turn(-24))
        put("GownLow" + side, up, (0, 0, -80), turn(4 if math.cos(a) > 0 else -16), (1, 1, 1 if math.cos(a) > 0 else 1.25))
    for k, (s, side) in enumerate(((-1, "Day"), (1, "Night"))):
        here = put("Ribbon" + side, waist, (-26, s*12, 2), turn(38, -s*14))
        for j in range(3):
            here = put("Ribbon" + side if j < 2 else "RibbonEnd" + side, here, (0, 0, -52), turn(8 - 22*j))
    put("Sun", Matrix.Scale(size, 4), (10, -135, 300), turn(0, -12))
    put("Moon", Matrix.Scale(size, 4), (10, 135, 300), turn(0, 12))
    for files, spot in ((("SM_DuckHero_Aegis",), (.6, 2.9)), (("SM_DuckMoonbladeMantis_Body", "SM_DuckMoonbladeMantis_PartL1", "SM_DuckMoonbladeMantis_PartR1"), (-.4, -3.4))):
        for file in files:
            bpy.ops.import_scene.gltf(filepath=str(OUT / f"{file}.glb"))
            for obj in bpy.context.selected_objects:
                if not obj.parent:
                    joint = (.32, .24 if "L1" in file else -.24, 2.26) if "Part" in file else (0, 0, 0)
                    obj.location = Vector((*spot, 0)) + Vector(joint)
    floor = bpy.data.meshes.new("Floor")
    floor.from_pydata([(-60, -60, 0), (60, -60, 0), (60, 60, 0), (-60, 60, 0)], [], [(0, 1, 2, 3)])
    mat = bpy.data.materials.new("Floor")
    mat.use_nodes = True
    mat.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (.10, .095, .11, 1)
    floor.materials.append(mat)
    bpy.context.collection.objects.link(bpy.data.objects.new("Floor", floor))
    for spot, power, width, color in (((8, -5, 9), 1500, 3, (1, .9, .75)), ((6, 8, 5), 800, 5, (.7, .78, 1)), ((-9, 2, 7), 1300, 3, (.8, .7, 1))):
        lamp = bpy.data.objects.new("Lamp", bpy.data.lights.new("Lamp", "AREA"))
        lamp.data.energy, lamp.data.size, lamp.data.color, lamp.location = power, width, color, spot
        lamp.rotation_euler = (Vector((0, 0, 2.4)) - lamp.location).to_track_quat("-Z", "Y").to_euler()
        bpy.context.collection.objects.link(lamp)
    world = scene.world = bpy.data.worlds.new("World")
    world.use_nodes = True
    world.node_tree.nodes["Background"].inputs[0].default_value = (.28, .26, .36, 1)
    camera = scene.camera = bpy.data.objects.new("Camera", bpy.data.cameras.new("Camera"))
    bpy.context.collection.objects.link(camera)
    scene.render.engine = "BLENDER_EEVEE_NEXT"
    scene.eevee.taa_render_samples = 24
    scene.render.resolution_x, scene.render.resolution_y = 1000, 800
    PREVIEW.mkdir(parents=True, exist_ok=True)
    for name, eye, at, lens in (("front", (12.5, 0, 2.6), (0, 0, 2.2), 50), ("day", (4.5, -11, 2.6), (0, 0, 2.2), 50), ("night", (4.5, 11, 2.6), (0, 0, 2.2), 50), ("back", (-12, -2, 3.4), (0, 0, 2.2), 50),
                                ("face", (3.0, -.9, 4.1), (.2, 0, 3.75), 50), ("face2", (3.0, 1.2, 3.9), (.2, 0, 3.75), 50), ("sky", (4.2, 0, 3), (0, -1.15, 2.7), 60), ("sky2", (4.2, 0, 3), (0, 1.15, 2.7), 60)):
        camera.location, camera.data.lens = eye, lens
        camera.rotation_euler = (Vector(at) - Vector(eye)).to_track_quat("-Z", "Y").to_euler()
        scene.render.filepath = str(PREVIEW / f"{name}.png")
        bpy.ops.render.render(write_still=True)


if PREVIEW:
    previews()
