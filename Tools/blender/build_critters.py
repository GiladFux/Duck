"""Mirrorback Beetle, Bell Keeper, Cinder Puffer and the things enemies throw.
Run with Blender -b --factory-startup --python Tools/blender/build_critters.py [-- preview.png]
Meters, +X forward, +Y left. Import with Tools/unreal/import_critters.py.
Slot names pick the material instance: M_X becomes MI_X.
"""
import math
import random
import sys
from pathlib import Path
import bmesh
import bpy
from mathutils import Matrix, Vector

OUT = Path(__file__).resolve().parents[2] / "AssetsStaging/Meshes"
OUT.mkdir(parents=True, exist_ok=True)
bpy.ops.wm.read_factory_settings(use_empty=True)


def material(name, rgb, emission=0, metal=0, rough=.45):
    mat = bpy.data.materials.new("M_" + name)
    mat.use_nodes = True
    shader = mat.node_tree.nodes.get("Principled BSDF").inputs
    shader["Base Color"].default_value = (*rgb, 1)
    shader["Roughness"].default_value = rough
    shader["Metallic"].default_value = metal
    if emission:
        shader["Emission Color"].default_value = (*rgb, 1)
        shader["Emission Strength"].default_value = emission
    return mat


# The preview colours are close to the material instances in the game.
glass = material("SwarmerObsidian", (.045, .04, .055), rough=.15)
navy = material("TenguFeather", (.07, .08, .15))
bronze = material("TenguBronze", (.42, .30, .16), metal=.7)
gold = material("SentinelGold", (.62, .42, .12), metal=.8, rough=.3)
bone = material("SwarmerBone", (.78, .71, .58))
silver = material("WepSilver", (.75, .80, .86), metal=1, rough=.08)
cyan = material("WepGlowCyan", (.12, .85, 1), 3)
robe = material("WraithRobe", (.10, .08, .13))
ember = material("WraithEmber", (1, .46, .06), 5)
magma = material("ChargerMagma", (1, .25, .03), 4)
basalt = material("ChargerBasalt", (.10, .09, .095))
rock = material("RockBase", (.36, .32, .27))
rock_dark = material("RockDark", (.21, .19, .17))
jade = material("SpitterJade", (.10, .55, .34), rough=.2)
acid = material("SpitterAcid", (.25, 1, .5), 3)
porcelain = material("SpitterPorcelain", (.80, .86, .80), rough=.25)
verts, faces, slots = [], [], []
built = []


def add(points, polygons, palette):
    """Points in cm. The palette is one material or one per polygon."""
    base = len(verts)
    verts.extend(Vector(p) * .01 for p in points)
    for i, poly in enumerate(polygons):
        faces.append(tuple(base + v for v in poly))
        slots.append(palette[i] if isinstance(palette, (list, tuple)) else palette)


def carve(rows, palette, sides=6, axis=(0, 1, 0)):
    """Sweep polygon rings along a spine. Rows give the centre and two radii."""
    pts = [Vector(row[:3]) for row in rows]
    ring, polys, paint = [], [], []
    for i, (center, row) in enumerate(zip(pts, rows)):
        tangent = (pts[min(i+1, len(rows)-1)] - pts[max(0, i-1)]).normalized()
        up = tangent.cross(Vector(axis)).normalized()
        across = up.cross(tangent)
        for j in range(sides):
            a = math.tau * (j + .5) / sides
            ring.append(center + row[3]*math.sin(a)*across + row[4]*math.cos(a)*up)
        if i:
            start = (i-1)*sides
            for j in range(sides):
                u, v = start+j, start+(j+1) % sides
                polys.append((u, v, v+sides, u+sides))
                paint.append(palette[min(i-1, len(palette)-1)])
    end = len(ring) - sides
    polys.extend((tuple(range(sides)), tuple(range(end, end+sides))))
    paint.extend((palette[0], palette[-1]))
    add(ring, polys, paint)


def lathe(profile, palette, sides=10, center=(0, 0), squash=1.):
    """Turn (radius, z) pairs around a vertical axis."""
    ring, polys, paint = [], [], []
    for i, (radius, z) in enumerate(profile):
        for j in range(sides):
            a = math.tau * j / sides
            ring.append((center[0] + radius*math.cos(a), center[1] + radius*math.sin(a)*squash, z))
        if i:
            for j in range(sides):
                u, v = (i-1)*sides + j, (i-1)*sides + (j+1) % sides
                polys.append((u, v, v+sides, u+sides))
                paint.append(palette[min(i-1, len(palette)-1)])
    polys.extend((tuple(range(sides)), tuple(range(len(ring)-sides, len(ring)))))
    paint.extend((palette[0], palette[-1]))
    add(ring, polys, paint)


