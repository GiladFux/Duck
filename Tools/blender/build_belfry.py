"""Belfry of the Evening Star. Blender -b --factory-startup -P Tools/blender/build_belfry.py
Use -- --preview for Cycles views in /tmp. Units are metres, front is +X.
"""
import math
import runpy
import sys
from pathlib import Path

import bmesh
import bpy
from mathutils import Vector

# Share the abbey's chiselled profiles and folded ivy without running its export.
source = Path(__file__).resolve()
abbey = runpy.run_path(str(source.with_name("build_abbey.py")))
verts, faces, slots = (abbey[k] for k in ("verts", "faces", "slots"))
loft, block, turn, path, jewel, circle, tuft, trail = (
    abbey[k] for k in ("loft", "block", "turn", "path", "jewel", "circle", "tuft", "trail"))
rng = abbey["rng"]
rng.seed(734)
u = rng.uniform
palette = dict(abbey["palette"])
del palette["M_IvyLight"]
palette.update(M_Castle=(.222,.211,.196), M_Jet=(.022,.034,.055))
stone, light, dark, bronze, moss, ivy, castle, jet = range(8)
trail.__globals__["lime"] = ivy
name = 'SM_Belfry'
target = source.parents[2] / 'AssetsStaging' / 'Meshes' / (name+'.glb')
pi, sin, cos = math.pi, math.sin, math.cos


def rotate(start, angle):
    c,s = cos(angle),sin(angle)
    verts[start:] = [(c*x-s*y,s*x+c*y,z) for x,y,z in verts[start:]]


def ledge(z, r, h, mat, bevel=.04):
    block(0,z,2*r,h,2*r,mat,bevel,.17)


def pillar(x,y,r,z,top):
    turn(x,y,[(z,1.5*r),(z+.13,1.5*r),(z+.23,r),(top-.26,r),
              (top-.19,1.21*r),(top-.05,1.62*r),(top,1.62*r)],light,8)
    turn(x,y,[(top-.31,r),(top-.29,1.16*r),(top-.235,1.16*r)],bronze)


def lancet(x,y,bottom,spring,height,width,tube,mat):
    pts = [(x,y-width,bottom)]
    for side in (-1,1):
        for i in (range(7) if side<0 else range(5,-1,-1)):
            t=i/6
            pts.append((x,y+side*width*(1-t*t),spring+height*t*(1.36-.36*t)))
    pts.append((x,y+width,bottom))
    path(pts,tube,mat,6,depth=1.36)


def panel(x,y,z,shoulder,top,w,mat):
    outline = [(-w,z),(-w,shoulder),(-w*.73,shoulder+(top-shoulder)*.57),
               (0,top),(w*.73,shoulder+(top-shoulder)*.57),(w,shoulder),(w,z)]
    loft([[(dx,y+a,b) for a,b in outline] for dx in (x-.1,x)],mat)


def corbel(x,y,z,w,h):
    loft([[(x+a,y+b,z+c) for a,b in [(-.16,-r),(.151,-r),(.151,r),(-.16,r)]]
          for r,c in [(w*.32,0),(w*.5,h*.34),(w*.5,h)]],stone)


def lower(front):
    # Offset masonry joints between the corner buttresses.
    for i in range(9):
        m = (-1)**i*.42
        for a,b in [(-1.89,m),(m,1.89)]:
            block((a+b)/2,.68+i*.394,b-a,.395,.276,
                  rng.choice([castle,castle,stone,stone,dark]),.018,.076,2.065+u(-.01,.01))
    begin = len(verts)
    if front:
        panel(2.242,0,.12,2.62,3.81,.998,jet)
        for j in range(10):
            y=(j-4.5)*.186
            h=3.773-abs(y)*.57-.546*y*y
            loft([[(x,y+w,z) for w,z in [(-.088,.17),(.088,.17),
                  (.088,h-.088*(.57*math.copysign(1,y)+1.092*y)),
                  (-.088,h+.088*(.57*math.copysign(1,y)+1.092*y))]]
                  for x in (2.229,2.305)],castle)
        for s in (-1,1):
            for z in (.63,1.32,2.21):
                block(.501*s,z,.844,.083,.062,bronze,.01,.004,2.321)
                jewel(2.35,.164*s,z+.041,.124,.109,.046,bronze)
            circle(2.377,.19*s,1.58,.093,.021,bronze,12)
            jewel(2.331,.19*s,1.69,.068,.113,.067,bronze)
        block(0,.004,2.74,.211,.83,dark,x=2.46)
        circle(2.33,0,3.09,.26,.048,bronze,16)
        jewel(2.338,0,3.09,.212,.273,.064,bronze,16,.43)
    else:
        panel(2.234,0,1,2.6,3.82,.985,jet)
        for s in (-1,1):
            lancet(2.295,s*.453,1,2.48,.536,.44,.065,stone)
            jewel(2.26,s*.453,2.06,.077,.83,.047,bronze)
        circle(2.31,0,3.171,.346,.059,light,16)
        jewel(2.31,0,3.17,.268,.268,.078,bronze,12,.49)
        block(0,.87,2.34,.185,.391,light,x=2.26)
    for s in (-1,1):
        pillar(2.337,s*1.093,.121,.221 if front else 1,2.669)
    for w,r,mat in [(.943,.059,bronze),(1.11,.133,stone),(1.27,.074,light)]:
        lancet(2.321,0,.18 if front else .96,2.61,w*1.17,w,r,mat)
    if front:
        # Bring the door forward through the projecting base courses. Fill the
        # reveal back to the wall and graduate the plank ends under the hood.
        verts[begin:] = [(x+.252,y,z) for x,y,z in verts[begin:]]
        loft([[(x,y,z) for y,z in [(-1.216,.24),(-1.216,2.62),(-.918,3.443),
                                   (0,4.044),(.918,3.443),(1.216,2.62),(1.216,.24)]]
              for x in (2.147,2.483)],stone)
    for i in range(11):
        y=(i-5)*.412
        corbel(2.267,y,4.253,.241,.246)
        jewel(2.456,y,4.651,.119,.107,.075,light if i%2 else bronze)


