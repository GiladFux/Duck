"""Paints the title logo: the word "Duck" sawn from a thick board, in a mallard's colours, with a duck sitting in the u.

    blender -b --factory-startup -P Tools/blender/build_title_logo.py

Writes AssetsStaging/Textures/UI/T_UI_Logo.png. Import it with Tools/unreal/import_lettering.py.
"""
import math
import random
import sys
from pathlib import Path

import bmesh
import bpy
from mathutils import Matrix, Vector

ROOT = Path(__file__).resolve().parents[2]
FONT = ROOT / "AssetsStaging/Fonts/DuckCarved-Bold.ttf"
OUT = ROOT / "AssetsStaging/Textures/UI/T_UI_Logo.png"
SIZE = (1536, 640)

GREEN, RING, CHEST, BARK = (18, 112, 84), (246, 240, 224), (168, 84, 44), (46, 26, 12)
WHITE, BILL, INK = (250, 246, 236), (242, 146, 26), (24, 20, 18)


def linear(rgb):
    return tuple(((c / 255 + 0.055) / 1.055) ** 2.4 if c > 10 else c / 255 / 12.92 for c in rgb) + (1.0,)


def paint(name, rgb):
    mat = bpy.data.materials.new(name)
    mat.use_nodes = True
    shader = mat.node_tree.nodes["Principled BSDF"]
    shader.inputs["Base Color"].default_value = linear(rgb)
    shader.inputs["Roughness"].default_value = 0.75
    return mat


def solid(name, verts, faces, mat):
    mesh = bpy.data.meshes.new(name)
    mesh.from_pydata(verts, [], faces)
    mesh.update()
    obj = bpy.data.objects.new(name, mesh)
    bpy.context.collection.objects.link(obj)
    mesh.materials.append(mat)
    return obj


def ball(name, at, size, mat, turn=(0, 0, 0), detail=2, chop=0.0):
    bpy.ops.mesh.primitive_ico_sphere_add(subdivisions=detail, radius=1, location=at, rotation=turn)
    obj = bpy.context.object
    obj.name, obj.scale = name, size
    rng = random.Random(name)
    for v in obj.data.vertices:
        v.co *= 1 + rng.uniform(-chop, chop)
    obj.data.materials.append(mat)
    return obj


def letters():
    """One object a letter, cut into three painted bands by two level saw lines"""
    font = bpy.data.fonts.load(str(FONT))
    out, left = [], 0.0
    for index, char in enumerate("Duck"):
        curve = bpy.data.curves.new(char, "FONT")
        curve.body, curve.font, curve.size = char, font, 4.0
        curve.extrude, curve.bevel_depth, curve.bevel_resolution, curve.resolution_u = 0.42, 0.075, 0, 1
        obj = bpy.data.objects.new(char, curve)
        bpy.context.collection.objects.link(obj)
        bpy.context.view_layer.update()
        mesh = bpy.data.meshes.new_from_object(obj)
        bpy.data.objects.remove(obj)
        solid_letter = bpy.data.objects.new(char, mesh)
        bpy.context.collection.objects.link(solid_letter)
        xs = [v.co.x for v in mesh.vertices]
        shift = left - min(xs)
        for v in mesh.vertices:
            v.co.x += shift
        left += max(xs) - min(xs) + 0.16
        out.append(solid_letter)
    return out


def band(obj, mats, low, high):
    obj.data.materials.clear()  # Clearing also resets the faces' slots, so it comes first
    for mat in mats:
        obj.data.materials.append(mat)
    bm = bmesh.new()
    bm.from_mesh(obj.data)
    for y in (low, high):
        bmesh.ops.bisect_plane(bm, geom=bm.verts[:] + bm.edges[:] + bm.faces[:], plane_co=(0, y, 0), plane_no=(0, 1, 0))
    bm.normal_update()
    for face in bm.faces:
        y = face.calc_center_median().y
        face.material_index = 0 if y > high else 1 if y > low else 2
        face.smooth = False
    bm.to_mesh(obj.data)
    bm.free()


