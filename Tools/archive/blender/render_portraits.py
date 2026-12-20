"""
Studio-Lit 3D Realistic Character Portrait Renderer for Duck (UE 5.9).

Renders 512x512 RGBA dark-fantasy RPG character portraits using Blender 4.2 LTS Cycles
with OpenImageDenoise, AgX color management, sculpted bmesh anatomy & closed-dome armor/hoods,
physical brushed metal/leather/feather shaders, 3-point studio rim lighting, and Compositor glow:
  - AssetsStaging/Textures/UI/T_UI_Portrait_Aegis.png   (Heavy Armored Vanguard Battle-Duck)
  - AssetsStaging/Textures/UI/T_UI_Portrait_Strider.png (Sleek Arcane Ranger Battle-Duck)

Run headlessly:
    /home/gilad/.local/bin/blender --background --python Tools/blender/render_portraits.py
"""
import math
import os
import bpy
import bmesh
from mathutils import Vector

PROJECT_ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
OUT_DIR = os.path.join(PROJECT_ROOT, "AssetsStaging", "Textures", "UI")
os.makedirs(OUT_DIR, exist_ok=True)


# ---------------------------------------------------------------------------
# Scene, Render & Compositor Setup
# ---------------------------------------------------------------------------

def reset_scene():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    scene.render.engine = "CYCLES"
    scene.cycles.device = "CPU"
    scene.cycles.samples = 72
    scene.cycles.use_adaptive_sampling = True
    scene.cycles.adaptive_threshold = 0.012
    scene.cycles.use_denoising = True
    try:
        scene.cycles.denoiser = "OPENIMAGEDENOISE"
    except Exception:
        pass
    scene.cycles.max_bounces = 6
    scene.cycles.diffuse_bounces = 3
    scene.cycles.glossy_bounces = 4
    scene.cycles.transmission_bounces = 2

    scene.render.resolution_x = 512
    scene.render.resolution_y = 512
    scene.render.resolution_percentage = 100
    scene.render.image_settings.file_format = "PNG"
    scene.render.image_settings.color_mode = "RGBA"
    scene.render.image_settings.color_depth = "8"
    scene.render.film_transparent = False

    try:
        scene.view_settings.view_transform = "AgX"
        scene.view_settings.look = "AgX - Medium High Contrast"
    except Exception:
        scene.view_settings.view_transform = "Filmic"
        scene.view_settings.look = "Medium High Contrast"
    scene.view_settings.exposure = 0.22
    scene.view_settings.gamma = 1.0

    # Moody dark-fantasy ambient world
    world = bpy.data.worlds.new("StudioWorld")
    scene.world = world
    world.use_nodes = True
    bg = world.node_tree.nodes.get("Background")
    if bg:
        bg.inputs["Color"].default_value = (0.015, 0.022, 0.034, 1.0)
        bg.inputs["Strength"].default_value = 0.45

    # Compositor: tasteful optical bloom on emissive accents + smooth dark vignette
    scene.use_nodes = True
    tree = scene.node_tree
    tree.nodes.clear()

    rl = tree.nodes.new("CompositorNodeRLayers")
    glare = tree.nodes.new("CompositorNodeGlare")
    glare.glare_type = "FOG_GLOW"
    glare.quality = "HIGH"
    glare.threshold = 1.35
    glare.size = 6
    glare.mix = -0.45

    ellipse = tree.nodes.new("CompositorNodeEllipseMask")
    ellipse.width = 0.94
    ellipse.height = 0.94
    blur = tree.nodes.new("CompositorNodeBlur")
    blur.filter_type = "GAUSS"
    blur.size_x = 130
    blur.size_y = 130
    blur.use_relative = False

    mix_vig = tree.nodes.new("CompositorNodeMixRGB")
    mix_vig.blend_type = "MULTIPLY"
    mix_vig.inputs["Fac"].default_value = 0.48

    comp = tree.nodes.new("CompositorNodeComposite")

    tree.links.new(rl.outputs["Image"], glare.inputs["Image"])
    tree.links.new(ellipse.outputs["Mask"], blur.inputs["Image"])
    tree.links.new(glare.outputs["Image"], mix_vig.inputs[1])
    tree.links.new(blur.outputs["Image"], mix_vig.inputs[2])
    tree.links.new(mix_vig.outputs["Image"], comp.inputs["Image"])

    return scene


# ---------------------------------------------------------------------------
# Procedural Cycles PBR Material Library
# ---------------------------------------------------------------------------

def _new_bsdf_mat(name):
    mat = bpy.data.materials.new(name=name)
    mat.use_nodes = True
    nt = mat.node_tree
    bsdf = nt.nodes.get("Principled BSDF")
    return mat, nt, bsdf


def _add_tex_coord(nt):
    tc = nt.nodes.new("ShaderNodeTexCoord")
    mp = nt.nodes.new("ShaderNodeMapping")
    nt.links.new(tc.outputs["Object"], mp.inputs["Vector"])
    return tc, mp


def make_feather_mat(name, col_dark, col_light, sheen=0.55, roughness=0.50):
    mat, nt, bsdf = _new_bsdf_mat(name)
    _, mp = _add_tex_coord(nt)
    mp.inputs["Scale"].default_value = (12.0, 28.0, 28.0)

    noise = nt.nodes.new("ShaderNodeTexNoise")
    noise.inputs["Scale"].default_value = 3.5
    noise.inputs["Detail"].default_value = 10.0
    noise.inputs["Roughness"].default_value = 0.62

    ramp = nt.nodes.new("ShaderNodeValToRGB")
    ramp.color_ramp.elements[0].position = 0.25
    ramp.color_ramp.elements[0].color = col_dark
    ramp.color_ramp.elements[1].position = 0.76
    ramp.color_ramp.elements[1].color = col_light

    bump = nt.nodes.new("ShaderNodeBump")
    bump.inputs["Strength"].default_value = 0.10
    bump.inputs["Distance"].default_value = 0.006

    nt.links.new(mp.outputs["Vector"], noise.inputs["Vector"])
    nt.links.new(noise.outputs["Fac"], ramp.inputs["Fac"])
    nt.links.new(ramp.outputs["Color"], bsdf.inputs["Base Color"])
    nt.links.new(noise.outputs["Fac"], bump.inputs["Height"])
    nt.links.new(bump.outputs["Normal"], bsdf.inputs["Normal"])

    bsdf.inputs["Roughness"].default_value = roughness
    if "Sheen Weight" in bsdf.inputs:
        bsdf.inputs["Sheen Weight"].default_value = sheen
    if "Subsurface Weight" in bsdf.inputs:
        bsdf.inputs["Subsurface Weight"].default_value = 0.14
        bsdf.inputs["Subsurface Scale"].default_value = 0.018
    return mat