def chunk(radii, seed, count, body, seam, seams=.35, width=1.6, center=(0, 0, 0)):
    """A broken piece of stone: flat facets, with some edges glowing or worn."""
    rng = random.Random(seed)
    bm = bmesh.new()
    for i in range(count):
        # An even spread of directions keeps it chunky
        z = 1 - 2*(i+.5)/count
        a = i*2.39996 + rng.uniform(-.35, .35)
        flat = math.sqrt(1-z*z)
        r = rng.uniform(.78, 1.12)
        bm.verts.new((radii[0]*r*flat*math.cos(a), radii[1]*r*flat*math.sin(a), radii[2]*r*z))
    hull = bmesh.ops.convex_hull(bm, input=bm.verts)
    bmesh.ops.delete(bm, geom=[g for g in hull["geom_interior"] if isinstance(g, bmesh.types.BMVert)], context="VERTS")
    bmesh.ops.dissolve_limit(bm, angle_limit=math.radians(9), verts=bm.verts, edges=bm.edges)
    sharp = [e for e in bm.edges if e.is_manifold and rng.random() < seams]
    if sharp:
        bmesh.ops.bevel(bm, geom=sharp, offset=width, segments=1, affect="EDGES", clamp_overlap=True, material=1)
    bm.verts.index_update()
    paint = [seam if f.material_index else body for f in bm.faces]
    add([v.co + Vector(center) for v in bm.verts], [[v.index for v in f.verts] for f in bm.faces], paint)
    bm.free()


def export(name, origin=(0, 0, 0), ground=False):
    if ground:
        floor = min(v.z for v in verts)
        for v in verts:
            v.z -= floor
    pivot = Vector(origin) * .01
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
    print(name, len(mesh.polygons), tuple(round(d, 2) for d in obj.dimensions), [m.name for m in mats])
    bpy.ops.export_scene.gltf(filepath=str(OUT / (name+".glb")), use_selection=True, export_format="GLB", export_yup=True)
    obj.location = pivot
    built.append(obj)
    verts.clear()
    faces.clear()
    slots.clear()
    return obj


# --- Mirrorback Beetle -------------------------------------------------------
# A low, broad body. The soft glowing back shows only while the wing cases are open.
carve([(-74, 0, 48, 14, 12), (-60, 0, 54, 40, 30), (-22, 0, 58, 52, 36), (20, 0, 56, 47, 33), (40, 0, 52, 30, 24)],
      [glass, navy, navy, glass], 8)
carve([(-58, 0, 74, 22, 9), (-24, 0, 88, 34, 13), (14, 0, 84, 26, 10)], [cyan, cyan], 6)
carve([(34, 0, 50, 26, 22), (52, 0, 48, 24, 20), (66, 0, 42, 13, 12)], [bronze, glass], 6)
for s in (-1, 1):
    carve([(58, 13*s, 57, 5, 5), (65, 16*s, 58, 4, 4)], [cyan], 5)
    # Antlers curl up beside the mirror
    carve([(56, 20*s, 50, 8, 8), (74, 36*s, 50, 7, 7), (92, 40*s, 62, 5, 5), (98, 34*s, 80, 1, 1)], [bronze, bone, bone], 5, (0, 0, 1))
    for x, reach in ((-42, -20), (-8, 2), (22, 22)):
        carve([(x, 34*s, 46, 9, 9), (x+reach*.6, 66*s, 58, 8, 8), (x+reach, 78*s, 30, 6, 6), (x+reach*1.2, 84*s, 2, 3, 3)],
              [glass, bronze, bone], 5, (1, 0, 0))
export("SM_EnemyBeetle", ground=True)

for side, s in (("L", 1), ("R", -1)):
    # One half of the shell, hinged at its front edge
    carve([(24, 22*s, 78, 20, 8), (4, 26*s, 92, 27, 10), (-30, 27*s, 95, 30, 11), (-62, 24*s, 80, 24, 10), (-86, 16*s, 56, 9, 6)],
          [bronze, navy, navy, glass], 7)
    carve([(-6, 28*s, 103, 9, 3), (-30, 29*s, 107, 11, 3), (-52, 27*s, 98, 8, 3)], [cyan], 5)
    export("SM_Beetle_Wing" + side, (24, s*18, 82))

# The mirror: a tall convex disc of silver in a bronze rim, held upright in front of the head
rim, dish = [], []
for ring, (radius, x) in enumerate(((66, 86), (60, 92), (54, 92), (36, 99), (0, 103))):
    for j in range(12):
        a = math.tau * (j+.5) / 12
        dish.append((x, radius*.88*math.sin(a), 66 + radius*math.cos(a)))
