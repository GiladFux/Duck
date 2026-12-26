"""Pieces that belong to the shape of a map (Docs/MAPS.md): jump pad, chain link, broken giant ring.

  blender --background --factory-startup --python-exit-code 1 --python Tools/blender/build_map_pieces.py [-- preview.png]
Same conventions as build_campaign_biome_assets.py: metres, +X forward, lowest point of what stands at Z = 0.
Import with Tools/unreal/import_map_pieces.py.
"""
import math
import random
import sys
from pathlib import Path

import bpy

sys.path.insert(0, str(Path(__file__).resolve().parent))
from build_campaign_biome_assets import TAU, MeshBuilder  # noqa: E402


def jump_pad():
    """Low enough to walk over without collision. The arrows float the way the flight goes, +X."""
    mb = MeshBuilder("SM_JumpPad", ["M_CragRock", "M_FrostGlow"])
    for i in range(10):
        a = TAU * (i + .5) / 10
        mb.box((math.cos(a) * 1.72, math.sin(a) * 1.72, .05), (.52, .98, .24 + .05 * (i % 2)), "M_CragRock", rot=(0, 0, a), bevel=.06)
    mb.prism((0, 0, .03), 1.5, 1.5, .12, 20, "M_CragRock", bevel=.02)
    mb.loft([[(math.cos(TAU * i / 24) * r, math.sin(TAU * i / 24) * r, z) for i in range(24)]
             for r, z in ((1.46, .08), (1.46, .125), (1.28, .125), (1.28, .08))], "M_FrostGlow", loop=True)
    for i in range(4):
        a = TAU * (i + .5) / 4
        mb.prism((math.cos(a) * 1.78, math.sin(a) * 1.78, .55), .13, .03, .75, 4, "M_FrostGlow", bevel=0)

    def arrow(x, z, size, pitch):
        c, s = math.cos(pitch), math.sin(pitch)
        shape = [(.62, 0), (-.1, .62), (-.42, .62), (.3, 0), (-.42, -.62), (-.1, -.62)]
        rings = [[(x + (px * c) * size, py * size, z + (px * s) * size + lift) for px, py in shape] for lift in (0., .06 * size)]
        # The notch makes the outline concave: build it as two wings
        for wing in ((0, 1, 2, 3), (0, 3, 4, 5)):
            mb.loft([[rings[k][i] for i in wing] for k in (0, 1)], "M_FrostGlow")

    arrow(.05, .13, 1.1, 0.)
    for i in range(3):
        arrow(.35 + .5 * i, 1.7 + .95 * i, .85 - .12 * i, 1.05)
    return mb.build_and_export(shift_min_z=False)


def chain_link():
    """2.9 m long, laid along X. The centre is the origin."""
    mb = MeshBuilder("SM_ChainLink", ["M_CalderaBasalt"])
    straight, radius, bar = .62, .60, .23
    spine = [(straight * (1 if math.cos(a) >= 0 else -1) + math.cos(a) * radius, math.sin(a) * radius, 0.)
             for a in (TAU * (i + .5) / 12 for i in range(12))]
    mb.tube(spine, [bar] * len(spine), 6, "M_CalderaBasalt", loop=True)
    return mb.build_and_export(shift_min_z=False)


def great_ring():
    """A ring 30 m across that has stood in the land for ages. A third of it has fallen."""
    rng = random.Random(41)
    mb = MeshBuilder("SM_GreatRing", ["M_CragRock", "M_CragTop"])
    outer, inner, deep = 15., 11.9, 1.75

    def slab(a0, a1, r0, r1, half, wear=.0):
        rings = []
        for k in range(4):
            a = a0 + (a1 - a0) * k / 3
            j = [rng.uniform(-wear, wear) for _ in range(4)]
            rings.append([(-half + j[0], math.cos(a) * (r0 + j[1]), math.sin(a) * (r0 + j[1])), (half + j[2], math.cos(a) * (r0 + j[1]), math.sin(a) * (r0 + j[1])),
                          (half + j[2], math.cos(a) * (r1 + j[3]), math.sin(a) * (r1 + j[3])), (-half + j[0], math.cos(a) * (r1 + j[3]), math.sin(a) * (r1 + j[3]))])
        mb.loft(rings, "M_CragRock", mat_top="M_CragTop", top_thresh=.6)

    blocks, first, last = 17, math.radians(-42), math.radians(203)
    for i in range(blocks):
        a0 = first + (last - first) * i / blocks
        a1 = first + (last - first) * (i + 1) / blocks - .014
        end = min(i, blocks - 1 - i)
        slab(a0, a1, inner + (.9 if i == blocks - 1 else 0.), outer - (1.1 if end == 0 and i else 0.), deep, .10)
        # Two raised bands on every other block carry the old inscription
        if i % 2 == 0 and end:
            for r in (inner + .55, outer - .55):
                slab(a0 + .02, a1 - .02, r - .28, r + .28, deep + .2)
    # Buttress feet, and what broke off
    for y, tilt in ((12.6, -.1), (-12.6, .1)):
        mb.box((0, y * 1.02, -8.2), (5.2, 4.6, 5.2), "M_CragRock", rot=(tilt, 0, 0), bevel=.3, taper_top=(.8, .8))
    for x, y, z, s, a in ((3.4, -9.4, -9.1, 1.25, .5), (-4.4, -6.2, -9.5, 1., 1.7), (2.2, -4.6, -9.8, .7, 2.6)):
        mb.box((x, y, z), (3.3 * s, 2.5 * s, 2.7 * s), "M_CragRock", rot=(.3 * a, .4, a), bevel=.22)
    return mb.build_and_export(shift_min_z=False)


def preview(path):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    from build_campaign_biome_assets import OUT_DIR
    at = {"SM_JumpPad": ((0, 0, 0), 1), "SM_ChainLink": ((0, 4.5, .8), 1), "SM_GreatRing": ((14, -9, 3), .3)}
    for name, (loc, scale) in at.items():
        bpy.ops.import_scene.gltf(filepath=str(OUT_DIR / f"{name}.glb"))
        for obj in bpy.context.selected_objects:
            obj.location, obj.scale = loc, (scale,) * 3
    scene = bpy.context.scene
    scene.render.engine = "BLENDER_WORKBENCH"
    scene.display.shading.color_type = "MATERIAL"
    scene.display.shading.show_cavity = True
    scene.render.resolution_x, scene.render.resolution_y = 1100, 620
    camera = bpy.data.objects.new("Camera", bpy.data.cameras.new("Camera"))
    scene.collection.objects.link(camera)
    camera.location = (-9, 3, 5.2)
    camera.rotation_euler = (math.radians(70), 0, math.radians(-104))
    scene.camera = camera
    scene.render.filepath = path
    bpy.ops.render.render(write_still=True)


for build in (jump_pad, chain_link, great_ring):
    made = build()
    print("MAP PIECE", made.name, made.stat().st_size, [round(v, 2) for v in bpy.context.object.dimensions], len(bpy.context.object.data.polygons), "tris")
if "--" in sys.argv:
    preview(sys.argv[sys.argv.index("--") + 1])