def make_beak_mat(name, col_base=(0.86, 0.34, 0.03, 1.0), col_tip=(0.50, 0.16, 0.02, 1.0)):
    mat, nt, bsdf = _new_bsdf_mat(name)
    tc, _ = _add_tex_coord(nt)

    sep = nt.nodes.new("ShaderNodeSeparateXYZ")
    nt.links.new(tc.outputs["Generated"], sep.inputs["Vector"])

    noise = nt.nodes.new("ShaderNodeTexNoise")
    noise.inputs["Scale"].default_value = 26.0
    noise.inputs["Detail"].default_value = 7.0
    nt.links.new(tc.outputs["Object"], noise.inputs["Vector"])

    ramp = nt.nodes.new("ShaderNodeValToRGB")
    ramp.color_ramp.elements[0].position = 0.20
    ramp.color_ramp.elements[0].color = col_base
    ramp.color_ramp.elements[1].position = 0.94
    ramp.color_ramp.elements[1].color = col_tip

    nt.links.new(sep.outputs["X"], ramp.inputs["Fac"])
    nt.links.new(ramp.outputs["Color"], bsdf.inputs["Base Color"])

    bump = nt.nodes.new("ShaderNodeBump")
    bump.inputs["Strength"].default_value = 0.04
    bump.inputs["Distance"].default_value = 0.004
    nt.links.new(noise.outputs["Fac"], bump.inputs["Height"])
    nt.links.new(bump.outputs["Normal"], bsdf.inputs["Normal"])

    bsdf.inputs["Roughness"].default_value = 0.26
    if "Coat Weight" in bsdf.inputs:
        bsdf.inputs["Coat Weight"].default_value = 0.42
        bsdf.inputs["Coat Roughness"].default_value = 0.14
    return mat


def make_brushed_metal_mat(name, col_dark, col_light, rough_min=0.18, rough_max=0.38, metallic=0.95, bump_str=0.08):
    mat, nt, bsdf = _new_bsdf_mat(name)
    _, mp = _add_tex_coord(nt)
    mp.inputs["Scale"].default_value = (14.0, 3.0, 14.0)

    brush = nt.nodes.new("ShaderNodeTexNoise")
    brush.inputs["Scale"].default_value = 7.5
    brush.inputs["Detail"].default_value = 9.0
    brush.inputs["Roughness"].default_value = 0.60
    nt.links.new(mp.outputs["Vector"], brush.inputs["Vector"])

    col_ramp = nt.nodes.new("ShaderNodeValToRGB")
    col_ramp.color_ramp.elements[0].position = 0.25
    col_ramp.color_ramp.elements[0].color = col_dark
    col_ramp.color_ramp.elements[1].position = 0.78
    col_ramp.color_ramp.elements[1].color = col_light
    nt.links.new(brush.outputs["Fac"], col_ramp.inputs["Fac"])
    nt.links.new(col_ramp.outputs["Color"], bsdf.inputs["Base Color"])

    r_map = nt.nodes.new("ShaderNodeMapRange")
    r_map.inputs["From Min"].default_value = 0.25
    r_map.inputs["From Max"].default_value = 0.75
    r_map.inputs["To Min"].default_value = rough_min
    r_map.inputs["To Max"].default_value = rough_max
    nt.links.new(brush.outputs["Fac"], r_map.inputs["Value"])
    nt.links.new(r_map.outputs["Result"], bsdf.inputs["Roughness"])

    bump = nt.nodes.new("ShaderNodeBump")
    bump.inputs["Strength"].default_value = bump_str
    bump.inputs["Distance"].default_value = 0.004
    nt.links.new(brush.outputs["Fac"], bump.inputs["Height"])
    nt.links.new(bump.outputs["Normal"], bsdf.inputs["Normal"])

    bsdf.inputs["Metallic"].default_value = metallic
    if "Coat Weight" in bsdf.inputs:
        bsdf.inputs["Coat Weight"].default_value = 0.16
        bsdf.inputs["Coat Roughness"].default_value = 0.20
    return mat


def make_leather_mat(name, col_dark=(0.024, 0.030, 0.044, 1.0), col_light=(0.072, 0.086, 0.118, 1.0)):
    mat, nt, bsdf = _new_bsdf_mat(name)
    tc, _ = _add_tex_coord(nt)

    vor = nt.nodes.new("ShaderNodeTexVoronoi")
    vor.inputs["Scale"].default_value = 95.0
    nt.links.new(tc.outputs["Object"], vor.inputs["Vector"])

    noise = nt.nodes.new("ShaderNodeTexNoise")
    noise.inputs["Scale"].default_value = 9.0
    noise.inputs["Detail"].default_value = 8.0
    nt.links.new(tc.outputs["Object"], noise.inputs["Vector"])

    ramp = nt.nodes.new("ShaderNodeValToRGB")
    ramp.color_ramp.elements[0].position = 0.28
    ramp.color_ramp.elements[0].color = col_dark
    ramp.color_ramp.elements[1].position = 0.74
    ramp.color_ramp.elements[1].color = col_light
    nt.links.new(noise.outputs["Fac"], ramp.inputs["Fac"])
    nt.links.new(ramp.outputs["Color"], bsdf.inputs["Base Color"])

    r_map = nt.nodes.new("ShaderNodeMapRange")
    r_map.inputs["To Min"].default_value = 0.44
    r_map.inputs["To Max"].default_value = 0.72
    nt.links.new(noise.outputs["Fac"], r_map.inputs["Value"])
    nt.links.new(r_map.outputs["Result"], bsdf.inputs["Roughness"])

    bump = nt.nodes.new("ShaderNodeBump")
    bump.inputs["Strength"].default_value = 0.14
    bump.inputs["Distance"].default_value = 0.004
    nt.links.new(vor.outputs["Distance"], bump.inputs["Height"])
    nt.links.new(bump.outputs["Normal"], bsdf.inputs["Normal"])

    bsdf.inputs["Metallic"].default_value = 0.05
    if "Sheen Weight" in bsdf.inputs:
        bsdf.inputs["Sheen Weight"].default_value = 0.35
    return mat


def make_emissive_mat(name, color, strength=14.0):
    mat, nt, bsdf = _new_bsdf_mat(name)
    bsdf.inputs["Base Color"].default_value = color
    bsdf.inputs["Roughness"].default_value = 0.10
    if "Emission Color" in bsdf.inputs:
        bsdf.inputs["Emission Color"].default_value = color
        bsdf.inputs["Emission Strength"].default_value = strength
    return mat


def make_glossy_eye_mat(name, base_color=(0.012, 0.025, 0.045, 1.0)):
    mat, nt, bsdf = _new_bsdf_mat(name)
    bsdf.inputs["Base Color"].default_value = base_color
    bsdf.inputs["Roughness"].default_value = 0.02
    bsdf.inputs["IOR"].default_value = 1.52
    if "Coat Weight" in bsdf.inputs:
        bsdf.inputs["Coat Weight"].default_value = 1.0
        bsdf.inputs["Coat Roughness"].default_value = 0.01
    return mat


