"""Generate SM_Votive in metres. blender -b --factory-startup -P Tools/blender/build_lantern.py"""
import json
from math import cos, sin, pi, tau, radians, sqrt
from pathlib import Path
import random
import struct

import bpy
from mathutils import Vector
import numpy as np

NAME = "SM_Votive"
OUT = Path(__file__).resolve().parents[2] / "AssetsStaging" / "Meshes" / (NAME + ".glb")
BRONZE, DARK, STONE, MOSS, GLOW, JET = range(6)
# Preview colours, metalness and roughness. Keep a single slot for all gilding.
FINISH = {
    "M_Bronze": ((.58,.298,.082), .74, .37),
    "M_AshlarDark": ((.064,.078,.083), 0, .86),
    "M_Ashlar": ((.165,.182,.174), 0, .81),
    "M_Moss": ((.098,.146,.044), 0, .98),
    "M_LanternGlow": ((1,.38,.044), .05, .22),
    "M_Jet": ((.026,.034,.042), .48, .42),
}
rng = random.Random(124)
verts, faces, materials = [], [], []


def vertex(p):
    verts.append(Vector(p))
    return len(verts)-1


def face(mat, *ids):
    faces.append(ids)
    materials.append(mat)


def radial(a, radius, z, side=0):
    return Vector((radius*cos(a)-side*sin(a), radius*sin(a)+side*cos(a), z))


def join(low, high, mat):
    for i in range(len(low)):
        face(mat, low[i-1], low[i], high[i], high[i-1])


def lathe(n, profile, center=(0,0,0), phase=0, fluted=False):
    """Each (height, radius, finish) specifies the band below that station."""
    prev = None
    for z, radius, mat in profile:
        ring = []
        for i in range(n):
            a = phase + tau*i/n
            r = radius
            if fluted:
                r -= (.034 if .49 < z < 1.18 else .009)*(1-cos(a*12))*.5
            ring.append(vertex(Vector(center) + radial(a,r,z)))
        if prev is None:
            face(mat, *reversed(ring))
        else:
            join(prev, ring, mat)
        prev = ring
    face(mat, *prev)


def wire(path, width, mat=BRONZE, sides=5):
    """Sweep a small cast bead along a planar centre line with optional taper."""
    prev = None
    for i, p in enumerate(path):
        tangent = (path[min(i+1,len(path)-1)] - path[max(i-1,0)]).normalized()
        if prev is None:
            u = tangent.orthogonal().normalized()
        v = tangent.cross(u).normalized()
        u = v.cross(tangent)
        radius = width[i] if isinstance(width,list) else width
        ring = [vertex(p+radius*(u*cos(j*tau/sides)+v*sin(j*tau/sides))) for j in range(sides)]
        if prev is None:
            face(mat,*reversed(ring))
        else:
            join(prev,ring,mat)
        prev = ring
    face(mat,*prev)


def gem(a, d, x, z, w, h, relief, mat):
    """Raised, diamond-cut lozenge with an inset back."""
    rim = [vertex(radial(a,d,z+dz,x+dx)) for dx,dz in [(0,-h),(w,0),(0,h),(-w,0)]]
    top = vertex(radial(a,d+relief,z,x))
    back = vertex(radial(a,d-relief,z,x))
    for i in range(4):
        face(mat,rim[i-1],rim[i],top)
        face(mat,rim[i],rim[i-1],back)


def lichen(n,z,inner,outer,patches):
    # Broken cushions growing in the damp joint between tread and riser.
    for _ in range(patches):
        a = rng.uniform(0,tau)
        for j in range(rng.randint(4,9)):
            b = a + j*.059 + rng.uniform(-.022,.022)
            edge = cos(pi/n)/cos(b%(tau/n)-pi/n)
            p = radial(b,rng.uniform(inner,outer)*edge,z-.003)
            length = rng.uniform(.019,.061)
            w = rng.uniform(.016,.038)
            ring = []
            for k in range(6):
                t = k*pi/3
                ring.append(vertex(p+radial(b,w*cos(t),rng.uniform(-.005,.005),length*sin(t))))
            peak = vertex(p+radial(b,-.007,rng.uniform(.011,.028)))
            for k in range(6):
                face(MOSS,ring[k-1],ring[k],peak)


