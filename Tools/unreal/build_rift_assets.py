"""Import the rift gate and make its materials. Safe to re-run.

    UnrealEditor-Cmd <Duck.uproject> -ExecutePythonScript=<this file> -RenderOffscreen -unattended -nosplash \
        "-ini:EditorPerProjectUserSettings:[/Script/ModelContextProtocol.ModelContextProtocolSettings]:bAutoStartServer=False"

Materials need a renderer, so do not add -nullrhi. Sources come from Tools/blender/build_rift.py and build_rift_looks.py. Set DUCK_RIFT_ONLY=materials
to skip the import, or to a list like Mire,Spire to import only those looks.
ADuckBossPortal drives the materials: custom primitive data 0-2 is the rift's color, 3 the power of the runes, 4 the surge, 5 hides the glow from afar.
"""
import json
import os
from pathlib import Path
import runpy
import sys

import unreal as ue

ROOT = Path(ue.Paths.convert_relative_path_to_full(ue.Paths.project_dir()))
sys.dont_write_bytecode = True
sys.path.insert(0, str(ROOT / "Tools/unreal"))
import build_haven_materials as base  # noqa: E402

base.FOLDER = FOLDER = "/Game/Duck/Materials/Rift"
assets, mel = ue.EditorAssetLibrary, ue.MaterialEditingLibrary
LOOKS = ("Highlands", "Mire", "Cliffs", "Caldera", "Spire", "Haven")
# Which dresses have gems, and what the floating parts of each look are made of
GEMS = {"Cliffs": ("Gem",), "Spire": ("Gem",)}
DRIFTING = {"Highlands": ("Stone", "Gold"), "Mire": ("Gem",), "Cliffs": ("Gem",), "Caldera": ("Stone", "Gem"), "Spire": ("Stone", "Gold"), "Haven": ("Gem", "Gold")}

# The spinning noise repeats in no visible way and never winds up: every layer turns rigidly, its twist only depends on the radius.
NOISE = '''
struct FRift
{
    float Hash(float2 P) { P = frac(P * float2(0.1031, 0.1030)); P += dot(P, P.yx + 33.33); return frac((P.x + P.y) * P.x * 7.13); }
    float Value(float2 P)
    {
        float2 I = floor(P), F = frac(P);
        F = F * F * (3 - 2 * F);
        return lerp(lerp(Hash(I), Hash(I + float2(1, 0)), F.x), lerp(Hash(I + float2(0, 1)), Hash(I + 1), F.x), F.y);
    }
    float Fbm(float2 P, int Octaves)
    {
        float Sum = 0, Size = 0.5, Total = 0;
        for (int I = 0; I < Octaves; ++I)
        {
            Sum += Value(P) * Size; Total += Size; Size *= 0.5;
            P = float2(P.x * 1.6 - P.y * 1.2, P.x * 1.2 + P.y * 1.6) + 7.7;
        }
        return Sum / Total;
    }
    float2 Turn(float2 P, float A) { float S, C; sincos(A, S, C); return float2(P.x * C - P.y * S, P.x * S + P.y * C); }
    // Sharp little lights, one in some of the cells
    float Stars(float2 P, float Chance, float T)
    {
        float2 I = floor(P), F = frac(P) - 0.5;
        float H = Hash(I + 3.7);
        float2 At = (float2(Hash(I + 11.1), Hash(I + 27.9)) - 0.5) * 0.7;
        float D = length(F - At);
        return step(1 - Chance, H) * smoothstep(0.13, 0.0, D) * (0.55 + 0.45 * sin(T * (1.5 + 3 * H) + H * 90));
    }
} N;
'''

