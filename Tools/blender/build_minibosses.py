"""Emberscale Elder, Glacier Tortoise, Moonblade Mantis and Thunder Toad.
Run with Blender -b --factory-startup --python Tools/blender/build_minibosses.py [-- preview folder]
Built in cm, +X forward, +Y left, feet at Z=0. Import with Tools/unreal/import_minibosses.py.
Slot names pick the material instance: M_X becomes MI_X. New colours are written to
AssetsStaging/Meshes/miniboss_palette.json and the import makes instances of M_DuckStylized from it.
"""
import json
import math
import random
import sys
from pathlib import Path
import bmesh
import bpy
from mathutils import Vector

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / "AssetsStaging/Meshes"
bpy.ops.wm.read_factory_settings(use_empty=True)
verts, faces, slots = [], [], []
built, joints, palette_out = {}, {}, {}


def material(name, rgb, accent=None, glow=0, metal=.05, rough=.45, new=True):
    mat = bpy.data.materials.new("M_" + name)
    mat.use_nodes = True
    shader = mat.node_tree.nodes.get("Principled BSDF").inputs
    shader["Base Color"].default_value = (*rgb, 1)
    shader["Roughness"].default_value = rough
    shader["Metallic"].default_value = metal
    if glow:
        shader["Emission Color"].default_value = (*rgb, 1)
        shader["Emission Strength"].default_value = min(glow, 3) * .6
    if new:
        palette_out[name] = dict(BaseColor=rgb, AccentColor=accent or rgb, EmissiveColor=rgb if glow else (0, 0, 0),
                                 EmissiveIntensity=glow, Metallic=metal, Roughness=rough)
    return mat


bone = material("SwarmerBone", (.76, .69, .56), new=False)
obsidian = material("SwarmerObsidian", (.045, .04, .055), rough=.3, new=False)
magma = material("ChargerMagma", (1, .28, .03), glow=5, new=False)
ember = material("WraithEmber", (.96, .48, .08), glow=5, new=False)
# Lizard
scale = material("ElderScale", (.56, .075, .03), (.95, .3, .06))
scale_dark = material("ElderScaleDark", (.17, .03, .04), (.5, .09, .04))
belly = material("ElderBelly", (.86, .45, .14), (1, .72, .3))
fin = material("ElderFin", (1, .27, .02), (1, .48, .05), glow=.9)
husk = material("ElderHusk", (.62, .47, .33), (.86, .72, .52), rough=.8)
husk_dark = material("ElderHuskDark", (.34, .23, .17), (.55, .4, .28), rough=.85)
# Tortoise
hide = material("TortoiseHide", (.09, .21, .28), (.17, .36, .43), rough=.65)
hide_dark = material("TortoiseHideDark", (.075, .15, .22), (.18, .32, .4), rough=.65)
shell = material("TortoiseShell", (.03, .12, .34), (.1, .35, .7), rough=.3)
shell_rim = material("TortoiseShellRim", (.05, .30, .58), (.2, .6, .9), rough=.3)
ice = material("GlacierIce", (.08, .44, .88), (.25, .72, 1), glow=.35, metal=.1, rough=.12)
ice_core = material("GlacierIceCore", (.22, .78, 1), (.5, .92, 1), glow=2.2, rough=.1)
snow = material("GlacierSnow", (.82, .91, .97), (1, 1, 1), rough=.8)
# Mantis
petal = material("MantisPetal", (.74, .30, .54), (.95, .56, .76))
petal_dark = material("MantisPetalDark", (.40, .10, .38), (.75, .3, .65))
plum = material("MantisPlum", (.13, .045, .22), (.36, .14, .5), rough=.3)
moon = material("MantisMoonsteel", (.68, .74, .86), (.95, .97, 1), metal=.75, rough=.2)
moonlight = material("MantisMoonlight", (.25, .62, 1), (.55, .85, 1), glow=4, rough=.15)
mantis_eye = material("MantisEye", (1, .06, .28), (1, .25, .45), glow=1.6, rough=.12)
# Toad
skin = material("ToadSkin", (.055, .27, .22), (.2, .55, .36), rough=.35)
skin_dark = material("ToadSkinDark", (.025, .105, .12), (.08, .26, .26), rough=.35)
skin_light = material("ToadLip", (.34, .50, .10), (.55, .70, .18), rough=.4)
cloud = material("ToadCloud", (.30, .27, .56), (.50, .46, .80), rough=.85)
cloud_dark = material("ToadCloudDark", (.17, .15, .32), (.35, .32, .55), rough=.85)
bolt = material("ToadBolt", (1, .60, .03), (1, .72, .08), glow=1.8, rough=.15)
mouth = material("ToadMouth", (.62, .10, .20), (.95, .35, .42), rough=.3)


# --- Toolkit, grown out of build_critters.py ----------------------------------
def add(points, polygons, paint):
    """Points in cm. The paint is one material or one per polygon."""
    base = len(verts)
    verts.extend(Vector(p) * .01 for p in points)
    for i, poly in enumerate(polygons):
        faces.append(tuple(base + v for v in poly))
        slots.append(paint[i] if isinstance(paint, (list, tuple)) else paint)


def smooth(rows, steps=2):
    """Extra rows on a curve through the given ones."""
    out = []
    for i in range(len(rows) - 1):
        p = [rows[max(0, min(len(rows)-1, i+k))] for k in (-1, 0, 1, 2)]
        for n in range(steps):
            t = n / steps
            out.append(tuple(.5*(2*b + (c-a)*t + (2*a-5*b+4*c-d)*t*t + (3*b-a-3*c+d)*t**3) for a, b, c, d in zip(*p)))
    return out + [tuple(rows[-1])]


def frames(rows, axis):
    pts = [Vector(r[:3]) for r in rows]
    # Up stays up, whichever way the spine runs
    if (pts[-1] - pts[0]).cross(Vector(axis)).normalized().z < -.3:
        axis = -Vector(axis)
    for i, row in enumerate(rows):
        tangent = (pts[min(i+1, len(rows)-1)] - pts[max(0, i-1)]).normalized()
        up = tangent.cross(Vector(axis)).normalized()
        yield pts[i], tangent, up, up.cross(tangent), max(.2, row[3]), max(.2, row[4])


def carve(rows, palette, sides=6, axis=(0, 1, 0), box=1., cap=None):
    """Sweep rings along a spine: centre, half width along the axis, half height.
    The palette is a list per segment, or a function (segment, angle), 0 is the top and pi the underside."""
    ring, polys, paint = [], [], []
    for i, (center, _, up, across, wide, high) in enumerate(frames(rows, axis)):
        for j in range(sides):
            a = math.tau * (j + .5) / sides
            s, c = math.sin(a), math.cos(a)
            s, c = math.copysign(abs(s) ** box, s), math.copysign(abs(c) ** box, c)
            ring.append(center + wide*s*across + high*c*up)
        if i:
            start = (i-1)*sides
            for j in range(sides):
                u, v = start+j, start+(j+1) % sides
                polys.append((u, v, v+sides, u+sides))
                angle = math.tau * (j+1) / sides
                paint.append(palette(i-1, min(angle, math.tau-angle)) if callable(palette) else palette[min(i-1, len(palette)-1)])
    end = len(ring) - sides
    polys.extend((tuple(range(sides)), tuple(range(end, end+sides))))
    paint.extend((cap or paint[0], cap or paint[-1]))
    add(ring, polys, paint)


