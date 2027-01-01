"""Shared by build_rook.py and build_caldera.py: bevelled blocks, lathed drums, swept limbs, export and previews.
Cm, +X forward, +Y left, as in build_minibosses.py. Every part is written around its joint. The joints in the preview
tables have to match Describe() of the C++ body, where +Y is right.
Slot M_X becomes MI_X. Colours go to AssetsStaging/Meshes/<boss>_palette.json for Tools/unreal/import_giants.py.
"""
import json
import math
import random
import sys
from pathlib import Path
import bmesh
import bpy
from mathutils import Euler, Matrix, Vector

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / "AssetsStaging/Meshes"
bpy.ops.wm.read_factory_settings(use_empty=True)
verts, faces, slots = [], [], []
built, palette, tris = {}, {}, {}


def material(name, rgb, accent=None, glow=0, metal=.05, rough=.6, fill=0):
    """Fill is a little light of its own, so that the colour stays true in the shade of a dark arena."""
    mat = bpy.data.materials.new("M_" + name)
    mat.use_nodes = True
    shader = mat.node_tree.nodes.get("Principled BSDF").inputs
    shader["Base Color"].default_value = (*rgb, 1)
    shader["Roughness"].default_value = rough
    shader["Metallic"].default_value = metal
    if glow:
        shader["Emission Color"].default_value = (*rgb, 1)
        shader["Emission Strength"].default_value = min(glow, 3) * .6
    palette[name] = dict(BaseColor=rgb, AccentColor=accent or rgb, EmissiveColor=rgb if glow or fill else (0, 0, 0),
                         EmissiveIntensity=glow or fill, Metallic=metal, Roughness=rough)
    return mat


def add(points, polygons, paint):
    base = len(verts)
    verts.extend(Vector(p) * .01 for p in points)
    for i, poly in enumerate(polygons):
        faces.append(tuple(base + v for v in poly))
        slots.append(paint[i] if isinstance(paint, (list, tuple)) else paint)


def mark():
    return len(verts), len(faces)


def mirror(start):
    """Copies everything since start to the other side."""
    v0, f0 = start
    base = len(verts)
    verts.extend(Vector((v.x, -v.y, v.z)) for v in verts[v0:base])
    for poly, mat in list(zip(faces[f0:], slots[f0:])):
        faces.append(tuple(base + v - v0 for v in reversed(poly)))
        slots.append(mat)


def turn(start, rotation=(0, 0, 0), about=(0, 0, 0), move=(0, 0, 0)):
    """Turns (degrees around X, Y, Z) and moves everything since start."""
    spin = Euler([math.radians(a) for a in rotation]).to_matrix()
    about, move = Vector(about) * .01, Vector(move) * .01
    for i in range(start[0], len(verts)):
        verts[i] = spin @ (verts[i] - about) + about + move


def block(center, size, paint, top=1., bevel=8., rotation=(0, 0, 0), lean=(0, 0), paint_top=None):
    """A bevelled box. Top scales its upper side (a number or a pair), lean shifts it."""
    tx, ty = top if isinstance(top, (tuple, list)) else (top, top)
    bm = bmesh.new()
    bmesh.ops.create_cube(bm, size=1.)
    for v in bm.verts:
        up = v.co.z > 0
        v.co = Vector((v.co.x * size[0] * (tx if up else 1) + (lean[0] if up else 0),
                       v.co.y * size[1] * (ty if up else 1) + (lean[1] if up else 0), v.co.z * size[2]))
    if bevel:
        bmesh.ops.bevel(bm, geom=list(bm.edges), offset=min(bevel, min(size) * .4), segments=1, profile=.5, affect="EDGES")
    bm.normal_update()
    bm.verts.index_update()
    spin = Euler([math.radians(a) for a in rotation]).to_matrix()
    paints = [paint_top if paint_top and f.normal.z > .5 else paint for f in bm.faces]
    add([Vector(center) + spin @ v.co for v in bm.verts], [[v.index for v in f.verts] for f in bm.faces], paints)
    bm.free()


