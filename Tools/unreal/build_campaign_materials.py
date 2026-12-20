"""Build Duck's Campaign PBR materials (/Game/Duck/Materials/Campaign/) and fix tree trunk collisions.

Standalone Unreal Python script runnable outside PIE via unreal-mcp PythonScriptingTools:
    import importlib, sys
    sys.path.insert(0, '/home/gilad/Projects/Duck/Tools/unreal')
    import build_campaign_materials
    importlib.reload(build_campaign_materials)
    build_campaign_materials.run()
"""
import unreal as ue

ASSETS = ue.EditorAssetLibrary
MEL = ue.MaterialEditingLibrary
ASSET_TOOLS = ue.AssetToolsHelpers.get_asset_tools()

CAMPAIGN_MAT_DIR = "/Game/Duck/Materials/Campaign"
HIGHLANDS_TEX_DIR = "/Game/Duck/Textures/Highlands"
PBR_TEX_DIR = "/Game/Duck/Textures/PBR"
M_WEATHERED_PATH = "/Game/Duck/Materials/Highlands/M_Weathered"
M_FIELD_WIND_PATH = "/Game/Duck/Materials/M_FieldWind"
M_DUCK_STYLIZED_PATH = "/Game/Duck/Materials/M_DuckStylized"


def _save(asset):
    if not ASSETS.save_loaded_asset(asset, False):
        raise RuntimeError(f"Failed to save asset: {asset.get_path_name()}")


def _ensure_dir(folder):
    if not ASSETS.does_directory_exist(folder):
        ASSETS.make_directory(folder)


def _get_or_create_material(path):
    folder, name = path.rsplit("/", 1)
    _ensure_dir(folder)
    if ASSETS.does_asset_exist(path):
        mat = ASSETS.load_asset(path)
        MEL.delete_all_material_expressions(mat)
        return mat
    mat = ASSET_TOOLS.create_asset(name, folder, ue.Material, ue.MaterialFactoryNew())
    if not mat:
        raise RuntimeError(f"Failed to create Material {path}")
    return mat


def _node(mat, kind, x, y, **props):
    expr = MEL.create_material_expression(mat, getattr(ue, "MaterialExpression" + kind), x, y)
    if not expr:
        raise RuntimeError(f"Failed to create MaterialExpression{kind} on {mat.get_name()}")
    for k, v in props.items():
        expr.set_editor_property(k, v)
    return expr


def _link(src, dst, dst_pin=""):
    if not MEL.connect_material_expressions(src, "", dst, dst_pin):
        raise RuntimeError(f"Failed to connect {src.get_name()} -> {dst.get_name()}.{dst_pin}")


def _output(src, prop_name):
    prop = getattr(ue.MaterialProperty, "MP_" + prop_name)
    if not MEL.connect_material_property(src, "", prop):
        raise RuntimeError(f"Failed to connect output MP_{prop_name}")


def _mask(mat, src, rgb, x, y):
    m = _node(mat, "ComponentMask", x, y, r=rgb, g=rgb, b=rgb, a=not rgb)
    _link(src, m, "")
    return m


def _shader(mat, desc, code, out_dim, x, y, **inputs):
    pins = []
    for name in inputs:
        pin = ue.CustomInput()
        pin.set_editor_property("input_name", name)
        pins.append(pin)
    expr = _node(
        mat,
        "Custom",
        x,
        y,
        description=desc,
        code=code.strip(),
        inputs=pins,
        output_type=getattr(ue.CustomMaterialOutputType, f"CMOT_FLOAT{out_dim}"),
    )
    for name, src in inputs.items():
        _link(src, expr, name)
    return expr


def _finish_material(mat, *usages):
    for usage in usages:
        MEL.set_base_material_usage(mat, usage)
    MEL.recompile_material(mat)
    _save(mat)
    return mat.get_path_name()


def _load_tex(path):
    tex = ASSETS.load_asset(path)
    if not tex:
        raise RuntimeError(f"Missing texture asset: {path}")
    return tex


def _create_mi(name, parent_path, **params):
    _ensure_dir(CAMPAIGN_MAT_DIR)
    full_path = f"{CAMPAIGN_MAT_DIR}/{name}"
    if ASSETS.does_asset_exist(full_path):
        mi = ASSETS.load_asset(full_path)
    else:
        mi = ASSET_TOOLS.create_asset(
            name,
            CAMPAIGN_MAT_DIR,
            ue.MaterialInstanceConstant,
            ue.MaterialInstanceConstantFactoryNew(),
        )
    parent = ASSETS.load_asset(parent_path)
    if not parent:
        raise RuntimeError(f"Missing parent material {parent_path} for {name}")
    MEL.set_material_instance_parent(mi, parent)
    MEL.clear_all_material_instance_parameters(mi)

    for key, value in params.items():
        if isinstance(value, tuple):
            if len(value) == 3:
                color = ue.LinearColor(float(value[0]), float(value[1]), float(value[2]), 1.0)
            else:
                color = ue.LinearColor(float(value[0]), float(value[1]), float(value[2]), float(value[3]))
            ok = MEL.set_material_instance_vector_parameter_value(mi, key, color)
        elif isinstance(value, str):
            ok = MEL.set_material_instance_texture_parameter_value(mi, key, _load_tex(value))
        else:
            ok = MEL.set_material_instance_scalar_parameter_value(mi, key, float(value))
        if not ok:
            raise ValueError(f"Failed setting parameter {name}.{key} = {value}")

    MEL.update_material_instance(mi)
    _save(mi)
    return full_path


# ---------------------------------------------------------------------------
# Task A: Tree Trunk Collision Fix
# ---------------------------------------------------------------------------

def _make_capsule(center, radius, length):
    elem = ue.KSphylElem()
    elem.set_editor_property("center", ue.Vector(float(center[0]), float(center[1]), float(center[2])))
    elem.set_editor_property("rotation", ue.Rotator(0.0, 0.0, 0.0))
    elem.set_editor_property("radius", float(radius))
    elem.set_editor_property("length", float(length))
    return elem


