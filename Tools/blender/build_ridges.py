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


def smooth_abs(v, eps=0.045):
    return math.sqrt(v * v + eps)


def smoothstep(edge0, edge1, x):
    t = max(0.0, min(1.0, (x - edge0) / (edge1 - edge0)))
    return t * t * (3.0 - 2.0 * t)


def pchip_eval(xs, ys, x):
    """Monotone cubic Hermite (Fritsch-Carlson) interpolation: smooth C1 alpine profiles without overshoot."""
    k = len(xs)
    if x <= xs[0]:
        return float(ys[0])
    if x >= xs[-1]:
        return float(ys[-1])
    # Compute secant slopes
    h = [xs[i + 1] - xs[i] for i in range(k - 1)]
    d = [(ys[i + 1] - ys[i]) / max(1e-6, h[i]) for i in range(k - 1)]
    m = [0.0] * k
    m[0] = d[0]
    m[-1] = d[-1]
    for i in range(1, k - 1):
        if d[i - 1] * d[i] > 0.0:
            w1 = 2.0 * h[i] + h[i - 1]
            w2 = h[i] + 2.0 * h[i - 1]
            m[i] = (w1 + w2) / (w1 / d[i - 1] + w2 / d[i])
        else:
            m[i] = 0.0
    # Locate segment
    idx = 0
    for i in range(k - 1):
        if xs[i] <= x <= xs[i + 1]:
            idx = i
            break
    t = (x - xs[idx]) / max(1e-6, h[idx])
    t2 = t * t
    t3 = t2 * t
    h00 = 2.0 * t3 - 3.0 * t2 + 1.0
    h10 = t3 - 2.0 * t2 + t
    h01 = -2.0 * t3 + 3.0 * t2
    h11 = t3 - t2
    return float(h00 * ys[idx] + h10 * h[idx] * m[idx] + h01 * ys[idx + 1] + h11 * h[idx] * m[idx + 1])


def triangle(a, b, c, layer):
    p, q, r = verts[a], verts[b], verts[c]
    center = (p + q + r) / 3
    up = (q-p).cross(r-p).normalized().z
    assert up > 0, "Fold in slope"
    x, y, z = center
    slot = (FAR, NEAR, NEAR)[layer]
    if layer == 0:
        # Soft snow caps winding down sheltered alpine couloirs, leaving steeper ribs slate-blue.
        frost = z + 11.0 * n(x / 16.0, y / 16.0) + 4.5 * n(x / 7.0, y / 7.0)
        if frost > 64.0 and up > .38 - (frost - 64.0) * .010:
            slot = SNOW
    elif layer == 1:
        # Mid-distance spurs blend misty near/far slate with weathered cliff crags on steep faces.
        crag_noise = 7.0 * n(x / 20.0, y / 20.0)
        if up < .56 and z > 12.0 + crag_noise:
            slot = CLIFF
        elif z > 24.0 + crag_noise:
            slot = FAR
        else:
            slot = NEAR
    elif layer == 2:
        if up < .48 and z > 3.0 + 6.0 * n(x / 26.0, y / 26.0):
            slot = CLIFF
        elif z > SEA + 1.8 and up > .56:
            # Seed conifer groves on the brows, with meadow breaks along the water.
            density = .62 + 1.20 * n(x / 19.0, y / 19.0) + .34 * n(x / 7.5, y / 7.5)
            if groves.random() < density * min(1.0, (z - SEA) / 10.0):
                u, v = groves.random(), groves.random()
                if u + v > 1:
                    u, v = 1 - u, 1 - v
                sites.append(p + (q - p) * u + (r - p) * v)
    faces.append((a, b, c))
    slots.append(slot)