def lathe(rows, paint, sides=8, center=(0, 0), squash=1., offset=.5, cap=(None, None)):
    """Rows of (height, radius) from bottom to top. One paint for all or one per band."""
    ring, polys, paints = [], [], []
    for i, (z, r) in enumerate(rows):
        for j in range(sides):
            a = math.tau * (j + offset) / sides
            ring.append((center[0] + r * math.cos(a), center[1] + r * squash * math.sin(a), z))
        if i:
            for j in range(sides):
                u, v = (i-1)*sides + j, (i-1)*sides + (j+1) % sides
                polys.append((u, v, v+sides, u+sides))
                paints.append(paint[min(i-1, len(paint)-1)] if isinstance(paint, (list, tuple)) else paint)
    end = len(ring) - sides
    polys += [tuple(reversed(range(sides))), tuple(range(end, end+sides))]
    paints += [cap[0] or paints[0], cap[1] or paints[-1]]
    add(ring, polys, paints)


def limb(rows, paint, sides=6, axis=(0, 1, 0), box=1.):
    """Rings along a spine of (x, y, z, half width along the axis, half depth). A paint for all or one per segment."""
    points = [Vector(r[:3]) for r in rows]
    ring, polys, paints = [], [], []
    for i, row in enumerate(rows):
        along = (points[min(i+1, len(rows)-1)] - points[max(0, i-1)]).normalized()
        up = along.cross(Vector(axis)).normalized()
        side = up.cross(along)
        for j in range(sides):
            a = math.tau * (j + .5) / sides
            s, c = math.sin(a), math.cos(a)
            s, c = math.copysign(abs(s) ** box, s), math.copysign(abs(c) ** box, c)
            ring.append(points[i] + max(.3, row[3]) * s * side + max(.3, row[4]) * c * up)
        if i:
            for j in range(sides):
                u, v = (i-1)*sides + j, (i-1)*sides + (j+1) % sides
                polys.append((u, v, v+sides, u+sides))
                paints.append(paint[min(i-1, len(paint)-1)] if isinstance(paint, (list, tuple)) else paint)
    end = len(ring) - sides
    polys += [tuple(range(sides)), tuple(range(end, end+sides))]
    paints += [paints[0], paints[-1]]
    add(ring, polys, paints)


def rock(center, size, paint, seed=0, points=26, rough=.14, bevel=7., top=None, low=None, steep=.6, flat=None):
    """A boulder with large facets: the hull around points on an egg, half sizes as given. Faces that look up get the
    paint top, those that look down the paint low. Flat cuts it off this far above its centre."""
    chance = random.Random(seed)
    bm = bmesh.new()
    for i in range(points):
        z = 1 - 2*(i+.5)/points
        a = i*2.39996 + seed
        r = math.sqrt(1-z*z)
        k = 1 - rough*chance.random()
        v = [k*r*math.cos(a)*size[0], k*r*math.sin(a)*size[1], k*z*size[2]]
        if flat is not None:
            v[2] = min(v[2], flat)
        bm.verts.new(v)
    hull = bmesh.ops.convex_hull(bm, input=list(bm.verts))
    bmesh.ops.delete(bm, geom=[v for v in set(hull["geom_interior"] + hull["geom_unused"]) if isinstance(v, bmesh.types.BMVert)], context="VERTS")
    bmesh.ops.dissolve_limit(bm, angle_limit=math.radians(13), verts=list(bm.verts), edges=list(bm.edges))
    if bevel:
        bmesh.ops.bevel(bm, geom=list(bm.edges), offset=bevel, segments=1, profile=.5, affect="EDGES", clamp_overlap=True)
    bm.normal_update()
    bm.verts.index_update()
    paints = [top if top and f.normal.z > steep else low if low and f.normal.z < -.25 else paint for f in bm.faces]
    add([Vector(center) + v.co for v in bm.verts], [[v.index for v in f.verts] for f in bm.faces], paints)
    bm.free()


