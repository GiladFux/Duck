"""Abbey of the Evening Star. Run in a fresh Blender process with -b --factory-startup.
Add -- --preview to render both elevations in /tmp. Duck GLBs use metres, +X front.
"""
import math
import random
import sys
from pathlib import Path

import bmesh
import bpy
from mathutils import Vector

pi, sin, cos = math.pi, math.sin, math.cos
rng = random.Random(1227)
u = rng.uniform
name = "SM_AbbeyGate"
target = Path(__file__).resolve().parents[2] / "AssetsStaging" / "Meshes" / (name + ".glb")
palette = {
    "M_Ashlar": (.339, .302, .258),
    "M_AshlarLight": (.526, .464, .365),
    "M_AshlarDark": (.158, .153, .144),
    "M_Bronze": (.42, .227, .072),
    "M_Moss": (.096, .134, .031),
    "M_Ivy": (.033, .102, .046),
    "M_IvyLight": (.155, .277, .063),
}
stone, light, dark, bronze, moss, ivy, lime = range(7)
verts, faces, slots = [], [], []


def ashlar():
    return rng.choice([stone] * 7 + [light, light, dark])


def loft(rings, mat, loop=False):
    """Bridge successive cross sections. Normals are oriented per solid at the end."""
    n, first = len(rings[0]), len(verts)
    for row in rings:
        verts.extend(row)
    if not loop:
        last = first + (len(rings)-1)*n
        faces.extend([list(reversed(range(first, first+n))), list(range(last, last+n))])
    for k in range(len(rings) if loop else len(rings)-1):
        a, b = first + k*n, first + (k+1) % len(rings)*n
        for i in range(n):
            j = (i+1) % n
            faces.append((a+i, a+j, b+j, b+i))
    slots.extend([mat] * (len(faces) - len(slots)))


def block(y, z, w, h, depth, mat=None, bevel=.036, damage=.055, x=0, slope=0):
    # Cut each arris independently, then recede the bed and top edges.
    d, r = depth/2, w/2
    b = min(bevel, h*.24, r*.28, d*.28)
    cuts = [min(r*.6, d*.6, b + damage*rng.random()**4) for _ in range(4)]
    rings = []
    for dz, inset in [(0,b), (b,0), (h-b,0), (h,b)]:
        row = []
        for k, (sx, sy) in enumerate([(1,1),(-1,1),(-1,-1),(1,-1)]):
            wear = dz/h if (k + int(10*z))%2 else 1-dz/h
            c = min(r*.73, d*.73, cuts[k] * (.8 + wear**3)) * (1 - .42 * inset/b)
            for a, t in [(0,c), (c,0)][::sx*sy]:
                yy = sy*(r-inset-t)
                row.append((x+sx*(d-inset-a), y+yy, z+dz+slope*yy*dz/h))
        rings.append(row)
    loft(rings, ashlar() if mat is None else mat)


def turn(x, y, profile, mat, n=8, flute=0):
    loft([[(x+r*(1-flute*(i%2))*cos((2*i+1)*pi/n),
            y+r*(1-flute*(i%2))*sin((2*i+1)*pi/n), z)
           for i in range(n)] for z, r in profile], mat)


def path(points, radius, mat, sides=5, loop=False, depth=1):
    """Stone beads, tracery and stems with the cross section aligned to the facade."""
    pts = list(map(Vector, points))
    rings = []
    for i, p in enumerate(pts):
        t = pts[(i+1)%len(pts) if loop else min(len(pts)-1,i+1)] - pts[i-1 if i or loop else 0]
        v = Vector((0, -t.z, t.y)).normalized()
        a = t.cross(v).normalized()
        rings.append([p+radius*(v*cos(j*2*pi/sides)+a*depth*sin(j*2*pi/sides))
                      for j in range(sides)])
    loft(rings, mat, loop)


def jewel(x, y, z, w, h, d, mat, n=4, pinch=1, angle=0):
    # Ridged leaf or lozenge in relief, long axis oriented radially.
    def ring(offset, size):
        row = []
        for j in range(n):
            a = 2*pi*j/n
            r = size * (pinch if j%2 else 1)
            q, t = r*w*sin(a), r*h*cos(a)
            row.append((x+offset, y+q*cos(angle)+t*sin(angle), z+t*cos(angle)-q*sin(angle)))
        return row
    first = len(verts)
    verts.extend(ring(0, 1)+[(x+d,y,z),(x-d,y,z)])
    for i in range(n):
        a,b = first+i,first+(i+1)%n
        faces.extend([(a,b,first+n),(b,a,first+n+1)])
        slots.extend([mat,mat])


