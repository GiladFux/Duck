"""Run with blender -b --factory-startup -P Tools/blender/build_autumn.py.

Append -- preview to render a temporary contact sheet from the exported GLBs.
Design coordinates are metres, at 1:5 for Heartwood. All foliage is opaque
folded geometry. Use two-sided foliage materials for the open leaf surfaces.
"""
from math import sin, cos, tau
from pathlib import Path
from random import Random
import sys

import bpy
import numpy as np
from mathutils import Vector as V

OUT = Path(__file__).resolve().parents[2] / "AssetsStaging/Meshes"
REFERENCES = {"AmberMaple": "GoldenTree", "BlackPine": "StylizedTree",
              "Heartwood": "EldenGreatTree"}
COLORS = {
    "Bark": (.084, .032, .021), "BarkLight": (.245, .115, .055),
    "Amber": (.98, .165, .009), "Russet": (.46, .026, .006),
    "Honey": (1, .476, .027), "Pine": (.014, .092, .065),
    "Sage": (.116, .294, .155), "Gold": (1, .58, .046),
    "Sun": (1, .86, .32),
}
Z = V((0, 0, 1))
X = V((1, 0, 0))


def radial(a):
    return V((cos(a), sin(a), 0))


# Each scaffold starts at a spine joint. Its terminal fork is placed by
# azimuth, reach and elevation. The gaps between shelves expose the branches.
# Spine rows give x, y, height and radius.
MAPLE = [
    (0, 0, 0, .54), (.04, -.03, .39, .41), (.09, -.06, 1, .344),
    (.02, .02, 1.72, .308), (-.24, .14, 2.45, .288),
    (-.29, .19, 3, .254), (.07, .09, 3.59, .219),
    (.56, -.08, 4.08, .19), (.69, -.13, 4.62, .162),
    (.47, .06, 5.2, .13), (.65, .19, 5.85, .105),
    (1.12, .22, 6.46, .073), (1.28, .18, 7.03, .046)]
PINE = [
    (0, 0, 0, .46), (.04, -.04, .42, .362), (.15, -.05, 1.1, .29),
    (.24, .05, 1.76, .261), (.11, .21, 2.28, .242),
    (-.34, .27, 2.89, .216), (-.44, .19, 3.36, .188),
    (-.18, -.07, 3.82, .167), (.39, -.23, 4.25, .141),
    (.5, -.14, 4.72, .12), (.23, .15, 5.11, .096),
    (-.27, .17, 5.47, .08), (-.38, .06, 5.9, .063),
    (-.1, -.03, 6.31, .034)]
HEART = [
    (0, 0, -.443, 1.04), (0, 0, 0, .89), (.03, -.03, .53, .717),
    (.11, -.06, 1.03, .633), (.149, -.02, 1.55, .558),
    (.07, .047, 2.17, .521), (-.104, .09, 2.87, .506),
    (-.187, .105, 3.32, .534), (-.13, .043, 3.79, .488),
    (.15, -.11, 4.32, .419), (.33, -.19, 4.86, .339),
    (.27, -.13, 5.34, .268), (.024, .08, 5.87, .192),
    (-.18, .24, 6.34, .153), (-.133, .156, 6.87, .107),
    (.146, .072, 7.51, .077)]
BOUGHS = {
    "AmberMaple": [(4, 3.29, 2.44, 4.95), (5, .13, 3.98, 3.94),
                   (5, 1.92, 2.94, 5.16), (6, 5.05, 3, 4.81),
                   (7, 3.99, 2.87, 5.87), (7, 1.06, 3, 5.7),
                   (8, 2.72, 2.62, 6.41), (8, 5.91, 3.33, 5.42),
                   (9, 4.87, 2.05, 6.73), (10, 1.64, 1.83, 6.98),
                   (11, 3.12, 1.44, 7.37), (12, .06, 1.45, 7.5)],
    "BlackPine": [(4, .05, 2.88, 2.94), (5, 3.51, 2.59, 3.26),
                  (6, 1.72, 2.34, 3.79), (7, 5.1, 2.25, 3.94),
                  (8, .62, 2.13, 4.55), (9, 2.89, 2.22, 4.77),
                  (10, 4.15, 1.46, 5.11), (11, 6.11, 1.76, 5.54),
                  (11, 1.57, 1.26, 5.81), (12, 3.23, .96, 6.02),
                  (13, .19, .7, 6.35)],
    "Heartwood": [(6, 3.47, 2.93, 5.54), (7, .19, 2.85, 5.26),
                  (7, 2, 2.65, 5.75), (8, 4.96, 2.69, 5.62),
                  (8, 1, 2.79, 6.18), (8, 4, 2.64, 6.43),
                  (9, 2.81, 2.79, 6.21), (9, 5.73, 2.72, 6.29),
                  (10, 1.53, 2.38, 6.83), (10, 3.57, 2.14, 6.95),
                  (11, .37, 2, 7), (11, 4.71, 2.08, 7.03),
                  (12, 2.43, 1.88, 7.32), (13, 5.54, 1.6, 7.59),
                  (13, 3.83, 1.31, 7.5), (14, 1.25, 1.28, 7.65),
                  (15, 2.94, .85, 7.97), (15, .12, .86, 7.93)]}