polys, paint = [], []
for ring, mat in enumerate((bronze, cyan, silver, silver)):
    for j in range(12):
        u, v = ring*12+j, ring*12+(j+1) % 12
        polys.append((u, v, v+12, u+12))
        paint.append(mat)
polys.append(tuple(range(12)))
paint.append(bronze)
add(dish, polys, paint)
for j in range(3):
    a = math.tau * j / 3 + math.pi / 2
    y, z = 60*.88*math.cos(a), 66 + 60*math.sin(a)
    carve([(84, y, z, 9, 9), (96, y*1.05, 66+(z-66)*1.05, 7, 7), (104, y*1.08, 66+(z-66)*1.08, 1, 1)], [bronze, cyan], 5)
export("SM_Beetle_Mirror", (70, 0, 40))

# --- Bell Keeper -------------------------------------------------------------
# A bronze bell on two stubby feet. Eyes glow in the dark below the rim.
lathe([(50, 34), (66, 36), (68, 44), (62, 52), (56, 58)], [bronze, gold, bronze, bronze], 12)
lathe([(56, 58), (49, 86), (46, 112), (40, 132), (26, 146), (10, 151)], [bronze, bronze, bronze, bronze, gold], 12)
lathe([(50, 92), (52, 94), (52, 100), (48, 102)], [gold], 12)
lathe([(49, 36), (47, 60), (20, 62)], [robe], 12)
# Yoke and hanging loop
carve([(0, -34, 156, 7, 7), (0, 0, 164, 9, 8), (0, 34, 156, 7, 7)], [gold], 6, (1, 0, 0))
carve([(0, -10, 166, 4, 4), (0, -12, 180, 4, 4), (0, 0, 189, 4, 4), (0, 12, 180, 4, 4), (0, 10, 166, 4, 4)], [bronze], 5, (1, 0, 0))
for s in (-1, 1):
    # Prayer ribbons, eyes, feet
    carve([(0, 36*s, 154, 8, 2), (-6, 46*s, 128, 8, 2), (-3, 56*s, 104, 9, 2), (-10, 60*s, 82, 4, 1)], [robe, bone, robe], 4, (1, 0, 0))
    carve([(46, 13*s, 43, 6, 5), (52, 14*s, 43, 5, 4)], [ember], 6)
    carve([(-4, 24*s, 40, 11, 11), (0, 25*s, 18, 10, 10), (10, 25*s, 7, 13, 7), (28, 25*s, 4, 9, 4)], [robe, bronze, bronze], 6)
# Rune plates around the waist
for j in range(6):
    a = math.tau * j / 6
    c, n = math.cos(a), math.sin(a)
    carve([(46.5*c, 46.5*n, 118, 5, 5), (50*c, 50*n, 118, 4, 4)], [ember], 4, (0, 0, 1))
# The clapper
carve([(0, 0, 60, 4, 4), (0, 0, 36, 4, 4), (0, 0, 28, 11, 11), (0, 0, 18, 8, 8)], [bronze, gold, gold], 6)
export("SM_EnemyBell", ground=True)
# Hand bells that circle around it
lathe([(13, 0), (17, 1), (14, 8), (11, 22), (8, 28), (3, 30)], [gold, bronze, bronze, gold], 8)
carve([(0, 0, 30, 2.5, 2.5), (0, 0, 40, 5, 5), (0, 0, 46, 2, 2)], [gold], 5)
carve([(0, 0, 4, 2, 2), (0, 0, -4, 5, 5), (0, 0, -9, 2, 2)], [ember], 5)
export("SM_Bell_Chime", (0, 0, 20))

# --- Cinder Puffer -----------------------------------------------------------
# A ball of cooled lava. It rolls, so spikes and cracks go all the way around.
chunk((44, 44, 44), 7, 46, basalt, magma, .62, 2.6, (0, 0, 50))
rng = random.Random(11)
for i in range(16):
    z = 1 - 2*(i+.5)/16
    a = i*2.39996
    out = Vector((math.sqrt(1-z*z)*math.cos(a), math.sqrt(1-z*z)*math.sin(a), z))
    if out.x > .72:
        continue
    axis = (0, 0, 1) if abs(out.z) < .8 else (0, 1, 0)
    p, q, r = Vector((0, 0, 50)) + out*38, Vector((0, 0, 50)) + out*50, Vector((0, 0, 50)) + out*rng.uniform(60, 68)
    carve([(*p, 9, 9), (*q, 6, 6), (*r, .6, .6)], [glass, bone], 5, axis)