def circle(x, y, z, r, tube, mat, count=24, fraction=1, start=0, depth=1):
    path([(x, y+r*sin(start+2*pi*k/count), z+r*cos(start+2*pi*k/count))
          for k in range(int(count*fraction)+(fraction!=1))], tube, mat, 6, fraction==1, depth)


def pier(s):
    y = s*4.365
    for z, w, h, d, mat in [(0,2.53,.32,3.10,dark),(.31,2.48,.16,3.02,stone),
                            (.465,2.27,.32,2.72,stone),(.77,2.34,.12,2.82,light),
                            (3.98,2.26,.18,2.74,dark),(4.15,2.37,.12,2.86,stone),
                            (4.26,2.52,.17,3.02,light)]:
        block(y,z,w,h,d,mat,damage=.145)
    for i in range(7):
        mid = 4.34 + (-1)**i*.26
        for a,b in [(3.33,mid),(mid,5.36)]:
            block(s*(a+b)/2,.86+.45*i,b-a,.45,u(1.89,1.97))
    # Clustered shafts spring from separate octagonal stools.
    for f in (-1,1):
        for j,(cx,cy,r) in enumerate([(.92,3.43,.211),(1.08,3.73,.139),
                                      (1.15,3.99,.194),(1.13,4.84,.14),(1.02,5.16,.221),
                                      (.46,3.38,.142),(.52,5.31,.141)]):
            x, yy = f*cx, s*cy
            turn(x,yy,[(.76,r*1.38),(.97,r*1.38),(1.06,r),(1.12,r*1.14),(1.16,r)],stone)
            turn(x,yy,[(1.15,r),(1.23,r*.96),(3.68,r*.96),(3.76,r)],
                 light if j in (0,4) else stone, 16 if j%2==0 else 8, .145 if j%2==0 else 0)
            turn(x,yy,[(3.65,r),(3.72,r*1.22),(3.78,r*1.06),(3.96,r*1.54),(4.03,r*1.53)],light)
            if j<5:
                turn(x,yy,[(2.18,r),(2.2,r*1.1),(2.245,r*1.1),(2.26,r)],bronze if j%2==0 else dark)
                for a in (-.72,0,.72):
                    jewel(f*(cx+r*1.19*cos(a)),yy+r*1.19*sin(a),3.895,.075,.153,.057,stone,angle=a*.35)
        # Tall blind lancets in the recess between colonnettes.
        for cy in (4.31,4.575):
            yy = s*cy
            path([(f*1.005,yy+a,b) for a,b in [(-.126,1),(-.126,3.19),(-.09,3.37),
                  (0,3.53),(.09,3.37),(.126,3.19),(.126,1)]],.046,light,6,depth=1.8)
            jewel(f*.99,yy,2.3,.084,.78,.052,dark)
            jewel(f*1.04,yy,2.44,.047,.24,.031,bronze)
        for k in range(12):
            jewel(f*1.37,y+(k-5.5)*.176,4.07,.077,.083,.047,light if k%3 else bronze)
    turn(0,s*3.355,[(.8,.21),(1.1,.18),(3.78,.18),(4.08,.24)],light,16,.13)
    turn(0,s*5.34,[(.8,.252),(1.1,.201),(3.78,.201),(4.08,.27)],stone,16,.13)


def arc(s, t, offset):
    # Two quadratic arcs meet at a cusp. Orders share the same bed joints.
    return s*(3.13+offset)*(1-t*t), 4.41+(4.6+offset)*t-.99*t*t


def vault(s):
    for order, (base, width, depth, count) in enumerate([(0,.37,.69,15),(.35,.435,1.006,17),(.765,.425,1.23,19)]):
        for i in range(count):
            a, b = (i+.005)/count, (i+.995)/count
            d = depth+u(-.012,.012)
            cut = u(.027,.092)
            # Deep chamfers of irregular width on both exposed faces.
            profile = [(d-.055,0),(d,cut),(d,width-.042),(d-.042,width)]
            profile += [(-x,r) for x,r in reversed(profile)]
            rings = []
            for t,p in [(a,.022),(a+.006,0),(b-.006,0),(b,.022)]:
                rings.append([(x-math.copysign(p,x), *arc(s,t,base+r)) for x,r in profile])
            loft(rings, ashlar())
            if order==1:
                t = (a+b)/2
                y,z = arc(s,t,.577)
                ang = math.atan2(s*7.4*t,5.18-1.98*t)
                for f in (-1,1):
                    jewel(f*1.027,y,z,.117,.126,.083,bronze if i%4==0 else light,angle=ang)
        for f in (-1,1):
            for off,rad,mat in [(.07,.064,light),(width-.048,.039,bronze if order==1 else light)]:
                path([(f*depth,*arc(s,i/30,base+off)) for i in range(31)],rad,mat,6)
    # Intrados string courses follow the vault from either approach.
    for x in (-.42,0,.42):
        path([(x,*arc(s,i/30,.007)) for i in range(31)],.067,light if x else dark,6)