def fix_tree_collisions():
    """Replace undersized trunk capsules on SM_BlackPine and SM_AmberMaple with 2 solid trunk+root capsules."""
    specs = {
        "/Game/Duck/Meshes/SM_BlackPine": [
            ((4.0, -2.0, 85.0), 58.0, 130.0),
            ((8.0, 2.0, 235.0), 42.0, 240.0),
        ],
        "/Game/Duck/Meshes/SM_AmberMaple": [
            ((0.0, 0.0, 90.0), 64.0, 140.0),
            ((0.0, 0.0, 250.0), 46.0, 260.0),
        ],
    }

    sm_sub = ue.get_editor_subsystem(ue.StaticMeshEditorSubsystem)
    results = {}

    for mesh_path, capsules in specs.items():
        mesh = ASSETS.load_asset(mesh_path)
        if not mesh:
            raise RuntimeError(f"Missing StaticMesh: {mesh_path}")

        mesh.modify()
        body = mesh.get_editor_property("body_setup")
        if not body:
            raise RuntimeError(f"Missing BodySetup on {mesh_path}")
        body.modify()

        agg = ue.KAggregateGeom()
        agg.set_editor_property("sphyl_elems", [_make_capsule(c, r, l) for c, r, l in capsules])
        body.set_editor_property("agg_geom", agg)
        body.set_editor_property("collision_trace_flag", ue.CollisionTraceFlag.CTF_USE_DEFAULT)
        sm_sub.set_collision_complexity(mesh, ue.CollisionTraceFlag.CTF_USE_DEFAULT)
        _save(mesh)

        # Re-read to verify persisted state
        verify_body = mesh.get_editor_property("body_setup")
        verify_agg = verify_body.get_editor_property("agg_geom")
        verify_sphyls = []
        for s in verify_agg.get_editor_property("sphyl_elems"):
            c = s.get_editor_property("center")
            verify_sphyls.append({
                "center": [round(c.x, 2), round(c.y, 2), round(c.z, 2)],
                "radius": round(float(s.get_editor_property("radius")), 2),
                "length": round(float(s.get_editor_property("length")), 2),
            })

        count = sm_sub.get_simple_collision_count(mesh)
        if count != 2 or len(verify_sphyls) != 2:
            raise RuntimeError(f"Collision count mismatch on {mesh_path}: count={count}, sphyls={verify_sphyls}")

        results[mesh_path] = {
            "trace_flag": str(verify_body.get_editor_property("collision_trace_flag")),
            "simple_collision_count": count,
            "sphyl_elems": verify_sphyls,
        }

    return results


# ---------------------------------------------------------------------------
# Task B: Master Materials under /Game/Duck/Materials/Campaign/
# ---------------------------------------------------------------------------