SURFACE = NOISE + '''
float2 P = float2(Local.y, Local.z - 330) / 232;
float R = length(P);
float T = TimeSec;
// Layers behind the surface slide with the view, so the rift reads as a deep well from both sides.
float2 Slide = -View.yz / max(abs(View.x), 0.32);
float Spin = T * SpinSpeed * 0.10 + SpinPhase;

float3 Color = PortalColor.rgb, Accent = AccentColor.rgb;
float2 Deep = P + Slide * 0.62;
float DeepR = length(Deep);

// The far end: a dim cloud with stars
float2 A = N.Turn(Deep, 2.2 * log(DeepR + 0.22) + Spin * 0.55);
float Far = N.Fbm(A * 3.1 + 4, 4);
float3 Out = lerp(Color * 0.012, Color * float3(0.20, 0.16, 0.34), smoothstep(0.35, 0.75, Far));
Out += (Accent * 0.6 + 0.4) * (N.Stars(A * 13, 0.20, T) * 0.9 + N.Stars(A * 23 + 9, 0.16, T * 1.3) * 0.5);

// Spiral arms in the middle distance
float2 Mid = P + Slide * 0.30;
float MidR = length(Mid);
float2 B = N.Turn(Mid, 3.4 * log(MidR + 0.12) + Spin);
float2 Warp = float2(N.Fbm(B * 2.3 + 1.7, 3), N.Fbm(B * 2.3 + 9.2, 3)) - 0.5;
float Cloud = N.Fbm(B * 2.7 + Warp * 2.4, 5);
float Arms = 0.5 + 0.5 * cos(2 * atan2(B.y, B.x) + Warp.x * 5);
float Arm = pow(saturate(Arms), 1.7) * smoothstep(0.26, 0.70, Cloud) * smoothstep(1.05, 0.25, MidR);
Out = lerp(Out, Color * 0.85, saturate(Arm * 1.05));
float Vein = pow(saturate(1 - abs(Cloud - 0.52) * 7.5), 3) * (0.25 + 0.75 * Arms);
float Ember = saturate(Warp.y * 5 + 0.25) * smoothstep(0.15, 0.45, MidR);
Out += Color * Vein * 0.55 * (1 - Ember);
// Gold replaces the color instead of adding to it, or both would end up white.
Out = lerp(Out, Accent * 0.72, saturate(Vein * Ember * 0.85) * smoothstep(1.05, 0.6, MidR));

// Thin smoke right behind the surface
float2 C = N.Turn(P + Slide * 0.08, 4.2 * log(R + 0.3) + Spin * 1.7);
float Smoke = N.Fbm(C * float2(3.4, 5.2) + 21, 4);
Out *= 0.62 + 0.62 * Smoke;

// Light from the bottom of the well
float Heart = exp(-DeepR * DeepR * lerp(38, 8, Surge));
float3 Hot = lerp(Color, 1, 0.42);
Out += (lerp(Accent, 1, 0.35) * Heart * 0.85 + Color * exp(-DeepR * DeepR * 7) * 0.26) * (1 + 1.6 * Surge);

// A torn, burning rim. Open moves it in from the stone.
float2 Dir = P / max(R, 0.001);
float Lick = N.Fbm(N.Turn(Dir, Spin * 1.3) * 3.2 + R * 1.6 - T * 0.32, 4);
float Fine = N.Fbm(N.Turn(Dir, -Spin * 0.8) * 9.0 + float2(R * 5 + T * 0.9, 0), 3);
// Stays inside the disc, so its geometric edge never shows where the ring is broken.
float Border = Open * 0.962 - (Lick - 0.5) * lerp(0.26, 0.075, Open);
float In = Border - R;
float Flame = smoothstep(0.02, 0.30, Lick * 0.55 + Fine * 0.35 - In * 1.15) * exp(-max(In, 0) * 7.5);
float Line = exp(-abs(In - 0.055) * 30);
Out *= 1 - 0.55 * exp(-max(In, 0) * 7);
Out += Color * Flame * 0.70;
Out = lerp(Out, Accent * 0.80, saturate(Flame * 1.2 * smoothstep(0.54, 0.76, Fine)) * 0.9);
Out += Hot * Line * (0.10 + 0.75 * Fine * Fine) * 0.9;
// Rings run outwards while it surges
Out += Hot * Surge * pow(saturate(0.5 + 0.5 * sin(R * 26 - T * 17)), 6) * 0.55 * smoothstep(0.1, 0.6, R);

float Dim = lerp(1, 0.32, HideFar * smoothstep(3300, 5200, Depth));
float Alpha = smoothstep(0.0, 0.035, In) * smoothstep(0, 0.04, Open);
return float4(max(Out, 0) * Intensity * Dim, Alpha * lerp(0.985, 1, Heart));
'''