def make_backdrop_mat(name, col_center, col_edge):
    mat, nt, bsdf = _new_bsdf_mat(name)
    tc = nt.nodes.new("ShaderNodeTexCoord")
    grad = nt.nodes.new("ShaderNodeTexGradient")
    grad.gradient_type = "SPHERICAL"

    mp = nt.nodes.new("ShaderNodeMapping")
    mp.inputs["Location"].default_value = (-0.5, -0.5, 0.0)
    mp.inputs["Scale"].default_value = (1.5, 1.5, 1.0)

    ramp = nt.nodes.new("ShaderNodeValToRGB")
    ramp.color_ramp.elements[0].position = 0.0
    ramp.color_ramp.elements[0].color = col_edge
    ramp.color_ramp.elements[1].position = 0.85
    ramp.color_ramp.elements[1].color = col_center

    nt.links.new(tc.outputs["Generated"], mp.inputs["Vector"])
    nt.links.new(mp.outputs["Vector"], grad.inputs["Vector"])
    nt.links.new(grad.outputs["Fac"], ramp.inputs["Fac"])
    nt.links.new(ramp.outputs["Color"], bsdf.inputs["Base Color"])
    bsdf.inputs["Roughness"].default_value = 0.94
    return mat


# ---------------------------------------------------------------------------
# Sculpted Parametric BMesh Builders (Organic, Smooth, Zero Lego Bricks!)
# ---------------------------------------------------------------------------

def assign_mat(obj, mat):
    if obj.data.materials:
        obj.data.materials[0] = mat
    else:
        obj.data.materials.append(mat)


def _finalize_bmesh(name, bm, location, rotation, mat, solidify=0.0, subsurf=2):
    mesh = bpy.data.meshes.new(name + "_Mesh")
    bm.normal_update()
    bm.to_mesh(mesh)
    bm.free()

    obj = bpy.data.objects.new(name, mesh)
    bpy.context.collection.objects.link(obj)
    obj.location = location
    obj.rotation_euler = rotation

    if solidify > 0.0:
        sol = obj.modifiers.new("Solidify", "SOLIDIFY")
        sol.thickness = solidify
        sol.offset = 0.0
        sol.use_even_offset = True

    if subsurf > 0:
        sub = obj.modifiers.new("Subsurf", "SUBSURF")
        sub.levels = subsurf
        sub.render_levels = subsurf

    bpy.context.view_layer.objects.active = obj
    obj.select_set(True)
    bpy.ops.object.shade_smooth()
    obj.select_set(False)
    if mat is not None:
        assign_mat(obj, mat)
    return obj


def add_smooth_mesh(kind, location=(0, 0, 0), rotation=(0, 0, 0), scale=(1, 1, 1),
                    mat=None, subsurf=2, segments=32, rings=20,
                    radius=1.0, depth=1.0, radius2=0.0, name="Part"):
    if kind == "sphere":
        bpy.ops.mesh.primitive_uv_sphere_add(segments=segments, ring_count=rings, radius=radius, location=location, rotation=rotation)
    elif kind == "cylinder":
        bpy.ops.mesh.primitive_cylinder_add(vertices=segments, radius=radius, depth=depth, location=location, rotation=rotation)
    elif kind == "cone":
        bpy.ops.mesh.primitive_cone_add(vertices=segments, radius1=radius, radius2=radius2, depth=depth, location=location, rotation=rotation)
    elif kind == "torus":
        bpy.ops.mesh.primitive_torus_add(major_segments=segments, minor_segments=16, major_radius=radius, minor_radius=depth, location=location, rotation=rotation)
    elif kind == "plane":
        bpy.ops.mesh.primitive_plane_add(size=1.0, location=location, rotation=rotation)
    else:
        raise ValueError(kind)

    obj = bpy.context.active_object
    obj.name = name
    obj.scale = scale

    if subsurf > 0:
        sm = obj.modifiers.new("Subsurf", "SUBSURF")
        sm.levels = subsurf
        sm.render_levels = subsurf

    bpy.ops.object.shade_smooth()
    if mat is not None:
        assign_mat(obj, mat)
    return obj


def build_sculpted_duck_bill(center, mat_beak, mat_dark, length=0.38, width=0.145, height=0.078, pitch=0.0):
    """
    Sculpted parametric BMesh battle-duck bill:
    Smoothly contoured broad duck spatula bill with classic mid-pinch, flared spoon tip,
    arched upper culmen ridge, fierce curved smile line, lower mandible, and recessed nostrils.
    """
    cx, cy, cz = center

    # --- Upper Mandible (closed parametric spoon loft) ---
    bm = bmesh.new()
    n_len = 22
    n_ring = 24
    rings = []
    for i in range(n_len + 1):
        t = i / float(n_len)
        # x progresses forward from -0.04 (tucked into face) to +length
        x = -0.045 + t * (length + 0.045)
        # Classic stylized duck bill width profile: base -> subtle pinch -> broad spoon -> rounded tip
        if t < 0.999:
            tip_round = math.sqrt(max(0.0, 1.0 - max(0.0, (t - 0.62) / 0.38) ** 2.2))
        else:
            tip_round = 0.0
        spoon_flare = 1.0 - 0.14 * math.sin(t * math.pi * 1.1) + 0.22 * math.sin(max(0.0, t - 0.25) / 0.75 * math.pi)
        w = width * spoon_flare * tip_round

        # Height profile: high sculpted bridge at base, sleek flat bill toward tip
        h_top = height * ((1.0 - t) ** 0.72 * 0.85 + 0.15) * tip_round
        h_bot = 0.010 * tip_round
        # Subtle expressive upward curve near tip + fierce cheek smile line near base
        z_curve = 0.010 * math.sin(t * math.pi * 0.9) - 0.022 * t + 0.018 * (t ** 2.6)

        if i == n_len:
            tip_v = bm.verts.new((x, 0.0, z_curve + 0.004))
            rings.append([tip_v])
        else:
            row = []
            for j in range(n_ring):
                ang = (j / float(n_ring)) * 2.0 * math.pi
                ca = math.cos(ang)
                sa = math.sin(ang)
                y = ca * w
                if sa >= 0.0:
                    # Domed upper culmen with gentle side cheek bevel
                    z = z_curve + (sa ** 0.82) * h_top
                else:
                    # Gently concave underside mouth roof
                    z = z_curve + sa * h_bot
                row.append(bm.verts.new((x, y, z)))
            rings.append(row)

    for i in range(n_len - 1):
        r0, r1 = rings[i], rings[i + 1]
        for j in range(n_ring):
            jn = (j + 1) % n_ring
            bm.faces.new((r0[j], r1[j], r1[jn], r0[jn]))

    # Close tip cleanly to tip vertex
    tip_v = rings[-1][0]
    r_last = rings[-2]
    for j in range(n_ring):
        jn = (j + 1) % n_ring
        bm.faces.new((r_last[j], tip_v, r_last[jn]))
    # Cap back inside face
    bm.faces.new(list(reversed(rings[0])))

    upper = _finalize_bmesh("DuckBillUpper", bm, (cx, cy, cz + 0.006), (0.0, pitch, 0.0), mat_beak, solidify=0.0, subsurf=2)

    # --- Lower Mandible (sleek matching inverted shell tucked cleanly below) ---
    bm_l = bmesh.new()
    rings_l = []
    l_len = length * 0.84
    l_wid = width * 0.78
    l_h = height * 0.56
    for i in range(n_len + 1):
        t = i / float(n_len)
        x = -0.04 + t * (l_len + 0.04)
        tip_round = math.sqrt(max(0.0, 1.0 - max(0.0, (t - 0.58) / 0.42) ** 2.1)) if t < 0.999 else 0.0
        w = l_wid * (1.0 + 0.08 * math.sin(t * math.pi)) * tip_round
        h_down = l_h * ((1.0 - t) ** 0.65 * 0.78 + 0.22) * tip_round
        z_off = -0.014 - 0.016 * t + 0.014 * (t ** 2.2)

        if i == n_len:
            rings_l.append([bm_l.verts.new((x, 0.0, z_off))])
        else:
            row = []
            for j in range(n_ring):
                ang = (j / float(n_ring)) * 2.0 * math.pi
                ca, sa = math.cos(ang), math.sin(ang)
                y = ca * w
                z = z_off + (sa * 0.008 if sa >= 0.0 else -(abs(sa) ** 0.85) * h_down)
                row.append(bm_l.verts.new((x, y, z)))
            rings_l.append(row)

    for i in range(n_len - 1):
        r0, r1 = rings_l[i], rings_l[i + 1]
        for j in range(n_ring):
            jn = (j + 1) % n_ring
            bm_l.faces.new((r0[j], r1[j], r1[jn], r0[jn]))
    tip_vl = rings_l[-1][0]
    for j in range(n_ring):
        jn = (j + 1) % n_ring
        bm_l.faces.new((rings_l[-2][j], tip_vl, rings_l[-2][jn]))
    bm_l.faces.new(list(reversed(rings_l[0])))

    lower = _finalize_bmesh("DuckBillLower", bm_l, (cx, cy, cz), (0.0, pitch, 0.0), mat_beak, solidify=0.0, subsurf=2)

    # Subtle recessed oval nostrils on upper culmen slope
    for sy in (-1.0, 1.0):
        add_smooth_mesh(
            "sphere",
            location=(cx + length * 0.28, cy + sy * width * 0.34, cz + height * 0.60),
            rotation=(0.0, pitch + math.radians(22), sy * math.radians(16)),
            scale=(0.022, 0.010, 0.008),
            subsurf=1,
            mat=mat_dark,
            name=f"DuckNostril_{sy}",
        )

    return [upper, lower]