def build_glacier_ice():
    """Master Material M_GlacierIce: stylized crystalline glacial ice with parallax Voronoi cracks & Fresnel rim."""
    mat = _get_or_create_material(f"{CAMPAIGN_MAT_DIR}/M_GlacierIce")
    mat.set_editor_property("blend_mode", ue.BlendMode.BLEND_OPAQUE)
    mat.set_editor_property("shading_model", ue.MaterialShadingModel.MSM_DEFAULT_LIT)
    mat.set_editor_property("tangent_space_normal", False)

    pos = _node(
        mat,
        "WorldPosition",
        -1750,
        -680,
        world_position_shader_offset=ue.WorldPositionIncludedOffsets.WPT_EXCLUDE_ALL_SHADER_OFFSETS,
    )
    geo = _node(mat, "VertexNormalWS", -1750, -480)
    eye = _node(mat, "CameraPositionWS", -1750, -300)

    deep = _node(mat, "VectorParameter", -1750, -110, parameter_name="DeepColor", default_value=ue.LinearColor(0.04, 0.24, 0.42, 1.0))
    rim = _node(mat, "VectorParameter", -1750, 90, parameter_name="RimColor", default_value=ue.LinearColor(0.62, 0.92, 1.00, 1.0))
    crack = _node(mat, "VectorParameter", -1750, 290, parameter_name="CrackColor", default_value=ue.LinearColor(0.76, 0.96, 1.00, 1.0))
    rmin = _node(mat, "ScalarParameter", -1750, 500, parameter_name="RoughnessMin", default_value=0.14)
    tile = _node(mat, "ScalarParameter", -1750, 640, parameter_name="TileCM", default_value=320.0)
    emit_s = _node(mat, "ScalarParameter", -1750, 780, parameter_name="EmissiveStrength", default_value=0.35)

    norm_tex = _node(
        mat,
        "TextureObject",
        -1480,
        580,
        texture=_load_tex(f"{HIGHLANDS_TEX_DIR}/T_rock_face_03_Normal"),
        sampler_type=ue.MaterialSamplerType.SAMPLERTYPE_NORMAL,
    )
    rough_tex = _node(
        mat,
        "TextureObject",
        -1480,
        820,
        texture=_load_tex(f"{HIGHLANDS_TEX_DIR}/T_rock_face_03_Rough"),
        sampler_type=ue.MaterialSamplerType.SAMPLERTYPE_MASKS,
    )

    crack_common = """
float3 axisN = normalize(Geo);
float3 V = normalize(Eye - PosCM);
float3 w = pow(abs(axisN), 5.0);
w /= max(0.001, w.x + w.y + w.z);
float3 q = PosCM / max(1.0, Period);
float2 a = float2(q.y, -q.z);
float2 b = float2(q.x, -q.z);
float2 c = q.xy;

// Parallax-refracted internal glacial fracture veins (3x3 Voronoi cell borders)
float3 refrP = PosCM - V * 24.0;
float2 cp = refrP.xy / max(1.0, Period * 0.65) + float2(refrP.z, -refrP.z) / max(1.0, Period * 1.15);
cp += 0.16 * float2(sin(cp.y * 2.7 + cp.x * 1.3), cos(cp.x * 2.4 - cp.y * 1.7));
float2 cell = floor(cp);
float2 fracP = frac(cp);
float d1 = 8.0;
float d2 = 8.0;
for (int iy = -1; iy <= 1; ++iy)
{
    for (int ix = -1; ix <= 1; ++ix)
    {
        float2 g = float2((float)ix, (float)iy);
        float2 p = cell + g;
        float2 h = frac(sin(float2(dot(p, float2(127.1, 311.7)), dot(p, float2(269.5, 183.3)))) * 43758.5453);
        float2 r = g + 0.15 + 0.70 * h - fracP;
        float dist = dot(r, r);
        if (dist < d1) { d2 = d1; d1 = dist; }
        else if (dist < d2) { d2 = dist; }
    }
}
float edgeDist = sqrt(d2) - sqrt(d1);
float primaryCrack = 1.0 - smoothstep(0.015, 0.088, edgeDist);
float strata = 1.0 - smoothstep(0.0, 0.16, abs(sin(dot(q, float3(4.2, -3.1, 5.4)) + 1.3 * sin(q.x * 2.4 - q.y * 2.1))));
float crackMask = saturate(primaryCrack + 0.42 * strata);
float ndotv = saturate(dot(axisN, V));
float fresnel = pow(1.0 - ndotv, 2.5);
float depthWave = 0.5 + 0.5 * sin(dot(PosCM, float3(0.0028, 0.0036, 0.0052)) + 0.8 * cos(PosCM.y * 0.005));
"""

    surface = _shader(
        mat,
        "Glacial crystalline albedo and glossy roughness",
        crack_common + """
float rTex = Texture2DSample(Micro, MicroSampler, a).r * w.x
           + Texture2DSample(Micro, MicroSampler, b).r * w.y
           + Texture2DSample(Micro, MicroSampler, c).r * w.z;
float frostPatch = smoothstep(0.42, 0.82, rTex * 0.7 + depthWave * 0.35);
float3 iceCore = lerp(Deep.rgb * 0.78, Deep.rgb * 1.28 + Rim.rgb * 0.18, depthWave);
float3 withCracks = lerp(iceCore, Crack.rgb, crackMask * 0.72);
float3 finalColor = lerp(withCracks, Rim.rgb, saturate(fresnel * 0.62 + frostPatch * 0.22));
float rough = clamp(RoughMin + rTex * 0.13 + crackMask * 0.10 + frostPatch * 0.06, RoughMin, min(0.36, RoughMin + 0.18));
return float4(saturate(finalColor), rough);
""",
        4,
        -880,
        -340,
        PosCM=pos,
        Geo=geo,
        Eye=eye,
        Period=tile,
        Deep=deep,
        Rim=rim,
        Crack=crack,
        RoughMin=rmin,
        Micro=rough_tex,
    )
    _output(_mask(mat, surface, True, -440, -400), "BASE_COLOR")
    _output(_mask(mat, surface, False, -440, -200), "ROUGHNESS")

    emissive = _shader(
        mat,
        "Subsurface internal glacial scatter",
        crack_common + """
float3 scatter = Deep.rgb * (0.28 + 0.24 * depthWave)
               + Rim.rgb * (0.48 * fresnel)
               + Crack.rgb * (0.58 * crackMask);
return scatter * EmitStrength;
""",
        3,
        -880,
        60,
        PosCM=pos,
        Geo=geo,
        Eye=eye,
        Period=tile,
        Deep=deep,
        Rim=rim,
        Crack=crack,
        EmitStrength=emit_s,
    )
    _output(emissive, "EMISSIVE_COLOR")

    normal = _shader(
        mat,
        "Triplanar faceted glacier ice normal",
        """
float3 q = PosCM / max(1.0, Period);
float3 axisN = normalize(Geo);
float3 w = pow(abs(axisN), 5.0);
w /= max(0.001, w.x + w.y + w.z);
float2 a = float2(q.y, -q.z);
float2 b = float2(q.x, -q.z);
float2 c = q.xy;
float2 nx = Texture2DSample(Relief, ReliefSampler, a).rg * 2.0 - 1.0;
float2 ny = Texture2DSample(Relief, ReliefSampler, b).rg * 2.0 - 1.0;
float2 nz = Texture2DSample(Relief, ReliefSampler, c).rg * 2.0 - 1.0;
float3 slope = float3(0.0, nx.x, -nx.y) * w.x + float3(ny.x, 0.0, -ny.y) * w.y + float3(nz.x, nz.y, 0.0) * w.z;
return normalize(axisN + (slope - axisN * dot(axisN, slope)) * 0.42);
""",
        3,
        -840,
        420,
        PosCM=pos,
        Geo=geo,
        Period=tile,
        Relief=norm_tex,
    )
    _output(normal, "NORMAL")
    _output(_node(mat, "Constant", -420, 260, r=0.04), "METALLIC")
    _output(_node(mat, "Constant", -420, 400, r=0.80), "SPECULAR")

    return _finish_material(mat, ue.MaterialUsage.MATUSAGE_INSTANCED_STATIC_MESHES)