CORONA = NOISE + '''
float2 P = float2(Local.y, Local.z - 330);
float R = length(P);
float2 Dir = P / max(R, 1);
float Far = saturate((R - 214) / 166);
float2 Q = N.Turn(Dir, TimeSec * 0.11 + SpinPhase * 0.4 + Far * 0.9);
float Lick = N.Fbm(Q * 4.2 + Dir * (Far * 1.4 - TimeSec * 0.30), 4);
float Body = saturate(Lick * 1.5 - 0.30 - Far * lerp(1.05, 0.55, Surge)) * smoothstep(1, 0.55, Far) * smoothstep(0, 0.06, Far);
float Dim = 1 - HideFar * smoothstep(2600, 4300, Depth);
return float4(lerp(PortalColor.rgb, AccentColor.rgb, saturate(Lick * 2 - 0.7)) * Body * Open * Intensity * (0.15 + 0.95 * Surge) * Dim, 1);
'''

BEAM = NOISE + '''
float High = saturate(UV.y);
float Edge = pow(saturate(abs(dot(normalize(View), normalize(Normal)))), 2.4);
float Streak = N.Fbm(float2(atan2(Normal.y, Normal.x) * 2.2, Local.z / 420 - TimeSec * 0.35), 3);
float Body = Edge * (0.35 + 0.9 * Streak) * pow(1 - High, 1.8) * smoothstep(0, 0.05, High);
return float4(PortalColor.rgb * Body * Open * Intensity * (0.55 + 0.6 * Surge), 1);
'''

# Base color and roughness of the stone, gold and rune parts. Baked holds occlusion, worn edges and a random value.
SOLID = '''
float Luma = dot(Rock.rgb, float3(0.3, 0.59, 0.11));
float3 Color = Tint.rgb * lerp(1, 0.40 + Luma * 1.7, Texture) * lerp(1, 0.80 + 0.40 * Baked.z, Texture);
Color = lerp(Color, WearColor.rgb * (0.6 + Luma), saturate(Baked.y * (0.35 + 1.3 * Luma)) * Wear);
// Snow, moss or ash settles on what faces up.
float Settled = saturate((Normal.z - 0.45) * 2.4 + (Luma - 0.35) * 1.2) * Dust * saturate(Baked.x * 1.6 - 0.35);
Color = lerp(Color, DustColor.rgb * (0.62 + Luma * 0.9), Settled);
Color *= lerp(lerp(0.5, 0.16, Texture), 1, Baked.x);
// A dormant gate is darker, as if burnt out.
Color *= lerp(0.5, 0.85, saturate(Power));
return float4(Color, saturate(Roughness + (Rough.r - 0.6) * Texture * 0.7 + (1 - Baked.x) * 0.2));
'''

GLOW = '''
float Beat = 0.72 + 0.28 * sin(TimeSec * 1.25 + Baked.z * 6.2831);
float Power = Rift.w * Beat + Surge * 1.1;
float Dim = lerp(1, 0.25, HideFar * smoothstep(3000, 4800, Depth));
return float4(lerp(Rift.rgb, 1, 0.03 + 0.22 * saturate(Surge)) * Power * Glow * Dim, 1);
'''

FLOAT = '''
float A = Baked.z * 6.2831;
float3 Away = normalize(float3(Local.x * 0.4, Local.y, Local.z - 330) + 0.001);
float3 Move = float3(sin(TimeSec * 0.7 + A) * 2.5, sin(TimeSec * 0.5 + A * 2) * 2.5, sin(TimeSec * 0.9 + A * 3) * 7);
Move += Away * Surge * (26 + 20 * Baked.z) + sin(TimeSec * 47 + A * float3(1, 5, 9)) * Surge * 3.5;
return float4(Move * Float * saturate(Rift.w * 4 + Surge), 1);
'''


