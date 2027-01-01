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


plume = material("CrowPlume", (.075, .06, .21), (.19, .15, .46))
sheen = material("CrowSheen", (.15, .15, .52), (.30, .28, .85), glow=.10, rough=.4)
# Tips: pale enough to draw his outline in the dark
down = material("CrowDown", (.50, .36, .86), (.72, .56, 1.), glow=.28, rough=.7)
leather = material("CrowLeather", (.085, .05, .075), (.17, .10, .13), rough=.7)
gold = material("CrowGold", (.80, .44, .07), (1, .70, .20), metal=.55, rough=.3)
gold_dark = material("CrowGoldDark", (.40, .20, .05), (.60, .34, .09), metal=.5, rough=.4)
horn = material("CrowHorn", (.66, .56, .40), (.86, .77, .60), rough=.5)
horn_dark = material("CrowHornDark", (.20, .16, .15), (.34, .28, .26), rough=.45)
steel = material("CrowSteel", (.30, .31, .44), (.55, .56, .74), metal=.6, rough=.25)
glow = material("CrowGlow", (.60, .07, 1.), (.80, .30, 1.), glow=1.7, rough=.2)
arc = material("CrowArc", (.42, .03, 1.), (.60, .15, 1.), glow=2.2, rough=.2)
toy = material("CrowToy", (1., .68, .04), (1., .82, .2), rough=.35)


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
for y, l in ((0, 62), (17, 52), (-17, 52)):
    feather(l, 13, (17 - abs(y)*.35, y, 2), (.16, y*.006, -1), (1, y*.03, 0), plume, sheen if y else down, gold if not y else None)
# The collector wears one small yellow duck on his belt
loft([(6, 30, -14, 5, 2), (2, 30, -19, 8, 6.5), (-7, 30, -18, 7, 6), (-14, 30, -12, 1.5, 1.5)], toy, 7)
loft([(6, 30, -12, 4, 4), (6, 30, -6, 5.5, 5.5), (6, 30, -1, 3, 3)], toy, 7)
spike((10, 30, -7), (17, 30, -8), 3, gold, 1.6)
loft([(1, 28, 6, 1, 1), (2, 30, -14, 1, 1)], gold_dark, 4)
export("Hips", .8)

# A narrow waist, a deep chest and a mane of big feathers that frames the head
loft([(0, 0, -6, 20, 14), (1, 0, 14, 24, 17), (4, 0, 42, 37, 26), (2, 0, 64, 42, 27), (-2, 0, 80, 30, 21), (0, 0, 94, 13, 12)], [leather, plume, plume, plume, plume], 10)
# Breastplate: two gold plates that meet over a burning heart
start = mark()
add([(29, 0, 64), (27, 21, 72), (26, 30, 56), (30, 17, 36), (27, 0, 20), (35, 0, 54), (36, 12, 54)],
    [(0, 1, 6, 5), (1, 2, 6), (2, 3, 6), (3, 4, 5, 6), (0, 4, 3, 2, 1)], [gold, gold, gold_dark, gold, gold_dark])
# Shoulders: three stacked feathers over a gold cap
for k, (l, w, z, out) in enumerate(((76, 24, 76, .95), (66, 21, 70, .62), (54, 18, 63, .3))):
    feather(l, w, (-2 + 4*k, 24 + 4*k, z + 4), (-.12 + .1*k, out, .34 - .42*k), (.25, -.35, 1), (sheen, plume, plume)[k], (down, sheen, sheen)[k], None, 5)
loft([(3, 30, 80, 17, 12), (3, 45, 77, 15, 11), (3, 56, 69, 7, 6)], [gold, gold_dark], 6, (1, 0, 0))
mirror(start)
loft([(33, 0, 52, 11, 12), (38, 0, 52, 10, 11)], gold_dark, 6, (0, 1, 0))
loft([(34, 0, 52, 0, 0), (39, 0, 52, 8, 9.5), (46, 0, 52, 0, 0)], glow, 6, (0, 1, 0))
for a, l in ((180, 112), (152, 108), (-152, 108), (124, 100), (-124, 100), (97, 80), (-97, 80), (70, 50), (-70, 50)):
    c, s = math.cos(math.radians(a)), math.sin(math.radians(a))
    feather(l, 21, (c*9, s*13, 72), (c*.8, s*1.15, .84), (-c, -s, .5), plume if abs(a) in (180, 122, 70) else sheen, down, None, 4.5)
export("Torso", 1.)