class Tree:
    def __init__(self, name):
        self.name = name
        self.hero = name == "Heartwood"
        self.pine = name == "BlackPine"
        self.spine = HEART if self.hero else PINE if self.pine else MAPLE
        self.rand = Random(name).uniform
        self.points, self.faces, self.slots = [], [], []
        self.grooves = []

    def face(self, indices, slot):
        self.faces.append(indices)
        self.slots.append(slot)

    def wood(self, path, radii, sides, twist=.26, gold=False):
        # Parallel transport keeps ridges continuous through elbow bends.
        u = (path[1] - path[0]).orthogonal().normalized()
        phase = self.rand(0, tau)
        start = len(self.points)
        for i, (p, r) in enumerate(zip(path, radii)):
            axis = (path[min(i+1, len(path)-1)] - path[max(0, i-1)]).normalized()
            v = axis.cross(u).normalized()
            u = v.cross(axis)
            base = len(self.points)
            for k in range(sides):
                a = tau*k/sides
                b = a + twist*i/(len(path)-1)
                ridge = sin(5*a + phase) + .62*cos(9*a - phase + .14*i)
                scale = 1 + .095*ridge if sides >= 7 else 1
                self.points.append(p + (u*cos(b) + v*sin(b))*(r*scale))
                if i:
                    j, h = base+k, base+(k+1) % sides
                    slot = "Sun" if gold else "BarkLight" if sides >= 7 and ridge > .82 else "Bark"
                    self.face((j-sides, h-sides, h, j), slot)
        self.face(tuple(reversed(range(start, start+sides))), "Sun" if gold else "Bark")
        self.face(tuple(range(base, base+sides)), "Sun" if gold else "BarkLight")
        if self.hero and sides == 12:
            self.grooves.append((start, radii))

    def trunk(self):
        r = self.rand
        spine = [V(row[:3]) for row in self.spine]
        self.wood(spine, [row[3] for row in self.spine], 48 if self.hero else 22, 1.65)
        for i in range(12 if self.hero else 8):
            a = i*tau/(12 if self.hero else 8) + r(-.12,.12)
            reach = r(1.85, 3.06) if self.hero else r(.94,1.58)
            width = r(.22,.38) if self.hero else r(.121,.21)
            path = [radial(a+.38)*width + Z*width*6,
                    radial(a+.18)*width*2 + Z*width*3.1,
                    radial(a)*width*2.7 + Z*width*1.45,
                    radial(a-.12)*reach*.62 + Z*width*.64,
                    radial(a-.04)*reach*.81 + Z*width*.35,
                    radial(a+.07)*reach + Z*(-.31 if self.hero else .017)]
            self.wood(path, [width*f for f in (.67,1,.95,.68,.39,.08)], 12 if self.hero else 7)
            self.wood([path[3], path[4]+radial(a+1.6)*.2,
                       path[5]+radial(a+1.32)*.34], [width*.41,width*.22,.012], 6)
            if self.hero:
                # Strands wrap up from individual root buttresses. Vary their
                # burial in the trunk so only portions of the vein glow.
                ridge, vein, widths = [], [], []
                for j in range(1, 10+i%5):
                    d = radial(a+.21*j+.14*sin(i+j*1.13))
                    w = width*(1-.057*j)
                    p = spine[j]+d*(self.spine[j][3]-.52*w)
                    ridge.append(p)
                    widths.append(w)
                    vein.append(p+d*w*(.97+.105*sin(j*2+i)))
                self.wood(ridge, widths, 11, 1.4)
                self.fissure(vein, widths, i)
        self.flutes(spine)
        for joint, a, reach, height in BOUGHS[self.name]:
            self.branch(spine[joint], a, reach, height, self.spine[joint][3])

        self.inlay()

    def inlay(self):
        # Follow the actual surface rings down the great boughs and roots.
        # Raised threads of bark shelter thin slivers of light.
        for seed,(start, radii) in enumerate(self.grooves):
            for lane in range(5):
                path, sizes = [], []
                for i, (w, w2) in enumerate(zip(radii, radii[1:])):
                    for j in range(4):
                        f = j*.25
                        angle = seed + 2.4*lane + .41*sin((i+f)*2 + lane)
                        index = int(angle)
                        def edge(row):
                            first = start+12*row
                            return self.points[first+index%12].lerp(
                                self.points[first+(index+1)%12], angle-index)
                        path.append(edge(i).lerp(edge(i+1),f))
                        sizes.append((w*(1-f)+w2*f)*(.089+.036*cos(i*3+j+seed)))
                sizes[0] = sizes[-1] = .001
                gold = lane == seed%5
                self.wood(path, [s*.53 if gold else s for s in sizes], 5, gold=gold)

    def fissure(self, vein, widths, seed):
        # Split a seam down its length into uneven, tapering rivulets.
        rng = Random(seed).uniform
        path, sizes = [], []
        for i, (start, end) in enumerate(zip(vein,vein[1:])):
            tangent = Z.cross(start).normalized()
            for j in range(5):
                w = widths[i]
                lateral = tangent*w*(rng(-.21,.21)+.16*sin(i*5+j))
                path.append(start.lerp(end,j/5) + lateral)
                sizes.append(w*rng(.028,.105))
                if j == 2:
                    side = tangent*w*rng(.37,.71)*(-1 if i%2 else 1)
                    self.wood([path[-1],path[-1]+side+Z*.14,
                               end+side*1.25],[w*.043,w*.022,.001],4,gold=True)
        sizes[0] = sizes[-1] = .001
        self.wood(path, sizes, 5, gold=True)

    def flutes(self, spine):
        # Narrow bark folds curve in and out of the cambium. Sink both ends.
        n = 26 if self.hero else 8
        for i in range(n):
            a = tau*i/n
            last = 6+i%6
            path, widths = [], []
            for j in range(last):
                index = j+1 if self.hero else j
                center = spine[index]
                radius = self.spine[index][3]
                wave = a + .228*j + .21*sin(i+j*1.34)
                bury = .72 if j in (0,last-1) else .99+.066*cos(i*7+j)
                path.append(center + radial(wave)*(radius*bury))
                widths.append(radius*(.15+.044*sin(i+2*j)))
            self.wood(path,widths,8 if self.hero else 5,.9)

    def branch(self, p, a, reach, height, radius):
        r = self.rand
        d, side = radial(a), radial(a+tau/4)
        bend = r(-.52,.52)
        rise = Z*(height-p.z)
        path = [p]
        for i, f in enumerate((.145,.29,.47,.68,.81,1)):
            lift = (.13,.09,-.07,-.15,-.13,0) if self.pine else (.14,.245,.087,-.14,-.15,0)
            path.append(p+d*reach*f + side*(bend*sin(f*5)+r(-.085,.085))
                        + rise*f + Z*(lift[i]+r(-.056,.056)))
        width = min(radius*.86, .089*reach if self.hero else .054*reach)
        self.wood(path, [width*f for f in (1,.91,.78,.67,.49,.36,.174)],
                  12 if self.hero else 7, .68)
        # Side forks and short deadwood spurs break the silhouette under each shelf.
        spur = path[2] + side*.32 + d*.21 + Z*.19
        self.wood([path[2], spur, spur+d*.31+Z*.22], [width*.39,width*.2,.009], 5)
        n = 6 if self.hero else 5 if self.pine else 4
        for j in range(n):
            base = path[7-n+j]
            angle = a + (-1 if j%2 else 1)*r(.84,1.57)*(1-j/n*.56)
            if j == n-1:
                angle = a
            direction = radial(angle)
            size = r(.72,1.12)*min(1,.64+.21*reach)
            end = base + direction*size*.79
            end.z = height + (r(-.09,.125) if self.pine else r(-.28,.36))
            mid = base.lerp(end,.49)+side*r(-.18,.18)+Z*r(-.18,.065)
            self.wood([base,mid,end],[width*.347,width*.192,.013], 5)
            count = 7 if self.hero else 5
            for k in range(count):
                origin = mid.lerp(end, k/(count-1))
                b = angle + (1 if k%2 else -1)*r(.64,1.98)*(1-.8*k/count)
                tip = origin + radial(b)*r(.32,.69)*size
                tip.z += r(.03,.22) if self.pine else r(-.34,.39)
                if not self.pine and not self.hero:
                    tip += X*.39 - Z*.085
                elbow = origin.lerp(tip,.52)+Z*r(.07,.22)+side*r(-.11,.11)
                self.wood([origin,elbow,tip],[.018,.012,.005], 3)
                self.spray(elbow, tip, b, size)
                if self.hero and r(0,1)<.28:
                    pendulum = tip - Z*r(.57,1.61) + X*.13
                    self.wood([tip,pendulum],[.011,.003],3, gold=True)
                    self.spray(tip,pendulum,b,.61)

    def spray(self, start, end, a, size):
        r = self.rand
        light = r(-.28,.28)
        count = 29 if self.hero else 13
        for j in range(count):
            f = j/(count-1)
            p = start.lerp(end,f)
            theta = a + j*2.39996 + r(-.38,.38)
            tilt = r(-.38, .83) if self.pine else r(-.88,.79)
            d = radial(theta) + Z*tilt
            if not self.hero and not self.pine:
                d += X*.54
            length = size*r(.22,.465) * (.73 if self.hero else 1 if self.pine else 1.25)
            d.normalize()
            wing = (Z.cross(d).normalized()+Z*r(-.87,.87)).normalized()
            mid = p + d*length*.51 + Z*length*.114
            tip = p + d*length
            idx = len(self.points)
            score = light + tilt*.43 + r(-.24,.24)
            if self.pine:
                slot = "Sage" if score>.245 else "Pine"
                self.points.append(p)
                for k in range(5):
                    target = tip + wing*length*(k-2)*.249 + Z*length*r(-.15,.15)
                    # Stagger each blade so the tips separate in silhouette.
                    edge = p + (target-p)*.41 - wing*length*.16
                    self.points.extend([edge, target])
                    self.face((idx,idx+1+k*2,idx+2+k*2),slot)
            elif self.hero:
                score += .23*(p.z-6.8)
                slot = "Sun" if score>.41 else "Gold" if score>-.19 else "Honey"
                self.points.extend([p,mid,tip,p+d*length*.46-wing*length*.25,
                                    p+d*length*.46+wing*length*.25])
                for h,k in ((0,3),(3,2),(2,4),(4,0)):
                    self.face((idx+1,idx+h,idx+k),slot)
            else:
                score += (p.z-6)*.14
                slot = "Honey" if score>.34 else "Russet" if score<-.205 else "Amber"
                # Five palmate points, cut deeply back between the lobes.
                self.points.append(p)
                outline = ((-.54,.28),(-.21,.31),(-.46,.77),(-.14,.53),
                           (0,1),(.14,.53),(.46,.77),(.21,.31),(.54,.28))
                if j%2 == 0:
                    outline = outline[2:-2]
                for x,y in outline:
                    self.points.append(p + (wing*x + d*y + Z*(.105 if abs(x)<.22 else -.08))*length)
                for k in range(len(outline)-1):
                    self.face((idx,idx+k+1,idx+k+2),slot)


