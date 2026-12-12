"""Regenerate Duck's foliage and movement materials in Unreal Editor, outside PIE."""
import unreal as ue

mel = ue.MaterialEditingLibrary
assets = ue.EditorAssetLibrary
root = "/Game/Duck/Materials/"
instances = root + "Instances/MI_"


def material(path):
    folder, name = path.rsplit("/", 1)
    if assets.does_asset_exist(path):
        mat = assets.load_asset(path)
        mel.delete_all_material_expressions(mat)
        return mat
    return ue.AssetToolsHelpers.get_asset_tools().create_asset(name, folder, ue.Material, ue.MaterialFactoryNew())


def node(mat, kind, x, y, **props):
    result = mel.create_material_expression(mat, getattr(ue, "MaterialExpression" + kind), x, y)
    for prop, value in props.items():
        result.set_editor_property(prop, value)
    return result


def link(source, target, socket):
    if not mel.connect_material_expressions(source, "", target, socket):
        raise RuntimeError(f"Cannot connect {source} to {target}.{socket}")


def output(source, prop):
    if not mel.connect_material_property(source, "", getattr(ue.MaterialProperty, "MP_" + prop)):
        raise RuntimeError(f"Cannot connect {prop}")


def shader(mat, label, code, size, x, y, **inputs):
    pins = []
    for name in inputs:
        pin = ue.CustomInput()
        pin.set_editor_property("input_name", name)
        pins.append(pin)
    expr = node(mat, "Custom", x, y, inputs=pins, description=label, code=code,
                output_type=getattr(ue.CustomMaterialOutputType, "CMOT_FLOAT" + str(size)))
    for name, src in inputs.items():
        link(src, expr, name)
    return expr


def mask(mat, source, rgb, x, y):
    split = node(mat, "ComponentMask", x, y, r=rgb, g=rgb, b=rgb, a=not rgb)
    link(source, split, "")
    return split


def finish(mat, usage):
    mel.set_base_material_usage(mat, usage)
    mel.recompile_material(mat)
    if not assets.save_loaded_asset(mat, False):
        raise RuntimeError(f"Couldn't save {mat}")