def graph(name, glow):
    g = base.Graph(name)
    g.mat.set_editor_property("blend_mode", glow)
    g.mat.set_editor_property("shading_model", ue.MaterialShadingModel.MSM_UNLIT)
    g.mat.set_editor_property("two_sided", True)
    return g


def scalar(g, name, value, **more):
    return g.node("ScalarParameter", parameter_name=name, default_value=value, **more)


def vector(g, name, *rgb, **more):
    return g.node("VectorParameter", parameter_name=name, default_value=ue.LinearColor(*rgb, 1), **more)


def local_view(g, local=True):
    if not local:
        return g.node("CameraVectorWS")
    out = g.node("Transform", -850, transform_source_type=ue.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_WORLD,
                 transform_type=ue.MaterialVectorCoordTransform.TRANSFORM_LOCAL)
    g.link(g.node("CameraVectorWS"), out)
    return out


def rift_inputs(g):
    return dict(Local=g.node("LocalPosition"), TimeSec=g.node("Time"), PortalColor=vector(g, "PortalColor", .5, .16, 1.),
                Open=scalar(g, "Open", 1.), Surge=scalar(g, "Activation", 0.), Intensity=scalar(g, "Intensity", 1.25))


def spinning(g):
    return dict(AccentColor=vector(g, "AccentColor", 1., .62, .20), SpinPhase=scalar(g, "SpinPhase", 0.),
                HideFar=scalar(g, "HideFar", 0.), Depth=g.node("PixelDepth"))