def create_vanguard_helm_dome(name, rx, ry, rz, location, rotation, mat, thickness=0.030):
    """
    Closed-top sculpted battle helmet dome!
    Fully closed over the crown (phi=0), sweeping lower down the back & temples,
    with an angular V-arched brow cutout in front so the duck's fierce eyes stay 100% visible!
    """
    bm = bmesh.new()
    n_u = 40  # full 360 around head
    n_v = 16  # crown apex -> rim edge

    apex = bm.verts.new((0.0, 0.0, rz))
    rings = []
    for iv in range(1, n_v + 1):
        vf = iv / float(n_v)
        row = []
        for iu in range(n_u):
            ang = (iu / float(n_u)) * 2.0 * math.pi  # 0 = +X (front center)
            # Front brow sits higher (phi_max ~ 66 deg with slight V-peak at center), back drops deeper (112 deg)
            front_w = 0.5 * (1.0 + math.cos(ang))  # 1 at front, 0 at back
            center_dip = math.exp(-((ang if ang < math.pi else ang - 2 * math.pi) / 0.32) ** 2) * 0.14
            phi_max = math.radians(114.0 - 46.0 * (front_w ** 1.15)) + center_dip
            phi = vf * phi_max

            # Subtle outward flare right along the lower helmet rim
            flare = 1.0 + 0.06 * (vf ** 3.0)
            x = math.sin(phi) * math.cos(ang) * rx * flare
            y = math.sin(phi) * math.sin(ang) * ry * flare
            z = math.cos(phi) * rz
            row.append(bm.verts.new((x, y, z)))
        rings.append(row)

    # Connect apex fan
    r0 = rings[0]
    for iu in range(n_u):
        iun = (iu + 1) % n_u
        bm.faces.new((apex, r0[iu], r0[iun]))

    # Connect rings
    for iv in range(len(rings) - 1):
        ra, rb = rings[iv], rings[iv + 1]
        for iu in range(n_u):
            iun = (iu + 1) % n_u
            bm.faces.new((ra[iu], rb[iu], rb[iun], ra[iun]))

    return _finalize_bmesh(name, bm, location, rotation, mat, solidify=thickness, subsurf=2)


def create_helm_rim_band(name, rx, ry, rz, location, rotation, mat, thickness=0.024, band_width=0.065):
    """Gilded bronze trim band hugging the exact lower rim contour of the Vanguard helmet."""
    bm = bmesh.new()
    n_u = 44
    n_v = 4
    rings = []
    for iv in range(n_v + 1):
        vf = 1.0 - band_width + (iv / float(n_v)) * band_width
        row = []
        for iu in range(n_u):
            ang = (iu / float(n_u)) * 2.0 * math.pi
            front_w = 0.5 * (1.0 + math.cos(ang))
            center_dip = math.exp(-((ang if ang < math.pi else ang - 2 * math.pi) / 0.32) ** 2) * 0.14
            phi_max = math.radians(114.0 - 46.0 * (front_w ** 1.15)) + center_dip
            phi = vf * phi_max
            flare = 1.02 + 0.065 * (vf ** 3.0)
            x = math.sin(phi) * math.cos(ang) * rx * flare
            y = math.sin(phi) * math.sin(ang) * ry * flare
            z = math.cos(phi) * rz
            row.append(bm.verts.new((x, y, z)))
        rings.append(row)

    for iv in range(n_v):
        ra, rb = rings[iv], rings[iv + 1]
        for iu in range(n_u):
            iun = (iu + 1) % n_u
            bm.faces.new((ra[iu], rb[iu], rb[iun], ra[iun]))

    return _finalize_bmesh(name, bm, location, rotation, mat, solidify=thickness, subsurf=2)


def create_sculpted_crest_fin(name, location, rotation, mat):
    """Sleek curved Spartan/Vanguard gilded-bronze helmet crest arch (smoothly sculpted fin, zero boxes!)."""
    bm = bmesh.new()
    n_arc = 22
    n_prof = 12
    rings = []
    for i in range(n_arc + 1):
        t = i / float(n_arc)  # 0 = front forehead -> 0.5 = top crown (90 deg) -> 1 = rear nape
        ang = math.radians(44.0 + 124.0 * t)  # sweeps heroically OVER the top crown (44 deg -> 168 deg)
        r_inner = 0.305
        # Smooth heroic fin height peaking over the crown, tapering cleanly at front & back
        fin_h = 0.115 * (math.sin(t * math.pi) ** 0.68)
        fin_w = 0.030 * (math.sin(t * math.pi) ** 0.60 + 0.16)
        r_mid = r_inner + fin_h * 0.5

        row = []
        for j in range(n_prof):
            pa = (j / float(n_prof)) * 2.0 * math.pi
            # Teardrop/diamond cross-section
            dr = math.cos(pa) * (fin_h * 0.55)
            dy = math.sin(pa) * fin_w * (0.65 if math.cos(pa) > 0 else 1.0)
            r = r_mid + dr
            x = math.cos(ang) * r
            z = math.sin(ang) * r
            row.append(bm.verts.new((x, dy, z)))
        rings.append(row)

    for i in range(n_arc):
        ra, rb = rings[i], rings[i + 1]
        for j in range(n_prof):
            jn = (j + 1) % n_prof
            bm.faces.new((ra[j], rb[j], rb[jn], ra[jn]))
    bm.faces.new(list(reversed(rings[0])))
    bm.faces.new(rings[-1])

    return _finalize_bmesh(name, bm, location, rotation, mat, solidify=0.0, subsurf=2)