def surface(rows, at, angle, axis=(0, 1, 0)):
    """Point, direction along the spine and outward normal on a carved body."""
    i = min(int(at), len(rows)-2)
    pair = list(frames(rows, axis))[i:i+2]
    t = at - i
    p, tangent, up, across, wide, high = (a.lerp(b, t) if isinstance(a, Vector) else a+(b-a)*t for a, b in zip(*pair))
    s, c = math.sin(angle), math.cos(angle)
    return p + wide*s*across + high*c*up, tangent.normalized(), (s/wide*across + c/high*up).normalized()


def spike(base, tip, width, mats, sides=4, flat=1., axis=None, bend=(0, 0, 0)):
    base, tip = Vector(base), Vector(tip)
    along = (tip-base).normalized()
    axis = Vector(axis) if axis else (Vector((0, 1, 0)) if abs(along.y) < .8 else Vector((0, 0, 1)))
    axis = (axis - along*axis.dot(along)).normalized()
    mid = base.lerp(tip, .5) + Vector(bend)
    carve([(*base, width, width*flat), (*mid, width*.66, width*flat*.66), (*tip, .4, .4)], mats, sides, axis)


def plate(point, along, normal, length, width, lift, mat, sink=3.):
    """One pointed scale that lies on the body and lifts toward its tip."""
    side = along.cross(normal).normalized()
    root = point - normal*sink
    points = [root - along*length*.35, root + side*width + along*length*.1, root + along*length*.1 - side*width,
              point + normal*lift + along*length*.08, point + normal*lift*.9 + along*length*.75]
    add(points, [(0, 1, 3), (0, 3, 2), (1, 4, 3), (2, 3, 4), (0, 2, 4, 1)], mat)


def prism(base, direction, length, radius, mats=None, twist=0.):
    """An ice crystal: six flat sides and an off-centre point."""
    d = Vector(direction).normalized()
    x = d.cross(Vector((0, 1, 0)) if abs(d.y) < .8 else Vector((0, 0, 1))).normalized()
    y = d.cross(x)
    points = []
    for share, r in ((0, .82), (.68, 1.), (1., .16)):
        for j in range(6):
            a = math.tau*j/6 + twist
            points.append(Vector(base) + d*length*(share + (.05*math.cos(a+1) if share == .68 else 0)) + radius*r*(math.cos(a)*x + math.sin(a)*y))
    polys = [(k*6+j, k*6+(j+1) % 6, k*6+6+(j+1) % 6, k*6+6+j) for k in range(2) for j in range(6)]
    a, b = mats or (ice, ice_core)
    add(points, polys + [tuple(range(6)), tuple(range(12, 18))], [a]*6 + [a, b, a, a, b, a] + [a, b])


def ball(center, radii, paint, rows=5, sides=8, turn=0.):
    """A faceted ball. The paint is one material or a function of the outward direction."""
    points, polys, colors = [Vector((0, 0, 1))], [], []
    for i in range(1, rows):
        p = math.pi*i/rows
        points += [Vector((math.sin(p)*math.cos(math.tau*(j+.5*(i % 2))/sides+turn), math.sin(p)*math.sin(math.tau*(j+.5*(i % 2))/sides+turn), math.cos(p))) for j in range(sides)]
    points.append(Vector((0, 0, -1)))
    for j in range(sides):
        k = (j+1) % sides
        polys.append((0, 1+j, 1+k))
        for i in range(rows-2):
            u, v = 1+i*sides, 1+(i+1)*sides
            polys += [(u+j, v+j, u+k), (u+k, v+j, v+k)] if i % 2 else [(u+j, v+j, v+k), (u+j, v+k, u+k)]
        last = 1+(rows-2)*sides
        polys.append((last+j, len(points)-1, last+k))
    for poly in polys:
        colors.append(paint(sum((points[v] for v in poly), Vector()).normalized()) if callable(paint) else paint)
    add([Vector(center) + Vector((p.x*radii[0], p.y*radii[1], p.z*radii[2])) for p in points], polys, colors)


def zigzag(points, width, mat, axis=(1, 0, 0), depth=None):
    """A lightning bolt that narrows toward its end."""
    n = len(points)-1
    carve([(*p, width*(1-.8*i/n), (depth or width)*(1-.8*i/n)) for i, p in enumerate(points)], [mat], 4, axis)


def mirror(start):
    """Copy everything added since start to the other side."""
    v0, f0 = start
    base = len(verts)
    verts.extend(Vector((v.x, -v.y, v.z)) for v in verts[v0:base])
    for poly, mat in list(zip(faces[f0:], slots[f0:])):
        faces.append(tuple(base + v - v0 for v in reversed(poly)))
        slots.append(mat)


def mark():
    return len(verts), len(faces)


def flush():
    verts.clear()
    faces.clear()
    slots.clear()


def export(name, joint=(0, 0, 0), ground=False):
    if ground:
        floor = min(v.z for v in verts)
        for v in verts:
            v.z -= floor
    pivot = Vector(joint) * .01
    mesh = bpy.data.meshes.new(name)
    mesh.from_pydata([p-pivot for p in verts], [], faces)
    mats = list(dict.fromkeys(slots))
    for mat in mats:
        mesh.materials.append(mat)
    for poly, mat in zip(mesh.polygons, slots):
        poly.material_index = mats.index(mat)
    bm = bmesh.new()
    bm.from_mesh(mesh)
    bmesh.ops.recalc_face_normals(bm, faces=list(bm.faces))
    bmesh.ops.triangulate(bm, faces=list(bm.faces))
    bmesh.ops.dissolve_degenerate(bm, dist=1e-5, edges=list(bm.edges))
    bm.to_mesh(mesh)
    bm.free()
    obj = bpy.data.objects.new(name, mesh)
    bpy.context.collection.objects.link(obj)
    bpy.ops.object.select_all(action="DESELECT")
    bpy.context.view_layer.objects.active = obj
    obj.select_set(True)
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.uv.smart_project(island_margin=.012)
    bpy.ops.object.mode_set(mode="OBJECT")
    assert len(mesh.uv_layers.active.data) == len(mesh.loops)
    low, high = ([round(100*f(v[k] for v in verts), 1) for k in range(3)] for f in (min, max))
    print("MESH", name, "tris", len(mesh.polygons), "cm", low, high, [m.name for m in mats])
    bpy.ops.export_scene.gltf(filepath=str(OUT / (name+".glb")), use_selection=True, export_format="GLB", export_yup=True)
    obj.location = pivot
    built[name] = obj
    # Unreal's +Y is right
    joints[name] = dict(joint=[joint[0], -joint[1], joint[2]], tris=len(mesh.polygons), min=[low[0], -high[1], low[2]], max=[high[0], -low[1], high[2]],
                        slots=[m.name for m in mats], emissive=[m.name for m in mats if m in GLOWS])
    flush()
    return obj