# --- Head: a horned mask with a beak like a dagger --------------------------------
loft([(-3, 0, -12, 11, 11), (-3, 0, 4, 18, 18), (1, 0, 20, 21, 22), (0, 0, 35, 17, 18), (-3, 0, 44, 8, 9)], plume, 8)
loft([(12, 0, 17, 15, 14), (30, 0, 15, 11.5, 11), (50, 0, 9, 7, 7), (70, 0, -2, 2.6, 3.4), (77, 0, -9, 0, 0)], [horn, horn, horn_dark, horn_dark], 6, (0, 1, 0), 0)
start = mark()
add([(24, 7, 24), (21, 18, 32), (11, 22, 30), (15, 20, 24), (23.5, 13, 20.5), (26, 13, 26)], [(0, 1, 5), (1, 2, 3, 5), (3, 4, 5), (4, 0, 5), (0, 4, 3, 2, 1)], glow)
loft([(25.4, 13.6, 29.5, .5, .5), (26.6, 14, 25.6, 1.3, 1.), (24.6, 14, 21.5, .4, .4)], plume, 4)
add([(33, 1, 30), (23, 22, 46), (0, 28, 44), (9, 25, 32.5), (30, 9, 24.5), (26, 12, 41)], [(0, 5, 1), (1, 5, 3, 2), (0, 4, 5), (4, 3, 5), (0, 1, 2, 3, 4)], [horn, horn, horn_dark, horn_dark, horn_dark])
for l, a, z in ((46, .55, 30), (40, .9, 16)):
    feather(l, 9, (-8, 12, z), (-1, a*.6, .5*(z/20-.4)), (0, 1, .2), sheen, down, None, 3, False)
mirror(start)
feather(58, 11, (-9, 0, 36), (-1, 0, .55), (0, 1, 0), plume, sheen, None, 3.5)
export("Head", .8)
loft([(4, 0, 0, 11, 5), (22, 0, -3, 8, 4.5), (44, 0, -8, 3.5, 2.5), (54, 0, -13, 0, 0)], [horn_dark, horn_dark, horn], 6)
export("Jaw", .8)
# He wears the broken shell of a golden egg, open side up. Its cracked rim makes the spikes.
sides = 12
profile = ((9, -3), (17, 3), (22.5, 13), (25.5, 25), (26, 33))
tall = (68, 30, 52, 27, 42, 24, 46, 24, 42, 27, 52, 30)
points, polys, paints = [], [], []
for inner in (0, 1):
    for r, z in profile:
        for j in range(sides):
            a = math.tau*j/sides
            points.append(((r-2.4*inner)*math.cos(a), (r-2.4*inner)*math.sin(a), z + 1.5*inner))
    for j in range(sides):
        a = math.tau*j/sides
        r = 26.5 - 2*inner + (tall[j]-33)*.10
        points.append((r*math.cos(a), r*math.sin(a), tall[j] - .8*inner))
rings = len(profile) + 1
for inner in (0, 1):
    for i in range(rings-1):
        for j in range(sides):
            u, v = (inner*rings+i)*sides+j, (inner*rings+i)*sides+(j+1) % sides
            quad = (u, v, v+sides, u+sides)
            polys.append(quad[::-1] if inner else quad)
            paints.append(gold_dark if inner or (i + j) % 7 == 0 else gold)
for j in range(sides):
    u, v = (rings-1)*sides+j, (rings-1)*sides+(j+1) % sides
    polys.append((u, v, v+rings*sides, u+rings*sides))
    paints.append(horn)
polys += [tuple(range(sides))[::-1], tuple(range(rings*sides, rings*sides+sides))]
add(points, polys, paints + [gold_dark, glow])
# Cracks with light behind them, and what is left of the yolk
for j, way in ((1, .5), (5, -.4), (9, .45)):
    a = math.tau*(j+.5)/sides
    line = []
    for z, da in ((34, 0), (26, .14*way), (20, -.12*way), (11, .1*way)):
        r = {34: 26.2, 26: 25.8, 20: 24.6, 11: 21.8}[z]
        line.append((r*math.cos(a+da), r*math.sin(a+da), z, 1.5 if z != 11 else .3, 1.))
    loft(line, glow, 4, (-math.sin(a), math.cos(a), 0))
loft([(0, 0, 4, 15, 15), (0, 0, 12, 13, 13), (0, 0, 17, 5, 5)], glow, 8)
export("Crown", .5)

# --- Arms ----------------------------------------------------------------------------
loft([(0, 0, 8, 11, 11), (0, 0, -8, 13, 13), (0, 0, -34, 10, 10), (0, 0, -58, 8.5, 8.5)], [plume, plume, leather], 7, (1, 0, 0))
for k in range(4):
    a = math.tau*(k+.5)/4
    feather(36, 11, (7*math.cos(a), 7*math.sin(a), -2), (.28*math.cos(a), .28*math.sin(a), -1), (math.cos(a), math.sin(a), 0), sheen if k % 2 else plume, None, None, 3, False)