def overgrowth(z, radius, bevel, clusters):
    """Let occasional fingers of moss cross the bevel and trail down a block."""
    for _ in range(clusters):
        a = (rng.randrange(12)+.5)*pi/6
        d = radius*cos(pi/12)
        x = rng.uniform(-.12,.12)*radius
        for j in range(rng.randint(3,6)):
            life = rng.uniform(.35,1.)
            x += rng.uniform(.012,.023)
            wire([radial(a,d-bevel-.014,z+.002,x),
                  radial(a,d-bevel,z+.003,x+.005),
                  radial(a,d,z-bevel*.86,x),
                  radial(a,d,z-bevel-.047*life,x-.007)],
                 [.007,.015*life+.004,.013*life+.004,.002],MOSS)


def pedestal():
    lathe(12,[
        (0,.614,DARK),(.035,.65,DARK),(.118,.65,DARK),(.146,.619,STONE),
        (.146,.537,DARK),(.162,.528,JET),(.194,.554,STONE),(.249,.554,DARK),
        (.267,.532,STONE),(.267,.467,DARK),(.295,.458,BRONZE),(.315,.458,DARK),
        (.369,.391,DARK),(.399,.379,STONE),(.411,.399,BRONZE),
        (.432,.399,BRONZE),(.455,.365,DARK),(.475,.346,DARK)])
    lichen(12,.146,.538,.594,10)
    lichen(12,.267,.466,.509,6)
    lathe(72,[
        (.45,.339,DARK),(.487,.338,DARK),(.53,.322,STONE),(.59,.308,DARK),
        (.72,.29,DARK),(.92,.279,DARK),(1.086,.29,DARK),(1.158,.313,DARK),
        (1.195,.338,STONE),(1.22,.34,DARK)],fluted=True)
    lathe(12,[
        (1.19,.335,DARK),(1.207,.372,BRONZE),(1.229,.372,BRONZE),
        (1.239,.35,JET),(1.282,.387,DARK),(1.352,.48,DARK),(1.368,.51,STONE),
        (1.415,.51,DARK),(1.439,.485,STONE),(1.439,.348,DARK),(1.46,.318,DARK)])
    lichen(12,1.439,.398,.458,8)
    overgrowth(.146,.65,.031,4)
    overgrowth(.267,.554,.022,3)
    overgrowth(1.439,.51,.025,3)
    for i in range(12):
        a = i*pi/6
        # Chased recesses in the rolled mouldings, with occasional patina.
        for z, radius in [(.421,.399),(1.218,.372)]:
            for x in (-.057,0,.057):
                gem(a+pi/12,radius*cos(pi/12),x,z,.019,.006,.002,
                    MOSS if rng.random()<.09 else JET)
        gem(a,.315,0,.526,.039,.107,.015,BRONZE)
        gem(a,.313,0,1.145,.046,.099,.019,BRONZE)
        gem(a+pi/12,.535,0,.221,.043,.022,.008,BRONZE)
        if i%2:
            continue
        # Six chased fleurs-de-lis in the flute crowns. Rolled terminal leaves.
        gem(a,.28,0,.926,.036,.147,.022,BRONZE)
        gem(a,.303,0,.917,.019,.045,.009,JET)
        for sign in (-1,1):
            curl = [(0,.806),(.024,.85),(.06,.885),(.09,.886),(.113,.862),
                    (.116,.83),(.097,.807),(.071,.81),(.063,.831),(.078,.844)]
            wire([radial(a,.275-.12*x,z,sign*x) for x,z in curl],
                 [.009,.013,.015,.014,.012,.01,.009,.008,.007,.004])
            # Roots sweep into the carved ridges below the flower.
            wire([radial(a,d,z,x*sign) for x,z,d in [
                (0,.861,.282),(.012,.77,.282),(.036,.702,.269),
                (.082,.636,.263),(.126,.591,.271)]],[.008,.013,.011,.009,.004])
        gem(a,.289,0,.786,.033,.046,.014,BRONZE)


