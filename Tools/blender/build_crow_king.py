"""Malcor, the Crow King: every part of his jointed body, his weapon and his crows.
Run with Blender -b --factory-startup --python Tools/blender/build_crow_king.py
Built in cm, +X forward, +Y left, each part around its joint. Limbs hang down along -Z, the blade stands up along +Z.
Import with Tools/unreal/import_crow_king.py. Joints live in UDuckCrowBody (Source/Duck/Boss/DuckCrowKing.cpp).
"""
import json
import math
from pathlib import Path
import bmesh
import bpy
from mathutils import Vector

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / "AssetsStaging/Meshes"
bpy.ops.wm.read_factory_settings(use_empty=True)
verts, faces, slots, palette, total = [], [], [], {}, 0


def material(name, rgb, accent=None, glow=0., metal=.05, rough=.55):
    mat = bpy.data.materials.new("M_" + name)
    palette[name] = dict(BaseColor=rgb, AccentColor=accent or rgb, EmissiveColor=rgb if glow else (0, 0, 0),
                         EmissiveIntensity=glow, Metallic=metal, Roughness=rough)
    return mat


plume = material("CrowPlume", (.022, .018, .060), (.12, .08, .34), glow=.03)
sheen = material("CrowSheen", (.040, .036, .150), (.20, .16, .62), glow=.05, rough=.34)
# Tips: pale enough to draw his outline in the dark
down = material("CrowDown", (.130, .060, .340), (.42, .24, .90), glow=.14, rough=.55)
leather = material("CrowLeather", (.06, .035, .08), (.20, .12, .28), rough=.7)
gold = material("CrowGold", (.40, .19, .035), (.95, .58, .18), glow=.03, metal=.6, rough=.3)
gold_dark = material("CrowGoldDark", (.10, .048, .026), (.38, .20, .08), metal=.6, rough=.38)
horn = material("CrowHorn", (.36, .29, .22), (.62, .52, .40), rough=.5)
horn_dark = material("CrowHornDark", (.085, .065, .080), (.26, .20, .24), rough=.45)
steel = material("CrowSteel", (.13, .14, .26), (.50, .52, .80), glow=.03, metal=.6, rough=.25)
glow = material("CrowGlow", (.60, .07, 1.), (.80, .30, 1.), glow=1.7, rough=.2)
arc = material("CrowArc", (.42, .03, 1.), (.60, .15, 1.), glow=2.2, rough=.2)
ember = material("CrowEye", (1., .012, .035), (1., .06, .05), glow=3.2, rough=.2)
dawn = material("CrowDawn", (1., .58, .08), (1., .85, .4), glow=3., rough=.3)


def add(points, polygons, paint):
    base = len(verts)
    verts.extend(Vector(p) * .01 for p in points)
    for i, poly in enumerate(polygons):
        faces.append(tuple(base + v for v in poly))
        slots.append(paint[i] if isinstance(paint, (list, tuple)) else paint)


def loft(rows, paint, sides=8, axis=(0, 1, 0), turn=.5):
    """Rings along a line: x, y, z, half width along the axis, half depth across it. One paint for each segment."""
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
                colors.append(paint[min(i-1, len(paint)-1)] if isinstance(paint, (list, tuple)) else paint)
    end = len(points) - sides
    polys += [tuple(range(sides)), tuple(range(end, end+sides))]
    add(points, polys, colors + [colors[0], colors[-1]])


def spike(base, tip, wide, paint, deep=None, sides=4, axis=(0, 1, 0), bend=(0, 0, 0)):
    a, b = Vector(base), Vector(tip)
    m = a.lerp(b, .5) + Vector(bend)
    loft([(*a, wide, deep or wide), (*m, wide*.7, (deep or wide)*.7), (*b, 0, 0)], paint, sides, axis)