for s in (-1, 1):
    carve([(38, 15*s, 60, 9, 8), (45, 16*s, 60, 8, 7)], [ember], 6)
    carve([(40, 6*s, 73, 3, 3), (46, 26*s, 70, 3, 3)], [glass], 4, (1, 0, 0))
carve([(41, -14, 36, 4, 3), (46, 0, 32, 4, 3), (41, 14, 36, 4, 3)], [magma], 4, (1, 0, 0))
# A fuse on top
carve([(-6, 0, 92, 4, 4), (-10, 0, 104, 3, 3), (-20, 0, 112, 3, 3)], [robe], 5)
carve([(-20, 0, 112, 5, 5), (-28, 0, 116, 1, 1)], [ember], 5)
export("SM_EnemyPuffer")

# --- Things that are thrown. All centred, flying toward +X. ---
# A shard of volcanic glass broken off the charger's own armour
chunk((44, 30, 32), 3, 20, glass, magma, .34, 2.2)
for i, (x, y, z, size) in enumerate(((30, 14, 12, 15), (-26, -16, 14, 17), (4, 18, -20, 13))):
    out = Vector((x, y, z)).normalized()
    carve([(*(out*18), size, size*.8), (*(out*36), size*.7, size*.5), (*(out*(50+i*3)), .8, .8)], [glass], 5, (0, 0, 1))
export("SM_Shot_Obsidian")
# Dug-up stone
chunk((30, 25, 24), 21, 18, rock, rock_dark, .5, 2.4)
chunk((13, 12, 11), 5, 12, rock_dark, rock, .4, 1.5, (-20, 14, 10))
export("SM_Shot_Rubble")
# Lava with a crust that is still breaking up
chunk((26, 26, 26), 9, 34, magma, ember, .3, 2)
for i in range(9):
    z = 1 - 2*(i+.5)/9
    a = i*2.39996
    flat = math.sqrt(1-z*z)
    chunk((13, 13, 8), 40+i, 10, basalt, magma, .15, 1, (23*flat*math.cos(a), 23*flat*math.sin(a), 23*z))
for y, z, length in ((10, 6, 46), (-9, -4, 56), (2, -12, 40)):
    carve([(-18, y, z, 7, 7), (-32, y*1.3, z*1.3, 5, 5), (-length, y*1.5, z*1.5, 1, 1)], [magma], 5)
export("SM_Shot_Magma")
# A crystal grown by the Prism Spitter
carve([(-46, 0, 0, 3, 3), (-28, 0, 0, 10, 10), (20, 0, 0, 13, 13), (58, 0, 0, .8, .8)], [porcelain, jade, acid], 6)
for j in range(3):
    a = math.tau * j / 3
    y, z = math.cos(a), math.sin(a)
    carve([(-36, 6*y, 6*z, 2, 2), (-24, 15*y, 15*z, 5, 5), (4, 19*y, 19*z, 5, 5), (24, 18*y, 18*z, .6, .6)], [jade, acid], 5)
export("SM_Shot_Prism")


def flame(name, face):
    carve([(27, 0, 0, 5, 5), (18, 0, 0, 17, 17), (0, 0, 0, 22, 22), (-24, 0, 3, 14, 14), (-46, 0, -3, 7, 7), (-70, 0, 4, .8, .8)],
          [ember, ember, magma, magma, magma], 7)
    for j in range(4):
        a = math.tau * j / 4 + .5
        y, z = math.cos(a), math.sin(a)
        carve([(6, 19*y, 19*z, 7, 7), (-18, 23*y, 23*z, 5, 5), (-40, 18*y, 18*z, .7, .7)], [magma, ember], 4)
    if face:
        # The spirit inside the lantern looks back at you
        for s in (-1, 1):
            carve([(16, 7*s, 6, 5, 6), (25, 6*s, 6, 3.4, 4.4)], [robe], 5)
        carve([(18, 0, -7, 5, 3), (25, 0, -6, 3.4, 2)], [robe], 5)
    export(name)


flame("SM_Shot_Wisp", True)
flame("SM_Shot_Ember", False)