def massif(keys, layer):
    # Higher silhouette and slope resolution for painterly, weathered alpine ridges.
    radius, apron, rear, step, front_rows, back_rows = (
        (412, 66, 35, 1.48, 28, 10),
        (363, 39, 28, 1.80, 16, 7),
        (311, 26, 22, 1.48, 14, 8),
    )[layer]
    seed = rng.uniform(20, 900)
    angles, heights = zip(*keys)
    peak = max(heights)
    count = round(math.radians(angles[-1] - angles[0]) * radius / step)
    start = len(verts)
    shear = rng.uniform(-16, 16)
    crest = []
    for i in range(count + 1):
        jitter = rng.uniform(-.08, .08) if 0 < i < count else 0.0
        a = angles[0] + (angles[-1] - angles[0]) * (i + jitter) / count
        s = math.radians(a) * radius
        # Broad sweeping alpine undulations + soft organic secondary ridges (no sawtooth spikes).
        relief = (peak - BED) / 100.0
        base_h = pchip_eval(angles, heights, a)
        # Taper relief modulation near the underwater massif ends for seamless shoreline transitions.
        end_fade = smoothstep(0.0, 0.08, i / count) * smoothstep(0.0, 0.08, 1.0 - i / count)
        h = base_h + end_fade * relief * (
            8.0 * n(s / 19.0, seed)
            + 3.6 * n(s / 9.2, seed + 3.7)
            + 1.1 * n(s / 4.2, seed + 8.1)
        )
        crest.append((a, s, max(0.0, h - BED) if 0 < i < count else 0.0))
    max_crest = max(h for _, _, h in crest)
    scale = (peak - BED) / max(1e-5, max_crest)
    rows = front_rows + back_rows + 1
    for i, (a, s, h) in enumerate(crest):
        drift = (1., .62, .32)[layer] * (shear + 19.0 * n(s / 56.0, seed + 14.0))
        height = h * scale
        if layer == 0 and 80 < a < 94:
            saddle = 12.0 + 1.4 * n(s / 11.0, seed) + .55 * n(s / 5.0, seed)
            height += (saddle - BED - height) * min(1.0, (a - 80.0) / 5.0, (94.0 - a) / 4.0)
        for j in range(-front_rows, back_rows + 1):
            t = (j + rng.uniform(-.07, .07) if j not in (-front_rows, 0, back_rows) else float(j))
            t /= front_rows if j < 0 else back_rows
            d = abs(t)
            # Fan weathered ribs gently down the slopes; keep rows nested so no slopes fold.
            along = s + drift * d * (1.0 if t < 0 else .38) + .12 * n(s * .5, j)
            theta = along / radius
            spine = radius + (11, 8, 6)[layer] * math.tanh(1.8 * n(along / 58.0, seed))
            r = spine + t * (apron if t < 0 else rear)
            # Rounded glacial buttresses, soft weathered strata/terraces, and long scree aprons.
            w = s + 7.5 * n(s / 36.0 + seed, d * 1.6)
            ribs = .34 - smooth_abs(n(w / 24.0, seed + d * 1.45), 0.05)
            flutes = .26 - smooth_abs(n(w / 11.5, seed + d * 2.9), 0.06)
            broad = n(s / 48.0, seed + d * 1.8)
            strata = 0.032 * math.sin(d * 17.0 + 2.2 * n(s / 30.0, seed + 5.3)) * smoothstep(0.12, 0.45, d) * smoothstep(0.95, 0.55, d)
            erosion = .48 * ribs + .18 * flutes + .22 * broad + strata
            # Soft rounded crest shoulder melting into a concave alpine scree curve.
            crest_round = 1.0 - 0.028 * (1.0 - smoothstep(0.0, 0.14, d)) * (1.0 if d > 0 else 0.0)
            power = (1.38, 1.20, 1.14)[layer]
            slope = ((1.0 - d) ** power) * crest_round
            factor = slope * (1.0 + erosion * smoothstep(0.0, 0.24, d))
            # Never overshoot summit height or dip below sea bed.
            factor = max(0.0, min(1.0, factor))
            z = BED + height * factor
            verts.append(Vector((math.cos(theta) * r, math.sin(theta) * r, z)))
        if not i:
            continue
        for j in range(rows - 1):
            p = start + (i - 1) * rows + j
            q = p + rows
            if (verts[p] - verts[q + 1]).length_squared < (verts[q] - verts[p + 1]).length_squared:
                triangle(p, p + 1, q + 1, layer)
                triangle(p, q + 1, q, layer)
            else:
                triangle(p, p + 1, q, layer)
                triangle(q, p + 1, q + 1, layer)


def fir(p):
    # Fuller, 5-sided painterly alpine conifers instead of sharp 4-sided spikes.
    height = rng.uniform(2.1, 4.9)
    width = height * rng.uniform(.20, .30)
    yaw = rng.random() * math.tau
    lean = rng.uniform(-.04, .04)
    sides = 5
    # Two staggered overlapping bough whorls; sink lower skirt into the terrain face.
    for base, tip, reach, twist in ((-.15, .66, 1.0, 0.0), (.28, 1.0, .74, math.pi / sides)):
        root = len(verts)
        verts.append(p + Vector((lean * tip * height, 0, tip * height)))
        for i in range(sides):
            angle = yaw + twist + i * (math.tau / sides)
            r = width * reach * rng.uniform(.88, 1.12)
            verts.append(p + Vector((r * math.cos(angle), r * math.sin(angle),
                                     height * (base + rng.uniform(-.035, .035)))))
            faces.append((root, root + i + 1, root + (i + 1) % sides + 1))
            slots.append(PINE)


def assign_smooth_uvs(mesh):
    """Fast cylindrical-planar UV projection: continuous tangents and zero seam tearing."""
    uv_layer = mesh.uv_layers.new(name='UVMap')
    uv_data = uv_layer.data
    v_coords = np.empty(len(mesh.vertices) * 3, dtype=np.float32)
    mesh.vertices.foreach_get('co', v_coords)
    v_coords = v_coords.reshape(-1, 3)
    loop_verts = np.empty(len(mesh.loops), dtype=np.int32)
    mesh.loops.foreach_get('vertex_index', loop_verts)
    pts = v_coords[loop_verts]
    theta = np.arctan2(pts[:, 1], pts[:, 0])
    u = ((theta + math.pi) / math.tau) * 8.0
    v = (pts[:, 2] - BED) / 120.0
    uvs = np.empty(len(mesh.loops) * 2, dtype=np.float32)
    uvs[0::2] = u
    uvs[1::2] = v
    uv_data.foreach_set('uv', uvs)


def build():
    for layer, ranges in enumerate((BACK, SPURS, FRONT)):
        for keys in ranges:
            massif(keys, layer)
    rng.shuffle(sites)
    occupied = set()
    for p in sites:
        cell = (math.floor(p.x / 1.9), math.floor(p.y / 1.9))
        if cell in occupied:
            continue
        occupied.add(cell)
        fir(p)
        if len(occupied) >= 4400:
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
    # Smooth-shade all ridge and conifer polygons so lighting sweeps softly across slopes.
    mesh.polygons.foreach_set('use_smooth', np.ones(len(faces), dtype=bool))
    mesh.update()
    assert not mesh.validate()
    assert min(f.area for f in mesh.polygons) > 1e-6
    # Area+angle weighted normals give crisp yet painterly shading along alpine contours.
    wn = obj.modifiers.new(name='WeightedNormal', type='WEIGHTED_NORMAL')
    wn.mode = 'FACE_AREA_WITH_ANGLE'
    wn.weight = 50
    wn.keep_sharp = False
    bpy.ops.object.modifier_apply(modifier=wn.name)
    assign_smooth_uvs(mesh)
    mesh.update()
    print("Normals & UV complete", flush=True)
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