def read_mesh(name):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.gltf(filepath=str(OUT / f"SM_{name}.glb"))
    obj, = bpy.context.scene.objects
    assert obj.type == 'MESH' and obj.matrix_world.is_identity
    return obj


def bounds(obj):
    return np.array(obj.bound_box)[[0,6]]


def material(slot):
    m = bpy.data.materials.new("M_"+slot)
    m.use_nodes = True
    color = (*COLORS[slot], 1)
    m.diffuse_color = color
    bsdf = m.node_tree.nodes.get("Principled BSDF")
    bsdf.inputs["Base Color"].default_value = color
    bsdf.inputs["Roughness"].default_value = .82
    if slot in ("Sun","Gold"):
        bsdf.inputs["Emission Color"].default_value = color
        bsdf.inputs["Emission Strength"].default_value = 2.2 if slot == "Sun" else .38
    return m


def build(name, reference):
    target = bounds(read_mesh(reference))
    bpy.ops.wm.read_factory_settings(use_empty=True)
    tree = Tree(name)
    tree.trunk()
    points = np.array(tree.points)* (5 if tree.hero else 1)
    # Fit the crown to the old bounds without translating the root collar.
    if not tree.hero:
        points[:,2] = np.maximum(points[:,2],0)
    if name == "AmberMaple":
        # Bend the leader and all its sprays consistently downwind.
        points[:,0] += .39*np.maximum(points[:,2]-4.25,0)**1.15
    for axis in range(3):
        v = points[:,axis]
        for sign in (-1,1):
            extent = max(v*sign)
            if extent > 0:
                excess = np.maximum(0, (v*sign/extent-.32)/.68)
                v += excess**1.5*(target[int(sign>0),axis] - sign*extent)
    mesh = bpy.data.meshes.new("SM_"+name)
    mesh.from_pydata(points.tolist(), [], tree.faces)
    obj = bpy.data.objects.new(mesh.name,mesh)
    bpy.context.collection.objects.link(obj)
    bpy.context.view_layer.objects.active = obj
    obj.select_set(True)
    used = set(tree.slots)
    slots = [slot for slot in COLORS if slot in used]
    for slot in slots:
        mesh.materials.append(material(slot))
    for poly,slot in zip(mesh.polygons,tree.slots):
        poly.material_index = slots.index(slot)
        poly.use_smooth = len(poly.vertices)==4
    mesh.update()
    assert not mesh.validate()
    bpy.ops.object.mode_set(mode='EDIT')
    bpy.ops.mesh.select_all(action='SELECT')
    bpy.ops.uv.smart_project(angle_limit=1.35, island_margin=.00015, margin_method='ADD',
                             rotate_method='AXIS_ALIGNED_Y')
    bpy.ops.object.mode_set(mode='OBJECT')
    obj.modifiers.new("Triangulate",'TRIANGULATE')
    file = OUT / f"SM_{name}.glb"
    bpy.ops.export_scene.gltf(filepath=str(file),export_format='GLB',use_selection=True,
                              export_apply=True,export_yup=True,export_cameras=False,
                              export_lights=False)
    obj = read_mesh(name)
    mesh = obj.data
    assert np.allclose(bounds(obj),target,atol=.0001), (bounds(obj),target)
    assert mesh.uv_layers and set(m.name for m in mesh.materials)=={"M_"+s for s in slots}
    assert all(p.area > 1e-10 and len(p.vertices)==3 for p in mesh.polygons)
    if tree.hero:
        assert len(mesh.polygons) >= 100000
    else:
        assert 12000 <= len(mesh.polygons) <= 28000
    print("VERIFIED", name, len(mesh.polygons), "tris",file.stat().st_size,"bytes",
          list(mesh.materials.keys()),bounds(obj), "min area",min(p.area for p in mesh.polygons),flush=True)


