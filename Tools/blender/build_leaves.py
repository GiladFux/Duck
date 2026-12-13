"""One autumn crown's airborne leaves. UV0 stores leaf phase and starting height."""
from pathlib import Path
from math import sin, cos, tau
from random import Random
import bpy
from mathutils import Euler, Vector


def build():
    rng=Random(116)
    vertices,faces,params=[],[],[]
    for i in range(36):
        angle=rng.random()*tau
        radius=rng.uniform(1.35,4.15)
        phase=rng.random()
        height=.28+phase*5.4
        center=Vector((radius*cos(angle),radius*sin(angle),height))
        orientation=Euler((rng.uniform(-1.1,1.1),rng.uniform(-1.2,1.2),angle)).to_matrix()
        length=rng.uniform(.075,.146)
        k=len(vertices)
        # Folded five-lobed leaves, sharing phase across every face of a blade.
        vertices.append(center)
        for j in range(10):
            a=tau*j/10
            reach=(1.-.24*(1.-cos(a))) * (1. if j%2==0 else .48)
            vertices.append(center+orientation @ Vector((length*reach*cos(a),length*reach*sin(a),.027*reach)))
            faces.append((k,k+1+j,k+1+(j+1)%10))
            params.append((phase,1-height/6))
    m=bpy.data.meshes.new('LeafDrift')
    m.from_pydata(vertices,[],faces)
    uv=m.uv_layers.new()
    for p,data in zip(m.polygons,params):
        for j in p.loop_indices:
            uv.data[j].uv=data
    m.materials.append(bpy.data.materials.get('M_LeafDrift') or bpy.data.materials.new('M_LeafDrift'))
    obj=bpy.data.objects.new('SM_LeafDrift',m)
    bpy.context.collection.objects.link(obj)
    selected=list(bpy.context.selected_objects)
    try:
        bpy.ops.object.select_all(action='DESELECT')
        obj.select_set(True)
        target=Path(__file__).resolve().parents[2]/'AssetsStaging/Meshes/SM_LeafDrift.glb'
        bpy.ops.export_scene.gltf(filepath=str(target),use_selection=True,export_format='GLB',export_yup=True)
    finally:
        bpy.data.objects.remove(obj,do_unlink=True)
        bpy.data.meshes.remove(m)
        for item in selected:
            item.select_set(True)


if __name__=='__main__':
    build()