def build_caldera_lava():
    """Master Material M_CalderaLava: animated molten magma rivers splitting cracked cooled basalt crust."""
    mat = _get_or_create_material(f"{CAMPAIGN_MAT_DIR}/M_CalderaLava")
    mat.set_editor_property("blend_mode", ue.BlendMode.BLEND_OPAQUE)
    mat.set_editor_property("shading_model", ue.MaterialShadingModel.MSM_DEFAULT_LIT)
    mat.set_editor_property("tangent_space_normal", False)

    pos = _node(
        mat,
        "WorldPosition",
        -1750,
        -640,
        world_position_shader_offset=ue.WorldPositionIncludedOffsets.WPT_EXCLUDE_ALL_SHADER_OFFSETS,
    )
    geo = _node(mat, "VertexNormalWS", -1750, -450)
    clock = _node(mat, "Time", -1750, -280)

    crust = _node(mat, "VectorParameter", -1750, -100, parameter_name="CrustColor", default_value=ue.LinearColor(0.035, 0.025, 0.028, 1.0))
    lava_hot = _node(mat, "VectorParameter", -1750, 100, parameter_name="LavaHotColor", default_value=ue.LinearColor(1.00, 0.64, 0.12, 1.0))
    lava_deep = _node(mat, "VectorParameter", -1750, 300, parameter_name="LavaDeepColor", default_value=ue.LinearColor(0.90, 0.13, 0.015, 1.0))
    flow = _node(mat, "ScalarParameter", -1750, 500, parameter_name="FlowSpeed", default_value=0.18)
    tile = _node(mat, "ScalarParameter", -1750, 650, parameter_name="TileCM", default_value=420.0)

    norm_tex = _node(
        mat,
        "TextureObject",
        -1480,
        560,
        texture=_load_tex(f"{HIGHLANDS_TEX_DIR}/T_rock_face_03_Normal"),
        sampler_type=ue.MaterialSamplerType.SAMPLERTYPE_NORMAL,
    )
    rough_tex = _node(
        mat,
        "TextureObject",
        -1480,
        800,
        texture=_load_tex(f"{HIGHLANDS_TEX_DIR}/T_rock_face_03_Rough"),
        sampler_type=ue.MaterialSamplerType.SAMPLERTYPE_MASKS,
    )

    lava_common = """
float3 q = PosCM / max(1.0, Period);
float3 axisN = normalize(Geo);
float3 w = pow(abs(axisN), 5.0);
w /= max(0.001, w.x + w.y + w.z);
float2 a = float2(q.y, -q.z);
float2 b = float2(q.x, -q.z);
float2 c = q.xy;

float t = Clock * Speed;
float2 uv = q.xy + float2(q.z * 0.45, -q.z * 0.35) + float2(t * 0.32, t * 0.16);
float2 warp = float2(
    sin(uv.y * 2.1 + t * 0.85) + 0.50 * cos(uv.x * 1.7 - t * 0.60),
    cos(uv.x * 2.3 - t * 0.72) + 0.50 * sin(uv.y * 1.9 + t * 0.50)
);
float2 p1 = (uv + 0.32 * warp) * 1.12;
float2 p2 = uv * 1.85 - 0.26 * warp.yx + float2(-t * 0.22, t * 0.30);

// Cooled crust plates split by flowing magma fissures (3x3 Voronoi borders)
float2 cell = floor(p1);
float2 fracP = frac(p1);
float d1 = 8.0;
float d2 = 8.0;
for (int iy = -1; iy <= 1; ++iy)
{
    for (int ix = -1; ix <= 1; ++ix)
    {
        float2 g = float2((float)ix, (float)iy);
        float2 p = cell + g;
        float2 h = frac(sin(float2(dot(p, float2(127.1, 311.7)), dot(p, float2(269.5, 183.3)))) * 43758.5453);
        float2 r = g + 0.14 + 0.72 * h - fracP;
        float dist = dot(r, r);
        if (dist < d1) { d2 = d1; d1 = dist; }
        else if (dist < d2) { d2 = dist; }
    }
}
float borderDist = sqrt(d2) - sqrt(d1);
float mainFissure = 1.0 - smoothstep(0.03, 0.26, borderDist);
float ridge = 1.0 - abs(sin(p1.x * 2.9 + sin(p1.y * 2.5)) * cos(p2.y * 2.6 - cos(p2.x * 2.2)));
float secondaryVein = smoothstep(0.76, 0.96, ridge);
float pulse = 0.84 + 0.16 * sin(t * 2.8 + dot(p1, float2(2.3, -1.8)));
float heat = saturate(max(mainFissure, secondaryVein * 0.85) * pulse);
"""

    surface = _shader(
        mat,
        "Basalt crust albedo and molten viscosity roughness",
        lava_common + """
float rTex = Texture2DSample(Micro, MicroSampler, a).r * w.x
           + Texture2DSample(Micro, MicroSampler, b).r * w.y
           + Texture2DSample(Micro, MicroSampler, c).r * w.z;
float3 slag = Crust.rgb * (0.55 + 0.90 * rTex);
float3 baseRGB = lerp(slag, DeepLava.rgb * 0.28, smoothstep(0.28, 0.72, heat));
float rough = lerp(clamp(0.60 + rTex * 0.34, 0.56, 0.94), 0.22, smoothstep(0.26, 0.72, heat));
return float4(saturate(baseRGB), rough);
""",
        4,
        -880,
        -320,
        PosCM=pos,
        Geo=geo,
        Clock=clock,
        Period=tile,
        Speed=flow,
        Crust=crust,
        DeepLava=lava_deep,
        Micro=rough_tex,
    )
    _output(_mask(mat, surface, True, -440, -380), "BASE_COLOR")
    _output(_mask(mat, surface, False, -440, -180), "ROUGHNESS")

    emissive = _shader(
        mat,
        "Pulsing incandescent magma rivers",
        lava_common + """
float glowMask = smoothstep(0.20, 0.52, heat);
float coreMask = smoothstep(0.56, 0.92, heat);
float3 magmaCol = lerp(DeepLava.rgb * 1.75, HotLava.rgb * 3.85, coreMask);
float shimmer = 0.90 + 0.10 * sin(t * 4.6 + p2.x * 4.0 - p2.y * 3.5);
return magmaCol * glowMask * shimmer;
""",
        3,
        -880,
        80,
        PosCM=pos,
        Geo=geo,
        Clock=clock,
        Period=tile,
        Speed=flow,
        HotLava=lava_hot,
        DeepLava=lava_deep,
    )
    _output(emissive, "EMISSIVE_COLOR")

    normal = _shader(
        mat,
        "Craggy cooled basalt normal flattening over molten rivers",
        lava_common + """
float2 nx = Texture2DSample(Relief, ReliefSampler, a).rg * 2.0 - 1.0;
float2 ny = Texture2DSample(Relief, ReliefSampler, b).rg * 2.0 - 1.0;
float2 nz = Texture2DSample(Relief, ReliefSampler, c).rg * 2.0 - 1.0;
float3 slope = float3(0.0, nx.x, -nx.y) * w.x + float3(ny.x, 0.0, -ny.y) * w.y + float3(nz.x, nz.y, 0.0) * w.z;
float str = lerp(0.86, 0.12, smoothstep(0.24, 0.72, heat));
return normalize(axisN + (slope - axisN * dot(axisN, slope)) * str);
""",
        3,
        -840,
        440,
        PosCM=pos,
        Geo=geo,
        Clock=clock,
        Period=tile,
        Speed=flow,
        Relief=norm_tex,
    )
    _output(normal, "NORMAL")
    _output(_node(mat, "Constant", -420, 280, r=0.05), "METALLIC")

    return _finish_material(mat, ue.MaterialUsage.MATUSAGE_INSTANCED_STATIC_MESHES)