export("ArmUpper")
loft([(0, 0, 5, 8, 8), (0, 0, -6, 11.5, 11.5), (0, 0, -38, 9.5, 9.5), (0, 0, -52, 7, 7)], [gold_dark, gold, gold_dark], 7, (1, 0, 0))
spike((-8, 0, -8), (-34, 0, 12), 8, sheen, 3, 4, (0, 1, 0))
spike((-8, 0, -24), (-28, 0, -8), 7, plume, 3, 4, (0, 1, 0))
export("ArmLower", .8)
# A fist around the grip: knuckles in front, three claws
loft([(-2, 0, -9, 9, 9), (-1, 0, 0, 10.5, 10.5), (-2, 0, 9, 9, 9)], leather, 7)
for z in (-7, 0, 7):
    loft([(5, -8, z, 3.6, 3.6), (12, -2, z, 3.6, 3.6), (10, 7, z, 3.2, 3.2), (2, 11, z-1, 0, 0)], [horn_dark, horn_dark, horn], 5, (0, 0, 1))
export("Hand", .8)

# --- Legs -------------------------------------------------------------------------------
loft([(0, 0, 8, 14, 15), (1, 0, -14, 17, 18), (1, 0, -48, 11, 12), (0, 0, -78, 8, 8)], [plume, plume, leather], 7, (0, 1, 0))
feather(50, 15, (8, 0, 2), (.18, 0, -1), (1, 0, 0), sheen, None, None, 4)
export("Thigh")
loft([(0, 0, 6, 8, 8), (2, 0, -6, 12, 11), (0, 0, -40, 8.5, 9), (0, 0, -72, 6, 6)], [gold, gold, gold_dark], 7, (0, 1, 0))
spike((8, 0, -8), (22, 0, 14), 8, gold, 4)
export("Shin", .8)
loft([(-6, 0, -2, 7, 7), (4, 0, -3, 8.5, 6), (13, 0, -6, 7, 4)], horn_dark, 6)
for a in (-26, 0, 26):
    c, s = math.cos(math.radians(a)), math.sin(math.radians(a))
    loft([(8*c, 8*s, -6, 4.4, 5), (25*c, 25*s, -6, 3.6, 4), (34*c, 34*s, -5, 3, 3.4), (46*c, 46*s, -11, 0, 0)], [horn_dark, horn_dark, horn], 5)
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
    feather(50, 10, (-5, y, -24), (-.06, 0, -1), (-1, y*.02, 0), sheen, None, None, 2.5)
export("CapeUp")
add(*strip(40, 15, 52, 44), plume)
feather(74, 14, (-5, 0, -14), (-.03, 0, -1), (-1, 0, 0), plume, down, None, 2.5)
export("CapeLow")
loft([(0, 0, 6, 9, 9), (0, 0, -20, 11, 9), (0, 0, -70, 8, 7), (0, 0, -96, 7, 6)], [sheen, plume, plume], 6, (0, 1, 0))
for z in (-18, -44, -70):
    feather(44, 14, (5, 0, z+8), (.12, 0, -1), (1, 0, 0), sheen if z == -44 else plume, None, None, 3)
export("WingArm")
feather(168, 20, (0, 0, 4), (0, 0, -1), (1, 0, 0), plume, sheen, None, 4.5)
loft([(0, 0, 8, 3.5, 6), (0, 0, -80, 2.6, 5), (0, 0, -150, .6, 1.5)], horn_dark, 4, (0, 1, 0), 0)
export("Quill")

# --- The Feather of Kings: a pole with one enormous quill of steel ------------------------------
loft([(0, 0, -96, 3.4, 3.4), (0, 0, 34, 3.8, 3.8)], leather, 6, (1, 0, 0))
spike((0, 0, -92), (0, 0, -122), 7, gold, 7, 5)
for z in (-62, -22, 18):
    loft([(0, 0, z-3, 5, 5), (0, 0, z+3, 5, 5)], gold, 6, (1, 0, 0))
start = len(verts)
sheet([(-7, 0), (-21, 22), (-31, 60), (-19, 66), (-29, 98), (-17, 104), (-22, 130), (0, 178), (13, 140), (20, 96), (21, 50), (15, 16), (7, 0)], 6, steel, None, plume, (0, 1, 0))
moved(start, (0, 0, 34))
loft([(0, 0, 30, 3, 8.5), (0, 0, 120, 2.4, 7), (0, 0, 196, .6, 1)], glow, 4, (1, 0, 0), 0)
for s in (-1, 1):
    spike((s*4, 0, 32), (s*34, 0, 50), 8, gold, 5, 4, (0, 1, 0), (0, 0, -7))
loft([(0, 0, 26, 11, 9), (0, 0, 42, 9, 9)], gold, 6, (1, 0, 0))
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

(OUT / "crow_palette.json").write_text(json.dumps(palette, indent=1))
print("TOTAL tris of the meshes", total)