def sheet(outline, thick, paint, spine=None, edge=None, normal=(1, 0, 0), ridge=1.):
    """A faceted blade or feather: an outline of (across, along) points around a raised spine.
    It lies in the plane across the normal; along runs up +Z of the part. The edge colour dips its tip."""
    n = Vector(normal).normalized()
    up = Vector((0, 0, 1))
    side = up.cross(n).normalized()
    count = len(outline)
    low = min(p[1] for p in outline)
    high = max(p[1] for p in outline)
    rim = [side*x + up*z for x, z in outline]
    points = rim[:]
    front, back = [], []
    steps = 4
    for k in range(steps+1):
        z = low + (high-low)*(.06 + .86*k/steps)
        fat = thick*ridge*(1 - .75*k/steps)
        points += [up*z + n*fat, up*z - n*fat]
    def nearest(p):
        t = (p.z - low)/(high-low)
        return max(0, min(steps, round((t-.06)/.86*steps)))
    polys, colors = [], []
    for i in range(count):
        j = (i+1) % count
        a, b = nearest(rim[i]), nearest(rim[j])
        for s in (0, 1):
            pa, pb = count + 2*a + s, count + 2*b + s
            polys.append((i, j, pb) if pa == pb else (i, j, pb, pa))
            colors.append(edge if edge and (rim[i].z + rim[j].z)*.5 > low + (high-low)*.56 else paint)
    add(points, polys, colors)
    if spine:
        loft([(*(up*(low - (high-low)*.02)), 2.2, thick+1.2), (*(up*(low+(high-low)*.55)), 1.6, thick*.7+1), (*(up*(high-2)), .5, .8)], spine, 4, side, 0)


def moved(start, move=(0, 0, 0), turn=None, scale=1.):
    """Moves everything added since start"""
    for v in verts[start:]:
        p = Vector(v) * scale
        if turn:
            p = turn @ p
        v[:] = p + Vector(move) * .01


def feather(length, width, at, aim, face, paint, edge=None, spine=None, thick=3.5, notch=True):
    """One big simple feather from a point toward aim. Face is the way its flat side looks."""
    from mathutils import Matrix
    start = len(verts)
    w, l = width, length
    outline = [(-.25*w, 0), (-.85*w, .22*l), (-w, .55*l)]
    if notch:
        outline += [(-.62*w, .62*l), (-.82*w, .76*l)]
    outline += [(0, l), (.78*w, .74*l), (w, .46*l), (.8*w, .2*l), (.25*w, 0)]
    sheet(outline, thick, paint, spine, edge)
    z = Vector(aim).normalized()
    x = Vector(face)
    x = (x - z*x.dot(z)).normalized()
    y = z.cross(x)
    moved(start, at, Matrix((x, y, z)).transposed())


def claw(points, paint, sides=5, axis=(0, 1, 0), flat=1.):
    """A curved horn or talon through points (x, y, z, half width), sharp at its end"""
    loft([(x, y, z, r, r*flat) for x, y, z, r in points], paint, sides, axis)


def mirror(start):
    v0, f0 = start
    base = len(verts)
    verts.extend(Vector((v.x, -v.y, v.z)) for v in verts[v0:base])
    for poly, mat in list(zip(faces[f0:], slots[f0:])):
        faces.append(tuple(base + v - v0 for v in reversed(poly)))
        slots.append(mat)


def mark():
    return len(verts), len(faces)


def export(name, bevel=0.):
    global total
    mesh = bpy.data.meshes.new("SM_Crow_" + name)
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
        hard = [e for e in bm.edges if len(e.link_faces) == 2 and e.calc_face_angle(0) > .45 and e.calc_length() > .05]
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
    verts.clear(), faces.clear(), slots.clear()