def create_ranger_hood_shell(name, location, rotation, mat, mat_trim):
    """
    True draped dark-fantasy Ranger Cowl/Hood!
    OPEN in front (facing +X!) with an overhanging dramatic peaked brow arch,
    sweeping cleanly around the sides, top crown, and pointed back peak,
    framing the duck's face, glowing blue tactical visor, and sculpted bill!
    """
    bm = bmesh.new()
    bm_trim = bmesh.new()

    n_ring = 36  # around the face-opening perimeter (0=top peak, pi/2=left cheek, pi=chin/neck, 3pi/2=right cheek)
    n_depth = 18  # from front hood opening rim (s=0) back to the closed pointed hood tail (s=1)

    rings = []
    trim_rings = []
    for idp in range(n_depth + 1):
        s = idp / float(n_depth)  # 0 = front opening brim, 1 = rear hood point
        # Back-to-front X progression: brim sweeps forward at top (+0.28) and curves back at cheeks (+0.08)
        # Rear closes to a draped pointed peak at (-0.42, 0, +0.26)
        taper = math.sqrt(max(0.0, 1.0 - (s ** 1.65))) if s < 0.999 else 0.0
        if idp == n_depth:
            peak_v = bm.verts.new((-0.44, 0.0, 0.22))
            rings.append([peak_v])
        else:
            row = []
            for ir in range(n_ring):
                a = (ir / float(n_ring)) * 2.0 * math.pi  # 0 = top center, pi = bottom neck
                # Tighter, mysterious draped ranger hood hugging the head closely with dramatic pointed brow peak
                top_peak = math.exp(-((min(a, 2 * math.pi - a)) / 0.38) ** 2) * 0.065 * (1.0 - 0.35 * s)
                # Subtle organic leather fold ripples along sides
                fold = 0.010 * math.sin(a * 5.0 + s * 3.5) * math.sin(s * math.pi)

                rad_y = (0.315 + fold) * taper
                rad_z = (0.325 + top_peak + fold) * taper

                # Center spine sweeps back into a sleek pointed ranger hood tail
                cz = -0.01 + 0.15 * (s ** 1.15)
                # Front brow brim overhangs dramatically at top center (cos(a)=1), framing the visor!
                brim_x = 0.27 * math.cos(a) * (1.0 - s) + 0.05 * (1.0 - s)
                x = brim_x - 0.52 * (s ** 1.05)
                y = math.sin(a) * rad_y
                z = cz + math.cos(a) * rad_z

                # Gently tuck bottom neck area back so collar meets scarf cleanly
                if math.cos(a) < -0.35:
                    tuck = (-math.cos(a) - 0.35) / 0.65
                    x -= 0.06 * tuck * (1.0 - s)
                    z += 0.04 * tuck * (1.0 - s)

                row.append(bm.verts.new((x, y, z)))
            rings.append(row)

            # Build brushed silver trim piping along the first 2 rings of the front hood brim
            if idp <= 2:
                t_row = []
                for v in row:
                    # Offset very slightly outward/forward for crisp silver embroidered edge
                    t_row.append(bm_trim.verts.new((v.co.x + 0.014, v.co.y * 1.022, v.co.z * 1.022)))
                trim_rings.append(t_row)

    for idp in range(n_depth - 1):
        ra, rb = rings[idp], rings[idp + 1]
        for ir in range(n_ring):
            irn = (ir + 1) % n_ring
            bm.faces.new((ra[ir], rb[ir], rb[irn], ra[irn]))

    peak_v = rings[-1][0]
    r_last = rings[-2]
    for ir in range(n_ring):
        irn = (ir + 1) % n_ring
        bm.faces.new((r_last[ir], peak_v, r_last[irn]))

    for idp in range(len(trim_rings) - 1):
        ra, rb = trim_rings[idp], trim_rings[idp + 1]
        for ir in range(n_ring):
            irn = (ir + 1) % n_ring
            bm_trim.faces.new((ra[ir], rb[ir], rb[irn], ra[irn]))

    hood_obj = _finalize_bmesh(name, bm, location, rotation, mat, solidify=0.032, subsurf=2)
    trim_obj = _finalize_bmesh(name + "_Trim", bm_trim, location, rotation, mat_trim, solidify=0.015, subsurf=2)
    return hood_obj, trim_obj


def create_curved_collar(name, rx, ry, height, theta_start, theta_end, location, rotation, mat, thickness=0.030, taper_top=1.06):
    """Smooth curved open-top armor gorget or visor band."""
    bm = bmesh.new()
    seg_u, seg_v = 28, 10
    grid = []
    for iv in range(seg_v + 1):
        vf = iv / float(seg_v)
        z = (vf - 0.5) * height
        bulge = 1.0 + 0.10 * math.sin(vf * math.pi)
        taper = 1.0 + (taper_top - 1.0) * vf
        row = []
        for iu in range(seg_u + 1):
            uf = iu / float(seg_u)
            ang = theta_start + (theta_end - theta_start) * uf
            x = math.cos(ang) * rx * bulge * taper
            y = math.sin(ang) * ry * bulge * taper
            row.append(bm.verts.new((x, y, z)))
        grid.append(row)

    for iv in range(seg_v):
        for iu in range(seg_u):
            bm.faces.new((grid[iv][iu], grid[iv][iu + 1], grid[iv + 1][iu + 1], grid[iv + 1][iu]))

    return _finalize_bmesh(name, bm, location, rotation, mat, solidify=thickness, subsurf=2)


def add_studio_camera_and_backdrop(scene, cam_loc, target_loc, lens, backdrop_center, backdrop_edge):
    cam_data = bpy.data.cameras.new("PortraitCam")
    cam_data.lens = lens
    cam_data.dof.use_dof = True
    cam_data.dof.focus_distance = (Vector(target_loc) - Vector(cam_loc)).length * 0.94
    cam_data.dof.aperture_fstop = 4.5
    cam_obj = bpy.data.objects.new("PortraitCam", cam_data)
    bpy.context.collection.objects.link(cam_obj)
    cam_obj.location = cam_loc

    direction = Vector(target_loc) - Vector(cam_loc)
    cam_obj.rotation_euler = direction.to_track_quat("-Z", "Y").to_euler()
    scene.camera = cam_obj

    bg_dir = direction.normalized()
    bg_pos = Vector(target_loc) + bg_dir * 3.0
    bg_mat = make_backdrop_mat("M_StudioBackdrop", backdrop_center, backdrop_edge)
    backdrop = add_smooth_mesh(
        "plane",
        location=bg_pos,
        rotation=((-bg_dir).to_track_quat("Z", "Y")).to_euler(),
        scale=(6.5, 6.5, 1.0),
        subsurf=0,
        mat=bg_mat,
        name="StudioBackdrop",
    )
    return cam_obj, backdrop


