"""Original playable bodies modeled after Duck's five T_UI_Portrait paintings.
Run with blender -b --factory-startup --python-exit-code 1 -P Tools/blender/build_hero_bodies.py.
All dimensions in metres. Preserve the shared animated feet and shoulder pivots.
"""
import json
import sys
from math import cos, sin, pi, tau
from pathlib import Path

import bpy
import bmesh
from mathutils import Vector

sys.path.insert(0, str(Path(__file__).resolve().parent))
from build_wukong_creatures import clear_scene, join_and_export, OUT_DIR

# Enamel, edging, plumage, magic, cloak.
LOOKS = {
    'Aegis': ('222f43', 'e4ac49', 'f4c878', '62eaff', '172337'),
    'Strider': ('52687e', 'b5d4e5', 'e8ded1', '72dbff', '54687d'),
    'PyreSeer': ('902b17', 'ffc457', 'ffdaa2', 'ffa134', 'ad4218'),
    'UmbraBlade': ('403453', '9686b3', 'c6bed4', 'bb6bff', '493960'),
    'VerdantWarden': ('235337', 'b68939', 'f8d68c', '62ffab', '15472c'),
}
palette = {}


def material(name, hex_rgb, metal=0., rough=.54, glow=0.):
    color = [(int(hex_rgb[i:i+2], 16) / 255) ** 2.2 for i in (0, 2, 4)]
    name = 'M_' + name
    palette[name] = dict(color=color, metallic=metal, roughness=rough, emissive=glow)
    mat = bpy.data.materials.new(name)
    mat.diffuse_color = (*color, 1)
    mat.metallic, mat.roughness = metal, rough
    return mat


def ring(center, a, b, count=12):
    return [Vector(center) + Vector(a)*cos(i*tau/count) + Vector(b)*sin(i*tau/count)
            for i in range(count)]


def loft(rows, mat, bands=None, smooth=True):
    """Join closed contours. Use a material index per span for flush inlaid trim."""
    n = len(rows[0])
    verts = [v for row in rows for v in row]
    faces = [list(reversed(range(n)))]
    slots = [mat]
    for j in range(len(rows)-1):
        for i in range(n):
            a, b = j*n+i, j*n+(i+1)%n
            faces.append((a, b, b+n, a+n))
            slots.append((bands or {}).get(j, mat))
    faces.append(list(range(len(verts)-n, len(verts))))
    slots.append(mat)
    mesh = bpy.data.meshes.new('Panel')
    mesh.from_pydata(verts, [], faces)
    for m in dict.fromkeys(slots):
        mesh.materials.append(m)
    for poly, m in zip(mesh.polygons, slots):
        poly.material_index = mesh.materials.find(m.name)
        poly.use_smooth = smooth and len(poly.vertices) == 4
    bm = bmesh.new()
    bm.from_mesh(mesh)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces[:])
    bm.to_mesh(mesh)
    bm.free()
    obj = bpy.data.objects.new('Panel', mesh)
    bpy.context.collection.objects.link(obj)
    parts.append(obj)


def shell(profile, mat, bands=None, y=0, count=12):
    loft([ring((x,y,z), (rx,0,0), (0,ry,0), count) for z,x,rx,ry in profile], mat, bands)


def jewel(x, y, z, radius, frame, light, tilt=0., count=10):
    normal = Vector((cos(tilt), sin(tilt), 0))
    side = Vector((-sin(tilt), cos(tilt), 0))
    loft([ring(Vector((x,y,z)) + normal * (radius*d), side*radius*r,
               (0,0,radius*r), count) for d,r in [(-.52,.86),(0,1),(.19,.91),(.24,.71),(.41,.59)]],
         light, {0:frame,1:frame,2:frame})


def hood(cloth, trim, lining, count):
    # The opening projects over the brow, sweeps back at the jaw and closes behind the neck.
    rows = []
    for x, z, ry, rz, sweep in [
        (-.39,1.16,.025,.028,0), (-.26,1.19,.205,.205,0),
        (-.09,1.135,.323,.306,0), (.11,1.111,.367,.358,.065),
        (.234,1.114,.345,.338,.195), (.249,1.114,.341,.332,.20),
        (.243,1.111,.321,.308,.20), (.07,1.106,.306,.301,.08),
        (-.12,1.10,.228,.224,0)]:
        rows.append([(x+sweep*sin(a),ry*cos(a),z+rz*sin(a))
                     for a in (i*tau/count for i in range(count))])
    loft(rows, cloth, {4:trim,5:trim,6:lining,7:lining})


def helmet(plate, trim, light, horns):
    shell([(1.154,.115,.351,.327),(1.184,.115,.356,.33),(1.20,.115,.343,.32),
           (1.31,.10,.299,.285),(1.407,.085,.189,.18),(1.446,.08,.066,.066)],
          plate, {0:trim,1:trim}, count=12)
    jewel(.439,0,1.236,.053,trim,light)
    if horns:
        for s in (-1,1):
            profile = [(.23,1.29,.084),(.34,1.32,.071),(.37,1.335,.074),
                       (.401,1.35,.069),(.49,1.407,.047),(.555,1.492,.024),(.57,1.566,.004)]
            loft([ring((.105,s*y,z),(r,0,0),(0,-s*r*sin(i*.23),r*cos(i*.23)),7)
                  for i,(y,z,r) in enumerate(profile)],trim,{2:light})
    else:
        loft([ring((.095+.298*cos(a),0,1.105+.30*sin(a)),(0,.041,0),
                   (h*cos(a),0,h*sin(a)),6)
              for a,h in [(pi*i/16,.045+.106*sin(pi*(i-3)/13)) for i in range(4,16,2)]],trim)