GLOWS = (magma, ember, fin, ice, ice_core, moonlight, mantis_eye, bolt)


# --- Emberscale Elder ----------------------------------------------------------
# A frilled fire lizard: long and low, sprawling legs, a fan of fins that opens behind a heavy jaw.
def lizard(shed=False):
    """Yields each part. The shed skin uses the same body with dry colours and torn gaps."""
    top, dark, under, glow, web, horn, eye = ((husk, husk_dark, husk, magma, husk_dark, husk, magma) if shed else
                                              (scale, scale_dark, belly, magma, fin, bone, ember))

    def coat(i, a):
        return under if a > 2.3 else dark if a < .75 else top

    spine = smooth([(-104, 0, 80, 28, 24), (-70, 0, 88, 48, 38), (-20, 0, 92, 60, 44), (30, 0, 98, 58, 44), (70, 0, 108, 44, 38), (100, 0, 122, 32, 30)], 2)
    carve(spine, coat, 12)
    for r in range(1, 10):
        for a, w in ((.95, 13), (1.45, 14), (1.95, 12)):
            for s in (-1, 1):
                p, t, n = surface(spine, r + (.5 if a == 1.45 else 0), a*s)
                plate(p, -t, n, 25, w, 5, dark if a < 1 else top)
    # Cracks of heat along the flanks
    for s in (-1, 1):
        for r in (2.3, 4.3, 6.3):
            p, t, n = surface(spine, r, 2.18*s)
            carve([(*(p - t*9 + n*1), 2, 2), (*(p + n*2.5 + Vector((0, 0, 4))), 3.5, 3.5), (*(p + t*10 + n), 1.5, 1.5)], [glow], 4, (0, 0, 1))
    for r, size in ((.6, 22), (2, 31), (3.6, 40), (5.2, 42), (6.8, 34), (8.2, 25)):
        p, t, n = surface(spine, r, 0)
        spike(p - n*6, p + n*size - t*size*.65, size*.38, [dark, web], 4, .3 if not shed else .35, (1, 0, 0))
    yield "Body", (0, 0, 0)

    # Head and neck
    carve(smooth([(80, 0, 114, 34, 30), (104, 0, 128, 31, 28), (128, 0, 140, 32, 27)], 2), coat, 10)
    skull = smooth([(112, 0, 145, 34, 28), (140, 0, 153, 45, 30), (166, 0, 149, 40, 25), (194, 0, 139, 30, 19), (214, 0, 133, 25, 15), (226, 0, 128, 14, 8)], 2)
    carve(skull, lambda i, a: dark if a < .8 and i < 6 else glow if a > 2.6 and i > 2 else top, 10, box=.8)
    jaw = smooth([(118, 0, 120, 34, 15), (148, 0, 111, 36, 12), (182, 0, 104, 28, 9), (208, 0, 104, 14, 6)], 2)
    carve(jaw, lambda i, a: under if a > 1.7 else glow if a < .8 and i < 5 else dark, 10, box=.8, cap=dark)
    start = mark()
    for x, y, z, down in ((206, 17, 124, 14), (192, 23, 124, 11), (177, 28, 126, 12), (161, 33, 128, 9)):
        spike((x, y, z+3), (x+3, y*1.02, z-down), 4.2, [horn], 4)
    for x, y, z in ((199, 14, 107), (184, 22, 108), (169, 27, 110)):
        spike((x, y, z-2), (x+2, y+1, z+11), 3.6, [horn], 4)
    # A heavy brow over a burning eye
    ball((158, 36, 160), (12, 8, 9), eye, 5, 8)
    if not shed:
        carve([(166, 42, 153, 2, 2), (165, 43, 160, 2.6, 2.6), (163, 42, 167, 1.5, 1.5)], [obsidian], 4)
    carve([(136, 34, 172, 9, 7), (156, 38, 172, 11, 6), (176, 32, 162, 7, 4)], [dark], 6)
    # Horns sweep back and up, a smaller pair along the cheek
    carve(smooth([(136, 24, 170, 11, 11), (108, 34, 188, 9, 9), (82, 42, 214, 6, 6), (70, 41, 240, .6, .6)], 2), [dark, horn], 6)
    carve(smooth([(130, 42, 138, 9, 9), (110, 58, 134, 7, 7), (90, 70, 140, .6, .6)], 2), [horn], 5, (0, 0, 1))
    spike((216, 9, 140), (212, 12, 151), 5, [dark], 4)
    spike((170, 14, 104), (160, 18, 80), 5, [horn], 4)
    mirror(start)
    spike((190, 0, 102), (184, 0, 76), 6, [horn], 4)
    # The frill: long ribs with glowing skin between them
    ribs = []
    for k in range(9):
        a = math.radians(-128 + 32*k)
        out = Vector((0, math.sin(a), math.cos(a)))
        length = (62 if k in (0, 8) else 76 if k % 2 else 86) * (.95 if k == 4 else 1)
        root, tip = Vector((116, 0, 140)) + out*27, Vector((116 - length*.55, 0, 140)) + out*(27+length*.82)
        ribs.append((root, tip))
        spike(root, tip, 5, [dark, horn], 5)
    for k, ((r0, t0), (r1, t1)) in enumerate(zip(ribs, ribs[1:])):
        if shed and k in (2, 5):
            continue
        dip = (r0+r1+t0+t1)/4 + ((t0+t1)-(r0+r1))*.13
        e0, e1 = r0.lerp(t0, .86), r1.lerp(t1, .86)
        back = Vector((-2.5, 0, 0))
        pts = [r0, e0, dip, e1, r1]
        polys = [(0, 1, 2), (0, 2, 4), (2, 3, 4)]
        add(pts + [p+back for p in pts], polys + [tuple(5+v for v in reversed(p)) for p in polys] + [(1, 6, 7, 2), (2, 7, 8, 3)], web)
    yield "PartL1", (90, 0, 116)

    # Tail with a burning club of blades
    tail = smooth([(-86, 0, 82, 32, 27), (-124, 4, 68, 27, 23), (-164, 11, 52, 21, 18), (-204, 14, 42, 15, 13), (-240, 8, 42, 11, 10), (-268, -2, 50, 9, 8)], 2)
    carve(tail, coat, 10)
    for r in range(1, 9):
        for a in (1.05, 1.65):
            for s in (-1, 1):
                p, t, n = surface(tail, r + (.5 if a > 1.5 else 0), a*s)
                plate(p, t, n, 21-r, 10-r*.6, 4, dark if a < 1.5 else top)
        p, t, n = surface(tail, r, 0)
        spike(p - n*4, p + n*(24-r*1.4) + t*13, 9-r*.5, [dark, web], 4, .32, (1, 0, 0))
    for k in range(6):
        a = math.tau*k/6
        out = Vector((-.45, math.sin(a), math.cos(a)))
        root = Vector((-262 + 6*(k % 2), -1, 49))
        spike(root, root + out.normalized()*(36 if k % 2 else 44), 9, [dark, web], 4, .5)
    spike((-262, -1, 49), (-312, -8, 62), 12, [glow, web], 5)
    yield "PartR1", (-90, 0, 82)

    for part, x, z, back in (("PartL2", 62, 90, 0), ("PartR2", -66, 84, 1)):
        start = mark()
        lean = -1 if back else 1
        carve(smooth([(x, 34, z, 26, 24), (x-6*lean, 68, z+4, 22, 23), (x-10*lean, 92, z-12, 16, 17)], 2), coat, 8, (1, 0, 0))
        carve(smooth([(x-10*lean, 90, z-8, 17, 17), (x+2*lean, 100, 42, 13, 13), (x+4, 101, 16, 13, 12)], 2), [top, top, dark], 8)
        spike((x-12*lean, 98, z-4), (x-22*lean, 120, z+16), 9, [dark, web], 4, .5)
        carve([(x-10, 101, 9, 14, 9), (x+10, 102, 8, 18, 8), (x+24, 103, 5, 14, 5)], [dark], 8)
        for d, (dx, dy) in enumerate(((34, -13), (40, 0), (33, 14))):
            carve([(x+14, 103+dy*.7, 8, 7, 7), (x+dx-6, 103+dy, 7, 6, 6), (x+dx+4, 103+dy*1.1, 5, 4, 4)], [top], 6)
            spike((x+dx, 103+dy*1.1, 7), (x+dx+17, 103+dy*1.25, 1), 4.4, [horn], 4)
        spike((x-4, 101, 10), (x-32, 103, 2), 8, [horn], 4)
        mirror(start)
        yield part, (x, 0, z)


