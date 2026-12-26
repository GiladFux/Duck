"""Import Sorrel the fox: materials, meshes of Tools/blender/build_fox.py and her sounds. Safe to re-run.

    UnrealEditor-Cmd <Duck.uproject> -ExecutePythonScript=<this file> -RenderOffscreen -unattended -nosplash \
        "-ini:EditorPerProjectUserSettings:[/Script/ModelContextProtocol.ModelContextProtocolSettings]:bAutoStartServer=False"

Materials need a renderer, so do not add -nullrhi. Set DUCK_FOX_ONLY=materials to skip the rest.
UDuckFoxRigComponent drives everything with custom primitive data, so equal parts share one draw:
0 how far she has dissolved, 1 hit flash, 2 how strongly a tail burns (-1 puts out her eyes), 3 mirage, 4 a random number per part.
"""
import os
from pathlib import Path
import runpy
import sys

import unreal as ue

ROOT = Path(ue.Paths.convert_relative_path_to_full(ue.Paths.project_dir()))
sys.dont_write_bytecode = True
sys.path.insert(0, str(ROOT / "Tools/unreal"))
import build_haven_materials as base  # noqa: E402

base.FOLDER = FOLDER = "/Game/Duck/Materials/Fox"
assets, mel = ue.EditorAssetLibrary, ue.MaterialEditingLibrary
PARTS = ("Hips", "Chest", "Neck", "Head", "Jaw", "Ear", "LegFrontUpper", "LegFrontLower", "PawFront", "LegRearUpper", "LegRearLower", "PawRear",
         "TailRoot", "TailMid", "TailTip", "Flame")
SOUNDS = ("FoxHowl", "FoxFire", "FoxVanish")

NOISE = '''
struct FFox
{
    float Hash(float3 P) { P = frac(P * 0.1031); P += dot(P, P.zyx + 31.32); return frac((P.x + P.y) * P.z); }
    float Value(float3 P)
    {
        float3 I = floor(P), F = frac(P);
        F = F * F * (3 - 2 * F);
        float4 A = float4(Hash(I), Hash(I + float3(1,0,0)), Hash(I + float3(0,1,0)), Hash(I + float3(1,1,0)));
        float4 B = float4(Hash(I + float3(0,0,1)), Hash(I + float3(1,0,1)), Hash(I + float3(0,1,1)), Hash(I + 1));
        float4 C = lerp(A, B, F.z);
        return lerp(lerp(C.x, C.y, F.x), lerp(C.z, C.w, F.x), F.y);
    }
} N;
'''

# Emissive light and what is cut away
LIGHT = NOISE + '''
float3 V = Paint.rgb * Paint.rgb;
float Edge = 1 - saturate(abs(dot(normalize(View), normalize(Normal))));
float T = TimeSec;
float3 Out = 0;
float Keep = 1;
if (Flame > 0.5)
{
    float Always = V.g, Heat = V.r;
    float On = saturate(Lit);
    // Strands of fire run towards the tip and tear it apart
    float Lick = N.Value(float3(Local.x * 0.055 - T * (2.2 + On), Local.yz * 0.10) + V.b * 17 + Seed * 31);
    // Bright where one looks deep into it, darker and torn at the borders
    float Deep = Heat * lerp(1.1, 0.35, pow(Edge, 1.5));
    float3 Amber = lerp(float3(0.80, 0.09, 0.004), float3(1.0, 0.42, 0.05), saturate(Deep * 1.25 + Lick * 0.45 - 0.2));
    float3 Blue = lerp(float3(0.012, 0.14, 1.0), float3(0.60, 0.88, 1.0), smoothstep(0.30, 1.0, Deep + Lick * 0.40));
    float Beat = 0.85 + 0.25 * Lick;
    float3 Fire = lerp(Amber * 1.15, Blue * 1.7, On) * Beat;
    float3 Eye = lerp(float3(1.0, 0.24, 0.01), float3(1.0, 0.50, 0.07), Heat) * 1.25 * saturate(1 + Lit);
    Out = lerp(Fire, Eye, step(0.5, Always));
    Keep = Always > 0.5 ? 1 : saturate((Heat + 0.62 - Lick * 0.95 - 0.45 * smoothstep(0.5, 1.0, Edge)) * 8);
}
else
{
    // The arenas are lit from behind, so she brings some light of her own.
    float3 Facing = Normal * (dot(View, Normal) < 0 ? -1 : 1);
    Out = V * Fill * saturate(0.50 + 0.55 * dot(Facing, normalize(View + float3(0, 0, 0.9))));
    // Warm light around the silhouette, stronger from above
    float Up = saturate(Normal.z * 0.5 + 0.5);
    Out += lerp(V, RimColor.rgb, 0.55) * pow(Edge, 3.2) * Rim * (0.35 + 0.85 * Up);
}
// An illusion shimmers at the edges
float Wave = N.Value(float3(World.xy * 0.02, World.z * 0.05 - T * 2.6));
float Shiver = Mirage * smoothstep(0.45, 0.95, Edge) * smoothstep(0.52, 0.80, Wave);
Out += float3(0.20, 0.45, 1.0) * Shiver * 0.55;
Keep *= 1 - step(0.72, Shiver * N.Hash(floor(World * 0.6) + floor(T * 14)) * 1.6);
// Smoke eats her from the inside out, with a burning border
float Smoke = N.Value(float3(World.xy * 0.030, World.z * 0.022 - T * 0.9)) * 0.62 + N.Value(float3(World.xy * 0.085, World.z * 0.06 - T * 1.7) + 9) * 0.38;
float Left = Smoke - lerp(0.16, 0.84, Gone);
Keep *= Gone > 0.003 ? step(0, Left) : 1;
float Burn = Gone > 0.003 ? smoothstep(0.075, 0.0, Left) : 0;
Out = lerp(Out, lerp(float3(1.0, 0.36, 0.04), float3(0.45, 0.75, 1.0), smoothstep(0.025, 0.0, Left)) * 1.3, Burn);
Out = lerp(Out, float3(1.0, 0.72, 0.42) * 1.25, saturate(Flash) * (0.40 + 0.60 * Edge));
return float4(Out, Keep);
'''