def add_area_light(name, location, target, energy, color, size_x, size_y=None):
    ldata = bpy.data.lights.new(name=name, type="AREA")
    ldata.energy = energy
    ldata.color = color
    ldata.shape = "RECTANGLE" if size_y is not None else "DISK"
    ldata.size = size_x
    if size_y is not None:
        ldata.size_y = size_y
    lobj = bpy.data.objects.new(name, ldata)
    bpy.context.collection.objects.link(lobj)
    lobj.location = location
    lobj.rotation_euler = (Vector(target) - Vector(location)).to_track_quat("-Z", "Y").to_euler()
    return lobj


# ---------------------------------------------------------------------------
# Portrait 1: AEGIS — Heavy Armored Vanguard Battle-Duck Bust
# ---------------------------------------------------------------------------

def render_aegis_portrait():
    scene = reset_scene()

    m_feather = make_feather_mat(
        "M_AegisFeather",
        col_dark=(0.56, 0.34, 0.05, 1.0),
        col_light=(0.98, 0.76, 0.20, 1.0),
        sheen=0.60,
        roughness=0.48,
    )
    m_brow = make_feather_mat(
        "M_AegisBrowFeather",
        col_dark=(0.30, 0.16, 0.03, 1.0),
        col_light=(0.62, 0.38, 0.08, 1.0),
        sheen=0.45,
        roughness=0.52,
    )
    m_beak = make_beak_mat(
        "M_AegisBeak",
        col_base=(0.88, 0.35, 0.03, 1.0),
        col_tip=(0.52, 0.16, 0.02, 1.0),
    )
    m_gunmetal = make_brushed_metal_mat(
        "M_AegisGunmetal",
        col_dark=(0.06, 0.08, 0.11, 1.0),
        col_light=(0.20, 0.24, 0.31, 1.0),
        rough_min=0.20,
        rough_max=0.40,
        metallic=0.94,
        bump_str=0.09,
    )
    m_bronze = make_brushed_metal_mat(
        "M_AegisGildedBronze",
        col_dark=(0.48, 0.30, 0.08, 1.0),
        col_light=(0.94, 0.70, 0.26, 1.0),
        rough_min=0.16,
        rough_max=0.34,
        metallic=0.96,
        bump_str=0.07,
    )
    m_rune = make_emissive_mat("M_AegisStormRune", (0.14, 0.88, 1.0, 1.0), strength=15.0)
    m_eye_dark = make_glossy_eye_mat("M_AegisEyeDark", (0.010, 0.020, 0.038, 1.0))
    m_eye_sclera = make_glossy_eye_mat("M_AegisEyeSclera", (0.85, 0.92, 0.96, 1.0))
    m_dark_detail = make_brushed_metal_mat(
        "M_AegisDarkRecess",
        col_dark=(0.02, 0.02, 0.03, 1.0),
        col_light=(0.04, 0.05, 0.07, 1.0),
        rough_min=0.5,
        rough_max=0.7,
        metallic=0.4,
        bump_str=0.04,
    )

    # 1. Sculpted Heroic Duck Head, Cheeks & Neck
    add_smooth_mesh("sphere", (0.0, 0.0, 1.06), scale=(0.305, 0.285, 0.285), mat=m_feather, name="AegisHead")
    for sy in (-1.0, 1.0):
        add_smooth_mesh("sphere", (0.08, sy * 0.155, 0.985), scale=(0.14, 0.115, 0.10), mat=m_feather, name=f"AegisCheek_{sy}")
    add_smooth_mesh("cylinder", (-0.01, 0.0, 0.82), radius=0.195, depth=0.26, mat=m_feather, name="AegisNeck")

    # 2. Anatomically Sculpted BMesh Duck Bill (NO rectangular boxes!)
    build_sculpted_duck_bill((0.22, 0.0, 0.97), m_beak, m_dark_detail, length=0.34, width=0.145, height=0.074, pitch=math.radians(3))

    # 3. Expressive, Clearly Visible Fierce Battle-Duck Eyes & Angled Heroic Brows!
    for sy in (-1.0, 1.0):
        # White sclera base slightly recessed
        add_smooth_mesh("sphere", (0.205, sy * 0.150, 1.072), scale=(0.056, 0.050, 0.060), mat=m_eye_sclera, name=f"AegisEyeWhite_{sy}")
        # Glossy dark iris/pupil facing forward-outward
        add_smooth_mesh("sphere", (0.236, sy * 0.163, 1.072), scale=(0.038, 0.035, 0.045), mat=m_eye_dark, name=f"AegisEyePupil_{sy}")
        # Crisp glowing storm-cyan battle iris ring
        add_smooth_mesh(
            "torus",
            (0.258, sy * 0.172, 1.073),
            rotation=(0.0, math.radians(82), sy * math.radians(24)),
            radius=0.021,
            depth=0.0052,
            mat=m_rune,
            subsurf=1,
            name=f"AegisEyeIrisGlow_{sy}",
        )
        # Fierce V-angled heroic furrowed eyebrow (inner corner tilted DOWN toward nose, outer corner UP!)
        add_smooth_mesh(
            "sphere",
            (0.222, sy * 0.148, 1.122),
            rotation=(sy * math.radians(26), math.radians(14), sy * math.radians(-18)),
            scale=(0.088, 0.092, 0.026),
            mat=m_brow,
            name=f"AegisFierceBrow_{sy}",
        )

    # 4. Closed-Top Forged Gunmetal Vanguard Battle-Helm + Gilded Bronze Trim & Sculpted Crest Fin
    helm_loc = (-0.015, 0.0, 1.095)
    helm_rot = (0.0, math.radians(6), 0.0)
    create_vanguard_helm_dome("AegisHelmDome", 0.345, 0.325, 0.315, helm_loc, helm_rot, m_gunmetal, thickness=0.032)
    create_helm_rim_band("AegisHelmRimTrim", 0.352, 0.332, 0.318, helm_loc, helm_rot, m_bronze, thickness=0.022, band_width=0.085)
    create_sculpted_crest_fin("AegisHelmCrest", (-0.015, 0.0, 1.11), (0.0, math.radians(6), 0.0), m_bronze)

    # Subtle glowing cyan storm-rune diamond cleanly set on the center forehead of the helm
    add_smooth_mesh(
        "sphere",
        (0.326, 0.0, 1.218),
        rotation=(0.0, math.radians(22), 0.0),
        scale=(0.018, 0.032, 0.048),
        mat=m_rune,
        subsurf=1,
        name="AegisHelmRuneGem",
    )
    # Gilded bronze diamond bezel framing forehead storm rune
    add_smooth_mesh(
        "torus",
        (0.322, 0.0, 1.218),
        rotation=(0.0, math.radians(68), 0.0),
        radius=0.044,
        depth=0.011,
        mat=m_bronze,
        subsurf=2,
        name="AegisHelmRuneBezel",
    )

    # 5. Heavy Armored Gorget, Chest Cuirass & Massive Layered Pauldrons
    add_smooth_mesh("sphere", (-0.02, 0.0, 0.45), scale=(0.42, 0.56, 0.42), mat=m_gunmetal, name="AegisCuirass")
    create_curved_collar("AegisGorget", 0.30, 0.33, 0.16, math.radians(-115), math.radians(115), (0.01, 0.0, 0.76), (0.0, math.radians(-8), 0.0), m_gunmetal, thickness=0.032)
    create_curved_collar("AegisGorgetTrim", 0.318, 0.348, 0.030, math.radians(-118), math.radians(118), (0.015, 0.0, 0.835), (0.0, math.radians(-8), 0.0), m_bronze, thickness=0.024, taper_top=1.01)

    # Sculpted curved breastplate medallion + glowing storm-cyan arc core (flush full golden bezel!)
    add_smooth_mesh("sphere", (0.29, 0.0, 0.56), scale=(0.14, 0.28, 0.22), mat=m_gunmetal, name="AegisChestPlate")
    add_smooth_mesh("torus", (0.425, 0.0, 0.565), rotation=(0.0, math.radians(84), 0.0), radius=0.088, depth=0.022, mat=m_bronze, subsurf=2, name="AegisCoreFrame")
    add_smooth_mesh("sphere", (0.432, 0.0, 0.565), scale=(0.028, 0.068, 0.068), mat=m_rune, subsurf=2, name="AegisCoreGem")

    # Massive Layered Gunmetal & Gilded-Bronze Shoulder Pauldrons
    for sy in (-1.0, 1.0):
        add_smooth_mesh("sphere", (-0.02, sy * 0.52, 0.66), rotation=(sy * math.radians(24), math.radians(6), sy * math.radians(-8)), scale=(0.34, 0.26, 0.24), mat=m_gunmetal, name=f"AegisPauldronMain_{sy}")
        add_smooth_mesh("torus", (-0.01, sy * 0.49, 0.71), rotation=(sy * math.radians(52), math.radians(8), sy * math.radians(-10)), radius=0.255, depth=0.034, mat=m_bronze, subsurf=2, name=f"AegisPauldronRim_{sy}")
        add_smooth_mesh("sphere", (-0.03, sy * 0.58, 0.49), rotation=(sy * math.radians(18), 0.0, 0.0), scale=(0.30, 0.22, 0.19), mat=m_gunmetal, name=f"AegisPauldronLower_{sy}")
        for rx, rz in [(0.23, 0.70), (0.26, 0.60), (0.22, 0.50)]:
            add_smooth_mesh("sphere", (rx, sy * 0.50, rz), radius=0.022, mat=m_bronze, subsurf=1, name=f"AegisRivet_{sy}_{rz}")

    # 6. Heroic 3/4 Portrait Camera & 3-Point Studio Rim Lighting
    target = (0.08, 0.0, 0.96)
    cam_loc = (2.42, -1.42, 1.08)
    add_studio_camera_and_backdrop(
        scene,
        cam_loc=cam_loc,
        target_loc=target,
        lens=64.0,
        backdrop_center=(0.028, 0.062, 0.095, 1.0),
        backdrop_edge=(0.005, 0.008, 0.014, 1.0),
    )

    add_area_light("AegisKeyWarm", (2.4, -2.5, 2.3), target, energy=195.0, color=(1.0, 0.88, 0.70), size_x=1.5, size_y=1.2)
    add_area_light("AegisRimCyan", (-1.4, 2.1, 2.1), (0.0, 0.0, 1.05), energy=290.0, color=(0.18, 0.86, 1.0), size_x=1.2, size_y=1.6)
    add_area_light("AegisRimGold", (-1.3, -1.9, 1.6), (0.0, -0.25, 0.92), energy=115.0, color=(1.0, 0.74, 0.36), size_x=1.0, size_y=1.3)
    add_area_light("AegisFaceFill", (2.6, 1.6, 1.05), (0.18, 0.0, 1.04), energy=48.0, color=(0.74, 0.86, 1.0), size_x=1.6)
    add_area_light("AegisBackHalo", (-0.6, 0.3, 1.1), (-2.6, 1.5, 1.0), energy=58.0, color=(0.14, 0.62, 0.95), size_x=1.6)

    out_path = os.path.join(OUT_DIR, "T_UI_Portrait_Aegis.png")
    scene.render.filepath = out_path
    bpy.ops.render.render(write_still=True)
    print(f"[Portrait] Rendered {out_path} (512x512 RGBA)")
    return out_path