for part, joint in lizard():
    export("SM_DuckEmberscaleElder_" + part, joint)
# The shed skin: one still piece, split open along the back with fire inside
for part, joint in lizard(True):
    pass
start = mark()
for k in range(7):
    x = -64 + 22*k
    carve([(x-9, 5*(-1)**k, 131-abs(k-3)*1.5, 6, 5), (x+13, -5*(-1)**k, 131-abs(k-3)*1.5, 6, 5)], [magma], 4)
for s in (-1, 1):
    zigzag([(44, 57*s, 96), (28, 62*s, 112), (10, 60*s, 98), (-12, 60*s, 114), (-34, 56*s, 96), (-60, 48*s, 104)], 5, magma, (0, 1, 0))
    zigzag([(60, 48*s, 76), (30, 54*s, 70), (6, 56*s, 78), (-28, 54*s, 66), (-56, 48*s, 74)], 4, magma, (0, 1, 0))
    zigzag([(148, 43*s, 146), (166, 39*s, 138), (184, 32*s, 146), (200, 27*s, 136)], 3.5, magma, (0, 1, 0))
export("SM_DuckEmberscaleHusk", ground=True)


# --- Glacier Tortoise ------------------------------------------------------------
# A walking glacier: a broad domed shell under a crown of crystals, on four pillars.
def dome(lift=0., closed=False):
    sides = 14
    profile = [(96, 50), (126, 58), (133, 74), (126, 92), (110, 116), (84, 138), (50, 152), (14, 158)]
    ring, polys, paint = [], [], []
    for i, (r, z) in enumerate(profile):
        for j in range(sides):
            a = math.tau*j/sides
            ring.append((r*1.06*math.cos(a), r*.92*math.sin(a), z+lift))
        if i:
            for j in range(sides):
                u, v = (i-1)*sides+j, (i-1)*sides+(j+1) % sides
                polys.append((u, v, v+sides, u+sides))
                paint.append(hide_dark if i == 1 else snow if i == 2 else shell_rim if i == 3 else shell)
    polys += [tuple(range(sides)), tuple(range(len(ring)-sides, len(ring)))]
    add(ring, polys, paint + [hide_dark, shell])
    # Raised horn plates in two rows
    for count, r, z, size, tilt, turn in ((9, 116, 106, 30, .62, 0), (6, 76, 142, 29, 1.05, .3), (1, 0, 156, 30, 1.571, 0)):
        for j in range(count):
            a = math.tau*j/count + turn
            out = Vector((math.cos(a)*1.06, math.sin(a)*.92, 0))
            normal = Vector((math.cos(a)*math.cos(tilt), math.sin(a)*math.cos(tilt), math.sin(tilt)))
            side = normal.cross(Vector((0, 0, 1)) if tilt < 1.5 else Vector((1, 0, 0))).normalized()
            up = side.cross(normal)
            c = out*r + Vector((0, 0, z+lift))
            hexa = [(math.cos(math.tau*k/6), math.sin(math.tau*k/6)) for k in range(6)]
            pts = [c - normal*12 + (side*x*1.12 + up*y)*size for x, y in hexa] + [c + normal*4 + (side*x + up*y)*size*.86 for x, y in hexa] + [c + normal*11 + (side*x + up*y)*size*.42 for x, y in hexa]
            rings = [(b+k, b+(k+1) % 6, b+6+(k+1) % 6, b+6+k) for b in (0, 6) for k in range(6)]
            add(pts, rings + [tuple(range(6)), tuple(range(12, 18))], [ice]*6 + [shell]*6 + [shell, shell_rim])
    # Snow and icicles on the rim
    rng = random.Random(4)
    for j in range(18):
        a = math.tau*(j+.5)/18
        x, y = 131*1.06*math.cos(a), 131*.92*math.sin(a)
        ball((x*.97, y*.97, 76+lift), (17, 17, 8), snow, 4, 6, a)
        if closed or abs(math.sin(a)) > .25 and j % 3:
            spike((x*.96, y*.96, 68+lift), (x*.98, y*.98, 68+lift-rng.uniform(16, 30)), 6, [ice], 5)
    # The crown, tallest just behind the middle
    for x, y, z, dx, dy, length, r in ((-18, 0, 142, -.16, .02, 118, 24), (22, 24, 140, .22, .34, 82, 18), (20, -28, 140, .28, -.4, 70, 16), (-52, 32, 130, -.5, .42, 80, 18),
                                       (-54, -30, 130, -.46, -.46, 92, 19), (56, 0, 130, .6, .04, 54, 14), (-6, 62, 124, .05, .85, 58, 14), (-4, -62, 124, -.05, -.85, 62, 14),
                                       (-88, 2, 112, -.95, .1, 62, 15), (2, 34, 142, .1, .3, 60, 11), (-24, -34, 142, -.1, -.3, 66, 12)):
        prism((x, y, z+lift), (dx, dy, 1), length, r, twist=x*.1)