def duck(at, size):
    white, bill, ink = paint("Down", WHITE), paint("Bill", BILL), paint("Ink", INK)
    parts = [ball("Head", (0, 0.62, 0), (0.62, 0.60, 0.58), white, detail=2, chop=0.02),
             ball("Body", (0.10, -1.05, -0.12), (0.66, 1.30, 0.60), white, detail=2, chop=0.03)]
    # A broad bill, turned a little to its left
    top = [(-0.30, 0.02, 0.0), (0.30, 0.02, 0.0), (0.34, -0.02, 0.52), (0.18, -0.05, 0.72), (-0.18, -0.05, 0.72), (-0.34, -0.02, 0.52)]
    rise = [(-0.17, 0.20, 0.0), (0.17, 0.20, 0.0), (0.12, 0.08, 0.46), (-0.12, 0.08, 0.46)]
    under = [(x * 0.86, y - 0.15, z * 0.92) for x, y, z in top]
    n = len(top) + len(rise)
    faces = [(6, 7, 8, 9), (0, 6, 9, 5), (7, 1, 2, 8), (9, 8, 3, 4), (5, 9, 4), (8, 2, 3), (0, 1, 7, 6)]
    faces += [((i + 1) % 6, i, n + i, n + (i + 1) % 6) for i in range(6)] + [tuple(n + i for i in range(5, -1, -1))]
    beak = solid("Beak", top + rise + under, faces, bill)
    beak.location = (0.03, 0.50, 0.44)
    parts.append(beak)
    for side in (-1, 1):
        parts.append(ball(f"Eye{side}", (0.27 * side, 0.80, 0.47), (0.085, 0.105, 0.06), ink, detail=2))
    # Three stiff feathers on the crown
    for i, lean in enumerate((-0.35, 0.0, 0.3)):
        tuft = solid(f"Tuft{i}", [(-0.10, 0, -0.06), (0.10, 0, -0.06), (0, 0, 0.12), (lean * 0.8, 0.27 - abs(lean) * 0.25, -0.05)],
                     [(0, 1, 3), (1, 2, 3), (2, 0, 3), (0, 2, 1)], white)
        tuft.location = (lean * 0.22, 1.16, 0)
        parts.append(tuft)
    place = Matrix.Translation(at) @ Matrix.Rotation(math.radians(-7), 4, "Z") @ Matrix.Rotation(math.radians(20), 4, "Y") @ Matrix.Scale(size, 4)
    bpy.context.view_layer.update()
    for part in parts:
        part.matrix_world = place @ part.matrix_world


def main():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    mats = [paint("Green", GREEN), paint("Ring", RING), paint("Chest", CHEST)]
    word = letters()
    turns, lifts = (1.6, -1.2, 1.0, -1.8), (0.0, 0.05, -0.04, 0.03)
    for obj, turn, lift in zip(word, turns, lifts):
        # Each letter carries its own ring at the height of a duck's neck.
        band(obj, mats, 1.06, 1.30)
        mid = sum((Vector(c) for c in obj.bound_box), Vector()) / 8
        obj.matrix_world = Matrix.Translation(Vector((0, lift, 0))) @ Matrix.Translation(mid) @ Matrix.Rotation(math.radians(turn), 4, "Z") @ Matrix.Translation(-mid)
    bpy.context.view_layer.update()
    u = [word[1].matrix_world @ Vector(c) for c in word[1].bound_box]
    x0, x1, top = min(c.x for c in u), max(c.x for c in u), max(c.y for c in u)
    duck(Vector(((x0 + x1) * 0.5, top - 0.12, 0.05)), 0.74)

    corners = [obj.matrix_world @ Vector(c) for obj in scene.objects if obj.type == "MESH" for c in obj.bound_box]
    lo = Vector((min(c.x for c in corners), min(c.y for c in corners), 0))
    hi = Vector((max(c.x for c in corners), max(c.y for c in corners), 0))
    mid = (lo + hi) * 0.5
    camera = bpy.data.objects.new("Camera", bpy.data.cameras.new("Camera"))
    scene.collection.objects.link(camera)
    camera.data.lens = 85
    span = max(hi.x - lo.x, (hi.y - lo.y) * SIZE[0] / SIZE[1]) * 1.06
    away = span * camera.data.lens / camera.data.sensor_width
    # Slightly from below and the right, so the thickness of the board shows
    eye = mid + Vector((0.13, -0.17, 1.0)).normalized() * away
    back = (eye - mid).normalized()
    right = Vector((0, 1, 0)).cross(back).normalized()
    camera.matrix_world = Matrix.Translation(eye) @ Matrix((right, back.cross(right), back)).transposed().to_4x4()
    scene.camera = camera
    for name, energy, turn, colour in (("Sun", 2.5, (-0.75, 0.5, 0), (1, 0.95, 0.86)), ("Fill", 0.5, (0.7, -0.6, 0), (0.72, 0.86, 1))):
        light = bpy.data.objects.new(name, bpy.data.lights.new(name, "SUN"))
        light.data.energy, light.data.color, light.data.angle = energy, colour, 0.05
        light.rotation_euler = turn
        scene.collection.objects.link(light)
    world = bpy.data.worlds.new("World")
    world.use_nodes = True
    world.node_tree.nodes["Background"].inputs[0].default_value = (0.62, 0.70, 0.74, 1)
    world.node_tree.nodes["Background"].inputs[1].default_value = 0.42
    scene.world = world
    scene.render.engine = "CYCLES"
    scene.cycles.samples, scene.cycles.use_denoising = 96, True
    scene.view_settings.view_transform = "Standard"
    scene.render.film_transparent = True
    scene.render.image_settings.file_format, scene.render.image_settings.color_mode = "PNG", "RGBA"
    scene.render.resolution_x, scene.render.resolution_y, scene.render.resolution_percentage = *SIZE, 100
    OUT.parent.mkdir(parents=True, exist_ok=True)
    scene.render.filepath = str(OUT)
    bpy.ops.render.render(write_still=True)
    print(f"[Duck] Wrote {OUT}")


try:
    main()
except Exception:
    import traceback
    traceback.print_exc()
    sys.exit(1)