SOLID = NOISE + '''
float3 V = Paint.rgb * Paint.rgb;
float Grain = N.Value(Local * float3(0.35, 0.9, 0.9)) * 0.6 + N.Value(Local * 0.12 + Seed * 9) * 0.4;
float3 Color = V * lerp(1, 0.78 + 0.44 * Grain, Mottle);
Color = Flame > 0.5 ? 0 : Color * (1 - 0.7 * saturate(Gone * 2));
return float4(Color, saturate(Roughness + (Grain - 0.5) * 0.22 * Mottle));
'''

# Fire sways, and a vanishing body is drawn out into wisps
MOVE = NOISE + '''
float T = TimeSec;
float3 Out = 0;
if (Flame > 0.5 && Paint.g < 0.5)
{
    float Free = 1 - Paint.r * Paint.r;
    float A = Paint.b * 6.2831 + Seed * 40;
    Out.xy = float2(sin(T * 7.3 + A), cos(T * 6.1 + A * 1.7)) * 5 * Free;
    Out.z = sin(T * 9.7 + A) * 3 * Free + 9 * Free;
}
float G = saturate(Gone);
float3 Drift = float3(N.Value(World * 0.012 + T * 0.6), N.Value(World * 0.012 + 40 - T * 0.6), 0) - float3(0.5, 0.5, 0);
Out += G * (Normal * 14 * G + Drift * 95 * G + float3(0, 0, 60 * G * N.Value(World * 0.02 + 7)));
return float4(Out, 1);
'''


def scalar(g, name, value, slot=None):
    extra = {} if slot is None else dict(use_custom_primitive_data=True, primitive_data_index=slot)
    return g.node("ScalarParameter", parameter_name=name, default_value=value, **extra)


def materials():
    g = base.Graph("M_Fox")
    g.mat.set_editor_property("blend_mode", ue.BlendMode.BLEND_MASKED)
    g.mat.set_editor_property("two_sided", True)
    g.mat.set_editor_property("opacity_mask_clip_value", .5)
    paint, clock, local, normal = g.node("VertexColor"), g.node("Time"), g.node("LocalPosition"), g.node("VertexNormalWS")
    world = g.node("WorldPosition")
    still = g.node("WorldPosition", world_position_shader_offset=ue.WorldPositionIncludedOffsets.WPT_EXCLUDE_ALL_SHADER_OFFSETS)
    gone, flash, lit, mirage, seed = (scalar(g, name, 0., i) for i, name in enumerate(("Gone", "Flash", "Lit", "Mirage", "Seed")))
    flame = scalar(g, "Flame", 0.)
    rim = g.node("VectorParameter", parameter_name="RimColor", default_value=ue.LinearColor(1., .50, .20, 1))
    light = g.custom(LIGHT, Paint=paint, View=g.node("CameraVectorWS"), Normal=normal, TimeSec=clock, Local=local, World=world, Lit=lit, Seed=seed, Flame=flame,
                     Mirage=mirage, Gone=gone, Flash=flash, Rim=scalar(g, "Rim", .5), Fill=scalar(g, "Fill", .3), RimColor=rim)
    g.output(light, True, "EMISSIVE_COLOR")
    g.output(light, False, "OPACITY_MASK")
    body = g.custom(SOLID, Paint=paint, Local=local, Seed=seed, Flame=flame, Gone=gone, Mottle=scalar(g, "Mottle", 1.), Roughness=scalar(g, "Roughness", .75))
    g.output(body, True, "BASE_COLOR")
    g.output(body, False, "ROUGHNESS")
    mel.connect_material_property(scalar(g, "Metallic", 0.), "", ue.MaterialProperty.MP_METALLIC)
    mel.connect_material_property(scalar(g, "Specular", .35), "", ue.MaterialProperty.MP_SPECULAR)
    move = g.custom(MOVE, Paint=paint, TimeSec=clock, World=still, Normal=normal, Seed=seed, Flame=flame, Gone=gone)
    g.output(move, True, "WORLD_POSITION_OFFSET")
    g.finish()
    for name, values in {
        "FoxFur": dict(Rim=.45, Fill=.34, Roughness=.76, Mottle=1.),
        "FoxMask": dict(Rim=.20, Fill=.30, Roughness=.26, Mottle=.25, Specular=.5),
        "FoxGold": dict(Rim=.30, Fill=.32, Roughness=.30, Metallic=.85, Mottle=.3, Specular=.5),
        "FoxFlame": dict(Flame=1.),
    }.items():
        base.instance(f"MI_{name}", g.mat, values)