# --- Trunk ---------------------------------------------------------------------
loft([(0, 0, -20, 15, 12), (0, 0, -6, 26, 19), (0, 0, 8, 25, 18), (0, 0, 16, 21, 15)], [leather, leather, gold], 8)
loft([(19, 0, 2, 9, 4), (23, 0, 4, 5, 3)], gold, 6, (0, 1, 0))
for y, l in ((0, 66), (19, 56), (-19, 56)):
    feather(l, 13, (17 - abs(y)*.35, y, 2), (.16, y*.006, -1), (1, y*.03, 0), sheen if y else plume, down, gold if not y else None)
# The skull of a rival on his belt, with chains to both sides
loft([(0, 0, 3, 29, 22), (0, 0, 11, 28.5, 21.5)], leather, 8)
start = len(verts)
loft([(-8, 0, 3, 6, 6), (-3, 0, 4, 13, 11), (6, 0, 3, 12, 9), (16, 0, 0, 7, 6), (30, 0, -8, 4, 4), (36, 0, -18, 0, 0)], [horn_dark, horn, horn, horn, horn], 7)
for side in (-1, 1):
    loft([(6, side*7, 5, 4, 4), (10, side*9.5, 5, 2.5, 2.5)], leather, 5, (0, 0, 1))
    loft([(8, side*7.5, 5, 1.6, 1.6), (12, side*9.5, 5, .4, .4)], ember, 5, (0, 0, 1))
    claw([(-2, side*9, 10, 4), (-8, side*17, 18, 3), (-8, side*20, 30, 0)], horn_dark)
moved(start, (24, 0, 2), None, 1.15)
export("Hips", .8)

# A narrow waist, a deep chest and a mane of big feathers that frames the head
loft([(0, 0, -6, 20, 14), (1, 0, 14, 24, 17), (4, 0, 42, 37, 26), (2, 0, 64, 42, 27), (-2, 0, 80, 30, 21), (0, 0, 94, 13, 12)], [leather, plume, plume, plume, plume], 10)
# Breastplate: two gold plates that meet over a burning heart
start = mark()
add([(29, 0, 64), (27, 21, 72), (26, 30, 56), (30, 17, 36), (27, 0, 20), (35, 0, 54), (36, 12, 54)],
    [(0, 1, 6, 5), (1, 2, 6), (2, 3, 6), (3, 4, 5, 6), (0, 4, 3, 2, 1)], [gold, gold, gold_dark, gold, gold_dark])
# Shoulders: three stacked feathers over a gold cap
for k, (l, w, z, out) in enumerate(((92, 30, 78, .98), (80, 27, 71, .64), (64, 23, 63, .3))):
    feather(l, w, (-2 + 4*k, 24 + 4*k, z + 4), (-.12 + .1*k, out, .34 - .42*k), (.25, -.35, 1), (sheen, plume, plume)[k], (down, sheen, sheen)[k], None, 5)
loft([(3, 28, 82, 20, 15), (3, 48, 79, 19, 14), (3, 63, 68, 8, 7)], [gold, gold_dark], 6, (1, 0, 0))
mirror(start)
loft([(33, 0, 52, 11, 12), (38, 0, 52, 10, 11)], gold_dark, 6, (0, 1, 0))
loft([(34, 0, 52, 0, 0), (40, 0, 52, 9, 10.5), (48, 0, 52, 0, 0)], ember, 6, (0, 1, 0))
for z, r, paint in ((70, 37, gold_dark), (76, 34, gold)):
    loft([(0, 0, z, r+2, r*.72), (0, 0, z+7, r-3, r*.66)], paint, 10)
start = len(verts)
loft([(-33, 0, 20, 0, 0), (-36, 0, 27, 15, 7), (-37, 0, 42, 20, 9), (-36, 0, 58, 14, 7), (-33, 0, 66, 0, 0)], gold, 8)
loft([(-44, 7, 62, .4, .6), (-46.5, -3, 52, 2, 1.6), (-47, 5, 43, 2, 1.6), (-46, -4, 32, 2, 1.6), (-43, 2, 24, .4, .6)], glow, 4)
for side in (-1, 1):
    spike((-34, side*14, 50), (-38, side*58, 74), 8, gold, 4, 4, (0, 0, 1))
    spike((-34, side*14, 38), (-38, side*50, 46), 7, gold_dark, 4, 4, (0, 0, 1))
