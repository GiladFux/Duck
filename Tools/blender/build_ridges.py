"""Duck highlands backdrop. Run with blender -b --factory-startup -P Tools/blender/build_ridges.py.

Place at world zero, scale 1. Coordinates in metres, Blender +Y is UE -Y.
The open skirts terminate underwater. No collision or shadow casting needed.
"""
import json
import math
from pathlib import Path
import random
import struct

import bpy
import numpy as np
from mathutils import Vector, noise

NAME = "SM_MistRange"
OUT = Path(__file__).resolve().parents[2] / "AssetsStaging" / "Meshes" / (NAME + ".glb")
SEA, BED = -5.2, -12.
NEAR, FAR, PINE, SNOW, CLIFF = range(5)
# Preview values in linear space. Keep the distant rock lifted above the dark treeline.
SLOTS = {
    "M_RidgeNear": (.083, .155, .162),
    "M_RidgeFar": (.254, .344, .445),
    "M_RidgePine": (.031, .074, .079),
    "M_Snow": (.76, .838, .87),
    "M_Cliff": (.142, .195, .259),
}
# (bearing from +X in degrees, crest elevation). Uneven arêtes, leaning shoulders
# and deep passes. Leave actual water channels between the separate massifs.
BACK = [
    [(9,-12),(17,22),(19,16),(24,30),(29,11),(31,-12)],
    [(34,-12),(39,31),(43,44),(45,63),(46,52),(48,70),(51,43),(56,27),(59,-12)],
    [(59,-12),(65,30),(67,24),(70,41),(74,23),(76,30),(80,17),(85,12),
     (90,13),(96,23),(99,37),(101,27),(104,43),(107,32),(113,19),(116,-12)],
    [(121,-12),(127,29),(132,47),(134,39),(139,71),(141,63),(146,95),
     (147,76),(149,81),(152,49),(155,58),(159,26),(165,13),(167,-12)],
    [(171,-12),(177,26),(182,37),(186,70),(189,63),(191,45),(194,54),
     (200,91),(202,80),(204,105),(206,74),(209,60),(211,68),(215,41),
     (221,57),(225,24),(231,-12)],
    [(238,-12),(244,36),(250,51),(254,77),(256,68),(259,85),(264,35),
     (267,45),(270,22),(277,12),(281,-12)],
    [(286,-12),(291,19),(295,45),(299,37),(304,65),(306,88),(309,70),
     (313,55),(315,64),(319,30),(323,21),(327,-12)],
    [(330,-12),(334,18),(339,26),(343,14),(350,-12)],
]
SPURS = [
    [(22,-12),(29,19),(34,40),(38,28),(41,35),(46,12),(50,-12)],
    [(101,-12),(109,21),(112,32),(115,11),(117,-12)],
    [(146,-12),(152,19),(159,50),(163,39),(166,47),(172,21),(175,-12)],
    [(183,-12),(187,22),(192,39),(197,29),(200,13),(204,-12)],
    [(208,-12),(216,25),(222,50),(224,44),(227,56),(231,24),(233,-12)],
    [(256,-12),(262,20),(269,39),(272,46),(279,24),(282,-12)],
    [(297,-12),(303,21),(310,29),(316,48),(321,39),(327,17),(333,-12)],
]
FRONT = [
    [(12,-12),(16,7),(20,15),(24,7),(32,-12)],
    [(36,-12),(43,12),(50,22),(54,18),(57,29),(64,11),(70,-12)],
    [(67,-12),(72,10),(77,6),(81,-12)],
    [(92,-12),(99,6),(103,14),(108,8),(114,-12)],
    [(122,-12),(129,10),(134,23),(140,12),(146,17),(154,-12)],
    [(159,-12),(166,13),(173,31),(178,19),(181,23),(185,10),(192,-12)],
    [(195,-12),(201,6),(210,23),(215,17),(220,10),(222,-12)],
    [(237,-12),(242,28),(247,22),(250,29),(256,13),(264,-12)],
    [(269,-12),(274,9),(279,14),(284,-12)],
    [(286,-12),(290,20),(296,31),(299,24),(305,12),(310,14),(316,-12)],
    [(320,-12),(327,9),(332,19),(336,11),(341,13),(348,-12)],
]

rng = random.Random(80219)
groves = random.Random(1304)
verts, faces, slots = [], [], []
sites = []


def n(x, y=0):
    return noise.noise((x, y, 3.17), noise_basis='PERLIN_NEW')