def pinnacle(y, z, height, r):
    turn(0,y,[(z,r),(z+.12*height,r),(z+.18*height,r*1.13),
              (z+.23*height,r*.89),(z+.81*height,r*.14)],stone)
    for k in range(4):
        t = .28+k*.125
        for j in range(4):
            a = j*pi/2
            rr = r*(1-t)
            jewel(rr*cos(a),y+rr*sin(a),z+t*height,rr*.38,.093,rr*.38,light)
    turn(0,y,[(z+.73*height,.056),(z+.84*height,.113),(z+height,.012)],light)


def shoulder(s):
    intact = s<0
    # Staggered coursing behind the haunch. Ends die into the outer roll.
    for i in range(5):
        a = [4.21,4.14,4.04,3.89,3.71][i]
        block(s*(a+5.38)/2,4.41+i*.38,5.38-a,.38,u(1.65,1.77))
    for i in range(9 if intact else 6):
        block(s*5.14,4.41+.414*i,.726,.414,u(1.96,2.07),damage=.14,
              slope=.32 if not intact and i==5 else 0)
    for f in (-1,1):
        for cy in (4.91,5.36):
            top = (7.83 if intact else 6.49)+u(-.07,.07)
            turn(f*1.018,s*cy,[(4.4,.163),(4.67,.157),(4.76,.112),
                  (top,.112),(top+.085,.162),(top+.15,.165)],light)
        if intact:
            path([(f*1.045,s*y,z) for y,z in [(4.91,7.61),(5,7.93),(5.14,8.08),
                  (5.29,7.93),(5.36,7.61)]],.08,stone,6)
        for j in range(3):
            jewel(f*1.031,s*5.14,5.13+j*.352,.106,.174,.076,dark)
            jewel(f*1.09,s*5.14,5.13+j*.352,.067,.092,.052,bronze)
    if intact:
        block(s*5.14,8.12,.91,.188,2.29,light)
        pinnacle(s*5.14,8.28,1.44,.385)
        for f in (-1,1):
            turn(f*.82,s*5.14,[(8.27,.201),(8.46,.21),(9.015,.032)],stone)
    else:
        block(5.28,6.89,.44,.32,1.45,damage=.22,slope=.74)
        block(5.20,7.16,.32,.21,.67,damage=.19,slope=-.4)
    # A pierced rose, with surviving fragments of the second wheel.
    y,z = s*4.055,7.16
    fraction = 1 if intact else .43
    start = 0 if intact else 1.85
    circle(0,y,z,.835,.132,stone,32,fraction,start,5.65)
    for f in (-1,1):
        circle(f*.696,y,z,.835,.083,light,32,fraction,start)
        circle(f*.72,y,z,.724,.032,bronze,32,fraction,start)
    for i in (range(8) if intact else (3,4,5)):
        a = i*pi/4
        petal = [(0,y+sin(a+b)*r,z+cos(a+b)*r) for r,b in
                 [(.192,0),(.365,-.36),(.546,-.29),(.73,0),(.546,.29),(.365,.36)]]
        path(petal,.056,light,5,True,5)
    circle(0,y,z,.18,.064,stone,16,depth=4.8)
    if intact:
        for f in (-1,1):
            jewel(f*.302,y,z,.198,.198,.09,bronze,16,.58)
        # Broken gable rising above the rose.
        for k in range(6):
            a,b = k/6,(k+1)/6
            rings = []
            for t in (a,b):
                rings.append([(x,s*(2.18+2.72*t),8.51-.42*t+h) for x,h in
                              [(-.85,0),(.85,0),(.92,.09),(.92,.228),(.85,.29),(-.85,.29),(-.92,.228),(-.92,.09)]])
            loft(rings,ashlar())
        pinnacle(s*2.89,8.64,.783,.197)
        for j in range(3):
            block(-3.38-j*.34,8.59-.053*j,.34,.36-j*.069,1.34,damage=.135,slope=u(-.36,.36))
        # A fractured web carries the surviving rake back onto the arch.
        for yy,zz,w,h,slope in [(2.52,7.84,.78,.63,-.14),(3.07,7.68,.46,.73,-.16),
                                  (3.51,8.01,.44,.315,-.18),(4.31,8.02,.54,.18,-.11)]:
            block(-yy,zz,w,h,1.45,stone,damage=.17,slope=-slope)
    # Missing coping and shards leave a ragged outline above the extrados.
    for i in range(6 if intact else 4):
        t = 1-(i+.5)*.056
        yy,zz = arc(s,t,1.18)
        block(yy,zz-.205,.49-.032*i,u(.39,.69),u(1.68,2.1),damage=.20,slope=-s*u(.2,.85))