def buttress(broken):
    # One radial buttress at each diagonal. Inclined weatherings shed water.
    # Splayed feet set the exact width along both world axes.
    loft([[(a,b,z) for a,b in [(2.21,-w),(x-.106,-w),(x,-w+.106),(x,w-.106),
                                (x-.106,w),(2.21,w)]]
          for z,x,w in [(.007,4.251,.476),(.063,4.28326,.525),(.301,4.28326,.525),(.36,4.215,.466)]],dark)
    for z,a,b,w,h,mat in [(.34,2.42,4.107,.91,.23,stone),
                            (.56,2.52,3.89,.817,1.34,castle),(1.89,2.5,3.94,.89,.152,light),
                            (2.03,2.54,3.68,.735,1.57,stone),(3.58,2.54,3.75,.82,.159,light),
                            (3.72,2.47,3.49,.65,.93,castle),(4.61,2.49,3.55,.76,.227,stone)]:
        block(0,z,w,h,b-a,mat,damage=.14,x=(a+b)/2)
    for z,x,w in [(.55,4,.41),(2.03,3.937,.417),(3.72,3.75,.382)]:
        loft([[(3.11,-w,z),(x,-w,z),(x,w,z),(3.11,w,z)],
              [(3.11,-w*.79,z+.366),(x-.32,-w*.79,z+.366),
               (x-.32,w*.79,z+.366),(3.11,w*.79,z+.366)]],stone)
    jewel(3.691,0,2.97,.197,.492,.076,dark)
    jewel(3.736,0,2.98,.102,.277,.044,bronze)
    for s in (-1,1):
        pillar(3.41,s*.346,.085,2.28,3.625)
    if broken:
        block(0,4.81,.616,.419,.789,dark,x=3.041,slope=-.51)
        block(-.15,5.163,.307,.207,.42,stone,x=3.032,slope=.43)
        tuft(3.171,.023,5.303,.163)
    else:
        turn(3.134,0,[(4.805,.406),(5.157,.357),(5.24,.401),(5.321,.353),
                      (6.28,.046)],stone)
        turn(3.134,0,[(6.125,.063),(6.233,.099),(6.497,.009)],bronze)


def gallery():
    # True openings. The outer faces of the fan-shaped voussoirs follow the
    # spring curve and the backs run up to the square cornice.
    for s in (-1,1):
        pillar(1.972,s*1.368,.124,4.91,6.967)
        pillar(2.006,s*1.661,.089,4.91,6.967)
        for i in range(8):
            rings=[]
            for t in ((i+.004)/8,(i+.996)/8):
                y=1.287*(1-t*t)
                z=6.923+1.49*t*(1.34-.34*t)
                # The extrados meets the next side at the corner post.
                yy=1.971*(1-t**1.64)
                zz=6.923+1.722*(1-(1-t)**3)
                rings.append([(x,s*q,h) for x,q,h in
                              [(1.376,y,z),(1.941,y,z),(2.008,y+.029,z+.044),
                               (2.008,yy+.02,zz+.012),(1.375,yy+.02,zz+.012)]])
            loft(rings,stone if i%3 else castle)
        for z,w,h in [(4.934,.287,.146),(6.819,.333,.15)]:
            block(s*1.617,z,.824,h,w,light,.023,x=1.935)
    for w,r,mat in [(1.286,.076,light),(1.444,.094,stone),(1.548,.041,bronze)]:
        lancet(2.046,0,6.866,6.923,w*1.147,w,r,mat)
    jewel(2.093,0,8.437,.238,.283,.091,light)
    jewel(2.181,0,8.437,.102,.167,.049,bronze)
    for j in range(9):
        corbel(2.083,(j-4)*.452,8.584,.202,.178)


