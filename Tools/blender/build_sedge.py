"""Blender MCP or headless. Export a field of curved sedge with oat panicles."""
import bpy
from math import sin, cos, tau
from pathlib import Path
from random import Random
from mathutils import Vector


def build(root):
    rng = Random(928)
    rand = rng.uniform
    verts, faces, indices = [], [], []

    def ribbon(base, axis, height, lean, width, slot, steps):
        start = len(verts)
        perp = Vector((-axis.y, axis.x, 0))
        for k in range(steps+1):
            t = k/steps
            p = base + axis*(t*t*lean) + Vector((.09*t*t, .03*t, height*(t-.18*t*t)))
            half = width*(1-t**1.45)*.5
            verts.append(p-perp*half)
            if k < steps:
                verts.append(p+perp*half)
                a = start+2*k
                faces.append((a,a+1,a+3,a+2) if k+1<steps else (a,a+1,a+2))
                indices.append(slot)
        return p

    for _ in range(31):
        angle, r = rand(0,tau), rng.random()**.57
        root_pos = Vector((cos(angle)*r,sin(angle)*r,0))
        height = rand(.35,.72)*(1-.42*r*r)
        for i in range(9):
            a = i*2.4 + rand(-.3,.3)
            axis = Vector((cos(a), sin(a),0))
            ribbon(root_pos+axis*rand(.0,.09),axis,height*rand(.54,1.18),rand(.05,.33),
                   rand(.016,.034),0 if i%4 else 1,3)
        if rng.random() < .33:
            axis = Vector((cos(angle),sin(angle),0))
            tip = ribbon(root_pos,axis,height+.27,.09,.014,1,3)
            for i in range(7):
                a = 2.4*i
                ribbon(tip+Vector((.008*i,0,.012*i)),Vector((cos(a),sin(a),0)),
                       .10-.007*i,.028,.024,2,1)

    mesh=bpy.data.meshes.new('Sedge')
    mesh.from_pydata(verts,[],faces)
    for name,c in [('MeadowGrass',(.11,.19,.05)),('GrassBlade',(.28,.3,.06)),('GoldenFlowers',(.85,.64,.32))]:
        mat=bpy.data.materials.get('M_'+name) or bpy.data.materials.new('M_'+name)
        mat.diffuse_color=(*c,1)
        mesh.materials.append(mat)
    for poly,idx in zip(mesh.polygons,indices):
        poly.material_index=idx
        poly.use_smooth=True
    obj=bpy.data.objects.new('SM_Sedge',mesh)
    bpy.context.collection.objects.link(obj)
    active=bpy.context.view_layer.objects.active
    selected=list(bpy.context.selected_objects)
    try:
        bpy.ops.object.select_all(action='DESELECT')
        bpy.context.view_layer.objects.active=obj
        obj.select_set(True)
        bpy.ops.object.mode_set(mode='EDIT')
        bpy.ops.mesh.select_all(action='SELECT')
        bpy.ops.uv.smart_project(island_margin=.002)
        bpy.ops.object.mode_set(mode='OBJECT')
        mesh.calc_loop_triangles()
        print('Sedge',tuple(obj.dimensions),len(mesh.loop_triangles))
        bpy.ops.export_scene.gltf(filepath=str(root/'AssetsStaging/Meshes/SM_Sedge.glb'),
                                  use_selection=True,export_format='GLB',export_yup=True)
    finally:
        if obj.mode!='OBJECT':
            bpy.ops.object.mode_set(mode='OBJECT')
        bpy.data.objects.remove(obj,do_unlink=True)
        bpy.data.meshes.remove(mesh)
        bpy.context.view_layer.objects.active=active
        for old in selected:
            old.select_set(True)


if __name__ == '__main__':
    build(Path(__file__).resolve().parents[2])