def movement():
    mat = material(root + "VFX/M_CloudStep")
    mat.set_editor_property("blend_mode", ue.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property("shading_model", ue.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("two_sided", True)
    # Relative time gives every puff its own expansion and evaporation, independent of frame rate.
    mist = shader(mat, "Rolling dust and sunlit edges", """
float2 p = UV * 2 - 1;
float r = length(p);
float2 q = p * (1.3 - Age * .4) + float2(Seed * 7, Age * .85);
q += .13 * sin(q.yx * 5.2 + Age * 3);
float2 eddy = sin(q.xy * 8.7 + 1.3 * sin(q.yx * 6.2));
float lobes = dot(eddy, float2(.081, .094)) + .048 * sin(dot(q, float2(21, 14)));
float rim = r - lobes + .24 * Age;
float cover = (1 - smoothstep(.39, .81, rim)) * (1 - smoothstep(.68, .98, r));
float highlight = smoothstep(.22, .58, rim) + .14 * eddy.y - .25 * p.y;
float3 tint = lerp(float3(.19,.15,.105), float3(1.05,.81,.47), saturate(highlight));
return float4(tint, cover * .42 * (1 - smoothstep(.08, .94, Age)));
""", 4, -830, 10, UV=node(mat, "TextureCoordinate", -1150, -170),
                  Age=node(mat, "ParticleRelativeTime", -1150, 30),
                  Seed=node(mat, "ParticleRandom", -1150, 210))
    output(mask(mat, mist, True, -480, -100), "EMISSIVE_COLOR")
    fade = node(mat, "DepthFade", -240, 170, fade_distance_default=20.0)
    link(mask(mat, mist, False, -480, 160), fade, "")
    output(fade, "OPACITY")
    finish(mat, ue.MaterialUsage.MATUSAGE_NIAGARA_SPRITES)
    for name in ("DashBurst", "FootstepDust"):
        assign_sprite(name, "CloudStepMist", mat)


def assign_sprite(name, emitter, mat):
    system = assets.load_asset("/Game/Duck/VFX/NS_" + name)
    prefix = system.get_path_name() + ":" + emitter + "_"
    renderers = [r for r in ue.ObjectIterator(ue.NiagaraSpriteRendererProperties)
                 if r.get_path_name().startswith(prefix)]
    if len(renderers) != 1:
        raise RuntimeError(f"Expected one {emitter} renderer on {name}")
    if renderers[0].get_editor_property("material") != mat:
        system.modify()
        renderers[0].set_editor_property("material", mat)
        if not assets.save_loaded_asset(system, False):
            raise RuntimeError(f"Couldn't save {system}")


def spell_sparks():
    mat = material(root + "VFX/M_GildedMote")
    mat.set_editor_property("blend_mode", ue.BlendMode.BLEND_ADDITIVE)
    mat.set_editor_property("shading_model", ue.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("two_sided", True)
    glint = shader(mat, "Fading gold flecks", """
float2 p = abs(UV * 2 - 1);
float diamond = 1 - smoothstep(.06, .49, dot(p,float2(1.5,.79)));
float halo = pow(saturate(1 - length(p)), 3);
float fade = 1 - smoothstep(.04, .65, Age);
return (float3(4.1,2.55,.91)*diamond + float3(1,.43,.095)*halo) * fade;
""", 3, -390, 0, UV=node(mat, "TextureCoordinate", -720, -90),
                  Age=node(mat, "ParticleRelativeTime", -720, 130))
    output(glint, "EMISSIVE_COLOR")
    finish(mat, ue.MaterialUsage.MATUSAGE_NIAGARA_SPRITES)
    assign_sprite("ArcaneBoltBurst", "ArcaneMotes", mat)


# Local height at full bend (cm), lateral travel (cm), shaded and lit colors.
FOLIAGE = {
    "TreeFoliageDark": (665, 9, (.019, .049, .043), (.135, .25, .107)),
    "TreeFoliageLight": (665, 9, (.037, .093, .063), (.219, .34, .126)),
    "GoldenTreeLeaves": (795, 13, (.28, .079, .009), (.98, .605, .065)),
    "GrassBlade": (56, 8, (.059, .099, .028), (.32, .46, .12)),
    "Wildflower": (56, 8, (.49, .182, .025), (1, .83, .39)),
    "MeadowGrass": (78, 10, (.082, .162, .038), (.37, .48, .13)),
    "GoldenFlowers": (78, 10, (.79, .259, .026), (1, .86, .28)),
}


def tune(name, parent=None, **params):
    mi = assets.load_asset(instances + name)
    if parent:
        mel.set_material_instance_parent(mi, parent)
    for param, value in params.items():
        if isinstance(value, tuple):
            ok = mel.set_material_instance_vector_parameter_value(mi, param, ue.LinearColor(*value, 1))
        else:
            ok = mel.set_material_instance_scalar_parameter_value(mi, param, value)
        if not ok:
            raise RuntimeError(f"Couldn't set {name}.{param}")
    mel.update_material_instance(mi)
    if not assets.save_loaded_asset(mi, False):
        raise RuntimeError(f"Couldn't save {mi}")


def foliage():
    mat = material(root + "M_FieldWind")
    mat.set_editor_property("blend_mode", ue.BlendMode.BLEND_MASKED)
    mat.set_editor_property("two_sided", True)
    mat.set_editor_property("shading_model", ue.MaterialShadingModel.MSM_TWO_SIDED_FOLIAGE)
    world = node(mat, "WorldPosition", -1550, 100,
                 world_position_shader_offset=ue.WorldPositionIncludedOffsets.WPT_EXCLUDE_ALL_SHADER_OFFSETS)
    height = node(mat, "ScalarParameter", -1490, 310, parameter_name="TipHeight", default_value=70)
    bend = shader(mat, "Meadow gusts", """
float h = saturate(Rest.z / max(1., HeightCM));
float phase = dot(P.xy, float2(.0057, .0038)) - Clock * 2.1;
float gust = sin(phase) + .35 * sin(phase * 1.63 + Clock * .38);
float flutter = sin(dot(P.xy, float2(.025, -.016)) - Clock * 4.5);
float reach = Travel * h * h * (.38 + .56 * gust + .16 * flutter);
return float3(reach, reach * .48 + h * flutter, -.05 * abs(reach));
""", 3, -650, 610, P=world, HeightCM=height, Rest=node(mat, "PreSkinnedPosition", -1230, 520),
                  Clock=node(mat, "Time", -1230, 720),
                  Travel=node(mat, "ScalarParameter", -1230, 920, parameter_name="TravelCM", default_value=8))
    output(bend, "WORLD_POSITION_OFFSET")
    # A coarse wash of color plus small strokes on the crowns. World coordinates
    # exclude displacement so the pattern rides along as branches sway.
    leaf = shader(mat, "Broken canopy and meadow pigment", """
float3 w = P * .008;
float wash = sin(w.x + .43*w.z) * cos(w.y - .82*w.z) + .56*sin(.41*w.y + .29*w.x);
// Project onto three axes to avoid stretching a flat pattern over rounded crowns.
float3 q = P * float3(.082,.079,.116);
q += .34 * sin(q.zxy * 1.7 + sin(q.yzx));
float3 tile = floor(q);
float3 hash = frac(tile * float3(.1031,.1030,.0973));
hash += dot(hash, hash.yzx + 33.33);
float rnd = frac((hash.x + hash.y) * hash.z);
float3 uv = frac(q) - .5 + .22 * (frac(hash) - .5);
float fleck = 1 - smoothstep(.09, .34, dot(uv,uv));
float crown = step(200., HeightCM);
float detail = 1 - smoothstep(2300., 6800., distance(Eye, P));
float stroke = ((rnd - .5) * .43 + .13) * fleck * detail;
float pigment = saturate(.36 + .20 * wash + lerp(stroke * .32, stroke, crown) + .19 * Normal.z);
float3 dye = lerp(Shade, Sun, pigment);
float gap = step(.79, rnd) * step(wash, .23) * fleck;
return float4(dye, Fade * (1 - gap * crown * detail));
""", 4, -940, -390, P=world, HeightCM=height, Eye=node(mat, "CameraPositionWS", -1730, -670),
                   Normal=node(mat, "PixelNormalWS", -1450, -910),
                   Shade=node(mat, "VectorParameter", -1460, -680, parameter_name="BaseColor",
                              default_value=ue.LinearColor(.05, .1, .03, 1)),
                   Sun=node(mat, "VectorParameter", -1460, -435, parameter_name="AccentColor",
                            default_value=ue.LinearColor(.44, .53, .14, 1)),
                   Fade=node(mat, "PerInstanceFadeAmount", -1460, -155))
    color = mask(mat, leaf, True, -490, -410)
    output(color, "BASE_COLOR")
    output(mask(mat, leaf, False, -490, -180), "OPACITY_MASK")
    output(node(mat, "Constant", -370, 45, r=.82), "ROUGHNESS")
    soft = node(mat, "Multiply", -300, 380, const_b=.52)
    link(color, soft, "A")
    output(soft, "SUBSURFACE_COLOR")
    mel.set_base_material_usage(mat, ue.MaterialUsage.MATUSAGE_NANITE)
    finish(mat, ue.MaterialUsage.MATUSAGE_INSTANCED_STATIC_MESHES)
    for name, (h, travel, shade, light) in FOLIAGE.items():
        tune(name, mat, TipHeight=h, TravelCM=travel, BaseColor=shade, AccentColor=light)


def terrain():
    tune("TerrainGrass", BaseColor=(.123, .218, .07), SecondaryColor=(.351, .387, .129),
         DetailNormalStrength=.20, DetailAlbedoStrength=.24, DetailRoughnessStrength=.20)
    tune("TerrainDirtPath", DetailNormalStrength=.42, DetailAlbedoStrength=.36)
    tune("GreatTreeGoldCanopy", EmissiveIntensity=.52, EmissiveColor=(1., .55, .076))


def build_all():
    movement()
    spell_sparks()
    foliage()
    terrain()


if __name__ == "__main__":
    build_all()