dome()
export("SM_DuckGlacierTortoise_Body")
carve(smooth([(76, 0, 74, 34, 28), (112, 0, 84, 30, 26), (140, 0, 98, 30, 26)], 2), lambda i, a: hide if a < 1.9 else hide_dark, 10)
skull = smooth([(124, 0, 104, 34, 30), (152, 0, 112, 42, 34), (178, 0, 108, 37, 28), (198, 0, 98, 25, 20), (208, 0, 88, 12, 13)], 2)
carve(skull, lambda i, a: hide if a < 1.9 else hide_dark, 10, box=.85)
carve(smooth([(140, 0, 84, 32, 12), (170, 0, 78, 30, 10), (192, 0, 77, 16, 7)], 2), [hide_dark], 8, box=.85)
start = mark()
ball((174, 31, 113), (15, 9, 12), hide_dark, 5, 8)
ball((178, 35, 113), (9, 7, 8), ice_core, 5, 8)
carve([(185, 38, 107, 1.5, 2), (185, 40, 113, 2.4, 3), (184, 38, 119, 1.5, 2)], [obsidian], 4)
carve([(150, 32, 131, 12, 9), (177, 37, 127, 12, 7), (199, 24, 111, 6, 4)], [snow], 6)
prism((150, 28, 128), (-.6, .5, 1), 44, 9)
prism((140, 38, 112), (-.8, .9, .3), 32, 7)
spike((178, 16, 76), (176, 18, 50), 6, [ice], 5)
spike((160, 24, 78), (156, 28, 58), 5, [ice], 5)
mirror(start)
# A hooked beak, a crystal on the brow and an icicle beard
carve(smooth([(186, 0, 112, 20, 15), (206, 0, 104, 15, 13), (216, 0, 86, 6, 7), (215, 0, 76, 1, 1)], 2), [bone], 6)
prism((166, 0, 134), (-.35, 0, 1), 52, 12)
spike((188, 0, 76), (188, 0, 42), 7, [ice], 5)
export("SM_DuckGlacierTortoise_PartL1", (84, 0, 78))
carve(smooth([(-98, 0, 70, 24, 19), (-134, 0, 56, 17, 14), (-164, 0, 50, 9, 8), (-178, 0, 54, 3, 3)], 2), [hide, hide, hide_dark], 8)
for x, z, h in ((-122, 74, 26), (-144, 64, 22), (-162, 56, 17)):
    prism((x, 0, z-6), (-.6, 0, 1), h, 6.5)
export("SM_DuckGlacierTortoise_PartR1", (-100, 0, 70))
for part, x in (("PartL2", 74), ("PartR2", -74)):
    start = mark()
    carve(smooth([(x*.8, 48, 72, 34, 32), (x*1.04, 82, 58, 33, 33), (x*1.1, 90, 30, 28, 28), (x*1.1+3, 91, 8, 33, 33), (x*1.1+3, 91, 0, 32, 32)], 2),
          lambda i, a: hide_dark if i > 5 else hide, 9)
    for dx, dy in ((30, -14), (35, 3), (28, 20)):
        spike((x*1.1+dx-6, 91+dy, 9), (x*1.1+dx+11, 91+dy*1.1, 1), 8, [bone], 5)
    ball((x*1.06, 101, 58), (24, 18, 13), snow, 4, 8)
    for dx, length, r in ((-16, 30, 8), (2, 44, 10), (18, 26, 7)):
        prism((x*1.06+dx, 104, 60), (dx*.02, .75, 1), length, r)
    mirror(start)
    export("SM_DuckGlacierTortoise_" + part, (x, 0, 64))
# Withdrawn: every opening frozen over
dome(-50, True)
carve([(0, 0, 8, 100, 88), (0, 0, 0, 80, 70)], [hide_dark], 14)
for x, y, wide in ((128, 0, 34), (-130, 0, 24), (90, 88, 28), (90, -88, 28), (-90, 88, 28), (-90, -88, 28)):
    out = Vector((x, y, 0)).normalized()
    c = Vector((x*.9, y*.9, 14))
    for k, share in ((-1, .8), (0, 1.1), (1, .75)):
        prism(c + out.cross(Vector((0, 0, 1)))*k*wide*.55, out + Vector((0, 0, .12)) + out.cross(Vector((0, 0, 1)))*k*.3, wide*1.2*share, wide*.4)
export("SM_DuckGlacierShell", ground=True)


# --- Moonblade Mantis -------------------------------------------------------------
# Tall and thin with a flower's colours, two crescent moons for arms.
def crescent(center, u, v, radius, a0, a1, width, thick, steps=12, edge=None, body=None):
    """A sickle in the plane u, v: sharp outer edge that shines, hollow inner side."""
    center, u, v = Vector(center), Vector(u).normalized(), Vector(v)
    v = (v - u*v.dot(u)).normalized()
    n = u.cross(v)
    points, polys, paint = [], [], []
    for i in range(steps+1):
        t = i/steps
        a = math.radians(a0 + (a1-a0)*t)
        out = math.cos(a)*u + math.sin(a)*v
        w = max(.3, width*math.sin(math.pi*(.13 + .87*t))**.75)
        h = max(.2, thick*(w/width))
        rim = center + out*radius
        points += [rim, rim - out*w*.24 + n*h*.75, rim - out*w*.62 + n*h, rim - out*w, rim - out*w*.62 - n*h, rim - out*w*.24 - n*h*.75]
        if i:
            b = (i-1)*6
            polys += [(b+j, b+(j+1) % 6, b+6+(j+1) % 6, b+6+j) for j in range(6)]
            e, m = edge or moonlight, body or moon
            paint += [e, m, plum, plum, m, e]
    polys += [tuple(range(6)), tuple(range(steps*6, steps*6+6))]
    add(points, polys, paint + [plum, moonlight])


def stripes(i, a):
    return plum if a > 2.2 else petal if i % 2 else petal_dark


abdomen = smooth([(-14, 0, 128, 17, 17), (-46, 0, 118, 38, 34), (-88, 0, 120, 45, 38), (-126, 0, 138, 34, 29), (-154, 0, 162, 18, 15), (-166, 0, 184, 2, 2)], 2)
carve(abdomen, stripes, 10)
carve(smooth([(-20, 0, 126, 24, 22), (6, 0, 146, 27, 25), (22, 0, 182, 22, 21), (29, 0, 218, 28, 24), (34, 0, 244, 17, 16), (38, 0, 258, 11, 11)], 2),
      lambda i, a: petal if a > 2 else plum, 9)