def blob(center, radii, mat, wobble=0., seed=0, sides=10, rows=6):
    """A smooth drop of slime"""
    rng = random.Random(seed)
    base, ring = len(verts), []
    for i in range(1, rows):
        b = math.pi * i / rows
        for j in range(sides):
            a = math.tau * j / sides
            r = 1 + wobble * math.sin(3*a + seed) * math.sin(2*b + seed*1.7) + rng.uniform(-.02, .02)
            ring.append((center[0] + radii[0]*r*math.cos(b), center[1] + radii[1]*r*math.sin(b)*math.cos(a), center[2] + radii[2]*r*math.sin(b)*math.sin(a)))
    polys = [(i*sides+j, i*sides+(j+1) % sides, (i+1)*sides+(j+1) % sides, (i+1)*sides+j) for i in range(rows-2) for j in range(sides)]
    ring += [(center[0]+radii[0], center[1], center[2]), (center[0]-radii[0], center[1], center[2])]
    top, end = len(ring)-2, len(ring)-1
    for j in range(sides):
        polys.append((top, (j+1) % sides, j))
        polys.append((end, (rows-2)*sides+j, (rows-2)*sides+(j+1) % sides))
    add(ring, polys, mat)


# What the borer spits: a wobbling glob of acid that drags strings and drops behind it
blob((4, 0, 0), (27, 24, 24), acid, .10, 3)
blob((-20, 5, 5), (18, 13, 13), acid, .08, 5)
blob((-38, 8, 7), (13, 6, 6), acid, 0, 2, 7, 5)
blob((-60, 10, 8), (7, 5, 5), acid, 0, 1, 7, 5)
blob((-26, -13, -9), (12, 7, 7), acid, 0, 4, 7, 5)
blob((-47, -18, -13), (6, 4.5, 4.5), acid, 0, 6, 7, 5)
blob((-76, 4, 1), (4.5, 3.5, 3.5), acid, 0, 8, 6, 4)
# Bubbles of its dark skin on the surface
for i, (x, y, z, size) in enumerate(((20, 10, 12, 6), (12, -15, 12, 7), (16, 4, -18, 6), (-4, 19, -10, 6), (-6, -4, 22, 7))):
    blob((x, y, z), (size, size, size), jade, 0, i, 7, 5)
export("SM_Shot_Acid")

# --- Preview -----------------------------------------------------------------
if "--" in sys.argv:
    spots = {"SM_EnemyBeetle": (0, 2.6), "SM_Beetle_WingL": (0, 2.6), "SM_Beetle_WingR": (0, 2.6), "SM_Beetle_Mirror": (0, 2.6),
             "SM_EnemyBell": (0, .4), "SM_Bell_Chime": (.3, -.65), "SM_EnemyPuffer": (0, -1.7)}
    shots = [o for o in built if o.name.startswith("SM_Shot")]
    for obj in built:
        if obj.name in spots:
            obj.location += Vector((*spots[obj.name], 0))
    for i, obj in enumerate(shots):
        obj.location = (1.9, 2.7 - i*1.05, .4)
        obj.rotation_euler = (0, 0, -.5)
    plane = bpy.data.meshes.new("Floor")
    plane.from_pydata([(-20, -20, 0), (20, -20, 0), (20, 20, 0), (-20, 20, 0)], [], [(0, 1, 2, 3)])
    ground = bpy.data.objects.new("Floor", plane)
    plane.materials.append(material("Floor", (.16, .19, .15)))
    bpy.context.collection.objects.link(ground)
    scene = bpy.context.scene
    camera = bpy.data.objects.new("Camera", bpy.data.cameras.new("Camera"))
    camera.data.lens = 50
    camera.location = (9.6, 2.4, 3.7)
    camera.rotation_euler = (Vector((.5, .4, .55)) - camera.location).to_track_quat("-Z", "Y").to_euler()
    bpy.context.collection.objects.link(camera)
    scene.camera = camera
    for spot, power, size in (((5, -4, 6), 700, 3), ((3, 7, 4), 350, 4), ((-6, 0, 5), 400, 4)):
        lamp = bpy.data.objects.new("Lamp", bpy.data.lights.new("Lamp", "AREA"))
        lamp.data.energy, lamp.data.size = power, size
        lamp.location = spot
        lamp.rotation_euler = (Vector((0, 0, .5)) - lamp.location).to_track_quat("-Z", "Y").to_euler()
        bpy.context.collection.objects.link(lamp)
    world = bpy.data.worlds.new("World")
    world.use_nodes = True
    world.node_tree.nodes["Background"].inputs[0].default_value = (.35, .42, .5, 1)
    world.node_tree.nodes["Background"].inputs[1].default_value = .6
    scene.world = world
    scene.render.engine = "BLENDER_EEVEE" if "BLENDER_EEVEE" in {e.identifier for e in scene.render.bl_rna.properties["engine"].enum_items} else "BLENDER_EEVEE_NEXT"
    scene.render.resolution_x, scene.render.resolution_y = 1500, 900
    scene.render.filepath = sys.argv[sys.argv.index("--") + 1]
    bpy.ops.render.render(write_still=True)