def triangle(a, b, c, layer):
    p, q, r = verts[a], verts[b], verts[c]
    center = (p + q + r) / 3
    up = (q-p).cross(r-p).normalized().z
    assert up > 0, "Fold in slope"
    x, y, z = center
    slot = (FAR, CLIFF, NEAR)[layer]
    if layer == 0:
        # Let snow wind down through sheltered couloirs, leaving sheer ribs bare.
        frost = z + 13*n(x/10, y/10) + 7*n(x/4, y/4)
        if frost > 74 and up > .42 - (frost-74)*.011:
            slot = SNOW
    elif layer == 2:
        if up < .52 and z > 1 + 6*n(x/26, y/26):
            slot = CLIFF
        elif z > SEA+1.8 and up > .56:
            # Seed groves on the brows, with meadow breaks along the water.
            density = .65 + 1.25*n(x/19, y/19) + .38*n(x/7, y/7)
            if groves.random() < density * min(1, (z-SEA)/10):
                u, v = groves.random(), groves.random()
                if u + v > 1:
                    u, v = 1-u, 1-v
                sites.append(p + (q-p)*u + (r-p)*v)
    faces.append((a, b, c))
    slots.append(slot)


def massif(keys, layer):
    radius, apron, rear, step, front_rows, back_rows = (
        (412, 66, 35, 1.82, 23, 9),
        (363, 37, 28, 2.35, 12, 6),
        (311, 25, 22, 1.85, 11, 8),
    )[layer]
    seed = rng.uniform(20, 900)
    angles, heights = zip(*keys)
    peak = max(heights)
    count = round(math.radians(angles[-1]-angles[0])*radius/step)
    start = len(verts)
    shear = rng.uniform(-18, 18)
    crest = []
    for i in range(count+1):
        a = angles[0] + (angles[-1]-angles[0])*(i+rng.uniform(-.18,.18))/count
        s = math.radians(a)*radius
        # Multi-scale fractures keep small teeth on the skyline between landmarks.
        relief = (peak-BED)/100
        h = float(np.interp(a, angles, heights))
        h += relief*(12*n(s/11,seed) + 7*n(s/4.8,seed) + 3*n(s/2,seed))
        crest.append((a, s, max(0, h-BED) if 0 < i < count else 0))
    scale = (peak-BED) / max(h for _, _, h in crest)
    rows = front_rows + back_rows + 1
    for i, (a, s, h) in enumerate(crest):
        drift = (1., .6, .3)[layer] * (shear + 21*n(s/52,seed+14))
        height = h*scale
        if layer == 0 and 80 < a < 94:
            saddle = 12 + 1.8*n(s/9,seed) + .85*n(s/4,seed)
            height += (saddle-BED-height)*min(1, (a-80)/5, (94-a)/4)
        for j in range(-front_rows, back_rows+1):
            t = (j + rng.uniform(-.14,.14) if j not in (-front_rows,0,back_rows) else j)
            t /= front_rows if j < 0 else back_rows
            d = abs(t)
            # Fan the ribs sideways from the summits. Sample the crest's radial
            # displacement after the bend so adjacent rows remain nested.
            along = s + drift*d*(1 if t < 0 else .38) + .17*n(s, j)
            theta = along / radius
            spine = radius + (11, 8, 6)[layer]*math.tanh(2*n(along/54, seed))
            r = spine + t*(apron if t < 0 else rear)
            # Warp drainage along the fall line. Broad buttresses split into
            # finer flutes, fading into long scree fans at the foot of each wall.
            w = s + 8*n(s/32 + seed, d*1.9)
            ribs = .32 - abs(n(w/20, seed + d*1.7))
            flutes = .28 - abs(n(w/8, seed + d*3.8))
            crags = n(s/4, seed+d*10)
            erosion = (.57*ribs + .25*flutes + .09*crags + .25*n(s/43,seed+d*2))
            slope = (1-d)**(1.32 if layer == 0 else 1.08)
            z = BED + height*slope*(1 + erosion*min(1, d*5))
            verts.append(Vector((math.cos(theta)*r, math.sin(theta)*r, z)))
        if not i:
            continue
        for j in range(rows-1):
            p = start + (i-1)*rows + j
            q = p+rows
            if (verts[p]-verts[q+1]).length_squared < (verts[q]-verts[p+1]).length_squared:
                triangle(p, p+1, q+1, layer)
                triangle(p, q+1, q, layer)
            else:
                triangle(p, p+1, q, layer)
                triangle(q, p+1, q+1, layer)