start = mark()
# Shoulder petals, folded wings and leaf plates along the abdomen
carve(smooth([(26, 14, 232, 18, 5), (12, 42, 244, 23, 5), (-12, 66, 236, 14, 4), (-32, 78, 222, .5, .5)], 2), [petal_dark, petal], 6, (1, 0, 0))
for tip, wide, mat, lift in (((-184, 66, 196), 36, petal, 0), ((-150, 96, 150), 30, petal_dark, -10), ((-206, 34, 244), 26, moon, 6)):
    root, tip = Vector((6, 12, 204+lift)), Vector(tip)
    rows = [(*root.lerp(tip, t), wide*w, 2.2*w+.2) for t, w in ((0, .3), (.25, .8), (.55, 1), (.82, .62), (1, .02))]
    carve(smooth(rows, 2), [mat], 6, (0, 1, .5))
    side = Vector((0, 1, .5)).normalized()
    a, b = root.lerp(tip, .1), root.lerp(tip, .9)
    up = (b-a).cross(side).normalized() * -2.4
    if up.z < 0:
        up = -up
    carve([(*(a+up), 2, 2), (*(a.lerp(b, .5)+up*1.4), 2, 2), (*(b+up), .6, .6)], [moonlight if mat is moon else plum], 4)
# Head: a wide wedge with huge eyes and swept antennae
carve(smooth([(46, 0, 274, 22, 18), (52, 22, 282, 19, 16), (52, 40, 290, 12, 12)], 2), [plum], 8, (1, 0, 0))
ball((58, 39, 291), (18, 14, 21), mantis_eye, 6, 9)
ball((71, 43, 291), (6, 5, 7), plum, 4, 7)
carve(smooth([(54, 12, 296, 3, 3), (34, 22, 322, 2.4, 2.4), (-4, 34, 334, 2, 2), (-44, 44, 324, 1, 1)], 2), [petal_dark, moon], 5)
spike((82, 6, 250), (90, 2, 238), 4, [moon], 4)
mirror(start)
carve([(36, 0, 276, 26, 20), (58, 0, 276, 26, 20), (76, 0, 258, 14, 12), (86, 0, 244, 5, 5)], [plum, petal, petal], 8)
# The mark of the moon, upright on the brow
crescent((52, 0, 322), (0, 1, 0), (-.25, 0, 1), 25, -205, 25, 11, 3.5, 12, moonlight, moonlight)
for z in (152, 176, 200):
    p = 14 if z == 152 else 28 if z == 176 else 38
    ball((p+2, 0, z), (7, 9 + (z-152)*.1, 9), moonlight if z == 176 else petal_dark, 4, 6)
export("SM_DuckMoonbladeMantis_Body")
for part, s in (("PartL1", 1), ("PartR1", -1)):
    ball((32, 24*s, 226), (14, 13, 14), petal_dark, 5, 8)
    carve(smooth([(32, 26*s, 226, 13, 14), (58, 48*s, 206, 15, 17), (84, 60*s, 178, 10, 11)], 2), [plum, petal, petal, plum], 7)
    ball((85, 60*s, 176), (11, 10, 11), moon, 4, 7)
    carve(smooth([(84, 60*s, 176, 10, 11), (92, 64*s, 208, 14, 18), (98, 68*s, 246, 10, 12)], 2), [plum, petal_dark, petal, plum], 7)
    for k in range(3):
        spike((94+k*2, (63+k*2)*s, 192+k*16), (114+k*4, (63+k*2)*s, 188+k*16), 4, [moon], 4)
    # The moonblade: from the wrist forward and down in one great arc
    crescent((86, 70*s, 166), (1, .06*s, 0), (0, 0, 1), 98, 104, -58, 36, 6, 14)
    crescent((78, 70*s, 262), (-.9, 0, .5), (.5, 0, .9), 26, -80, 80, 12, 4, 8)
    ball((94, 69*s, 250), (13, 10, 13), moon, 4, 7)
    export("SM_DuckMoonbladeMantis_" + part, (32, 24*s, 226))
for part, x, knee, foot in (("PartL2", 6, (52, 84, 172), (86, 112, 2)), ("PartR2", -34, (-66, 88, 178), (-118, 116, 2))):
    start = mark()
    k, f = Vector(knee), Vector(foot)
    hip = Vector((x, 12, 130))
    carve(smooth([(*hip, 16, 16), (*hip.lerp(k, .4), 16, 18), (*k, 8, 9)], 2), [plum, petal, petal, petal_dark], 7, (1, 0, 0))
    ball(k, (11, 11, 11), moon, 4, 7)
    carve(smooth([(*k, 8, 9), (*(k.lerp(f, .45)+Vector((0, 7, 0))), 7.5, 8.5), (*f, 3, 3)], 2), [petal_dark, plum, plum], 6, (1, 0, 0))
    spike(k + Vector((0, 2, 2)), k + Vector((-6 if x < 0 else 6, 14, 24)), 5, [moon], 4)
    for t in (.3, .5):
        p = k.lerp(f, t) + Vector((0, 6, 0))
        spike(p, p + Vector((0, 15, 5)), 3.4, [moon], 4)
    carve([(*(f+Vector((-4, 0, 3))), 6, 4), (*(f+Vector((14, 3, 1))), 2, 2)], [plum], 5)
    mirror(start)
    export("SM_DuckMoonbladeMantis_" + part, (x, 0, 130))


# --- Thunder Toad --------------------------------------------------------------------
# As wide as it is long. A thundercloud sits in its belly and rolls out over its back.
rng = random.Random(8)
back = smooth([(-112, 0, 74, 34, 30), (-82, 0, 90, 80, 56), (-30, 0, 98, 104, 70), (24, 0, 108, 108, 62), (66, 0, 122, 100, 44), (98, 0, 122, 78, 30), (114, 0, 116, 46, 14)], 2)
carve(back, lambda i, a: (mouth if i > 6 else cloud) if a > 2.2 else skin_dark if a < .55 else skin, 14)
# Storm belly, bulging out below on both sides
for x, y, z, r, mat in ((10, 0, 46, 48, cloud), (52, 34, 54, 34, cloud), (52, -34, 54, 34, cloud), (18, 66, 52, 38, cloud_dark), (18, -66, 52, 38, cloud_dark),
                        (-28, 62, 52, 38, cloud), (-28, -62, 52, 38, cloud), (-62, 26, 50, 36, cloud_dark), (-62, -26, 50, 36, cloud_dark)):
    ball((x, y, z), (r, r, r*.88), lambda d, m=mat: m if d.z > -.45 else cloud_dark, 6, 9, rng.random())
start = mark()
zigzag([(48, 72, 88), (58, 84, 68), (38, 98, 62), (44, 98, 38), (28, 96, 24)], 8, bolt, (0, 1, 0))
zigzag([(-20, 98, 92), (-8, 101, 70), (-28, 101, 62), (-20, 97, 38)], 8, bolt, (0, 1, 0))
# Gold eyes on high domes, with a bar for a pupil
carve(smooth([(34, 52, 142, 26, 24), (46, 56, 166, 29, 27), (50, 57, 184, 21, 20), (48, 57, 194, 6, 6)], 2), [skin, skin, skin_dark], 9)
ball((60, 60, 171), (22, 22, 19), bolt, 7, 10)
carve(smooth([(76, 46, 171, 3, 3), (81, 61, 171, 6.5, 3.5), (74, 77, 171, 3, 3)], 2), [obsidian], 6, (0, 0, 1))
carve(smooth([(58, 34, 186, 15, 5), (72, 54, 188, 19, 7), (62, 78, 183, 14, 5)], 2), [skin_dark], 6, (1, 0, 0))
for x, y, z in ((116, 14, 114),):
    ball((x, y, z), (7, 6, 6), skin_dark, 4, 7)
    ball((x+4, y, z+1), (4, 3, 3), obsidian, 4, 6)