def build(hero, colors):
    clear_scene()
    parts.clear()
    plate = material(hero+'Plate',colors[0],.58,.34)
    trim = material(hero+'Trim',colors[1],.78,.26)
    down = material(hero+'Down',colors[2])
    light = material(hero+'Light',colors[3],.05,.21,2.4)
    cloth = material(hero+'Cloth',colors[4])
    bill = material('PortraitBill','e98b2e',0,.31)
    dark = material('PortraitLeather','171320',.08,.34)
    hooded = hero in ('Strider','PyreSeer','UmbraBlade')
    # Cuirass, belt and collar. Leave room for the weapon hand on both sides.
    shell([(.245,-.02,.158,.164),(.308,-.045,.308,.274),(.378,-.047,.373,.328),
           (.406,-.045,.38,.336),(.461,-.04,.4,.35),(.48,-.04,.41,.356),
           (.612,-.025,.414,.36),(.744,.012,.35,.321),(.829,.05,.23,.239)],
          plate,{0:down,1:plate,2:trim,3:dark,4:trim},count=10)
    jewel(.387,0,.616,.114,trim,light,count=9)
    for s in (-1,1):
        shell([(.524,-.042,.135,.118),(.611,-.052,.212,.193),(.726,-.046,.222,.182),
               (.807,-.042,.177,.154),(.843,-.041,.148,.13),(.875,-.04,.063,.057)],
              trim if hero=='VerdantWarden' else plate,{3:trim},y=s*.39,count=8)
    shell([(.719,.036,.275,.289),(.787,.05,.349,.337),(.833,.05,.36,.342),
           (.868,.047,.304,.30),(.889,.049,.231,.224)],cloth if hooded else plate,
          {2:cloth if hooded else trim})
    if hooded:
        hood(cloth,trim,dark,14 if hero == "PyreSeer" else 16)
        if hero == 'PyreSeer':
            jewel(.356,0,1.224,.047,trim,light,count=5)
            # Flared standing collar, open at the bill.
            rows = []
            for r, h in [(.25,.925),(.392,1.026),(.405,1.048),(.375,1.04)]:
                rows.append([(.015+r*cos(a),r*sin(a),h-.126*(1+cos(a)))
                             for a in (i*tau/10 for i in range(10))])
            loft(rows,cloth,{2:trim})
        shell([(.783,.081,.294,.29),(.856,.085,.34,.33),(.936 if hero=='UmbraBlade' else .904,.078,.34,.312),
               (.969 if hero=='UmbraBlade' else .928,.078,.28,.28)],dark if hero=='UmbraBlade' else cloth)
    else:
        helmet(trim if hero=='VerdantWarden' else plate,trim,light,hero=='VerdantWarden')
    # Rounded cheeks and a tapered, double-lipped bill.
    shell([(.802,.091,.165,.169),(.875,.118,.263,.248),(.98,.132,.302,.28),
           (1.091,.125,.301,.29),(1.193,.098,.265,.26),(1.277,.103,.214,.193),(1.345,.089,.07,.065)],down)
    for z, depth in [(.968,.027),(1.009,.043)]:
        loft([ring((x,0,z+dz),(0,w,0),(0,0,depth*k),7)
              for x,w,dz,k in [(.358,.101,0,.83),(.462,.137,0,1),(.591,.132,-.009,.72),(.65,.083,-.01,.32)]],bill)
    for s in (-1,1):
        if hero=='Strider':
            loft([ring((x,s*y,1.09),(0,0,.028),(-.016,s*.013,0),4)
                  for x,y in [(.445,-.002),(.409,.162),(.301,.289),(.198,.316)]],dark)
            jewel(.404,s*.159,1.093,.084,trim,light,s*.36)
        else:
            jewel(.389,s*.139,1.085,.042,dark if hero=='Aegis' else down,dark if hero=='Aegis' else light,s*.39,8)
            if hero=='Aegis':
                jewel(.407,s*.145,1.099,.012,light,light,s*.4,5)
            loft([ring((x,s*y,z),(0,0,r),(r,0,0),5)
                  for x,y,z,r in [(.435,.049,1.113,.011),(.39,.142,1.15,.023),(.31,.23,1.158,.009)]],
                 cloth if hooded else trim)
    info = join_and_export(parts,'SM_DuckHero_'+hero,shift_min_z=False)
    assert info["tris"] < 1500
    assert info['bmin'][2] > .24 and info['bmax'][2] < 1.6


if __name__ == '__main__':
    parts = []
    for hero, colors in LOOKS.items():
        build(hero,colors)
    Path(OUT_DIR,'hero_palette.json').write_text(json.dumps(palette,indent=2)+'\n')