def pane(a):
    # Each facet has a solid spandrel above a pointed opening. The leading
    # is proud of the amber core so the lancet reads from either side.
    def at(x,z,d=.353):
        return radial(a,d,z,x)

    for sign in (-1,1):
        arch = [(.181,1.565),(.181,1.973),(.165,2.035),(.13,2.093),
                (.075,2.146),(0,2.203)]
        # Upper corner infill against the glass.
        edge = [(x*sign,z) for x,z in arch[1:]] + [(0,2.238),(.197*sign,2.238),(.197*sign,1.973)]
        if sign > 0:
            edge.reverse()
        face(JET,*[vertex(at(x,z,.345)) for x,z in edge])
        wire([at(x*sign,z) for x,z in arch],.015)
        # Cusped inner arch, with a trefoil crown.
        cusp = [(.177,1.901),(.157,1.971),(.123,2.009),(.077,2.016),
                (.092,2.061),(.068,2.1),(0,2.157)]
        wire([at(x*sign,z,.347) for x,z in cusp],.009,BRONZE)
        gem(a,.352,sign*.077,2.011,.014,.034,.009,BRONZE)
        gem(a,.348,sign*.144,2.164,.026,.041,.01,BRONZE)
        gem(a,.361,sign*.144,2.164,.012,.022,.008,GLOW)
        # Slender leaded glass lozenge and pointed sill.
        wire([at(x*sign,z,.342) for x,z in [
            (0,1.578),(.112,1.803),(0,2.063)]],.008,JET,4)
        wire([at(x*sign,z,.356) for x,z in [
            (.176,1.722),(.15,1.671),(.116,1.635),(.062,1.608),(0,1.6)]],.013)
    gem(a,.349,0,1.803,.046,.079,.012,BRONZE)
    gem(a,.362,0,1.803,.026,.05,.01,JET)
    gem(a,.373,0,1.803,.015,.031,.008,GLOW)
    for j in range(4):
        b = j*pi/2
        wire([at(0,1.803,.347), at(.056*cos(b),1.803+.088*sin(b),.347),
              at(.112*cos(b),1.803+.134*sin(b),.347) if j%2==0 else
              at(0,2.063 if j==1 else 1.584,.347)],.006,BRONZE,4)


def housing():
    lathe(6,[
        (1.431,.33,JET),(1.46,.397,BRONZE),(1.477,.421,JET),(1.51,.493,BRONZE),
        (1.531,.493,BRONZE),(1.545,.456,JET),(1.575,.456,JET),(1.588,.467,BRONZE),
        (1.606,.461,BRONZE)],phase=pi/6)
    lathe(6,[(1.583,.392,GLOW),(2.246,.392,GLOW)],phase=pi/6)
    for i in range(6):
        a = i*pi/3
        pane(a)
        b = a+pi/6
        lathe(8,[
            (1.585,.055,BRONZE),(1.643,.055,JET),(1.657,.061,BRONZE),
            (1.675,.061,BRONZE),(1.707,.039,BRONZE),(1.729,.039,JET),
            (1.739,.044,BRONZE),(1.751,.035,BRONZE),(2.068,.035,JET),
            (2.084,.045,BRONZE),(2.1,.041,BRONZE),(2.143,.058,JET),
            (2.155,.065,BRONZE),(2.189,.065,BRONZE),(2.236,.072,JET)],
            center=radial(b,.412,0),phase=b)
        gem(b,.446,0,1.905,.021,.163,.011,BRONZE)
        for x in (-.145,-.073,0,.073,.145):
            gem(a,.398,x,1.56,.015,.012,.008,BRONZE)


def canopy():
    # Folded roof with rolled eaves, flared corners and a gilded crown.
    lathe(6,[
        (2.204,.456,JET),(2.226,.496,BRONZE),(2.247,.496,BRONZE),
        (2.27,.554,JET),(2.285,.596,BRONZE),(2.308,.596,BRONZE),
        (2.319,.564,JET),(2.341,.499,JET),(2.4,.378,JET),(2.485,.253,JET),
        (2.563,.164,JET),(2.628,.116,JET)],phase=pi/6)
    for i in range(6):
        a = pi*i/3
        b = a+pi/6
        hip = [(.625,2.358),(.61,2.321),(.582,2.308),(.495,2.34),
               (.373,2.402),(.248,2.49),(.158,2.571),(.109,2.636)]
        wire([radial(b,r,z) for r,z in hip],[.006,.015,.024,.022,.021,.019,.017,.015],sides=6)
        lathe(6,[(2.266,.022,BRONZE),(2.308,.034,BRONZE),
                 (2.348,.024,BRONZE),(2.425,.004,BRONZE)],radial(b,.58,0))
        # Raised ribs follow the concave roof profile, forming a petal on each slope.
        for sign in (-1,1):
            wire([radial(a,r*sqrt(.75),z,x*sign) for r,z,x in [
                (.548,2.33,0),(.464,2.363,.063),(.38,2.406,.084),
                (.294,2.465,.055),(.244,2.503,0)]],.009)
        wire([radial(a,r*sqrt(.75),z) for r,z in [
            (.546,2.331),(.38,2.409),(.244,2.503),(.139,2.603)]],[.005,.013,.009,.004])
    lathe(12,[
        (2.594,.134,BRONZE),(2.622,.144,BRONZE),(2.637,.122,BRONZE),
        (2.651,.071,JET),(2.669,.065,BRONZE),(2.705,.083,BRONZE),
        (2.725,.075,BRONZE),(2.748,.044,BRONZE),(2.82,.004,BRONZE)])