def crystal(base, direction, length, radius, paint, tip=None):
    """Six flat sides and a point that sits off centre."""
    d = Vector(direction).normalized()
    x = d.cross(Vector((0, 1, 0)) if abs(d.y) < .8 else Vector((0, 0, 1))).normalized()
    y = d.cross(x)
    points = []
    for share, r in ((0, .8), (.66, 1.), (1., .12)):
        for j in range(6):
            a = math.tau*j/6 + .3
            points.append(Vector(base) + d*length*(share + (.05*math.cos(a+1) if share == .66 else 0)) + radius*r*(math.cos(a)*x + math.sin(a)*y))
    polys = [(k*6+j, k*6+(j+1) % 6, k*6+6+(j+1) % 6, k*6+6+j) for k in range(2) for j in range(6)]
    add(points, polys + [tuple(range(6)), tuple(range(12, 18))], [paint]*6 + [tip or paint]*6 + [paint, tip or paint])


def slab(outline, depth, paint, origin=(0, 0, 0), rim=None, inset=0., lift=0.):
    """A flat shape in the YZ plane, thick along X. Outline runs counterclockwise in (y, z). With a rim the inside is set
    in and its face lies lift further forward."""
    n = len(outline)
    o = Vector(origin)
    front = [o + Vector((depth/2, y, z)) for y, z in outline]
    back = [o + Vector((-depth/2, y, z)) for y, z in outline]
    sides = [(i, n+i, n+(i+1) % n, (i+1) % n) for i in range(n)]
    if not rim:
        add(front + back, sides + [tuple(range(n)), tuple(reversed(range(n, 2*n)))], paint)
        return
    inner = []
    for i, p in enumerate(outline):
        a, b, c = Vector(outline[i-1]), Vector(p), Vector(outline[(i+1) % n])
        n1, n2 = (Vector((-e.y, e.x)).normalized() for e in (b-a, c-b))
        half = (n1+n2).normalized()
        inner.append(b + half * inset / max(.45, half.dot(n1)))
    face = [o + Vector((depth/2 + lift, p.x, p.y)) for p in inner]
    polys = sides + [(i, (i+1) % n, 2*n+(i+1) % n, 2*n+i) for i in range(n)] + [tuple(range(2*n, 3*n)), tuple(reversed(range(n, 2*n)))]
    add(front + back + face, polys, [rim]*(2*n) + [paint, rim])


def sheet(front, thickness, paint, across):
    """A strip of cloth or plate: rows of points, as thick as given along -X (or along a vector)."""
    push = Vector(thickness) if isinstance(thickness, (tuple, list)) else Vector((-thickness, 0, 0))
    n = len(front)
    rows = n // across
    points = [Vector(p) for p in front] + [Vector(p) + push for p in front]
    polys, rim = [], []
    for r in range(rows-1):
        for i in range(across-1):
            a = r*across + i
            polys += [(a, a+1, a+1+across, a+across), (n+a+1, n+a, n+a+across, n+a+1+across)]
    edge = [i for i in range(across)] + [r*across + across-1 for r in range(1, rows)] + \
           [(rows-1)*across + i for i in range(across-2, -1, -1)] + [r*across for r in range(rows-2, 0, -1)]
    for a, b in zip(edge, edge[1:] + edge[:1]):
        rim.append((b, a, n+a, n+b))
    add(points, polys + rim, paint)


def export(name):
    mesh = bpy.data.meshes.new(name)
    mesh.from_pydata(list(verts), [], faces)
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
    low, high = ([round(100*f(v[k] for v in verts)) for k in range(3)] for f in (min, max))
    tris[name] = len(mesh.polygons)
    print("MESH", name, "tris", len(mesh.polygons), "cm", low, high, [m.name for m in mats])
    bpy.ops.export_scene.gltf(filepath=str(OUT / (name+".glb")), use_selection=True, export_format="GLB", export_yup=True)
    obj.hide_render = True
    built[name] = obj
    verts.clear()
    faces.clear()
    slots.clear()


