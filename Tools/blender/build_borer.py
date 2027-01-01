"""Rift Borer. Run with Blender -b --factory-startup --python Tools/blender/build_borer.py.
Meters, +X forward, +Y left. Import with Tools/unreal/import_sanctum.py import_mesh.
"""
import math
from pathlib import Path
import bpy
import bmesh
from mathutils import Vector

OUT = Path(__file__).resolve().parents[2] / "AssetsStaging/Meshes"
OUT.mkdir(parents=True, exist_ok=True)
bpy.ops.wm.read_factory_settings(use_empty=True)


def material(name, rgb, emission=0):
    mat = bpy.data.materials.new("M_" + name)
    mat.use_nodes = True
    shader = mat.node_tree.nodes.get("Principled BSDF").inputs
    shader["Base Color"].default_value = (*rgb, 1)
    shader["Roughness"].default_value = .4
    if emission:
        shader["Emission Color"].default_value = (*rgb, 1)
        shader["Emission Strength"].default_value = emission
    return mat


dark = material("SwarmerObsidian", (.045, .04, .055))
blue = material("TenguFeather", (.07, .08, .15))
brass = material("TenguBronze", (.42, .30, .16))
bone = material("SwarmerBone", (.78, .71, .58))
fire = material("ForgeEmber", (1, .095, .008), 2.4)
eye = material("WraithEmber", (1, .46, .06), 4.8)
verts, faces, slots = [], [], []


def carve(rows, palette, sides=5, axis=(0, 1, 0)):
    """Sweep polygon rings along the spine. Rows give center and two radii in cm."""
    pts = [Vector(row[:3]) for row in rows]
    base = len(verts)
    for i, (center, row) in enumerate(zip(pts, rows)):
        tangent = (pts[min(i+1, len(rows)-1)] - pts[max(0, i-1)]).normalized()
        up = tangent.cross(Vector(axis)).normalized()
        across = up.cross(tangent)
        for j in range(sides):
            a = math.tau * j / sides
            verts.append((center + row[3]*math.sin(a)*across + row[4]*math.cos(a)*up) * .01)
        if i:
            start = base + (i-1)*sides
            for j in range(sides):
                u, v = start+j, start+(j+1)%sides
                faces.append((u, v, v+sides, u+sides))
                slots.append(palette[i-1])
    end = len(verts) - sides
    faces.extend((tuple(range(base, base+sides)), tuple(range(end, end+sides))))
    slots.extend((palette[0], palette[-1]))


def export(name, origin=(0, 0, 0)):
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
    print(name, len(mesh.polygons), tuple(obj.dimensions), [m.name for m in mats])
    bpy.ops.export_scene.gltf(filepath=str(OUT / (name+".glb")), use_selection=True,
                              export_format="GLB", export_yup=True)
    obj.location = pivot
    verts.clear()
    faces.clear()
    slots.clear()


# Telescoping basalt plates with a furnace visible at the beveled joints.
carve([(-94,0,70,9,8),(-70,0,73,43,39),(-30,0,75,51,46),
       (16,0,72,45,42),(54,0,66,32,29),(71,0,65,21,19)],
      [dark, dark, dark, dark, dark], 8)
for x, z, w in [(-89,75,45),(-64,79,55),(-37,80,60)]:
    carve([(x,0,z, w*.67,w*.64),(x+6,0,z,w,w*.84),(x+10,0,z,w,w*.84),
           (x+30,0,z,w*.89,w*.74),(x+33,0,z,w*.84,w*.70)],
          [fire, brass, blue, dark], 8)

# Helm and upturned plough horn.
carve([(-10,0,80,57,49),(3,0,80,61,52),(16,0,80,60,51),
       (53,0,78,40,27),(73,0,74,9,8)], [fire, brass, blue, dark], 8)
carve([(33,0,89,19,12),(61,0,91,13,15),(82,0,109,10,10),
       (86,0,119,9,9),(87,0,146,1,1)], [brass, dark, fire, bone], 6)
