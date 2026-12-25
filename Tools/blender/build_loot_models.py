"""Blender --background --factory-startup --python build_loot_models.py
Render the inventory silhouette from the same mesh exported for the world.
"""
from pathlib import Path
import json
import sys
from math import sin, cos, tau, pi
import bmesh
import bpy
from mathutils import Vector, Matrix

HERE = Path(__file__).resolve().parent
STAGE = HERE.parents[1] / 'AssetsStaging'
sys.path.insert(0, str(HERE))
sys.dont_write_bytecode = True
import loot_items, loot_trinkets, loot_curios, loot_keepsakes, loot_heirlooms, loot_treasures, loot_trio, loot_sacrifices, loot_provisions

bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene
scene.render.engine = 'CYCLES'
scene.cycles.samples = 32
scene.cycles.use_denoising = False
scene.cycles.max_bounces = 1
scene.render.resolution_x = scene.render.resolution_y = 256
scene.render.resolution_percentage = 100
scene.render.image_settings.file_format = 'PNG'
scene.render.image_settings.color_mode = 'RGBA'
scene.render.film_transparent = True
scene.view_settings.view_transform = 'Standard'
scene.world = bpy.data.worlds.new('Studio')
scene.world.color = (.55,.60,.76)
bpy.ops.object.camera_add()
camera = scene.camera = bpy.context.object
camera.data.type = 'ORTHO'
camera.data.clip_start = .01
for position, power, diameter in [((1.6,-1.2,2),34,2), ((-1,1,1),18,1.5)]:
    bpy.ops.object.light_add(type='AREA', location=position)
    light = bpy.context.object
    light.rotation_euler = (-Vector(position)).to_track_quat('-Z','Y').to_euler()
    light.data.energy = power
    light.data.size = diameter

palette = {}
for key, value in json.loads((HERE/'loot_palette.json').read_text()).items():
    m = bpy.data.materials.new('M_Loot_'+key)
    m.diffuse_color = (*[(v/255)**2.2 for v in bytes.fromhex(value)],1)
    m.roughness = .49
    m.use_nodes = True
    shader = m.node_tree.nodes.get('Principled BSDF')
    shader.inputs['Base Color'].default_value = m.diffuse_color
    shader.inputs['Roughness'].default_value = .52
    shader.inputs['Emission Color'].default_value = m.diffuse_color
    shader.inputs['Emission Strength'].default_value = .28
    palette[key] = m

parts = {}
def start(name):
    global current
    assert name not in parts
    current = parts[name] = []

def geometry(color, verts, faces, bevel=0):
    mesh = bpy.data.meshes.new(color)
    mesh.from_pydata(verts,[],faces)
    mesh.materials.append(palette[color])
    bm = bmesh.new()
    bm.from_mesh(mesh)
    bmesh.ops.remove_doubles(bm, verts=list(bm.verts), dist=.0001)
    bmesh.ops.recalc_face_normals(bm,faces=list(bm.faces))
    if bevel:
        bmesh.ops.bevel(bm,geom=list(bm.edges),offset=bevel,segments=1,clamp_overlap=True)
    bm.to_mesh(mesh)
    bm.free()
    obj = bpy.data.objects.new(color,mesh)
    scene.collection.objects.link(obj)
    current.append(obj)

def loft(color, rings, bevel=0, loop=False):
    n = len(rings[0])
    faces = [] if loop else [tuple(range(n)),tuple(range(n*(len(rings)-1), n*len(rings)))]
    for i in range(len(rings) if loop else len(rings)-1):
        a,b = i*n,(i+1)%len(rings)*n
        for j in range(n):
            k=(j+1)%n
            faces.append((a+j,a+k,b+k,b+j))
    geometry(color,[p for ring in rings for p in ring],faces,bevel)

def lathe(color, sections, x=0,y=0,n=10):
    loft(color,[[(x+r*cos(tau*i/n),y+r*sin(tau*i/n),z) for i in range(n)] for z,r in sections])

def plate(color, points, depth, y=0, bevel=0):
    loft(color,[[(x,dy,z) for x,z in points] for dy in (y-depth/2,y+depth/2)],bevel)

def box(color, center, size):
    x,y,z=center
    w,d,h=(a/2 for a in size)
    plate(color,[(x-w,z-h),(x+w,z-h),(x+w,z+h),(x-w,z+h)],2*d,y)