# Warts that hold a charge
for at, angle, r in ((5.6, 1.12, 13), (4.4, 1.35, 10), (3.2, .95, 14), (2., 1.2, 11), (6.6, 1.38, 8), (8.6, .85, 9), (9.6, 1.2, 7), (3., 1.45, 8), (10.2, .4, 7)):
    p, _, n = surface(back, at, angle)
    ball(p, (r*1.35, r*1.35, r*.85), skin_dark, 4, 7)
    ball(p + n*r*.75, (r*.68, r*.68, r*.68), bolt, 4, 6)
mirror(start)
# One lip from corner to corner
lip = [(14, 108, 104, 2, 2), (34, 111, 101, 7, 6), (66, 104, 99, 9, 8), (94, 80, 99, 9, 8), (113, 44, 99, 9, 8)]
carve(smooth(lip + [(121, 0, 100, 9, 8)] + [(x, -y, *rest) for x, y, *rest in reversed(lip)], 2), [skin_light], 6, (0, 0, 1))
# Palate, seen when the jaw drops, and the dark of the throat
ball((52, 0, 72), (62, 74, 22), mouth, 6, 12)
ball((24, 0, 92), (40, 58, 14), obsidian, 5, 10)
carve([(30, 0, 100, 92, 6), (80, 0, 100, 80, 6), (108, 0, 101, 48, 5)], [mouth], 10)
# The cloud on its back and the bolts standing out of it
for x, y, z, r, mat in ((-34, 0, 170, 36, cloud), (-2, 26, 166, 27, cloud), (0, -28, 167, 28, cloud_dark), (-62, 28, 152, 30, cloud_dark), (-64, -26, 153, 31, cloud),
                        (-94, 0, 130, 28, cloud), (-34, 48, 154, 24, cloud), (-34, -50, 154, 24, cloud), (-34, 4, 194, 23, cloud)):
    ball((x, y, z), (r*1.1, r*1.1, r*.82), lambda d, m=mat: cloud_dark if d.z < -.2 else m, 6, 9, rng.random())
for x, y, z, dx, dy, h in ((-34, 0, 200, -10, 0, 78), (-56, 40, 168, -26, 26, 60), (-56, -40, 168, -26, -26, 60), (-92, 0, 146, -46, 0, 50)):
    zigzag([(x, y, z), (x+dx*.2+9, y+dy*.35, z+h*.34), (x+dx*.6-9, y+dy*.5, z+h*.42), (x+dx, y+dy, z+h)], 13, bolt, (0, 1, 0), 11)
export("SM_DuckThunderToad_Body")
for part, s in (("PartL1", 1), ("PartR1", -1)):
    # Folded hind leg: a great thigh, the shin tucked under and a webbed foot
    carve(smooth([(-68, 70*s, 66, 30, 32), (-44, 106*s, 78, 32, 36), (-8, 128*s, 78, 25, 28), (12, 134*s, 66, 15, 16)], 2),
          lambda i, a: skin_dark if a < .9 else skin_light if a > 2.5 else skin, 9, (0, 0, 1))
    carve(smooth([(8, 134*s, 66, 16, 17), (-24, 140*s, 40, 15, 16), (-52, 140*s, 16, 13, 13)], 2), [skin, skin_dark], 8)
    for x, y, z, r in ((-36, 132*s, 104, 9), (-10, 146*s, 98, 7), (-58, 122*s, 92, 8)):
        ball((x, y, z), (r*1.3, r*1.3, r), skin_dark, 4, 7)
        ball((x, y+3*s, z+r*.5), (r*.65, r*.65, r*.65), bolt, 4, 6)
    toes = [Vector((26, 120*s, 5)), Vector((38, 142*s, 5)), Vector((30, 164*s, 5)), Vector((8, 178*s, 5))]
    heel = Vector((-52, 140*s, 12))
    for toe in toes:
        carve([(*heel, 11, 10), (*heel.lerp(toe, .6), 6, 6), (*toe, 5, 5)], [skin], 6)
        ball(toe, (9, 9, 5), skin_light, 4, 7)
    web = [heel + Vector((14, 0, -4))] + [p for a, b in zip(toes, toes[1:]) for p in (heel.lerp(a, .92), heel.lerp((a+b)/2, .74))] + [heel.lerp(toes[-1], .92)]
    n = len(web)
    add([p + Vector((0, 0, h)) for h in (0, -3) for p in web], [(0, i, i+1) for i in range(1, n-1)] + [(n, n+i+1, n+i) for i in range(1, n-1)] + [(i, n+i, n+i+1, i+1) for i in range(1, n-1)], skin_light)
    export("SM_DuckThunderToad_" + part, (-64, 72*s, 66))
start = mark()
carve(smooth([(56, 66, 72, 26, 25), (62, 100, 62, 22, 23), (70, 118, 38, 17, 17), (78, 116, 12, 15, 14)], 2), lambda i, a: skin if a < 2.1 else skin_light, 8)
for dx, dy in ((26, -26), (36, -8), (34, 13), (18, 29)):
    carve([(76, 116, 10, 10, 9), (76+dx*.7, 116+dy*.7, 6, 6, 5), (76+dx, 116+dy, 5, 5, 4)], [skin_dark], 6)
    ball((76+dx, 116+dy, 5), (8, 8, 5), skin_light, 4, 7)
ball((62, 112, 76), (11, 11, 8), skin_dark, 4, 7)
ball((62, 114, 81), (6, 6, 6), bolt, 4, 6)
mirror(start)
export("SM_DuckThunderToad_PartL2", (58, 0, 72))
# Lower jaw with the throat pouch: a dish of a mouth lined in red, a storm behind the chin
carve(smooth([(14, 0, 84, 94, 13), (50, 0, 83, 96, 14), (84, 0, 83, 78, 13), (110, 0, 85, 44, 9), (119, 0, 87, 18, 5)], 2),
      lambda i, a: mouth if a < 1.1 else skin_light if a < 1.75 else skin, 12, cap=skin_light)
ball((60, 0, 66), (50, 66, 34), lambda d: cloud if d.z > -.3 else cloud_dark, 7, 12)
ball((84, 0, 70), (32, 42, 24), cloud, 6, 10)
for s in (-1, 1):
    zigzag([(104, 14*s, 82), (110, 26*s, 68), (100, 16*s, 62), (98, 28*s, 46)], 8, bolt, (1, 0, 0))