def bell():
    # Cast hollow shell, rolled lip, raised sound bow, clapper and headstock.
    profile=[(5.555,1.029),(5.596,1.052),(5.695,1.013),(5.771,.893),
             (5.924,.797),(6.177,.678),(6.73,.579),(6.929,.555),(7.018,.51),
             (7.115,.328),(7.134,.074),(7.019,.074),(6.944,.361),(6.815,.446),
             (6.385,.499),(5.995,.626),(5.763,.734),(5.558,.908)]
    loft([[(r*cos(i*pi/16),r*sin(i*pi/16),z) for i in range(32)] for z,r in profile],bronze,True)
    for z,r in [(5.721,.981),(5.901,.826),(6.708,.601),(6.835,.588)]:
        turn(0,0,[(z-.033,r-.036),(z,r+.018),(z+.03,r-.029)],bronze,24)
    turn(0,0,[(5.201,.052),(5.31,.136),(5.407,.15),(5.513,.058),(7.521,.061)],dark,12)
    for j in range(12):
        start=len(verts)
        jewel(.638,0,6.363,.135,.237,.075,bronze,8,.54)
        rotate(start,j*pi/6)
    for y in (-.23,.23):
        circle(0,y,7.191,.219,.072,bronze,12)
    block(0,7.259,2.15,.202,.369,castle)
    for s in (-1,1):
        block(s*.77,7.22,.132,.284,.411,bronze)
        block(s*.77,7.46,.119,1.244,.135,jet)
    block(0,8.282,3.57,.327,.353,castle)


def roof():
    # Flared octagonal slate courses, lapped at the drip edges.
    def radius(t):
        return .108+2.354*(1-t)**1.54
    def level(t):
        return 8.98+3.908*t
    for i in range(17):
        t=i/17
        r=radius(t)
        z=level(t)
        turn(0,0,[(z,r-.053),(z+.038,r),(level(t+1/17)+.033,radius(t+1/17)-.02)],jet,8)
    for j in range(8):
        a=(2*j+1)*pi/8
        path([((radius(t)+.003)*cos(a),(radius(t)+.003)*sin(a),level(t)+.018)
              for t in (i/17 for i in range(18))],.032,bronze,5)
    turn(0,0,[(12.386,.209),(12.479,.206),(12.776,.118),(12.856,.161),
              (12.955,.162),(13.011,.079),(13.5,.009)],bronze,12)
    for j in range(4):
        start=len(verts)
        # Tall corner tabernacles, one with only its weathered stump left.
        x,y=1.881,1.881
        block(y,8.813,.646,.369,.646,stone,x=x,slope=.33 if j==3 else 0)
        if j!=3:
            turn(x,y,[(9.151,.373),(9.326,.318),(9.402,.361),(9.475,.314),
                      (10.444,.039)],dark,8)
            turn(x,y,[(10.28,.071),(10.371,.101),(10.623,.007)],bronze)
            for k in range(4):
                a=k*pi/2
                turn(x+.261*cos(a),y+.261*sin(a),[(9.124,.09),(9.427,.055),(9.811,.01)],light,5)
        else:
            tuft(x,y,9.18,.161)
        # Slate dormer with a pointed recessed vent.
        loft([[(d,-.402,9.046),(d,.402,9.046),(d,.402,9.527),(d,0,9.988),
               (d,-.402,9.527)] for d in (1.327,2.068)],castle)
        panel(2.086,0,9.093,9.469,9.883,.274,jet)
        path([(2.091,-.473,9.489),(2.091,0,10.034),(2.091,.473,9.489)],.065,light,5)
        for k in range(4):
            block(0,9.181+k*.122,.46 if k<3 else .333,.047,.082,dark,.01,.01,2.107)
        jewel(2.12,0,9.861,.096,.146,.063,bronze)
        rotate(start,j*pi/2)


def grow(j):
    side=(-1,1,1,-1)[j]
    for x,y,z,length in [(2.491,1.52*side,4.931,2.423),(2.299,-1.693*side,8.977,1.384)]:
        tuft(x-.13,y,z,.286)
        for k in range(3):
            start=len(verts)
            trail(1,x,y+(k-1)*.215,z,length*u(.47,1.02),u(-.31,.31))
            verts[start:]=[(dx-.196*max(0,min(1,(z-dz-.33)/.466)),dy,dz)
                           for dx,dy,dz in verts[start:]]
    tuft(2.252,-1.731*side,.748,.211)