def finish(boss):
    (OUT / f"{boss}_palette.json").write_text(json.dumps(palette, indent=1) + "\n")
    print("TOTAL", boss, sum(tris.values()))


def bring(name, place):
    before = set(bpy.data.objects)
    bpy.ops.import_scene.gltf(filepath=str(OUT / (name + ".glb")))
    for obj in set(bpy.data.objects) - before:
        if not obj.parent:
            obj.location += Vector(place) * .01


def previews(assemblies, company=(300, 290), floor=(.10, .14, .20), size=(900, 800)):
    """Assemblies: name -> (joints, eye, look). A joint is (name, parent, mesh or None, pivot, turn in degrees XYZ, scale).
    A hero and a miniboss stand beside it."""
    if "--" not in sys.argv:
        return
    folder = Path(sys.argv[sys.argv.index("--") + 1])
    folder.mkdir(parents=True, exist_ok=True)
    scene = bpy.context.scene
    engines = {e.identifier for e in scene.render.bl_rna.properties["engine"].enum_items}
    scene.render.engine = "BLENDER_EEVEE_NEXT" if "BLENDER_EEVEE_NEXT" in engines else "BLENDER_EEVEE"
    scene.view_settings.view_transform = "Standard"
    plane = bpy.data.meshes.new("Floor")
    plane.from_pydata([(-60, -60, 0), (60, -60, 0), (60, 60, 0), (-60, 60, 0)], [], [(0, 1, 2, 3)])
    plane.materials.append(material("PreviewFloor", floor))
    bpy.context.collection.objects.link(bpy.data.objects.new("Floor", plane))
    camera = bpy.data.objects.new("Camera", bpy.data.cameras.new("Camera"))
    bpy.context.collection.objects.link(camera)
    scene.camera = camera
    for spot, power, wide in (((9, -8, 12), 3000, 4), ((6, 12, 7), 1300, 7), ((-10, -4, 10), 2200, 5)):
        lamp = bpy.data.objects.new("Lamp", bpy.data.lights.new("Lamp", "AREA"))
        lamp.data.energy, lamp.data.size, lamp.location = power, wide, spot
        lamp.rotation_euler = (Vector((0, 0, 2)) - lamp.location).to_track_quat("-Z", "Y").to_euler()
        bpy.context.collection.objects.link(lamp)
    world = bpy.data.worlds.new("World")
    world.use_nodes = True
    world.node_tree.nodes["Background"].inputs[0].default_value = (.18, .24, .34, 1)
    world.node_tree.nodes["Background"].inputs[1].default_value = .7
    scene.world = world
    bring("SM_DuckHero", (60, company[0], 0))
    for part, spot in (("Body", (0, 0, 0)), ("PartL1", (84, 0, 78)), ("PartR1", (-100, 0, 70)), ("PartL2", (74, 0, 64)), ("PartR2", (-74, 0, 64))):
        bring("SM_DuckGlacierTortoise_" + part, Vector(spot) + Vector((0, -company[1]-110, 0)))
    for name, (joints, eye, look) in assemblies.items():
        places, shown = {}, []
        for joint, parent, mesh, pivot, angles, scale in joints:
            local = Matrix.Translation(Vector(pivot) * .01) @ Euler([math.radians(a) for a in angles]).to_matrix().to_4x4()
            places[joint] = places[parent] @ local if parent else local
            if mesh:
                obj = bpy.data.objects.new(joint, built[mesh].data)
                bpy.context.collection.objects.link(obj)
                obj.matrix_world = places[joint] @ Matrix.Diagonal((*scale, 1))
                shown.append(obj)
        camera.data.lens = 50
        camera.location = eye
        camera.rotation_euler = (Vector(look) - camera.location).to_track_quat("-Z", "Y").to_euler()
        scene.render.resolution_x, scene.render.resolution_y = size
        scene.render.filepath = str(folder / (name + ".png"))
        bpy.ops.render.render(write_still=True)
        for obj in shown:
            bpy.data.objects.remove(obj)
