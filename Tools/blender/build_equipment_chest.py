"""Run in background Blender with --factory-startup. Units are metres, +X faces front."""

from pathlib import Path
import math

import bpy
import bmesh


OUT = Path(__file__).resolve().parents[2] / "AssetsStaging" / "Meshes"
NAVY, TEAL, BRASS, CRYSTAL, IVORY = range(5)
PALETTE = [
    ("Navy", "10233B"), ("Teal", "078D88"), ("Brass", "F6B84B"),
    ("Crystal", "53FCFF"), ("Ivory", "FFE7A2"),
]


def material(label, rgb):
    mat = bpy.data.materials.new("M_Equipment" + label)
    mat.use_nodes = True
    bsdf = mat.node_tree.nodes.get("Principled BSDF")
    srgb = [n / 255 for n in bytes.fromhex(rgb)]
    color = tuple(n / 12.92 if n <= .04045 else ((n + .055) / 1.055) ** 2.4 for n in srgb) + (1,)
    mat.diffuse_color = color
    bsdf.inputs["Base Color"].default_value = color
    bsdf.inputs["Metallic"].default_value = .62 if label == "Brass" else .16
    bsdf.inputs["Roughness"].default_value = .32
    if label == "Crystal":
        bsdf.inputs["Emission Color"].default_value = color
        bsdf.inputs["Emission Strength"].default_value = 2
    return mat


def chamfer(x, y, c, z):
    return [(x, y-c, z), (x-c, y, z), (-x+c, y, z), (-x, y-c, z),
            (-x, -y+c, z), (-x+c, -y, z), (x-c, -y, z), (x, -y+c, z)]


class Part:
    def __init__(self):
        self.verts, self.faces = [], []

    def loft(self, rings, styles, bottom=NAVY, top=NAVY):
        """Join profile loops. Adjacent offset loops form the single-segment bevels."""
        start, n = len(self.verts), len(rings[0])
        assert len(styles) == len(rings) - 1
        self.faces.append((bottom, list(range(start + n - 1, start - 1, -1))))
        for level, loop in enumerate(rings):
            assert len(loop) == n
            self.verts.extend(loop)
            if level == 0:
                continue
            style = styles[level-1]
            for i in range(n):
                a, b = start + i, start + (i + 1) % n
                self.faces.append((style if isinstance(style, int) else style[i], [a, b, b+n, a+n]))
            start += n
        self.faces.append((top, list(range(start, start+n))))

    def bridge(self, outline, x0, x1, sides, ends):
        self.loft([[(x, y, z) for y, z in outline] for x in (x0, x1)], [sides], ends, ends)

    def export(self, suffix, mats, offset=0):
        name = "SM_EquipmentChest_" + suffix
        mesh = bpy.data.meshes.new(name)
        # Material order is identical in both GLBs for the runtime material overrides.
        self.faces.sort(key=lambda face: face[0])
        mesh.from_pydata([(x + offset, y, z) for x, y, z in self.verts], [], [f for _, f in self.faces])
        for mat in mats:
            mesh.materials.append(mat)
        for poly, (slot, _) in zip(mesh.polygons, self.faces):
            poly.material_index = slot
        bm = bmesh.new()
        bm.from_mesh(mesh)
        bmesh.ops.recalc_face_normals(bm, faces=list(bm.faces))
        assert all(e.is_manifold for e in bm.edges)
        bm.to_mesh(mesh)
        bm.free()
        obj = bpy.data.objects.new(name, mesh)
        bpy.context.collection.objects.link(obj)
        bpy.ops.object.select_all(action="DESELECT")
        bpy.context.view_layer.objects.active = obj
        obj.select_set(True)
        bpy.ops.object.mode_set(mode="EDIT")
        bpy.ops.mesh.select_all(action="SELECT")
        bpy.ops.uv.smart_project(angle_limit=math.radians(58), island_margin=.012)
        bpy.ops.object.mode_set(mode="OBJECT")
        mesh.calc_loop_triangles()
        tris = len(mesh.loop_triangles)
        assert tris < 500 and min(t.area for t in mesh.loop_triangles) > 1e-8
        assert mesh.uv_layers and {p.material_index for p in mesh.polygons} == set(range(5))
        bounds = [(round(min(axis), 4), round(max(axis), 4)) for axis in zip(*obj.bound_box)]
        print(name, tris, "tris, XYZ bounds", bounds, "UVs", len(mesh.uv_layers))
        bpy.ops.export_scene.gltf(filepath=str(OUT / (name + ".glb")), export_format="GLB",
                                  use_selection=True, export_apply=True, export_yup=True, export_normals=True)
        return obj