moved(start, (-15, 0, 4))
# Three talons of iron rise from each shoulder
start = mark()
loft([(0, 34, 88, 25, 15), (0, 58, 86, 24, 14), (0, 76, 72, 13, 9)], [gold_dark, leather], 6, (1, 0, 0))
loft([(0, 40, 97, 20, 5), (0, 60, 95, 19, 5)], gold, 6, (1, 0, 0))
for x, y, tall, out in ((-14, 46, 74, 30), (2, 60, 62, 44), (16, 68, 42, 46)):
    claw([(x, y, 90, 9), (x - 6, y + out*.62, 90 + tall*.34, 7.5), (x - 10, y + out*.86, 90 + tall*.7, 4.5), (x - 6, y + out*.72, 90 + tall, 0)], [gold_dark, horn_dark, horn], 5, (1, 0, 0))
mirror(start)
# A burning crack down his breast
loft([(36.5, 3, 34, .5, .8), (38, -3, 27, 2.2, 1.6), (36, 3, 17, 2.2, 1.6), (33, -2, 8, .4, .6)], ember, 4)
for a, l in ((180, 168), (160, 176), (-160, 176), (138, 166), (-138, 166), (116, 140), (-116, 140), (94, 104), (-94, 104), (74, 62), (-74, 62)):
    c, s = math.cos(math.radians(a)), math.sin(math.radians(a))
    feather(l, 25, (c*9 - 4, s*17, 68), (c*.62, s*1.05, 1.), (-c, -s, .5), plume if abs(a) in (180, 138, 94) else sheen, down, None, 4.5)
export("Torso", 1.)

# --- Head: a long skull, a beak like a sickle with teeth, eyes that burn backward ----------------------
loft([(-6, 0, -12, 11, 11), (-6, 0, 4, 18, 18), (-2, 0, 20, 20, 21), (-4, 0, 33, 16, 18), (-10, 0, 42, 8, 10)], plume, 8)
loft([(10, 0, 18, 15, 13), (32, 0, 18, 11, 10.5), (58, 0, 13, 7.5, 8), (80, 0, 1, 5, 6), (91, 0, -15, 2.4, 3.4), (90, 0, -32, 0, 0)], [horn_dark, horn_dark, horn_dark, horn, horn], 6, (0, 1, 0), 0)
start = mark()
# Eye: a slit that runs up and back, with a flame behind it
add([(28, 7, 24), (22, 19, 35), (6, 24.5, 36), (11, 22, 25), (25, 13, 20), (28, 15, 28)], [(0, 1, 5), (1, 2, 3, 5), (3, 4, 5), (4, 0, 5), (0, 4, 3, 2, 1)], ember)
claw([(12, 21.5, 31, 4.5), (-8, 27, 39, 3), (-32, 31, 53, 0)], ember, 4, (0, 1, 0), .5)
# Brow: a heavy blade that hoods the eye and ends in a horn
add([(39, 1, 31), (25, 22, 48), (-6, 31, 52), (4, 26, 37), (33, 9, 25.5), (26, 13, 45)], [(0, 5, 1), (1, 5, 3, 2), (0, 4, 5), (4, 3, 5), (0, 1, 2, 3, 4)], [horn, horn, horn_dark, horn_dark, horn_dark])
claw([(0, 25, 42, 9), (-24, 35, 53, 7), (-46, 40, 74, 4), (-54, 37, 98, 0)], [horn_dark, horn_dark, horn], 5)
# Teeth along the edge of the beak
for k in range(5):
    x = 30 + 10.5*k
    spike((x, 9.2 - 1.25*k, 9.5 - .55*k*k), (x + 3, 9.4 - 1.3*k, -2 - .6*k*k), 2.3, horn, 1.8)