def solid():
    g = base.Graph("M_RiftSolid")
    textures = {}
    for key, name, kind in (("Rock", "Color", "COLOR"), ("Normal", "Normal", "NORMAL"), ("Rough", "Rough", None)):
        texture = assets.load_asset(f"/Game/Duck/Textures/Highlands/T_rock_face_03_{name}")
        node = g.node("TextureSampleParameter2D", parameter_name=key, texture=texture)
        node.set_editor_property("sampler_type", {
            "COLOR": ue.MaterialSamplerType.SAMPLERTYPE_COLOR, "NORMAL": ue.MaterialSamplerType.SAMPLERTYPE_NORMAL,
        }.get(kind) or (ue.MaterialSamplerType.SAMPLERTYPE_COLOR if texture.get_editor_property("srgb") else
                        ue.MaterialSamplerType.SAMPLERTYPE_MASKS if texture.get_editor_property("compression_settings") == ue.TextureCompressionSettings.TC_MASKS
                        else ue.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR))
        textures[key] = node
    baked, clock = g.node("VertexColor"), g.node("Time")
    rift = vector(g, "RiftColor", 0, 0, 0, use_custom_primitive_data=True, primitive_data_index=0)
    # The color parameter's own output drops alpha, so the power comes in as a separate value.
    power = scalar(g, "RiftPower", 0., use_custom_primitive_data=True, primitive_data_index=3)
    surge = scalar(g, "RiftSurge", 0., use_custom_primitive_data=True, primitive_data_index=4)
    amount = scalar(g, "Texture", 1.)
    color = g.custom(SOLID, Rock=textures["Rock"], Rough=textures["Rough"], Baked=baked, Texture=amount, Tint=vector(g, "Tint", .2, .19, .24),
                     WearColor=vector(g, "WearColor", .4, .37, .34), Wear=scalar(g, "Wear", 1.), Roughness=scalar(g, "Roughness", .8), Power=power,
                     Normal=g.node("VertexNormalWS"), Dust=scalar(g, "Dust", 0.), DustColor=vector(g, "DustColor", .5, .5, .5))
    g.output(color, True, "BASE_COLOR")
    g.output(color, False, "ROUGHNESS")
    join = g.node("AppendVector", -850)
    g.link(rift, join, "A")
    g.link(power, join, "B")
    g.output(g.custom(GLOW, TimeSec=clock, Baked=baked, Rift=join, Surge=surge, Glow=scalar(g, "Glow", 0.), Depth=g.node("PixelDepth"),
                      HideFar=scalar(g, "RiftHideFar", 0., use_custom_primitive_data=True, primitive_data_index=5)), True, "EMISSIVE_COLOR")
    flat = g.node("Constant3Vector", constant=ue.LinearColor(0, 0, 1, 0))
    blend = g.node("LinearInterpolate", -500)
    g.link(flat, blend, "A")
    g.link(textures["Normal"], blend, "B")
    g.link(amount, blend, "Alpha")
    mel.connect_material_property(blend, "", ue.MaterialProperty.MP_NORMAL)
    mel.connect_material_property(scalar(g, "Metallic", 0.), "", ue.MaterialProperty.MP_METALLIC)
    move = g.custom(FLOAT, TimeSec=clock, Baked=baked, Rift=join, Surge=surge, Float=scalar(g, "Float", 0.), Local=g.node("LocalPosition"))
    mask = g.node("ComponentMask", -300, r=True, g=True, b=True, a=False)
    g.link(move, mask)
    turn = g.node("Transform", -200, transform_source_type=ue.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_LOCAL,
                  transform_type=ue.MaterialVectorCoordTransform.TRANSFORM_WORLD)
    g.link(mask, turn)
    mel.connect_material_property(turn, "", ue.MaterialProperty.MP_WORLD_POSITION_OFFSET)
    g.finish()
    gold = dict(Texture=.15, Metallic=.55, Roughness=.36, Wear=.6)
    for end, drifting in (("", 0.), ("Float", 1.)):
        save_finish(g.mat, "MI_RiftRune" + end, dict(Texture=0., Roughness=.4, Glow=1.7, Wear=0., Float=drifting), dict(Tint=(.030, .026, .040)))
    save_finish(g.mat, "MI_RiftSnow", dict(Texture=.22, Roughness=.75, Wear=0.), dict(Tint=(.80, .88, .97)))
    # Tint, worn edges, what settles on top and how much of it, roughness, then the trim and the gem. Stone comes from the scans the stage's cliffs use.
    for name, scan, tint, wear, dust, amount, rough, trim, trim_wear, gem, gem_wear, gem_glow in (
        ("Highlands", "mossy_sandstone", (.38, .235, .115), (.58, .39, .21), (.10, .15, .035), .85, .85, (.72, .36, .09), (1., .70, .28), (.5, .3, .1), (1., .7, .3), .1),
        ("Mire", "rock_face_03", (.062, .076, .100), (.30, .38, .47), (.78, .88, 1.), .95, .72, (.42, .58, .74), (.85, .95, 1.), (.30, .66, .95), (.9, .97, 1.), .16),
        ("Cliffs", "rock_face_03", (.27, .265, .345), (.60, .60, .74), (.34, .30, .54), .30, .55, (.78, .82, .90), (1., 1., 1.), (.40, .26, .80), (.88, .82, 1.), .34),
        ("Caldera", "rock_face_03", (.020, .018, .021), (.060, .045, .042), (.10, .065, .05), .20, .60, (.34, .125, .040), (.85, .40, .14), (.10, .03, .015), (.4, .1, .03), 1.3),
        ("Spire", "monastery_stone_floor", (.022, .018, .034), (.10, .08, .14), (.1, .1, .1), 0., .34, (.86, .47, .095), (1., .74, .30), (.30, .01, .02), (.8, .2, .15), 1.),
        ("Haven", "mossy_sandstone", (.80, .57, .30), (1., .86, .60), (.10, .34, .03), .55, .85, (.95, .60, .09), (1., .84, .36), (1., .52, .68), (1., .8, .86), .05),
    ):
        # The duck's garden is painted, so its stone shows less grain.
        maps = {key: f"/Game/Duck/Textures/Highlands/T_{scan}_{kind}" for key, kind in (("Rock", "Color"), ("Normal", "Normal"), ("Rough", "Rough"))}
        grain = .45 if name == "Haven" else 1.
        looks = dict(
            Stone=(dict(Roughness=rough, Dust=amount, Texture=grain), dict(Tint=tint, WearColor=wear, DustColor=dust), maps),
            Gold=(gold, dict(Tint=trim, WearColor=trim_wear), {}),
            Gem=(dict(Texture=.22, Roughness=.2 if name != "Haven" else .7, Wear=1., Glow=gem_glow), dict(Tint=gem, WearColor=gem_wear), {}))
        for kind in ("Stone", "Gold") + GEMS.get(name, ()):
            save_finish(g.mat, f"MI_Rift{kind}_{name}", *looks[kind])
        for kind in DRIFTING[name]:
            scalars, colors, textures_ = looks[kind]
            save_finish(g.mat, f"MI_Rift{kind}_{name}Float", dict(scalars, Float=1.), colors, textures_)