def make_base():
    base = Part()
    # Armoured corner bevels, bright rim, recessed open cavity.
    base.loft([chamfer(*row) for row in [
        (.31,.52,.08,0), (.37,.575,.09,.055), (.37,.575,.09,.115),
        (.342,.55,.082,.135), (.342,.55,.082,.473), (.37,.575,.09,.488),
        (.37,.575,.09,.535), (.354,.56,.09,.56), (.292,.498,.07,.56),
        (.275,.48,.065,.145)]],
        [NAVY, BRASS, IVORY, [BRASS, TEAL]*4, NAVY, BRASS, IVORY, NAVY, NAVY])
    for sign in (-1, 1):
        # A cyan cut stone set in a gold kite-shaped bezel on every face.
        for side in (True, False):
            depth = .55 if side else .342
            def kite(d, w, h):
                loop = [(sign*(depth+d), y, .304+z) for y,z in [(w,0),(0,h),(-w,0),(0,-h)]]
                return [(y,x,z) for x,y,z in loop] if side else loop
            base.loft([kite(-.01,.158,.18), kite(.022,.158,.18), kite(.036,.133,.15),
                       kite(.037,.10,.117), kite(.065,.048,.063)],
                      [NAVY, BRASS, NAVY, CRYSTAL], top=CRYSTAL)
        # Twin brass pinions point to the centre clasp on the front and rear.
        for wing in (-1, 1):
            profile = [(.083,.324), (.18,.401), (.414,.438), (.36,.356),
                       (.26,.321), (.341,.321), (.285,.258), (.114,.265)]
            base.bridge([(wing*y,z) for y,z in profile], sign*.338, sign*.363,
                        [IVORY,IVORY,BRASS,NAVY,IVORY,BRASS,NAVY,NAVY], BRASS)
            y = .417 * wing
            base.bridge([(y-.033,.108),(y+.033,.108),(y+.033,.491),(y-.033,.491)],
                        sign*.337, sign*.356, BRASS, NAVY)
    return base


def make_lid():
    lid = Part()
    lid.loft([chamfer(*row) for row in [
        (.365,.57,.09,0), (.365,.57,.09,.035), (.36,.565,.09,.045),
        (.36,.565,.09,.105), (.255,.525,.068,.199), (.215,.50,.06,.21)]],
        [NAVY, IVORY, [BRASS,TEAL]*4, [BRASS,TEAL]*4, BRASS], top=TEAL)
    for sign in (-1, 1):
        # Raised transverse bindings echo the lower clasp straps.
        contour = [(-.37,.01),(-.37,.11),(-.257,.219),(.257,.219),(.37,.11),(.37,.01)]
        lid.loft([[(x, sign*y, z) for x,z in contour] for y in (.373,.46)],
                 [[BRASS,IVORY,BRASS,IVORY,BRASS,NAVY]], NAVY, NAVY)
        # Double-sided luminous rank marks and inset latch.
        lid.bridge([(-.12,.042),(.12,.042),(.08,.094),(-.08,.094)],
                   sign*.35, sign*.369, BRASS, CRYSTAL)
        for wing in (-1,1):
            lid.bridge([(wing*y,z) for y,z in [(.135,.048),(.26,.048),(.301,.09),(.175,.09)]],
                       sign*.35, sign*.368, NAVY, BRASS)
        # Gold sockets for the arched carrying grip.
        lid.loft([[(x,sign*(.225+y),z) for x,y in [(-w,-h),(w,-h),(w,h),(-w,h)]]
                  for w,h,z in [(.108,.068,.2),(.108,.068,.233),(.08,.055,.268)]],
                 [NAVY,BRASS], top=IVORY)
    handle = [(-.267,.245),(-.267,.359),(-.198,.426),(.198,.426),(.267,.359),(.267,.245),
              (.181,.245),(.181,.323),(.155,.348),(-.155,.348),(-.181,.323),(-.181,.245)]
    lid.bridge(handle, -.052, .052, [BRASS,IVORY,BRASS,IVORY,BRASS,NAVY,BRASS,BRASS,NAVY,BRASS,BRASS,NAVY], NAVY)
    lid.bridge([(-.136,.342),(.136,.342),(.136,.431),(-.136,.431)], -.058,.058,
               [NAVY,BRASS,TEAL,BRASS], TEAL)
    return lid


if __name__ == "__main__":
    bpy.ops.wm.read_factory_settings(use_empty=True)
    materials = [material(*spec) for spec in PALETTE]
    make_base().export("Base", materials)
    # Closed mount is (-37, 0, 56) cm. Preserve the hinge pivot in the GLB.
    lid = make_lid().export("Lid", materials, offset=.37)
    lid.location = (-.37, 0, .56)