# A beard of ragged feathers
for l, a, z in ((52, .5, 26), (46, .9, 12), (40, .7, 0)):
    feather(l, 9, (-10, 12, z), (-1, a*.6, .5*(z/20-.5)), (0, 1, .2), sheen, down, None, 3, False)
mirror(start)
for y in (-7, 7):
    feather(40, 8, (2, y, -6), (.25, y*.03, -1), (1, 0, 0), plume, down, None, 3, False)
export("Head", .8)
loft([(4, 0, 0, 11, 5), (24, 0, -3, 8, 4.5), (50, 0, -8, 4, 3), (68, 0, -17, 0, 0)], [horn_dark, horn_dark, horn], 6)
for side in (-1, 1):
    for k in range(3):
        spike((20 + 11*k, side*(7 - 1.5*k), -1 - k), (22 + 11*k, side*(7.2 - 1.5*k), 8 - k), 2.4, horn, 2)
export("Jaw", .8)
# Seven talons of dark gold close round a piece of the stolen light. Shards of the egg stand between them.
loft([(0, 0, -5, 20, 20), (0, 0, 3, 25, 25), (0, 0, 10, 24, 24)], [gold_dark, gold], 10)
loft([(0, 0, 2, 21, 21), (0, 0, 11, 17, 17)], leather, 10)
TALONS = ((0, 62), (48, 74), (-48, 74), (96, 92), (-96, 92), (146, 108), (-146, 108))
for a, tall in TALONS:
    c, s_ = math.cos(math.radians(a)), math.sin(math.radians(a))
    side = (-s_, c, 0)
    back = -8 if abs(a) > 60 else 0
    rows = [(c*22, s_*22, 2, 8.5, 5), (c*35 + back*.5, s_*35, tall*.34, 7, 4.5), (c*40 + back*1.4, s_*40, tall*.66, 4.6, 3.2), (c*30 + back*2, s_*30, tall, 0, 0)]
    loft(rows, [gold_dark, gold, gold], 5, side)
    loft([(c*29.5 + back*.2, s_*29.5, 8, .6, 1.2), (c*40 + back*.6, s_*40, tall*.36, 1.7, 1.6), (c*43.6 + back*1.4, s_*43.6, tall*.62, .4, .8)], glow, 4, side)
for a, tall in ((24, 30), (-24, 26), (72, 36), (-72, 40), (121, 42), (-121, 36), (180, 50)):
    c, s_ = math.cos(math.radians(a)), math.sin(math.radians(a))
    at = [(c*23 - s_*w, s_*23 + c*w, z) for w, z in ((-8, 4), (8, 4), (9, tall*.55), (2, tall), (-4, tall*.62), (-9, tall*.8))]
    inner = [(x - c*2.5, y - s_*2.5, z) for x, y, z in at]
    n = len(at)
    add(at + inner, [tuple(range(n)), tuple(range(n, 2*n))[::-1]] + [(i, (i+1) % n, n + (i+1) % n, n + i) for i in range(n)], [gold, glow] + [horn]*n)
loft([(0, 0, 13, 0, 0), (0, 0, 21, 10, 10), (0, 0, 32, 11.5, 11.5), (0, 0, 48, 0, 0)], glow, 6)
export("Crown", .5)

# --- Arms ----------------------------------------------------------------------------
loft([(0, 0, 8, 13, 13), (0, 0, -8, 16, 16), (0, 0, -34, 12.5, 12.5), (0, 0, -58, 10, 10)], [plume, plume, leather], 7, (1, 0, 0))
for k in range(4):
    a = math.tau*(k+.5)/4
    feather(36, 11, (7*math.cos(a), 7*math.sin(a), -2), (.28*math.cos(a), .28*math.sin(a), -1), (math.cos(a), math.sin(a), 0), sheen if k % 2 else plume, down, None, 3, False)