def save_finish(parent, name, scalars, colors, maps={}):
    mi = base.asset(name, ue.MaterialInstanceConstant, ue.MaterialInstanceConstantFactoryNew())
    mel.set_material_instance_parent(mi, parent)
    mel.clear_all_material_instance_parameters(mi)
    for key, value in scalars.items():
        mel.set_material_instance_scalar_parameter_value(mi, key, value)
    for key, value in colors.items():
        mel.set_material_instance_vector_parameter_value(mi, key, ue.LinearColor(*value, 1))
    for key, path in maps.items():
        mel.set_material_instance_texture_parameter_value(mi, key, assets.load_asset(path))
    mel.update_material_instance(mi)
    base.save(mi)


def build_materials():
    solid()
    surface = graph("M_RiftSurface", ue.BlendMode.BLEND_TRANSLUCENT)
    shader = surface.custom(SURFACE, View=local_view(surface), SpinSpeed=scalar(surface, "SpinSpeed", 1.4), **rift_inputs(surface), **spinning(surface))
    surface.output(shader, True, "EMISSIVE_COLOR")
    surface.output(shader, False, "OPACITY")
    surface.finish()
    corona = graph("M_RiftCorona", ue.BlendMode.BLEND_ADDITIVE)
    corona.output(corona.custom(CORONA, **rift_inputs(corona), **spinning(corona)), True, "EMISSIVE_COLOR")
    corona.finish()
    beam = graph("M_RiftBeam", ue.BlendMode.BLEND_ADDITIVE)
    beam.output(beam.custom(BEAM, View=local_view(beam, False), Normal=beam.node("VertexNormalWS"), UV=beam.node("TextureCoordinate"), **rift_inputs(beam)), True, "EMISSIVE_COLOR")
    beam.finish()


def convex(points):
    low, high = [[f(p[i] for p in points) for i in range(3)] for f in (min, max)]
    text = lambda p: "(X=%.3f,Y=%.3f,Z=%.3f)" % tuple(p)
    return f"(VertexData=({','.join(map(text, points))}),ElemBox=(Min={text(low)},Max={text(high)},IsValid=1))"


CAMPAIGN, HIGHLANDS = "/Game/Duck/Materials/Campaign/MI_", "/Game/Duck/Materials/Highlands/MI_"
# What the dresses wear besides the finishes of the rift: the materials of the land around them
WORN = {**{name: HIGHLANDS + name for name in ("Meadow", "Bark", "Moss", "Amber", "Honey", "Russet")},
        **{name: CAMPAIGN + name for name in ("MireSnow", "FrostIce", "MoonGround", "CalderaAsh", "CalderaLava", "SpireFlagstone")},
        "HavenGround": "/Game/Duck/Materials/Haven/MI_HavenGround", "HavenPaint": "/Game/Duck/Materials/Haven/MI_HavenPaint"}
# Triangle share and screen size of the lower levels of detail
LODS = {"RiftGate": ((.45, .34), (.14, .13)), "RiftDress": ((.5, .3), (.22, .12)), "RiftShards": ((.45, .3), (.14, .12)), "RiftRingOuter": ((.3, .25),), "RiftRingInner": ((.3, .25),)}