def model():
    for z,r,h,mat in [(0,2.584,.281,dark),(.27,2.444,.313,castle),(.57,2.386,.18,light),
                      (.703,2.124,3.622,dark),(4.21,2.287,.142,light),(4.352,2.302,.191,dark),
                      (4.507,2.419,.264,castle),(4.748,2.503,.182,light),(4.923,2.257,.106,stone),
                      (8.526,2.102,.185,castle),(8.701,2.248,.125,light),(8.812,2.341,.126,dark),
                      (8.927,2.384,.111,stone)]:
        ledge(z,r,h,mat)
    for j in range(4):
        start=len(verts)
        lower(j==0)
        block(1.67,4.966,.721,3.712,.721,castle,x=1.67)
        pillar(1.987,1.987,.18,4.951,8.603)
        gallery()
        grow(j)
        rotate(start,j*pi/2)
        start=len(verts)
        buttress(j==3)
        rotate(start,(2*j+1)*pi/4)
    bell()
    roof()


def preview(scene):
    scene.render.engine='CYCLES'
    scene.cycles.samples=4
    scene.cycles.use_denoising=True
    scene.render.resolution_x,scene.render.resolution_y=740,1040
    scene.render.resolution_percentage=100
    scene.world=bpy.data.worlds.new('Sky')
    scene.world.color=(.44,.515,.657)
    bpy.ops.object.camera_add()
    cam=scene.camera=bpy.context.object
    cam.data.type='ORTHO'
    cam.data.ortho_scale=14.46
    bpy.ops.object.light_add(type='SUN')
    sun=bpy.context.object
    sun.data.energy=4
    sun.data.color=(1,.865,.724)
    sun.data.angle=.15
    for label,location in [('front',(24,-5,6.72)),('rear',(-19,13,12.1))]:
        cam.location=location
        cam.rotation_euler=(Vector((0,0,6.61))-cam.location).to_track_quat('-Z','Y').to_euler()
        sun.rotation_euler=Vector((-math.copysign(.83,location[0]),.473,-1)).to_track_quat('-Z','Y').to_euler()
        scene.render.filepath='/tmp/belfry-'+label+'.png'
        bpy.ops.render.render(write_still=True)


def build():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene=bpy.context.scene
    scene.unit_settings.system='METRIC'
    model()
    mesh=bpy.data.meshes.new(name)
    mesh.from_pydata(verts,[],faces)
    obj=bpy.data.objects.new(name,mesh)
    scene.collection.objects.link(obj)
    bpy.context.view_layer.objects.active=obj
    obj.select_set(True)
    for key,rgb in palette.items():
        mat=bpy.data.materials.new(key)
        mat.diffuse_color=(*rgb,1)
        mat.use_nodes=True
        shader=mat.node_tree.nodes.get('Principled BSDF')
        shader.inputs['Base Color'].default_value=(*rgb,1)
        shader.inputs['Metallic'].default_value=.68 if key=='M_Bronze' else 0
        shader.inputs['Roughness'].default_value=.412 if key=='M_Bronze' else .794
        mesh.materials.append(mat)
    mesh.polygons.foreach_set('material_index',slots)
    bm=bmesh.new()
    bm.from_mesh(mesh)
    bmesh.ops.recalc_face_normals(bm,faces=list(bm.faces))
    bmesh.ops.triangulate(bm,faces=list(bm.faces))
    print('faces',len(bm.faces),'min area',min(f.calc_area() for f in bm.faces),flush=True)
    assert 25000<=len(bm.faces)<=45000
    assert all(e.is_manifold for e in bm.edges)
    assert all(f.calc_area()>1e-8 for f in bm.faces)
    bm.to_mesh(mesh)
    bm.free()
    bpy.context.view_layer.update()
    print(tuple(obj.dimensions),flush=True)
    assert min(v.co.z for v in mesh.vertices)==0
    bpy.ops.object.mode_set(mode='EDIT')
    bpy.ops.mesh.select_all(action='SELECT')
    bpy.ops.uv.smart_project(angle_limit=1.24,island_margin=.0003)
    bpy.ops.object.mode_set(mode='OBJECT')
    bpy.ops.export_scene.gltf(filepath=str(target),export_format='GLB',use_selection=True,
                              export_yup=True,export_normals=True,export_apply=True)
    print(name,target.stat().st_size,'bytes')
    if '--preview' in sys.argv:
        preview(scene)


if __name__ == '__main__':
    build()