export("ArmUpper")
loft([(0, 0, 5, 9, 9), (0, 0, -6, 14.5, 14.5), (0, 0, -38, 11.5, 11.5), (0, 0, -52, 8, 8)], [gold_dark, gold, gold_dark], 7, (1, 0, 0))
for z, l in ((-4, 1.), (-20, .8), (-34, .6)):
    claw([(-8, 0, z, 6), (-8 - 24*l, 0, z + 10*l, 4), (-8 - 36*l, 0, z + 32*l, 0)], [gold_dark, horn], 4)
export("ArmLower", .8)
# A fist around the grip: knuckles in front, three claws
loft([(-2, 0, -9, 9, 9), (-1, 0, 0, 10.5, 10.5), (-2, 0, 9, 9, 9)], leather, 7)
for z in (-7, 0, 7):
    loft([(5, -9, z, 3.8, 3.8), (13, -3, z, 3.8, 3.8), (12, 8, z, 3.2, 3.2), (2, 19, z-2, 0, 0)], [horn_dark, horn_dark, horn], 5, (0, 0, 1))
claw([(-6, 0, 8, 5), (-20, 0, 16, 3.5), (-30, 0, 30, 0)], [gold_dark, horn])
export("Hand", .8)

# --- Legs -------------------------------------------------------------------------------
loft([(0, 0, 8, 14, 15), (1, 0, -14, 17, 18), (1, 0, -48, 11, 12), (0, 0, -78, 8, 8)], [plume, plume, leather], 7, (0, 1, 0))
for a in (0, 90, 180, 270):
    c, s_ = math.cos(math.radians(a)), math.sin(math.radians(a))
    feather(52, 15, (9*c, 9*s_, 2), (.2*c, .2*s_, -1), (c, s_, 0), sheen, down, None, 4)
export("Thigh")
loft([(0, 0, 6, 8, 8), (2, 0, -6, 12, 11), (0, 0, -40, 8.5, 9), (0, 0, -72, 6, 6)], [gold, gold, gold_dark], 7, (0, 1, 0))
claw([(8, 0, -10, 9), (24, 0, 8, 6), (26, 0, 34, 0)], [gold_dark, horn], 5)
for side in (-1, 1):
    spike((-2, side*8, -14), (-16, side*22, 10), 7, gold, 3, 4, (0, 1, 0))
loft([(0, 0, -52, 10.5, 11), (0, 0, -60, 9.5, 10)], gold, 7)
export("Shin", .8)
loft([(-6, 0, -2, 7, 7), (4, 0, -3, 8.5, 6), (13, 0, -6, 7, 4)], horn_dark, 6)
for a in (-26, 0, 26):
    c, s = math.cos(math.radians(a)), math.sin(math.radians(a))
    loft([(8*c, 8*s, -6, 4.4, 5), (25*c, 25*s, -6, 3.6, 4), (38*c, 38*s, -2, 3.2, 3.8), (55*c, 55*s, -11, 0, 0)], [horn_dark, horn_dark, horn], 5)
loft([(-8, 0, -4, 4, 4), (-19, 0, -6, 3.4, 3.4), (-29, 0, -11, 0, 0)], [horn_dark, horn], 5)
export("Foot")

# --- Cloak and wings ------------------------------------------------------------------------
def strip(width, low, length, tail):
    """Cloth that hangs down, bent a little so that it catches the light"""
    w, d = width*.5, 5
    rows = [(0, w), (-length*.5, (w+low)*.5), (-length, low)]
    points, polys = [], []
    for z, half in rows:
        points += [(d*.4, -half, z), (-d, 0, z), (d*.4, half, z), (d*.4+3, 0, z)]
    for k in range(2):
        b = k*4
        polys += [(b+j, b+(j+1) % 4, b+4+(j+1) % 4, b+4+j) for j in range(4)]
    points.append((-1, 0, -length-tail))
    polys += [(0, 1, 2, 3)] + [(8+j, 8+(j+1) % 4, 12) for j in range(4)]
    return points, polys