def finish_of(slot, name):
    """The material of a slot. RiftGate_Mire and the like have a look of their own; the turning rings get theirs from the portal."""
    kind = slot.removeprefix("M_")
    if kind in WORN:
        return WORN[kind]
    if kind in ("RiftSurface", "RiftCorona", "RiftBeam"):
        return f"{FOLDER}/M_{kind}"
    part, _, look = name.partition("_")
    look = {"": "Highlands", "Loop": "Spire"}.get(look, look)
    drift = "Float" if part == "RiftShards" else ""
    if kind in ("RiftRune", "RiftSnow"):
        return f"{FOLDER}/MI_{kind}{drift}"
    return f"{FOLDER}/MI_{kind}_{look}{drift}"


def import_model(name, import_glb, read_glb, hulls):
    path = f"/Game/Duck/Meshes/SM_{name}"
    if assets.does_asset_exist(path) and not assets.delete_asset(path):
        raise RuntimeError(f"Could not replace {path}")
    glb = read_glb(ROOT / f"AssetsStaging/Meshes/SM_{name}.glb")
    mesh = import_glb(name)
    slots = [str(slot.get_editor_property("imported_material_slot_name")) for slot in mesh.static_materials]
    if sorted(slots) != sorted(glb["materials"]):
        raise RuntimeError(f"{name} slots {slots}, GLB has {glb['materials']}")
    for index, slot in enumerate(slots):
        look = finish_of(slot, name)
        found = assets.load_asset(look)
        if not found:
            raise RuntimeError(f"Missing {look}")
        mesh.set_material(index, found)
    editor = ue.get_editor_subsystem(ue.StaticMeshEditorSubsystem)
    levels = LODS.get(name.partition('_')[0])
    if levels:
        levels = [ue.StaticMeshReductionSettings(1., 1.)] + [ue.StaticMeshReductionSettings(share, screen) for share, screen in levels]
        if editor.set_lods(mesh, ue.StaticMeshReductionOptions(auto_compute_lod_screen_size=False, reduction_settings=levels)) != len(levels):
            raise RuntimeError(f"No LODs on {name}")
    editor.remove_collisions(mesh)
    wanted = len(hulls)
    if hulls:
        shape = ue.KAggregateGeom()
        # Unreal mirrors Y
        shape.import_text("(ConvexElems=(%s))" % ",".join(convex([(x, -y, z) for x, y, z in points]) for points in hulls))
        mesh.get_editor_property("body_setup").set_editor_property("agg_geom", shape)
    box_ = mesh.get_bounding_box()
    size = box_.max - box_.min
    got = (size.x, size.y, size.z, box_.min.z)
    if any(abs(a - e) > .5 for a, e in zip(got, (*glb["size_cm"], glb["z_min_cm"]))):
        raise RuntimeError(f"{name} bounds {got}, GLB has {glb}")
    base.save(mesh)
    count = editor.get_simple_collision_count(mesh) + editor.get_convex_collision_count(mesh)
    if count != wanted:
        raise RuntimeError(f"{name} has {count} collision shapes, expected {wanted}")
    ue.log(f"DUCK_RIFT_ASSET SM_{name} ok, tris {[mesh.get_num_triangles(i) for i in range(mesh.get_num_lods())]}, slots {slots}, collision {count}, "
           f"min {[round(v) for v in box_.min.to_tuple()]}, max {[round(v) for v in box_.max.to_tuple()]}")


if __name__ == "__main__":
    build_materials()
    only = os.environ.get("DUCK_RIFT_ONLY", "")
    if only != "materials":
        importer = runpy.run_path(str(ROOT / "Tools/unreal/import_sanctum.py"))["import_glb"]
        reader = runpy.run_path(str(ROOT / "Tools/unreal/import_new_heroes_pack.py"))["read_glb_info_cm"]
        solid = json.loads((ROOT / "AssetsStaging/Meshes/SM_RiftCollision.json").read_text())
        parts = [f"{part}_{look}" for look in LOOKS for part in ("RiftGate", "RiftDress", "RiftShards")] + ["RiftDress_Loop"]
        parts = [part for part in parts if part.partition("_")[2] in only.split(",")] if only else parts + ["RiftRingOuter", "RiftRingInner", "RiftSurface", "RiftCorona", "RiftBeam"]
        for part in parts:
            import_model(part, importer, reader, solid.get(part, []))
    ue.log("DUCK_RIFT_ASSETS_DONE")
