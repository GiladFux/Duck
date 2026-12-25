"""Build M_EmberOrb, the see-through fire shell of Ember Core's orb, in Unreal, outside PIE."""
import unreal as ue


PATH = "/Game/Duck/VFX/M_EmberOrb"
CODE = """
struct FNoise
{
    float hash(float3 p) { p = frac(p * .1031); p += dot(p, p.zyx + 31.32); return frac((p.x + p.y) * p.z); }
    float value(float3 p)
    {
        float3 i = floor(p), f = frac(p);
        f = f * f * (3 - 2 * f);
        return lerp(lerp(lerp(hash(i), hash(i+float3(1,0,0)), f.x), lerp(hash(i+float3(0,1,0)), hash(i+float3(1,1,0)), f.x), f.y),
                    lerp(lerp(hash(i+float3(0,0,1)), hash(i+float3(1,0,1)), f.x), lerp(hash(i+float3(0,1,1)), hash(i+float3(1,1,1)), f.x), f.y), f.z);
    }
    float fbm(float3 p) { return .55*value(p) + .3*value(p*2.1+7.3) + .15*value(p*4.3+19.1); }
} N;

// Direction from the middle of the orb. The flames climb and curl around it.
float3 n = normalize(Offset);
float t = TimeSec;
float3 flow = n * float3(5, 5, 3.4) - float3(0, 0, t * 1.5) + 40;
float warp = N.fbm(flow * .8 + t * .35);
float flame = N.fbm(flow + warp * 1.7);

// Glancing angles are the rim. Looking straight through stays almost clear.
float facing = abs(dot(n, normalize(View)));
// The very edge fades out, which hides the sphere's straight segments.
float edge = smoothstep(.02, .22, facing);
float rim = pow(saturate(1 - facing), 1.7);
// Flames are tallest at the ground and break up on the way to the top.
float low = saturate(.75 - n.z * .6);
float tongues = smoothstep(.50, .68, flame + rim * .20 + low * .07);
float hotspot = smoothstep(.62, .80, flame + rim * .16);
// Thin burning threads drift across the clear part.
float threads = 1 - smoothstep(.0, .03, abs(flame - .5));
// A hot line where the shell meets the ground.
float contact = pow(saturate(Contact), 2);

// Stay under the brightness where the tonemapper turns orange into white.
float3 red = float3(.75, .07, .01);
float3 orange = lerp(Color.rgb, float3(1, .24, .02), .7) * 1.25;
float3 yellow = float3(1.7, .72, .10);
float3 color = lerp(red, orange, saturate(tongues + contact * .5));
color = lerp(color, yellow, saturate(hotspot * rim * 1.3 + contact * flame * .5));
float opacity = edge * (.03 + rim * (.10 + .80 * tongues) + tongues * .07 + threads * .10) + contact * (.25 + .5 * flame);

// The little sun in the middle has a boiling surface and a soft edge.
float3 sun = lerp(orange, yellow * 1.25, smoothstep(.38, .62, flame));
color = lerp(color, sun, CoreAmount);
opacity = lerp(opacity, smoothstep(.05, .75, facing) * .9, CoreAmount);
return float4(color, saturate(opacity) * saturate(Strength));
"""


def build():
    if ue.get_editor_subsystem(ue.LevelEditorSubsystem).is_in_play_in_editor():
        raise RuntimeError("Stop PIE before building M_EmberOrb")
    mel, assets = ue.MaterialEditingLibrary, ue.EditorAssetLibrary
    folder, name = PATH.rsplit("/", 1)
    if assets.does_asset_exist(PATH):
        mat = assets.load_asset(PATH)
        mel.delete_all_material_expressions(mat)
    else:
        mat = ue.AssetToolsHelpers.get_asset_tools().create_asset(name, folder, ue.Material, ue.MaterialFactoryNew())
    mat.set_editor_property("blend_mode", ue.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property("shading_model", ue.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("two_sided", True)

    def node(kind, x, y, **props):
        expr = mel.create_material_expression(mat, getattr(ue, "MaterialExpression" + kind), x, y)
        for key, value in props.items():
            expr.set_editor_property(key, value)
        return expr

    def link(src, dst, pin):
        if not mel.connect_material_expressions(src, "", dst, pin):
            raise RuntimeError(f"Cannot connect {pin}")

    offset = node("Subtract", -1150, -300)
    link(node("WorldPosition", -1450, -340), offset, "A")
    link(node("ObjectPositionWS", -1450, -240), offset, "B")
    # DepthFade is 0 where the shell touches the ground and 1 in the open.
    contact = node("OneMinus", -1150, 300)
    link(node("DepthFade", -1450, 300, fade_distance_default=70.0), contact, "")
    sources = {
        "Offset": offset,
        "View": node("CameraVectorWS", -1150, -160),
        "Color": node("VectorParameter", -1150, -40, parameter_name="Color", default_value=ue.LinearColor(1, .4, .1, 1)),
        "TimeSec": node("Time", -1150, 180),
        "Contact": contact,
        "Strength": node("ScalarParameter", -1150, 420, parameter_name="Strength", default_value=1.0),
        "CoreAmount": node("ScalarParameter", -1150, 520, parameter_name="Core", default_value=0.0),
    }
    pins = []
    for key in sources:
        pin = ue.CustomInput()
        pin.set_editor_property("input_name", key)
        pins.append(pin)
    shader = node("Custom", -750, 0, inputs=pins, description="Ember orb", code=CODE,
                  output_type=ue.CustomMaterialOutputType.CMOT_FLOAT4)
    for key, src in sources.items():
        link(src, shader, key)
    for rgb, prop in ((True, ue.MaterialProperty.MP_EMISSIVE_COLOR), (False, ue.MaterialProperty.MP_OPACITY)):
        mask = node("ComponentMask", -350, -85 if rgb else 150, r=rgb, g=rgb, b=rgb, a=not rgb)
        link(shader, mask, "")
        if not mel.connect_material_property(mask, "", prop):
            raise RuntimeError(f"Cannot connect {prop}")
    mel.recompile_material(mat)
    if not assets.save_loaded_asset(mat, False):
        raise RuntimeError(f"Could not save {PATH}")
    return PATH


if __name__ == "__main__":
    ue.log(build())