add(*strip(36, 21, 80, 1), plume)
for y in (-9, 9):
    feather(56, 11, (-6, y, -22), (-.06, 0, -1), (-1, y*.02, 0), sheen, down, None, 2.5)
export("CapeUp")
add(*strip(42, 17, 62, 56), plume)
for y in (-10, 10):
    feather(56, 11, (-5, y, 8), (-.05, y*.004, -1), (-1, y*.02, 0), sheen, down, None, 2.5)
feather(112, 17, (-6, 0, -8), (-.03, 0, -1), (-1, 0, 0), sheen, down, gold_dark, 2.5)
for y in (-15, 15):
    feather(66, 9, (-4, y, -16), (-.05, y*.008, -1), (-1, y*.03, 0), plume, down, None, 2.5)
export("CapeLow")
loft([(0, 0, 6, 9, 9), (0, 0, -20, 11, 9), (0, 0, -70, 8, 7), (0, 0, -96, 7, 6)], [sheen, plume, plume], 6, (0, 1, 0))
for z in (-18, -44, -70):
    feather(44, 14, (5, 0, z+8), (.12, 0, -1), (1, 0, 0), sheen, down, None, 3)
export("WingArm")
feather(168, 22, (0, 0, 4), (0, 0, -1), (1, 0, 0), sheen, down, None, 4.5)
loft([(0, 0, 8, 3.5, 6), (0, 0, -80, 2.6, 5), (0, 0, -150, .6, 1.5)], horn_dark, 4, (0, 1, 0), 0)
export("Quill")

# --- The Feather of Kings: a pole with one enormous quill of steel, barbs and all ----------------
loft([(0, 0, -108, 4, 4), (0, 0, 34, 4.4, 4.4)], leather, 6, (1, 0, 0))
spike((0, 0, -100), (0, 0, -134), 9, gold, 9, 5)
for z in (-76, -24, 18):
    loft([(0, 0, z-4, 6.2, 6.2), (0, 0, z+4, 6.2, 6.2)], gold, 6, (1, 0, 0))
start = len(verts)
sheet([(-9, 0), (-34, 30), (-40, 92), (-34, 170), (0, 236), (26, 168), (30, 92), (25, 30), (9, 0)], 7, steel, None, None, (0, 1, 0))
moved(start, (0, 0, 34))
# Barbs along both edges, longer on the cutting one
for k in range(5):
    z = 62 + 38*k
    feather(72 - 5*k, 17 - k, (-24 + k*2, 0, z), (-.62 + .05*k, 0, 1), (0, 1, 0), steel, down, None, 5)
    feather(52 - 4*k, 13 - k, (18 - k*2, 0, z), (.5 - .05*k, 0, 1), (0, 1, 0), steel, sheen, None, 4.5)
loft([(14, 0, 96, 6, 15), (52, 0, 112, 5, 19), (92, 0, 98, 4, 16), (122, 0, 60, 2.6, 10), (134, 0, 14, 0, 0)], [gold_dark, steel, steel, steel], 4, (0, 1, 0), 0)
loft([(30, 0, 124, 6.6, 2), (62, 0, 124, 5.6, 2.2), (98, 0, 104, 4.6, 2), (126, 0, 60, .5, .6)], ember, 4, (0, 1, 0), 0)
loft([(0, 0, 30, 3.6, 10), (0, 0, 180, 2.8, 8.5), (0, 0, 292, .6, 1)], ember, 4, (1, 0, 0), 0)
for s_ in (-1, 1):
    spike((s_*4, 0, 34), (s_*48, 0, 58), 11, gold, 6, 4, (0, 1, 0), (0, 0, -10))
loft([(0, 0, 24, 14, 11), (0, 0, 46, 11, 11)], gold, 6, (1, 0, 0))
export("Blade", .8)