for s in (-1, 1):
    # Slanted eyes and scythe mandibles
    carve([(72,5*s,67,2,2),(69,15*s,69,7,6),(55,35*s,77,2,2)],
          [eye, eye], 5, (1,0,0))
    carve([(43,26*s,56,10,11),(67,29*s,48,12,9),
           (84,20*s,47,7,6),(88,8*s,56,1,1)], [brass,bone,bone], 5, (0,0,1))
    # Heavy splayed legs, with a hooked heel and tapered bone toes.
    for x, dx in [(-50,-27),(-12,6)]:
        k = x+dx
        carve([(x,26*s,62,12,14),(k,65*s,63,15,15),
               (k,73*s,54,14,13),(k,74*s,49,13,12),
               (k-2,71*s,14,7,7)], [dark,brass,fire,blue], 5, (1,0,0))
        carve([(k-2,71*s,22,8,9),(k,71*s,9,11,9),
               (k+15,74*s,3,2,2)], [dark,bone], 4)
    carve([(8,33*s,110,13,10),(-8,43*s,126,9,8),
           (-33,52*s,142,1,1)], [brass, dark])
# Ground the body exactly.
floor = min(v.z for v in verts)
for v in verts:
    v.z -= floor
export("SM_EnemyBorer")

for side, s in (("L",1), ("R",-1)):
    # Shoulder cuff and three flame-banded teeth on a broad spade.
    carve([(23,39*s,72,15,16),(39,61*s,76,23,24),(44,66*s,76,24,25),
           (51,69*s,74,22,22),(64,71*s,66,15,15)],
          [dark,brass,blue,fire], 6)
    carve([(49,70*s,70,17,17),(63,71*s,69,24,23),(82,70*s,57,28,19),
           (86,69*s,51,27,17),(89,68*s,43,23,12)], [brass,blue,fire,dark], 6)
    for j in (-1,0,1):
        y = (68+16*j)*s
        x = 92-abs(j)*6
        carve([(x-9,y,56,8,11),(x,y,44,10,11),(x+8,y,26,7,7),
               (x+7,y,6+abs(j)*6,1,1)], [brass,bone,bone], 5)
    export("SM_Borer_Claw"+side, (30,s*46,72))

# Curled up: overlapping plates around a ball, with its claws and horn tucked in as spikes.
# It rolls around its middle, 50 cm above the ground.
def band(half, radius, width, palette):
    """One armour plate that goes all the way around, across the way it rolls"""
    base = len(verts)
    sides = 14
    rows = [(half-width, radius*.90), (half-width*.8, radius), (half+width*.55, radius*.985), (half+width, radius*.86)]
    for y, r in rows:
        for j in range(sides):
            a = math.tau * j / sides
            bump = 1.05 if j % 2 else .96
            verts.append(Vector((r*bump*math.cos(a), y, 50 + r*bump*math.sin(a))) * .01)
    for i in range(len(rows)-1):
        for j in range(sides):
            u, v = base+i*sides+j, base+i*sides+(j+1) % sides
            faces.append((u, v, v+sides, u+sides))
            slots.append(palette[i])
    faces.extend((tuple(range(base, base+sides)), tuple(range(base+3*sides, base+4*sides))))
    slots.extend((palette[0], palette[-1]))


for y, width in ((0, 12), (-22, 11), (22, 11), (-40, 8), (40, 8)):
    band(y, math.sqrt(max(0, 53**2 - y*y)), width, [brass, blue if y else dark, dark])
# The furnace between the plates
for y in (-11, 11, -32, 32):
    band(y, math.sqrt(53**2 - y*y)*.955, 4, [fire, fire, fire])
for s in (-1, 1):
    carve([(0,44*s,50,20,20),(0,52*s,50,15,15),(0,58*s,50,4,4)], [brass, fire], 8, (0,0,1))
for i in range(7):
    a = math.tau * i / 7
    for y in ((0,) if i % 2 else (-20, 20)):
        r = math.sqrt(53**2 - y*y)
        c, n = math.cos(a), math.sin(a)
        carve([(c*(r-6),y,50+n*(r-6),8,8),(c*(r+4),y*1.05,50+n*(r+4),6,6),(c*(r+15),y*1.15,50+n*(r+15),.6,.6)], [brass,bone], 5)
export("SM_Borer_Ball")