def mesh(name, import_glb, read_glb):
    path = f"/Game/Duck/Meshes/SM_Fox_{name}"
    if assets.does_asset_exist(path) and not assets.delete_asset(path):
        raise RuntimeError(f"Could not replace {path}")
    glb = read_glb(ROOT / f"AssetsStaging/Meshes/SM_Fox_{name}.glb")
    out = import_glb(f"Fox_{name}")
    slots = [str(slot.get_editor_property("imported_material_slot_name")) for slot in out.static_materials]
    if sorted(slots) != sorted(glb["materials"]):
        raise RuntimeError(f"{name} slots {slots}, GLB has {glb['materials']}")
    for index, slot in enumerate(slots):
        look = assets.load_asset(f"{FOLDER}/MI_{slot.removeprefix('M_')}")
        if not look:
            raise RuntimeError(f"No material for {slot}")
        out.set_material(index, look)
    editor = ue.get_editor_subsystem(ue.StaticMeshEditorSubsystem)
    levels = [ue.StaticMeshReductionSettings(*row) for row in ((1., 1.), (.55, .12), (.25, .045))]
    if editor.set_lods(out, ue.StaticMeshReductionOptions(auto_compute_lod_screen_size=False, reduction_settings=levels)) != len(levels):
        raise RuntimeError(f"No LODs on {name}")
    editor.remove_collisions(out)
    box = out.get_bounding_box()
    size = box.max - box.min
    got = (size.x, size.y, size.z, box.min.z)
    if any(abs(a - e) > .5 for a, e in zip(got, (*glb["size_cm"], glb["z_min_cm"]))):
        raise RuntimeError(f"{name} bounds {got}, GLB has {glb}")
    base.save(out)
    ue.log(f"DUCK_FOX SM_Fox_{name} tris {[out.get_num_triangles(i) for i in range(out.get_num_lods())]} slots {slots} "
           f"min {[round(v) for v in box.min.to_tuple()]} max {[round(v) for v in box.max.to_tuple()]}")


def sounds():
    for name in SOUNDS:
        task = ue.AssetImportTask()
        task.filename = str(ROOT / f"AssetsStaging/Audio/SFX_{name}.wav")
        if not Path(task.filename).is_file():
            raise FileNotFoundError(task.filename)
        task.destination_path, task.destination_name = "/Game/Duck/Audio", f"SFX_{name}"
        task.replace_existing, task.automated, task.save = True, True, False
        ue.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
        wave = ue.load_asset(f"/Game/Duck/Audio/SFX_{name}")
        if not isinstance(wave, ue.SoundWave):
            raise RuntimeError(f"No sound SFX_{name}")
        wave.set_editor_property("looping", False)
        base.save(wave)
        ue.log(f"DUCK_FOX SFX_{name} ok")


if __name__ == "__main__":
    materials()
    if os.environ.get("DUCK_FOX_ONLY") != "materials":
        importer = runpy.run_path(str(ROOT / "Tools/unreal/import_sanctum.py"))["import_glb"]
        reader = runpy.run_path(str(ROOT / "Tools/unreal/import_new_heroes_pack.py"))["read_glb_info_cm"]
        for part in PARTS:
            mesh(part, importer, reader)
        sounds()
    ue.log("DUCK_FOX_DONE")