def seal():
    block(0,8.08,.634,1.356,2.622,light,damage=.109)
    block(0,9.37,.84,.196,2.695,stone,damage=.12,slope=.11)
    for f in (-1,1):
        jewel(f*1.309,0,8.708,.627,.842,.114,dark)
        circle(f*1.41,0,8.71,.384,.041,bronze)
        for i in range(8):
            a = pi*i/4
            jewel(f*1.437,.307*sin(a),8.71+.307*cos(a),.074,.258 if i%2==0 else .136,.064,
                  light if i%2==0 else bronze,angle=a)
        jewel(f*1.451,0,8.71,.153,.153,.093,bronze,8)


def fractures():
    # Torn coping, broken beds and splinters in the weathered east stump.
    for y,z,w,h,d,slope in [(1.09,8.64,.79,.44,2.29,-.34),(1.63,8.39,.41,.52,1.97,-.42),
                             (1.99,8.097,.39,.386,1.75,-.26),(1.39,8.85,.35,.24,1.36,-.31),
                             (4.93,6.66,.47,.364,1.73,.53),(5.19,7.03,.33,.34,.88,-.71),
                             (4.68,6.31,.29,.30,1.44,.65),(-3.09,8.49,.78,.22,2.07,.07)]:
        block(y,z,w,h,d,stone,damage=.23,slope=slope)
    for s in (-1,1):
        # Bonding stones and chipped faces break up the exposed returns.
        for j in range(6):
            for f in (-1,1):
                block(5.326*s, .89+j*.51, .144, .502, .83, ashlar(), .024, .119, f*.419)
        for j in range(4 if s>0 else 7):
            for f in (-1,1):
                block(5.468*s,4.444+j*.414,.143,.402,.96,ashlar(),.027,.108,f*.484)


def tuft(x,y,z,w):
    for k in range(5):
        cx,cy = x+u(-.097,.097),y+u(-w,w)
        r = u(.105,.235)
        turn(cx,cy,[(z-.147,r*.54),(z-.046,r),(z+.026,r*.81),(z+u(.055,.108),r*.37)],moss,6,.24)


def trail(f,x,y,z,length,lean):
    # Folded, lobed leaf blades alternate down a wandering vine.
    steps = int(length/.117)+1
    pts = []
    phase = u(0,6)
    for j in range(steps+1):
        t = j/steps
        pts.append((f*(x+.046*sin(phase+7*t)),y+t*lean+.065*sin(t*10+phase),z-length*t))
    # A hooked stem runs back across the bed into the mortar.
    path([(f*(x-.39),y-.06,z-.12),(f*(x-.16),y-.038,z+.034)]+pts,.019,ivy,3)
    for j,(cx,cy,cz) in enumerate(pts):
        sign = (-1)**j
        size = u(.099,.177)*(1-.47*(j/steps)**3)
        axis = u(.41,1.24)*sign
        def blade(a,b,c):
            return (cx+f*size*c,cy+size*(b*sin(axis)+a*cos(axis)),cz+size*(a*sin(axis)-b*cos(axis)))
        row = [blade(a,b,u(-.09,.26)) for a,b in [(0,0),(-.61,.11),(-.43,.52),(-.77,.71),
               (-.38,.89),(0,1.6),(.38,.89),(.77,.71),(.43,.52),(.61,.11)]]
        first = len(verts)
        verts.extend(row+[blade(0,.66,.49),blade(0,.66,.19)])
        mat = lime if rng.random()<.32 else ivy
        for i in range(10):
            a,b = first+i,first+(i+1)%10
            faces.extend([(a,b,first+10),(b,a,first+11)])
            slots.extend([mat,mat])


def overgrowth():
    for f in (-1,1):
        for y,z,x,w,length,n in [(-4.89,8.31,1.16,.456,2.68,6),(5.003,6.857,1.08,.256,2.22,5),
                    (-3.06,8.67,1.135,.32,1.43,4),(1.14,8.941,1.23,.34,1.92,5),
                    (3.88,4.42,1.45,.42,2.16,5),(-5.02,4.42,1.43,.32,1.19,3)]:
            if f<0 and y in (-3.06,3.88):
                continue
            tuft(f*(x-.182),y,z,w)
            for j in range(n):
                trail(f,x,y+w*(2*j/(n-1)-1),z+.045,length*u(.32,1.03),u(-.23,.23))
        for s in (-1,1):
            tuft(f*1.23,s*4.86,.47,.35)
            tuft(f*1.104,s*3.71,.87,.25)
            tuft(f*.89,s*4.41,6.29,.28)