# ---------------------------------------------------------------------------
# Portrait 2: STRIDER — Sleek Arcane Ranger Battle-Duck Bust
# ---------------------------------------------------------------------------

def render_strider_portrait():
    scene = reset_scene()

    m_feather = make_feather_mat(
        "M_StriderFeather",
        col_dark=(0.44, 0.39, 0.30, 1.0),
        col_light=(0.94, 0.88, 0.74, 1.0),
        sheen=0.55,
        roughness=0.48,
    )
    m_beak = make_beak_mat(
        "M_StriderBeak",
        col_base=(0.82, 0.31, 0.04, 1.0),
        col_tip=(0.42, 0.14, 0.03, 1.0),
    )
    m_leather = make_leather_mat(
        "M_StriderLeather",
        col_dark=(0.022, 0.030, 0.048, 1.0),
        col_light=(0.075, 0.095, 0.138, 1.0),
    )
    m_leather_dark = make_leather_mat(
        "M_StriderLeatherDark",
        col_dark=(0.014, 0.018, 0.030, 1.0),
        col_light=(0.048, 0.058, 0.082, 1.0),
    )
    m_silver = make_brushed_metal_mat(
        "M_StriderSilver",
        col_dark=(0.36, 0.42, 0.50, 1.0),
        col_light=(0.82, 0.88, 0.96, 1.0),
        rough_min=0.15,
        rough_max=0.32,
        metallic=0.96,
        bump_str=0.06,
    )
    m_titanium = make_brushed_metal_mat(
        "M_StriderTitanium",
        col_dark=(0.07, 0.09, 0.14, 1.0),
        col_light=(0.24, 0.29, 0.38, 1.0),
        rough_min=0.18,
        rough_max=0.36,
        metallic=0.94,
        bump_str=0.07,
    )
    m_optic = make_emissive_mat("M_StriderOpticBlue", (0.10, 0.68, 1.0, 1.0), strength=16.0)
    m_optic_core = make_emissive_mat("M_StriderOpticCore", (0.70, 0.96, 1.0, 1.0), strength=24.0)

    # 1. Sleek Agile Battle-Duck Head, Cheeks, Neck & Sculpted Aerodynamic Bill
    add_smooth_mesh("sphere", (0.04, 0.0, 1.04), scale=(0.285, 0.255, 0.265), mat=m_feather, name="StriderHead")
    for sy in (-1.0, 1.0):
        add_smooth_mesh("sphere", (0.10, sy * 0.135, 0.978), scale=(0.125, 0.095, 0.090), mat=m_feather, name=f"StriderCheek_{sy}")
    add_smooth_mesh("cylinder", (0.0, 0.0, 0.80), radius=0.18, depth=0.26, mat=m_leather_dark, name="StriderNeck")

    build_sculpted_duck_bill((0.23, 0.0, 0.965), m_beak, m_titanium, length=0.36, width=0.132, height=0.066, pitch=math.radians(4))

    # 2. Sleek Tactical Arcane Visor & Twin Glowing Electric-Blue Optic Goggles (100% Unobstructed in Front!)
    # Recessed dark-titanium goggle strap hugging the temples BEHIND the forward optic lenses
    create_curved_collar("StriderGoggleStrap", 0.285, 0.262, 0.065, math.radians(-115), math.radians(115), (0.04, 0.0, 1.088), (0.0, math.radians(6), 0.0), m_titanium, thickness=0.018, taper_top=1.0)
    # Sleek silver nose-bridge cleanly linking the two optic lenses (does not cross over lenses!)
    create_curved_collar("StriderVisorSilverBridge", 0.312, 0.280, 0.022, math.radians(-16), math.radians(16), (0.055, 0.0, 1.094), (0.0, math.radians(6), 0.0), m_silver, thickness=0.014, taper_top=1.0)

    for sy in (-1.0, 1.0):
        # Twin precision forward-mounted silver-bezeled glowing electric-blue optic lenses!
        eye_loc = (0.305, sy * 0.126, 1.086)
        eye_rot = (0.0, math.radians(85), sy * math.radians(22))
        add_smooth_mesh("cylinder", eye_loc, rotation=eye_rot, radius=0.066, depth=0.044, mat=m_titanium, subsurf=1, name=f"StriderOpticHousing_{sy}")
        add_smooth_mesh("torus", (0.326, sy * 0.134, 1.088), rotation=eye_rot, radius=0.060, depth=0.012, mat=m_silver, subsurf=2, name=f"StriderOpticBezel_{sy}")
        add_smooth_mesh("cylinder", (0.324, sy * 0.133, 1.088), rotation=eye_rot, radius=0.052, depth=0.016, mat=m_optic, subsurf=1, name=f"StriderOpticLens_{sy}")
        add_smooth_mesh("cylinder", (0.334, sy * 0.137, 1.088), rotation=eye_rot, radius=0.020, depth=0.010, mat=m_optic_core, subsurf=1, name=f"StriderOpticCore_{sy}")

    # 3. Properly Oriented Open-Front Draped Dark-Leather Ranger Hood + Silver Trim Piping!
    create_ranger_hood_shell("StriderHood", (0.04, 0.0, 1.078), (0.0, math.radians(10), 0.0), m_leather, m_silver)

    # Layered dark-leather scarf / cowl folds wrapping snugly below the chin & beak
    add_smooth_mesh("torus", (0.03, 0.0, 0.81), rotation=(0.0, math.radians(12), 0.0), radius=0.275, depth=0.068, mat=m_leather, subsurf=2, name="StriderCowlUpper")
    add_smooth_mesh("torus", (0.02, 0.0, 0.71), rotation=(0.0, math.radians(15), 0.0), radius=0.345, depth=0.078, mat=m_leather_dark, subsurf=2, name="StriderCowlLower")

    # 4. Sleek Leather Ranger Mantle, Brushed-Silver Shoulder Guards & Winged Cloak Clasp
    add_smooth_mesh("sphere", (-0.02, 0.0, 0.44), scale=(0.38, 0.54, 0.40), mat=m_leather_dark, name="StriderTorso")
    for sy in (-1.0, 1.0):
        add_smooth_mesh("sphere", (-0.02, sy * 0.47, 0.63), rotation=(sy * math.radians(22), math.radians(8), 0.0), scale=(0.31, 0.24, 0.21), mat=m_leather, name=f"StriderShoulderMantle_{sy}")
        add_smooth_mesh("torus", (0.01, sy * 0.45, 0.67), rotation=(sy * math.radians(52), math.radians(8), sy * math.radians(-10)), radius=0.22, depth=0.022, mat=m_silver, subsurf=2, name=f"StriderShoulderTrim_{sy}")

    # Ornate Metallic Brushed-Silver Cloak Clasp prominently mounted cleanly below cowl on front chest!
    clasp_loc = (0.378, -0.135, 0.520)
    clasp_rot = (math.radians(-6), math.radians(82), math.radians(-20))
    add_smooth_mesh("torus", clasp_loc, rotation=clasp_rot, radius=0.076, depth=0.017, mat=m_silver, subsurf=2, name="StriderClaspRing")
    add_smooth_mesh("cylinder", (0.366, -0.130, 0.518), rotation=clasp_rot, radius=0.062, depth=0.022, mat=m_titanium, subsurf=1, name="StriderClaspBacking")
    add_smooth_mesh("sphere", (0.390, -0.141, 0.522), scale=(0.024, 0.042, 0.048), mat=m_optic, subsurf=1, name="StriderClaspGem")
    # Sculpted curved silver wing-blades flanking cleanly outside the clasp ring
    for side in (-1.0, 1.0):
        add_smooth_mesh(
            "sphere",
            (0.352 - side * 0.036, -0.135 + side * 0.128, 0.534),
            rotation=(math.radians(14 * side), math.radians(-10), math.radians(-20 + side * 14)),
            scale=(0.018, 0.068, 0.028),
            mat=m_silver,
            subsurf=2,
            name=f"StriderClaspWing_{side}",
        )

    # 5. Heroic 3/4 Portrait Camera & Dramatic Rim Studio Lighting
    target = (0.08, -0.02, 0.96)
    cam_loc = (2.42, -1.38, 1.06)
    add_studio_camera_and_backdrop(
        scene,
        cam_loc=cam_loc,
        target_loc=target,
        lens=64.0,
        backdrop_center=(0.020, 0.052, 0.098, 1.0),
        backdrop_edge=(0.004, 0.006, 0.014, 1.0),
    )

    add_area_light("StriderKeySilver", (2.4, -2.4, 2.3), target, energy=185.0, color=(0.90, 0.95, 1.0), size_x=1.5, size_y=1.2)
    add_area_light("StriderRimBlue", (-1.4, 2.0, 2.2), (0.0, 0.0, 1.05), energy=320.0, color=(0.16, 0.70, 1.0), size_x=1.1, size_y=1.6)
    add_area_light("StriderRimLeft", (-1.3, -1.9, 1.6), (0.0, -0.25, 0.95), energy=125.0, color=(0.58, 0.84, 1.0), size_x=1.0, size_y=1.3)
    add_area_light("StriderFaceKey", (2.5, 1.1, 0.85), (0.20, 0.0, 1.02), energy=58.0, color=(1.0, 0.78, 0.54), size_x=1.4)
    add_area_light("StriderBackHalo", (-0.6, 0.25, 1.08), (-2.6, 1.4, 1.0), energy=60.0, color=(0.12, 0.52, 1.0), size_x=1.6)

    out_path = os.path.join(OUT_DIR, "T_UI_Portrait_Strider.png")
    scene.render.filepath = out_path
    bpy.ops.render.render(write_still=True)
    print(f"[Portrait] Rendered {out_path} (512x512 RGBA)")
    return out_path


def main():
    print("[DuckPortraits] Rendering 3D studio-lit character portraits in Cycles...")
    render_aegis_portrait()
    render_strider_portrait()
    print("[DuckPortraits] Done!")


if __name__ == "__main__":
    main()