def fir(p):
    height = rng.uniform(2.3, 5.6)
    width = height*rng.uniform(.145, .224)
    yaw = rng.random()*math.tau
    lean = rng.uniform(-.045,.045)
    # Two overlapping whorls. Sink the lower skirt into the sampled triangle.
    for base, tip, reach in ((-.15, .64, 1.), (.27, 1., .72)):
        root = len(verts)
        verts.append(p + Vector((lean*tip*height, 0, tip*height)))
        for i in range(4):
            angle = yaw + i*math.pi/2 + base
            r = width*reach*rng.uniform(.9,1.1)
            verts.append(p + Vector((r*math.cos(angle), r*math.sin(angle),
                                     height*(base+rng.uniform(-.04,.04)))))
            faces.append((root, root+i+1, root+(i+1)%4+1))
            slots.append(PINE)


def build():
    for layer, ranges in enumerate((BACK, SPURS, FRONT)):
        for keys in ranges:
            massif(keys, layer)
    rng.shuffle(sites)
    occupied = set()
    for p in sites:
        cell = (math.floor(p.x/1.8), math.floor(p.y/1.8))
        if cell in occupied:
            continue
        occupied.add(cell)
        fir(p)
        if len(occupied) >= 4800:
            break
    print("Firs", len(occupied), "triangles", len(faces), flush=True)
    mesh = bpy.data.meshes.new(NAME)
    mesh.from_pydata(verts, [], faces)
    obj = bpy.data.objects.new(NAME, mesh)
    bpy.context.collection.objects.link(obj)
    bpy.context.view_layer.objects.active = obj
    obj.select_set(True)
    for name, rgb in SLOTS.items():
        mat = bpy.data.materials.new(name)
        mat.diffuse_color = (*rgb, 1)
        mat.roughness = .94
        mesh.materials.append(mat)
    mesh.polygons.foreach_set('material_index', np.array(slots, dtype=np.int32))
    mesh.update()
    assert not mesh.validate()
    assert min(f.area for f in mesh.polygons) > 1e-6
    bpy.ops.object.mode_set(mode='EDIT')
    bpy.ops.mesh.select_all(action='SELECT')
    bpy.ops.uv.smart_project(angle_limit=math.radians(68), island_margin=.00008)
    bpy.ops.object.mode_set(mode='OBJECT')
    print("UV complete", flush=True)
    return obj


def check_glb():
    raw = OUT.read_bytes()
    magic, version, length, size, kind = struct.unpack_from('<4sIII4s', raw)
    assert (magic, version, length, kind) == (b'glTF', 2, len(raw), b'JSON')
    info = json.loads(raw[20:20+size])
    node, = info['nodes']
    assert node['name'] == NAME and not {'matrix','scale','rotation','translation'}.intersection(node)
    mesh, = info['meshes']
    positions = []
    counts = {}
    for part in mesh['primitives']:
        attrs = part['attributes']
        assert {'NORMAL', 'TEXCOORD_0', 'POSITION'} <= attrs.keys()
        name = info['materials'][part['material']]['name']
        counts[name] = info['accessors'][part['indices']]['count']//3
        acc = info['accessors'][attrs['POSITION']]
        view = info['bufferViews'][acc['bufferView']]
        offset = size + 28 + view.get('byteOffset',0) + acc.get('byteOffset',0)
        assert acc['componentType'] == 5126 and view.get('byteStride',12) == 12
        positions.append(np.frombuffer(raw,'<f4',acc['count']*3,offset).reshape(-1,3))
    assert set(counts) == set(SLOTS) and sum(counts.values()) == len(faces)
    x, z, neg_y = np.concatenate(positions).T
    y = -neg_y
    radius = np.hypot(x,y)
    a = np.degrees(np.arctan2(y,x))
    print("Triangles by exported section", counts)
    print("Bounds (m)", [(round(float(v.min()),2),round(float(v.max()),2)) for v in (x,y,z,radius)])
    saddle = z[abs(a-85)<=1].max()
    print("Tree sector, saddle, boss sector", z[abs(a-90)<=30].max(),
          saddle, z[abs(a)<=30].max(), "bytes", len(raw))
    assert 280 <= radius.min() and radius.max() <= 460
    assert 104.9 <= z.max() <= 105 and z.min() == BED
    assert z[abs(a-90)<=30].max() <= 45 and z[abs(a)<=30].max() <= 32
    assert 10 < saddle < 14 and not np.any(abs(a) < 7)


if __name__ == '__main__':
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.context.scene.unit_settings.system = 'METRIC'
    obj = build()
    bpy.ops.export_scene.gltf(filepath=str(OUT), export_format='GLB', use_selection=True,
                              export_yup=True, export_normals=True, export_texcoords=True)
    check_glb()