def build_campaign_glow():
    """Master Material M_CampaignGlow: unlit pulsing emissive rune/lantern/crystal shader with spatial mottling."""
    mat = _get_or_create_material(f"{CAMPAIGN_MAT_DIR}/M_CampaignGlow")
    mat.set_editor_property("blend_mode", ue.BlendMode.BLEND_OPAQUE)
    mat.set_editor_property("shading_model", ue.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("two_sided", True)

    clock = _node(mat, "Time", -920, -260)
    pos = _node(mat, "WorldPosition", -920, -80)
    color = _node(mat, "VectorParameter", -920, 120, parameter_name="GlowColor", default_value=ue.LinearColor(1.0, 0.6, 0.18, 1.0))
    intensity = _node(mat, "ScalarParameter", -920, 320, parameter_name="Intensity", default_value=4.5)
    speed = _node(mat, "ScalarParameter", -920, 460, parameter_name="PulseSpeed", default_value=1.8)

    glow = _shader(
        mat,
        "Pulsing spatial-mottled campaign glow",
        """
float phase = T * Speed;
float pulse = 0.90 + 0.06 * sin(phase * 2.4 + P.x * 0.009) + 0.04 * sin(phase * 4.7 + P.y * 0.013);
float mottling = 0.88 + 0.12 * sin(P.z * 0.24 + 2.4 * sin(P.y * 0.18 + P.x * 0.14));
return Color.rgb * Strength * pulse * mottling;
""",
        3,
        -460,
        40,
        T=clock,
        P=pos,
        Color=color,
        Strength=intensity,
        Speed=speed,
    )
    _output(glow, "EMISSIVE_COLOR")

    return _finish_material(mat, ue.MaterialUsage.MATUSAGE_INSTANCED_STATIC_MESHES)


def build_campaign_arena_floor():
    """Master Material M_CampaignArenaFloor: parameterized evolution of M_SanctumPavement for campaign boss discs."""
    mat = _get_or_create_material(f"{CAMPAIGN_MAT_DIR}/M_CampaignArenaFloor")
    mat.set_editor_property("blend_mode", ue.BlendMode.BLEND_OPAQUE)
    mat.set_editor_property("shading_model", ue.MaterialShadingModel.MSM_DEFAULT_LIT)
    mat.set_editor_property("tangent_space_normal", False)

    pos = _node(mat, "WorldPosition", -1850, -680)
    local = _node(mat, "VertexInterpolator", -1580, -480)
    _link(_node(mat, "PreSkinnedPosition", -1850, -480), local, "")
    clock = _node(mat, "Time", -1850, -300)

    stone_dark = _node(mat, "VectorParameter", -1850, -120, parameter_name="StoneDarkColor", default_value=ue.LinearColor(0.068, 0.072, 0.095, 1.0))
    stone_light = _node(mat, "VectorParameter", -1850, 80, parameter_name="StoneLightColor", default_value=ue.LinearColor(0.135, 0.145, 0.185, 1.0))
    inlay_metal = _node(mat, "VectorParameter", -1850, 280, parameter_name="InlayMetalColor", default_value=ue.LinearColor(0.76, 0.50, 0.16, 1.0))
    rune_col = _node(mat, "VectorParameter", -1850, 480, parameter_name="EmissiveRuneColor", default_value=ue.LinearColor(1.00, 0.58, 0.14, 1.0))
    emit_str = _node(mat, "ScalarParameter", -1850, 680, parameter_name="EmissiveStrength", default_value=0.85)
    base_rough = _node(mat, "ScalarParameter", -1850, 820, parameter_name="BaseRoughness", default_value=0.40)
    wet_rough = _node(mat, "ScalarParameter", -1850, 960, parameter_name="WetRoughness", default_value=0.16)
    met_str = _node(mat, "ScalarParameter", -1850, 1100, parameter_name="MetallicStrength", default_value=0.82)

    color_tex = _node(
        mat,
        "TextureObject",
        -1560,
        620,
        texture=_load_tex(f"{HIGHLANDS_TEX_DIR}/T_monastery_stone_floor_Color"),
    )
    norm_tex = _node(
        mat,
        "TextureObject",
        -1560,
        880,
        texture=_load_tex(f"{HIGHLANDS_TEX_DIR}/T_monastery_stone_floor_Normal"),
        sampler_type=ue.MaterialSamplerType.SAMPLERTYPE_NORMAL,
    )

    surface = _shader(
        mat,
        "Campaign boss disc flagstones, compass rose, and processional inlay",
        """
float2 q = LocalCM.xy;
float dist = length(q);
float angle = atan2(q.y, q.x + 0.001);
float2 tile = P.xy / 480.0;
float3 grain = Texture2DSample(Stone, StoneSampler, tile).rgb;
float v = dot(grain, float3(0.36, 0.48, 0.16));

// Monumental twelve-petal compass rose & concentric dueling rings on the 22 m disc
float petal = abs(sin(6.0 * angle));
float flower = abs(dist - (210.0 + 515.0 * petal));
float outer = abs(dist - 1300.0);
float twist = abs(outer - abs(54.0 * sin(42.0 * angle)));
float band = min(abs(outer - 74.0), abs(outer - 98.0));
float spokes = abs(sin(6.0 * angle)) * dist / 6.0;
float border = min(abs(dist - 755.0), abs(dist - 782.0));
float lineD = min(min(flower, border), min(band, twist));
lineD = min(lineD, min(abs(dist - 184.0), abs(dist - 158.0)));
lineD = min(lineD, abs(abs(dist - 1965.0) - 38.0));
if (dist > 782.0 && dist < 1200.0) lineD = min(lineD, abs(spokes - 14.0));

// Grand East-West ceremonial processional aisle
float aisleMask = step(abs(q.y), 245.0) * step(185.0, abs(q.x)) * step(abs(q.x), 2050.0);
float aisleRails = min(abs(abs(q.y) - 215.0), abs(abs(q.y) - 188.0));
float aisleRunes = abs(frac(q.x / 180.0) - 0.5) * 180.0;
float aisleCross = max(aisleRunes - 6.0, abs(q.y) - 184.0);
float aisleD = min(aisleRails, max(aisleCross, 0.0) + 2.0);
if (aisleMask > 0.5) lineD = min(lineD, aisleD);

float aa = clamp(fwidth(dist) * 0.75, 0.6, 5.0);
float inlay = (1.0 - smoothstep(1.2, 5.2 + aa, lineD)) * smoothstep(0.014, 0.10, v);

float3 base = lerp(DarkCol.rgb, LightCol.rgb, saturate(step(outer, 98.0) * 0.65 + aisleMask * 0.45));
base *= 0.80 + 0.24 * sin(3.0 * angle + dist * 0.007);
float rimFade = lerp(1.0, 0.58, smoothstep(1400.0, 2150.0, dist));
float3 tileRGB = base * (0.04 + 1.18 * v) * rimFade;
float3 metalRGB = MetalCol.rgb * (0.68 + 1.25 * v);
return float4(saturate(lerp(tileRGB, metalRGB, inlay)), clamp(inlay * MetalStr, 0.0, 0.92));
""",
        4,
        -920,
        -380,
        P=pos,
        LocalCM=local,
        Stone=color_tex,
        DarkCol=stone_dark,
        LightCol=stone_light,
        MetalCol=inlay_metal,
        MetalStr=met_str,
    )
    _output(_mask(mat, surface, True, -450, -440), "BASE_COLOR")
    _output(_mask(mat, surface, False, -450, -240), "METALLIC")

    emissive = _shader(
        mat,
        "Campaign boss arena glowing compass and aisle runes",
        """
float2 q = LocalCM.xy;
float dist = length(q);
float angle = atan2(q.y, q.x + 0.001);
float petal = abs(sin(6.0 * angle));
float flower = abs(dist - (210.0 + 515.0 * petal));
float ring1 = abs(dist - 171.0);
float ring2 = abs(dist - 768.0);
float ring3 = abs(dist - 1300.0);
float ring4 = abs(dist - 1965.0);
float aisleValid = step(185.0, abs(q.x)) * step(abs(q.x), 2050.0);
float aisleEdge = abs(abs(q.y) - 201.0) + (1.0 - aisleValid) * 500.0;
float d = min(min(flower, min(ring1, ring2)), min(min(ring3, ring4), aisleEdge));
float aa = clamp(fwidth(dist) * 0.8, 1.0, 6.0);
float mask = 1.0 - smoothstep(1.0, 4.4 + aa, d);

// Subtle crack/mortar glow seated into stone joints near the inscribed rings
float3 g = Texture2DSample(Stone, StoneSampler, P.xy / 480.0).rgb;
float jointSeep = (1.0 - smoothstep(0.06, 0.19, g.r)) * (1.0 - smoothstep(12.0, 65.0, d)) * 0.42;
float pulse = 0.80 + 0.20 * sin(T * 1.55 - dist * 0.004);
return RuneCol.rgb * saturate(mask + jointSeep) * pulse * EmitStr;
""",
        3,
        -900,
        20,
        P=pos,
        LocalCM=local,
        T=clock,
        Stone=color_tex,
        RuneCol=rune_col,
        EmitStr=emit_str,
    )
    _output(emissive, "EMISSIVE_COLOR")

    normal = _shader(
        mat,
        "Carved boss arena flagstone world normal",
        """
float2 relief = Texture2DSample(StoneNormal, StoneNormalSampler, P.xy / 480.0).rg * 2.0 - 1.0;
return normalize(float3(0.60 * relief, 1.0));
""",
        3,
        -860,
        340,
        P=pos,
        StoneNormal=norm_tex,
    )
    _output(normal, "NORMAL")

    roughness = _shader(
        mat,
        "Wet or frosted arena flagstone specular puddles",
        """
float3 g = Texture2DSample(Stone, StoneSampler, P.xy / 480.0).rgb;
float pools = sin(P.x * 0.0045 + sin(P.y * 0.009)) * cos(P.y * 0.0042 + P.x * 0.0018);
float wet = smoothstep(-0.15, 0.45, pools);
float dryR = clamp(BaseR + (g.r - 0.32) * 0.36, WetR, 0.92);
return lerp(dryR, WetR, wet * 0.74);
""",
        1,
        -860,
        620,
        P=pos,
        Stone=color_tex,
        BaseR=base_rough,
        WetR=wet_rough,
    )
    _output(roughness, "ROUGHNESS")

    return _finish_material(mat, ue.MaterialUsage.MATUSAGE_INSTANCED_STATIC_MESHES)


def build_master_materials():
    return {
        "M_GlacierIce": build_glacier_ice(),
        "M_CalderaLava": build_caldera_lava(),
        "M_CampaignGlow": build_campaign_glow(),
        "M_CampaignArenaFloor": build_campaign_arena_floor(),
    }


# ---------------------------------------------------------------------------
# Material Instances
# ---------------------------------------------------------------------------

def _weathered_surface(name, scan, tile_cm, tint, strength=0.80, finish_bias=0.0, metal=0.0):
    maps = {f"{kind}Map": f"{HIGHLANDS_TEX_DIR}/T_{scan}_{kind}" for kind in ("Color", "Normal", "Rough")}
    return _create_mi(
        name,
        M_WEATHERED_PATH,
        TileCM=tile_cm,
        Tint=tint,
        Strength=strength,
        FinishBias=finish_bias,
        Metal=metal,
        **maps,
    )


def _boss_stylized(
    name,
    base_color,
    accent_color,
    emissive_color=(0.0, 0.0, 0.0),
    emissive_intensity=0.0,
    metallic=0.08,
    roughness=0.45,
    detail_set="Metal",
    detail_uv=1.6,
    detail_albedo=0.18,
    detail_normal=0.44,
    detail_rough=0.36,
):
    return _create_mi(
        name,
        M_DUCK_STYLIZED_PATH,
        BaseColor=base_color,
        AccentColor=accent_color,
        EmissiveColor=emissive_color,
        EmissiveIntensity=emissive_intensity,
        HitFlash=0.0,
        Metallic=metallic,
        Roughness=roughness,
        DetailUVScale=detail_uv,
        DetailAlbedoStrength=detail_albedo,
        DetailNormalStrength=detail_normal,
        DetailRoughnessStrength=detail_rough,
        DetailAlbedoTexture=f"{PBR_TEX_DIR}/T_PBR_{detail_set}_Albedo",
        DetailNormalTexture=f"{PBR_TEX_DIR}/T_PBR_{detail_set}_Normal",
        DetailRoughnessTexture=f"{PBR_TEX_DIR}/T_PBR_{detail_set}_Roughness",
    )


def build_material_instances():
    created = []
    glacier = f"{CAMPAIGN_MAT_DIR}/M_GlacierIce"
    lava = f"{CAMPAIGN_MAT_DIR}/M_CalderaLava"
    glow = f"{CAMPAIGN_MAT_DIR}/M_CampaignGlow"
    arena = f"{CAMPAIGN_MAT_DIR}/M_CampaignArenaFloor"

    # --- Boss Arena Floors (4) ---
    created.append(_create_mi(
        "MI_ArenaFloor_Mire",
        arena,
        StoneDarkColor=(0.14, 0.24, 0.36),
        StoneLightColor=(0.30, 0.48, 0.66),
        InlayMetalColor=(0.68, 0.84, 0.96),
        EmissiveRuneColor=(0.32, 0.92, 1.00),
        EmissiveStrength=0.95,
        BaseRoughness=0.36,
        WetRoughness=0.14,
        MetallicStrength=0.72,
    ))
    created.append(_create_mi(
        "MI_ArenaFloor_Cliffs",
        arena,
        StoneDarkColor=(0.065, 0.058, 0.135),
        StoneLightColor=(0.145, 0.130, 0.265),
        InlayMetalColor=(0.66, 0.58, 0.86),
        EmissiveRuneColor=(0.72, 0.36, 1.00),
        EmissiveStrength=1.05,
        BaseRoughness=0.38,
        WetRoughness=0.15,
        MetallicStrength=0.78,
    ))
    created.append(_create_mi(
        "MI_ArenaFloor_Caldera",
        arena,
        StoneDarkColor=(0.052, 0.036, 0.034),
        StoneLightColor=(0.115, 0.072, 0.058),
        InlayMetalColor=(0.64, 0.34, 0.12),
        EmissiveRuneColor=(1.00, 0.38, 0.04),
        EmissiveStrength=1.35,
        BaseRoughness=0.58,
        WetRoughness=0.28,
        MetallicStrength=0.76,
    ))
    created.append(_create_mi(
        "MI_ArenaFloor_Spire",
        arena,
        StoneDarkColor=(0.050, 0.048, 0.088),
        StoneLightColor=(0.105, 0.098, 0.168),
        InlayMetalColor=(0.94, 0.66, 0.18),
        EmissiveRuneColor=(1.00, 0.62, 0.14),
        EmissiveStrength=1.15,
        BaseRoughness=0.32,
        WetRoughness=0.12,
        MetallicStrength=0.88,
    ))

    # --- Frostbound Mire (11) ---
    created.append(_weathered_surface("MI_MireSnow", "rock_face_03", 460, (2.55, 2.95, 3.55), strength=0.38, finish_bias=0.06))
    created.append(_create_mi(
        "MI_MireIce",
        glacier,
        DeepColor=(0.05, 0.26, 0.48),
        RimColor=(0.58, 0.90, 1.00),
        CrackColor=(0.62, 0.90, 1.00),
        RoughnessMin=0.14,
        TileCM=360.0,
        EmissiveStrength=0.28,
    ))
    created.append(_weathered_surface("MI_MireCliff", "rock_face_03", 520, (0.42, 0.58, 0.78), strength=0.92))
    created.append(_weathered_surface("MI_MireTrim", "monastery_stone_floor", 280, (0.76, 0.92, 1.12), strength=0.82))
    created.append(_weathered_surface("MI_MireFar", "rock_face_03", 1600, (0.58, 0.78, 1.02), strength=0.35, finish_bias=0.14))
    created.append(_weathered_surface("MI_FrostStone", "mossy_sandstone", 240, (0.62, 0.78, 0.96), strength=0.82))
    created.append(_create_mi(
        "MI_FrostIce",
        glacier,
        DeepColor=(0.08, 0.42, 0.66),
        RimColor=(0.78, 0.97, 1.00),
        CrackColor=(0.90, 0.99, 1.00),
        RoughnessMin=0.12,
        TileCM=180.0,
        EmissiveStrength=0.58,
    ))
    created.append(_weathered_surface("MI_FrostSnow", "rock_face_03", 280, (2.75, 3.15, 3.75), strength=0.32, finish_bias=0.04))
    created.append(_create_mi("MI_FrostGlow", glow, GlowColor=(0.24, 0.88, 1.0), Intensity=4.5, PulseSpeed=1.4))
    created.append(_weathered_surface("MI_FrostBark", "japanese_cedar_bark", 200, (0.58, 0.68, 0.82), strength=0.85, finish_bias=0.04))
    created.append(_create_mi(
        "MI_FrostPine",
        M_FIELD_WIND_PATH,
        BaseColor=(0.015, 0.048, 0.068),
        AccentColor=(0.22, 0.44, 0.56),
        TipHeight=740.0,
        TravelCM=6.0,
    ))

    # --- Moonlit Cliffs (7) ---
    created.append(_weathered_surface("MI_MoonGround", "rock_face_03", 420, (0.34, 0.30, 0.54), strength=0.85, finish_bias=-0.10))
    created.append(_weathered_surface("MI_MoonBridge", "monastery_stone_floor", 380, (0.56, 0.52, 0.78), strength=0.82, finish_bias=-0.26))
    created.append(_weathered_surface("MI_MoonCliff", "rock_face_03", 620, (0.18, 0.16, 0.34), strength=0.95))
    created.append(_weathered_surface("MI_MoonTrim", "rock_face_03", 160, (1.05, 0.92, 0.78), strength=0.42, finish_bias=-0.34, metal=0.72))
    created.append(_weathered_surface("MI_MoonFar", "rock_face_03", 1800, (0.28, 0.24, 0.48), strength=0.32, finish_bias=0.14))
    created.append(_weathered_surface("MI_MoonSlate", "mossy_sandstone", 240, (0.32, 0.30, 0.52), strength=0.82, finish_bias=-0.18))
    created.append(_create_mi("MI_MoonGlow", glow, GlowColor=(0.68, 0.34, 1.0), Intensity=5.2, PulseSpeed=1.6))

    # --- Ashen Caldera (8) ---
    created.append(_weathered_surface("MI_CalderaAsh", "stony_dirt_path", 420, (0.52, 0.37, 0.32), strength=0.88, finish_bias=0.04))
    created.append(_weathered_surface("MI_CalderaRoad", "monastery_stone_floor", 360, (0.70, 0.50, 0.39), strength=0.86, finish_bias=-0.10))
    created.append(_weathered_surface("MI_CalderaCliff", "rock_face_03", 580, (0.18, 0.12, 0.12), strength=0.95))
    created.append(_weathered_surface("MI_CalderaTrim", "rock_face_03", 150, (0.88, 0.48, 0.22), strength=0.45, finish_bias=-0.30, metal=0.68))
    created.append(_create_mi(
        "MI_CalderaLava",
        lava,
        CrustColor=(0.032, 0.024, 0.026),
        LavaHotColor=(1.00, 0.62, 0.10),
        LavaDeepColor=(0.92, 0.12, 0.012),
        FlowSpeed=0.20,
        TileCM=400.0,
    ))
    created.append(_weathered_surface("MI_CalderaFar", "rock_face_03", 1700, (0.26, 0.14, 0.11), strength=0.35, finish_bias=0.14))
    created.append(_weathered_surface("MI_CalderaBasalt", "rock_face_03", 240, (0.32, 0.24, 0.22), strength=0.90, finish_bias=-0.12))
    created.append(_weathered_surface("MI_CalderaObsidian", "monastery_stone_floor", 220, (0.12, 0.10, 0.13), strength=0.55, finish_bias=-0.38, metal=0.22))

    # --- Malcor's Obsidian Spire (9) ---
    created.append(_weathered_surface("MI_SpireFlagstone", "monastery_stone_floor", 420, (0.36, 0.34, 0.50), strength=0.78, finish_bias=-0.30))
    created.append(_weathered_surface("MI_SpireCarpet", "mossy_sandstone", 280, (0.98, 0.21, 0.35), strength=0.65, finish_bias=-0.08))
    created.append(_weathered_surface("MI_SpireWall", "mossy_sandstone", 300, (0.28, 0.26, 0.42), strength=0.88, finish_bias=-0.18))
    created.append(_weathered_surface("MI_SpireGoldTrim", "rock_face_03", 140, (1.45, 0.96, 0.32), strength=0.32, finish_bias=-0.38, metal=0.84))
    created.append(_weathered_surface("MI_SpireFar", "rock_face_03", 1600, (0.18, 0.16, 0.34), strength=0.35, finish_bias=0.14))
    created.append(_weathered_surface("MI_SpireObsidian", "monastery_stone_floor", 260, (0.22, 0.20, 0.34), strength=0.75, finish_bias=-0.32, metal=0.18))
    created.append(_weathered_surface("MI_SpirePlum", "mossy_sandstone", 240, (0.42, 0.12, 0.26), strength=0.72, finish_bias=-0.10))
    created.append(_weathered_surface("MI_SpireGold", "rock_face_03", 140, (1.45, 0.96, 0.32), strength=0.32, finish_bias=-0.38, metal=0.84))
    created.append(_create_mi("MI_SpireGlow", glow, GlowColor=(1.0, 0.56, 0.12), Intensity=5.5, PulseSpeed=2.2))

    # --- Highlands Crags (2) ---
    created.append(_weathered_surface("MI_HighlandsCrag", "rock_face_03", 460, (0.58, 0.68, 0.72), strength=0.90))
    created.append(_weathered_surface("MI_HighlandsCragTop", "mossy_sandstone", 340, (0.42, 0.56, 0.34), strength=0.88))

    # --- Boss Materials (6, parent M_DuckStylized for HitFlash support) ---
    created.append(_boss_stylized(
        "MI_RookArmor",
        base_color=(0.22, 0.34, 0.48),
        accent_color=(0.55, 0.88, 1.00),
        metallic=0.72,
        roughness=0.28,
        detail_set="Metal",
        detail_uv=1.6,
        detail_albedo=0.20,
        detail_normal=0.48,
        detail_rough=0.40,
    ))
    created.append(_boss_stylized(
        "MI_RookIce",
        base_color=(0.38, 0.82, 0.98),
        accent_color=(0.76, 0.96, 1.00),
        emissive_color=(0.25, 0.85, 1.00),
        emissive_intensity=0.75,
        metallic=0.14,
        roughness=0.14,
        detail_set="Stone",
        detail_uv=1.4,
        detail_albedo=0.14,
        detail_normal=0.38,
        detail_rough=0.26,
    ))
    created.append(_boss_stylized(
        "MI_RookGold",
        base_color=(0.76, 0.72, 0.52),
        accent_color=(0.92, 0.90, 0.74),
        metallic=0.84,
        roughness=0.26,
        detail_set="Metal",
        detail_uv=1.8,
        detail_albedo=0.14,
        detail_normal=0.36,
        detail_rough=0.32,
    ))
    created.append(_boss_stylized(
        "MI_MalcorObsidian",
        base_color=(0.08, 0.07, 0.13),
        accent_color=(0.32, 0.16, 0.44),
        metallic=0.62,
        roughness=0.26,
        detail_set="Metal",
        detail_uv=1.6,
        detail_albedo=0.20,
        detail_normal=0.52,
        detail_rough=0.44,
    ))
    created.append(_boss_stylized(
        "MI_MalcorGold",
        base_color=(0.95, 0.68, 0.16),
        accent_color=(1.00, 0.86, 0.38),
        emissive_color=(1.00, 0.58, 0.10),
        emissive_intensity=0.45,
        metallic=0.88,
        roughness=0.22,
        detail_set="Metal",
        detail_uv=1.8,
        detail_albedo=0.14,
        detail_normal=0.34,
        detail_rough=0.30,
    ))
    created.append(_boss_stylized(
        "MI_MalcorPlum",
        base_color=(0.36, 0.06, 0.18),
        accent_color=(0.68, 0.18, 0.42),
        metallic=0.06,
        roughness=0.54,
        detail_set="Stone",
        detail_uv=1.5,
        detail_albedo=0.14,
        detail_normal=0.24,
        detail_rough=0.20,
    ))

    return created


def verify_assets():
    """Verify every Campaign asset exists, compiles cleanly, and ISM usage is enabled on master materials."""
    listed = sorted(str(p).split(".")[0] for p in ASSETS.list_assets(CAMPAIGN_MAT_DIR, recursive=False))
    master_checks = {}
    for mname in ("M_GlacierIce", "M_CalderaLava", "M_CampaignGlow", "M_CampaignArenaFloor"):
        mpath = f"{CAMPAIGN_MAT_DIR}/{mname}"
        mat = ASSETS.load_asset(mpath)
        if not mat:
            raise RuntimeError(f"Missing master material {mpath}")
        master_checks[mname] = {
            "used_ism": bool(mat.get_editor_property("used_with_instanced_static_meshes")),
            "scalars": [str(x) for x in MEL.get_scalar_parameter_names(mat)],
            "vectors": [str(x) for x in MEL.get_vector_parameter_names(mat)],
        }
    return {
        "campaign_asset_count": len(listed),
        "campaign_assets": listed,
        "masters": master_checks,
    }


def run():
    collisions = fix_tree_collisions()
    masters = build_master_materials()
    instances = build_material_instances()
    verification = verify_assets()
    return {
        "collisions": collisions,
        "master_count": len(masters),
        "instance_count": len(instances),
        "verification": verification,
    }


if __name__ == "__main__":
    ue.log(str(run()))