# --- Loose things ---------------------------------------------------------------------------------
# Thrown feather, point first along +X, with its middle at the origin
start = len(verts)
feather(120, 15, (-50, 0, 0), (1, 0, 0), (0, 0, 1), steel, plume, None, 4)
loft([(-62, 0, 0, 2.5, 6.5), (20, 0, 0, 2, 5.5), (68, 0, 0, .3, .5)], glow, 4, (0, 1, 0), 0)
export("Dart")
# A crow in flight. Its wing is a part of its own, so that it can beat.
loft([(-34, 0, 0, 5, 2), (-16, 0, 1, 11, 9), (8, 0, 3, 11, 10), (24, 0, 8, 8, 8), (33, 0, 9, 6, 6)], [plume, sheen, plume, plume], 6)
spike((30, 0, 8), (52, 0, 3), 5, horn, 4)
loft([(-26, 0, 1, 6, 2), (-54, 0, 0, 15, 2)], plume, 4)
start = mark()
loft([(28, 4, 11, 2.4, 2.4), (29, 8, 11, 1, 1)], glow, 5, (0, 0, 1))
mirror(start)
export("Bird")
add([(18, 0, 0), (-14, 0, 0), (20, 34, 3), (-22, 34, 2), (4, 74, 0), (-10, 60, 0), (-26, 50, 0), (4, 20, 5)],
    [(0, 2, 7), (2, 4, 5, 7), (5, 6, 7), (6, 3, 7), (3, 1, 7), (1, 0, 7), (0, 1, 3, 6, 5, 4, 2)], [sheen, plume, sheen, plume, plume, plume, plume])
export("BirdWing")
# What the blade leaves in the air: a crescent from -62 to 62 degrees, 100 cm across
ring, polys = [], []
for k in range(13):
    a = math.radians(-62 + 124*k/12)
    fat = math.sin(math.pi*k/12)
    for r, z in ((100, 0), (100 - 9*fat - .5, 2.4*fat), (100 - 9*fat - .5, -2.4*fat)):
        ring.append((math.cos(a)*r, math.sin(a)*r, z))
    if k:
        b = (k-1)*3
        polys += [(b+j, b+(j+1) % 3, b+3+(j+1) % 3, b+3+j) for j in range(3)]
add(ring, polys + [(0, 1, 2), (36, 37, 38)], arc)
export("Slash")
# A road: one of his feathers, stuck in the floor, as tall as a door
feather(262, 30, (0, 0, -18), (0, 0, 1), (1, 0, 0), plume, sheen, None, 6)
loft([(0, 0, -20, 3.6, 8), (0, 0, 120, 2.8, 7), (0, 0, 236, .6, 1)], glow, 4, (1, 0, 0), 0)
loft([(0, 0, 0, 9, 7), (0, 0, 12, 7, 6)], gold, 6, (1, 0, 0))
for a, l in ((.5, 26), (2.4, 20), (4.3, 23)):
    spike((9*math.cos(a), 9*math.sin(a), -4), (26*math.cos(a), 26*math.sin(a), l-8), 7, horn_dark, 5)
export("Road", .6)

# A spark of the light that he drank, and one metre of a ray, along +X
loft([(0, 0, -26, 0, 0), (0, 0, -8, 13, 13), (0, 0, 6, 15, 15), (0, 0, 30, 0, 0)], dawn, 6)
for k in range(5):
    a = math.tau*k/5
    spike((10*math.cos(a), 10*math.sin(a), 0), (30*math.cos(a), 30*math.sin(a), 9*(-1)**k), 4, dawn, 4)
export("Spark")
loft([(0, 0, 0, 10, 10), (100, 0, 0, 10, 10)], dawn, 6)
export("Ray")

(OUT / "crow_palette.json").write_text(json.dumps(palette, indent=1))
print("TOTAL tris of the meshes", total)