def preview():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    scene.render.engine = 'CYCLES'
    scene.cycles.samples = 8
    scene.cycles.max_bounces = 1
    scene.cycles.use_denoising = False
    scene.world = bpy.data.worlds.new("Slate")
    scene.world.color = (.22,.255,.305)
    for i,name in enumerate(REFERENCES):
        bpy.ops.import_scene.gltf(filepath=str(OUT / f"SM_{name}.glb"))
        obj = bpy.context.active_object
        scale = 8/obj.dimensions.z
        obj.scale *= scale
        obj.location.x = (i-1)*8.85
    bpy.ops.object.light_add(type='SUN',rotation=(.8,-.62,-.35))
    bpy.context.object.data.energy = 4
    bpy.ops.object.light_add(type='SUN',rotation=(-1,.6,.2))
    bpy.context.object.data.energy = 2
    bpy.ops.object.camera_add()
    cam = scene.camera = bpy.context.object
    cam.data.type = 'ORTHO'
    cam.data.ortho_scale = 27
    scene.render.resolution_x,scene.render.resolution_y = 1920,700
    for index,pos in enumerate(((0,-34,4),(0,34,16))):
        cam.location = pos
        cam.rotation_euler = (V((0,0,3.87))-cam.location).to_track_quat('-Z','Y').to_euler()
        scene.render.filepath = f"/tmp/duck-autumn-{index}.png"
        bpy.ops.render.render(write_still=True)


if __name__ == "__main__":
    assert bpy.app.background
    if "preview" in sys.argv:
        preview()
    else:
        for key, source in REFERENCES.items():
            build(key, source)