def preview(scene):
    scene.render.engine = 'CYCLES'
    scene.cycles.samples = 4
    scene.cycles.use_denoising = True
    scene.render.resolution_x, scene.render.resolution_y = 1190, 1024
    scene.render.resolution_percentage = 100
    scene.world = bpy.data.worlds.new("Sky")
    scene.world.color = (.26,.309,.392)
    bpy.ops.object.camera_add()
    cam = scene.camera = bpy.context.object
    cam.data.type = 'ORTHO'
    cam.data.ortho_scale = 12.63
    bpy.ops.object.light_add(type='SUN')
    sun = bpy.context.object
    sun.data.energy = 3.8
    sun.data.color = (1,.851,.67)
    sun.data.angle = .18
    for f, view in [(1,"front"),(-1,"back")]:
        cam.location = (f*18, -3 if f>0 else 6, 6.78)
        cam.rotation_euler = (Vector((0,0,4.78))-cam.location).to_track_quat('-Z','Y').to_euler()
        sun.rotation_euler = Vector((-f*.65,.65,-1)).to_track_quat('-Z','Y').to_euler()
        scene.render.filepath = '/tmp/abbey-'+view+'.png'
        bpy.ops.render.render(write_still=True)


def build():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    scene.unit_settings.system = 'METRIC'
    for s in (-1,1):
        pier(s)
        vault(s)
        shoulder(s)
    seal()
    fractures()
    overgrowth()
    for f in (-1,1):
        for s in (-1,1):
            trail(f,1.435,s*4.96,.87,.59,-s*.26)
    mesh = bpy.data.meshes.new(name)
    mesh.from_pydata(verts,[],faces)
    obj = bpy.data.objects.new(name,mesh)
    scene.collection.objects.link(obj)
    bpy.context.view_layer.objects.active = obj
    obj.select_set(True)
    for key, rgb in palette.items():
        mat = bpy.data.materials.new(key)
        mat.diffuse_color = (*rgb,1)
        mat.use_nodes = True
        shader = mat.node_tree.nodes.get('Principled BSDF')
        shader.inputs['Base Color'].default_value = (*rgb,1)
        shader.inputs['Metallic'].default_value = .73 if key=='M_Bronze' else 0
        shader.inputs['Roughness'].default_value = .49 if key=='M_Bronze' else .87
        mesh.materials.append(mat)
    mesh.polygons.foreach_set("material_index", slots)
    bm = bmesh.new()
    bm.from_mesh(mesh)
    bmesh.ops.recalc_face_normals(bm,faces=list(bm.faces))
    bmesh.ops.triangulate(bm,faces=list(bm.faces))
    print('triangles',len(bm.faces),'min area',min(f.calc_area() for f in bm.faces),flush=True)
    assert 25000 <= len(bm.faces) <= 65000
    assert all(e.is_manifold for e in bm.edges)
    assert all(f.calc_area()>1e-8 for f in bm.faces)
    bm.to_mesh(mesh)
    bm.free()
    bpy.context.view_layer.update()
    # Use triangle intervals so even a sloping edge over the lane is tested.
    def limits(p):
        vs = [mesh.vertices[i].co for i in p.vertices]
        return min(v.y for v in vs),max(v.y for v in vs),min(v.z for v in vs)
    bounds = list(map(limits,mesh.polygons))
    width = 2*min(max(a,-b) for a,b,c in bounds if c<4.4)
    height = min(c for a,b,c in bounds if a<2.5 and b>-2.5)
    print('bounds',tuple(obj.dimensions),'clear span',width,'5m lane height',height,flush=True)
    assert width>=5 and height>=5 and min(v.co.z for v in mesh.vertices)==0
    bpy.ops.object.select_all(action='DESELECT')
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    bpy.ops.object.mode_set(mode='EDIT')
    bpy.ops.mesh.select_all(action='SELECT')
    bpy.ops.uv.smart_project(angle_limit=1.24,island_margin=.0003)
    bpy.ops.object.mode_set(mode='OBJECT')
    bpy.ops.export_scene.gltf(filepath=str(target),export_format='GLB',use_selection=True,
                              export_yup=True,export_normals=True,export_apply=True)
    print(name, target.stat().st_size, 'bytes')
    if '--preview' in sys.argv:
        preview(scene)


if __name__ == '__main__':
    build()