export("SM_DuckThunderToad_PartR2", (16, 0, 92))
# The tongue: exactly 100 cm to stretch, and its sticky end
carve([(0, 0, 0, 8, 6.5), (25, 0, 0, 8, 6.5), (50, 0, 0, 8, 6.5), (75, 0, 0, 8, 6.5), (100, 0, 0, 8, 6.5)], [mouth], 10)
export("SM_DuckToadTongue")
ball((10, 0, 0), (20, 17, 14), mouth, 6, 10)
ball((20, 0, 1), (13, 12, 11), lambda d: bolt if d.x > .55 else mouth, 5, 8)
export("SM_DuckToadTongueTip")

(OUT / "miniboss_palette.json").write_text(json.dumps(palette_out, indent=1) + "\n")


# --- Rig sheet for the game code ------------------------------------------------------
def rig(name, radius, height, extras, **points):
    ids = [n for n in joints if n.startswith(f"SM_Duck{name}_")]
    return dict(radius=radius, height=height, half_height=height/2, parts={n.rsplit("_", 1)[1]: joints[n]["joint"] for n in ids if not n.endswith("Body")},
                meshes={n: {k: v for k, v in joints[n].items() if k != "joint"} for n in ids + extras}, **points)


sheet = dict(
    note="Unreal axes: +X front, +Y right, +Z up, cm, from the origin between the feet. Parts mount with zero rotation, scale 1. All meshes 1 LOD, no collision.",
    EmberscaleElder=rig("EmberscaleElder", 95, 210, ["SM_DuckEmberscaleHusk"], mouth=[218, 0, 117], tail_tip=[-305, 5, 58], tail_sweep_radius=310),
    GlacierTortoise=rig("GlacierTortoise", 122, 230, ["SM_DuckGlacierShell"], mouth=[205, 0, 85], shell_spin_center=[0, 0, 60], shell_dome_top=108, shell_radius=150,
                        flipped_note="Upside down: roll 180 around X and lift the shell so the crystals sink a little into the ground, about Z=+150."),
    MoonbladeMantis=rig("MoonbladeMantis", 75, 300, [], blade_tips={"PartL1": [138, -73, 83], "PartR1": [138, 73, 83]}, blade_front=[184, 0, 166], eyes=[60, 0, 290]),
    ThunderToad=rig("ThunderToad", 115, 200, ["SM_DuckToadTongue", "SM_DuckToadTongueTip"], mouth=[104, 0, 96], belly=[20, 0, 50]))
(ROOT.parent / "MINIBOSS_RIG.json" if ROOT.parent.name == "worktrees" else ROOT / "Saved/MINIBOSS_RIG.json").write_text(json.dumps(sheet, indent=1) + "\n")


# --- Preview ------------------------------------------------------------------------------
if "--" in sys.argv:
    folder = Path(sys.argv[sys.argv.index("--") + 1])
    folder.mkdir(parents=True, exist_ok=True)
    scene = bpy.context.scene
    engines = {e.identifier for e in scene.render.bl_rna.properties["engine"].enum_items}
    scene.render.engine = "BLENDER_EEVEE_NEXT" if "BLENDER_EEVEE_NEXT" in engines else "BLENDER_EEVEE"
    scene.view_settings.view_transform = "Standard"
    plane = bpy.data.meshes.new("Floor")
    plane.from_pydata([(-30, -30, 0), (30, -30, 0), (30, 30, 0), (-30, 30, 0)], [], [(0, 1, 2, 3)])
    plane.materials.append(material("Floor", (.16, .20, .15), new=False))
    bpy.context.collection.objects.link(bpy.data.objects.new("Floor", plane))
    camera = bpy.data.objects.new("Camera", bpy.data.cameras.new("Camera"))
    bpy.context.collection.objects.link(camera)
    scene.camera = camera
    for spot, power, size in (((6, -5, 8), 1300, 3), ((5, 8, 5), 500, 5), ((-7, 0, 7), 700, 4)):
        lamp = bpy.data.objects.new("Lamp", bpy.data.lights.new("Lamp", "AREA"))
        lamp.data.energy, lamp.data.size, lamp.location = power, size, spot
        lamp.rotation_euler = (Vector((0, 0, 1)) - lamp.location).to_track_quat("-Z", "Y").to_euler()
        bpy.context.collection.objects.link(lamp)
    world = bpy.data.worlds.new("World")
    world.use_nodes = True
    world.node_tree.nodes["Background"].inputs[0].default_value = (.35, .42, .5, 1)
    world.node_tree.nodes["Background"].inputs[1].default_value = .6
    scene.world = world

    def shoot(name, eye, look, lens=50, size=(1100, 800)):
        camera.data.lens = lens
        camera.location = eye
        camera.rotation_euler = (Vector(look) - camera.location).to_track_quat("-Z", "Y").to_euler()
        scene.render.resolution_x, scene.render.resolution_y = size
        scene.render.filepath = str(folder / name)
        bpy.ops.render.render(write_still=True)

    groups = {k: [o for n, o in built.items() if n.startswith("SM_Duck" + k)] for k in
              ("EmberscaleElder", "EmberscaleHusk", "GlacierTortoise", "GlacierShell", "MoonbladeMantis", "ThunderToad", "ToadTongue")}
    for name, group in groups.items():
        for obj in built.values():
            obj.hide_render = obj not in group
        if name == "ToadTongue":
            continue
        far = 1.12 if name == "MoonbladeMantis" else 1
        shoot(name + "_front.png", (6.6*far, -4.2*far, 3.1), (0, 0, 1.45 if far > 1 else .95))
        shoot(name + "_side.png", (-.4, -8.4*far, 1.9), (-.3, 0, 1.5 if far > 1 else 1))
    # Jaw open, to check the mouth
    for obj in built.values():
        obj.hide_render = obj not in groups["ThunderToad"]
    jaw = built["SM_DuckThunderToad_PartR2"]
    jaw.rotation_euler = (0, math.radians(24), 0)
    shoot("ThunderToad_open.png", (6.2, -2.2, 1.6), (0, 0, .95))
    jaw.rotation_euler = (0, 0, 0)

    def place(objects, x, y):
        for obj in objects:
            obj.hide_render = False
            obj.location += Vector((x, y, 0))

    for obj in built.values():
        obj.hide_render = True
    place(groups["EmberscaleElder"], 0, 6.4)
    place(groups["GlacierTortoise"], 0, 2.9)
    place(groups["MoonbladeMantis"], 0, -.2)
    place(groups["ThunderToad"], 0, -3.5)
    for name, spots in (("SM_DuckHero", [(1.2, 1.2)]), ("SM_EnemyBeetle", [(1.2, -6)]), ("SM_EnemyBell", [(0, -7.8)])):
        before = set(bpy.data.objects)
        bpy.ops.import_scene.gltf(filepath=str(OUT / (name + ".glb")))
        place([o for o in set(bpy.data.objects) - before if not o.parent], *spots[0])
    shoot("Lineup.png", (16.5, -1.5, 5), (0, -.2, 1), 36, (1800, 700))