def build():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.context.scene.unit_settings.system = 'METRIC'
    pedestal()
    housing()
    canopy()
    mesh = bpy.data.meshes.new(NAME)
    mesh.from_pydata(verts,[],faces)
    obj = bpy.data.objects.new(NAME,mesh)
    bpy.context.collection.objects.link(obj)
    bpy.context.view_layer.objects.active = obj
    obj.select_set(True)
    for name,(rgb,metal,rough) in FINISH.items():
        mat = bpy.data.materials.new(name)
        mat.diffuse_color = (*rgb,1)
        mat.use_nodes = True
        shader = mat.node_tree.nodes.get('Principled BSDF').inputs
        shader['Base Color'].default_value = (*rgb,1)
        shader['Metallic'].default_value = metal
        shader['Roughness'].default_value = rough
        if name == 'M_LanternGlow':
            shader['Emission Color'].default_value = (1,.297,.032,1)
            shader['Emission Strength'].default_value = 3.4
        mesh.materials.append(mat)
    mesh.polygons.foreach_set('material_index',np.array(materials,dtype=np.int32))
    mesh.update()
    assert not mesh.validate()
    bpy.ops.object.mode_set(mode='EDIT')
    bpy.ops.mesh.select_all(action='SELECT')
    bpy.ops.mesh.quads_convert_to_tris(quad_method='BEAUTY',ngon_method='BEAUTY')
    bpy.ops.uv.smart_project(angle_limit=radians(65),island_margin=.0003)
    bpy.ops.object.mode_set(mode='OBJECT')
    print("Triangles",len(mesh.polygons),"dimensions",tuple(obj.dimensions))
    return obj


def check_export(obj):
    raw = OUT.read_bytes()
    magic, version, length, size, kind = struct.unpack_from('<4sIII4s',raw)
    assert (magic,version,length,kind) == (b'glTF',2,len(raw),b'JSON')
    doc = json.loads(raw[20:20+size])
    node, = doc['nodes']
    mesh, = doc['meshes']
    assert node['name'] == NAME and node['mesh'] == 0
    assert not {'translation','rotation','scale','matrix'}.intersection(node)
    assert [m['name'] for m in doc['materials']] == list(FINISH)
    assert max(doc['materials'][GLOW]['emissiveFactor']) > 0

    def read(index):
        acc = doc['accessors'][index]
        view = doc['bufferViews'][acc['bufferView']]
        assert 'byteStride' not in view
        offset = 28+size+view.get('byteOffset',0)+acc.get('byteOffset',0)
        dtype = {5123:'<u2',5125:'<u4',5126:'<f4'}[acc['componentType']]
        n = {'SCALAR':1,'VEC2':2,'VEC3':3}[acc['type']]
        data = np.frombuffer(raw,dtype,acc['count']*n,offset).reshape(-1,n)
        assert np.isfinite(data).all()
        return data

    sections, positions = {}, []
    for part in mesh['primitives']:
        ids = read(part['indices']).reshape(-1,3)
        attrs = part['attributes']
        pos = read(attrs['POSITION'])
        normals = read(attrs['NORMAL'])
        uv = read(attrs['TEXCOORD_0'])
        assert np.allclose(np.linalg.norm(normals,axis=1),1,atol=1e-4)
        for data in (pos,uv):
            a,b,c = data[ids.T]
            area = np.cross(b-a,c-a)
            assert np.min(np.linalg.norm(area,axis=1) if area.ndim==2 else abs(area)) > 1e-12
        sections[doc['materials'][part['material']]['name']] = len(ids)
        positions.append(pos)
    assert set(sections)==set(FINISH)
    assert 10000 <= sum(sections.values()) == len(obj.data.polygons) <= 18000
    # glTF axes X, Z, -Y.
    xyz = np.concatenate(positions)
    assert np.allclose(xyz.min(axis=0),[-.65,0,-.65])
    assert np.allclose(xyz.max(axis=0),[.65,2.82,.65])
    print("Validated GLB",len(raw),"bytes",sections)


if __name__ == '__main__':
    obj = build()
    bpy.ops.export_scene.gltf(filepath=str(OUT),export_format='GLB',use_selection=True,
                              export_yup=True,export_normals=True,export_texcoords=True)
    check_export(obj)