def rod(color, a,b,radius,n=6):
    axis=(Vector(b)-Vector(a)).normalized()
    u=axis.orthogonal().normalized()
    v=axis.cross(u)
    loft(color,[[Vector(p)+radius*(u*cos(tau*i/n)+v*sin(tau*i/n)) for i in range(n)] for p in (a,b)])

def ring(color, center, radius,tube,vertical=True):
    def point(t,s):
        r=radius+tube*cos(s)
        x,y,z=r*cos(t),r*sin(t),tube*sin(s)
        return Vector(center)+Vector((x,z,y) if vertical else (x,y,z))
    loft(color,[[point(tau*i/12,tau*j/4) for j in range(4)] for i in range(12)],loop=True)

def gem(color,center,radii):
    bm=bmesh.new()
    bmesh.ops.create_icosphere(bm,subdivisions=1,radius=1)
    bm.verts.index_update()
    geometry(color,[Vector(center)+Vector(radii)*v.co for v in bm.verts],
             [[v.index for v in face.verts] for face in bm.faces])
    bm.free()

from types import SimpleNamespace
api=SimpleNamespace(**{key:globals()[key] for key in ('start','lathe','plate','box','rod','ring','gem','loft')})
modules = (loot_items,loot_trinkets,loot_curios,loot_keepsakes,loot_heirlooms,loot_treasures,loot_trio,loot_sacrifices,loot_provisions)
expected = 55
for option, subset, count in [('--keepsakes', loot_keepsakes, 4), ('--heirlooms', loot_heirlooms, 5),
                              ('--treasures', loot_treasures, 9), ('--trio', loot_trio, 3),
                              ('--sacrifices', loot_sacrifices, 4), ('--provisions', loot_provisions, 6)]:
    if option in sys.argv:
        modules, expected = (subset,), count
        break
for module in modules:
    module.build(api)
assert len(parts) == expected
for group in parts.values():
    for obj in group:
        obj.hide_render=True
# --only=FoxMask,HoneyKey rebuilds just those models.
for argument in sys.argv:
    if argument.startswith('--only='):
        parts = {name: parts[name] for name in argument.removeprefix('--only=').split(',')}

for name, group in parts.items():
    bpy.ops.object.select_all(action='DESELECT')
    for obj in group:
        obj.select_set(True)
    obj=bpy.context.view_layer.objects.active=group[0]
    bpy.ops.object.join()
    obj.name=obj.data.name='SM_Loot_'+name
    obj.hide_render=False
    mesh=obj.data
    mesh.transform(Matrix.Rotation(pi/2,4,'Z'))
    lo,hi=[Vector(op(v.co[i] for v in mesh.vertices) for i in range(3)) for op in (min,max)]
    center=(lo+hi)*.5
    center.z=lo.z
    scale=.70/max(hi-lo)
    mesh.transform(Matrix.Scale(scale,4) @ Matrix.Translation(-center))
    mesh.update()
    bpy.ops.object.mode_set(mode='EDIT')
    bpy.ops.mesh.select_all(action='SELECT')
    bpy.ops.mesh.quads_convert_to_tris()
    bpy.ops.uv.smart_project(island_margin=.015)
    bpy.ops.object.mode_set(mode='OBJECT')
    mesh.calc_loop_triangles()
    if len(mesh.loop_triangles) > 500:
        raise ValueError(f'{name} exceeds the pickup triangle budget')
    print('LOOT',name,len(mesh.loop_triangles),flush=True)
    bpy.ops.export_scene.gltf(filepath=str(STAGE/'Meshes'/(obj.name+'.glb')),
        use_selection=True,export_format='GLB',export_yup=True,export_animations=False)
    # Slightly elevated three-quarter view, fitted to projected geometry.
    camera.rotation_euler=Vector((-1,-.32,-.23)).to_track_quat('-Z','Y').to_euler()
    basis=camera.rotation_euler.to_matrix()
    view=[basis.transposed() @ v.co for v in mesh.vertices]
    mn,mx=[Vector(op(v[i] for v in view) for i in range(3)) for op in (min,max)]
    camera.location=basis @ ((mn+mx)*.5+Vector((0,0,3)))
    camera.data.ortho_scale=max((mx-mn).xy)*1.12
    scene.render.filepath=str(STAGE/'Textures/Icons'/('T_Icon_'+name+'.png'))
    bpy.ops.render.render(write_still=True)
    obj.hide_render=True
