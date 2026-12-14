"""Build the friendly frost field on a UV-mapped plane in Unreal, outside PIE."""
import unreal as ue


PATH = "/Game/Duck/VFX/M_FriendlyFrost"
CODE = """
float age = saturate(FrostAge);
float2 p = UV * 2.0 - 1.0;
float radius = length(p);
float aa = clamp(max(length(ddx(p)), length(ddy(p))), .001, .04);

// Feather the broken perimeter without drawing a separate boundary line.
float2 ripple = sin(p.yx * 13.0 + sin(p.xy * 8.0));
float edge = radius + dot(ripple, float2(.021, .029)) + .012 * sin(41*p.x - 29*p.y);
float reach = 1.12 * smoothstep(0, .105, age);
float cover = (1 - smoothstep(reach-.18, reach, edge)) * (1 - smoothstep(.79,.95,edge));
cover *= 1 - smoothstep(.74, 1, age);

// The nearest two crystal centers meet along hairline, branching fractures.
float2 field = p * 4.2 + .13 * ripple + .038 * sin(p.yx * 49 + ripple);
float2 localUV = frac(field);
float2 cell = floor(field);
float first = 9, second = 9;
[unroll] for (int i = 0; i < 9; ++i)
{
    float2 offset = float2(i % 3, i / 3) - 1;
    float3 h = frac((cell + offset).xyx * float3(.1031,.1030,.0973));
    h += dot(h, h.yzx + 33.33);
    float2 jitter = frac((h.xx + h.yz) * h.zy);
    float2 delta = offset + .18 + .64 * jitter - localUV;
    float d = dot(delta,delta);
    second = min(second,max(first,d));
    first = min(first,d);
}
float gap = second-first;
float cracks = (1-smoothstep(.009,.045+aa*4,gap)) * saturate(.005/aa);
cracks *= smoothstep(.24,.60,radius) * (.68+.32*ripple.x);

// One drifting flake per tile. Keep the central crest clear.
float2 tile = p * 2.95 + float2(.18 * age, -.82 * age);
float3 seed = frac(floor(tile).xyx * float3(.154,.119,.137));
seed += dot(seed, seed.zxy + 23.7);
float3 rnd = frac((seed.xxy+seed.yzz)*seed.zyx);
float2 drift = frac(tile) - .5 + (rnd.xy-.5)*.30;
drift.x += .055*sin(7*age+6.28*rnd.y);
float snow = 0;
[unroll] for (int j = 0; j < 2; ++j)
{
    float span = j == 0 ? .425 : (.042+.036*rnd.z);
    float2 q = abs((j == 0 ? p : drift / 2.95) / span);
    // Fold into a 30 degree sector, then draw a stem and two fork pairs.
    float2 axis = float2(-.5,.8660254);
    q -= 2 * max(0,dot(q,axis)) * axis;
    q.y = abs(q.y);
    float stroke = length(q - float2(min(q.x,1.0),0)) - .032;
    float2 forkDir = float2(.65,.759934);
    float2 branch = q - float2(.58,0);
    stroke = min(stroke,length(branch-forkDir*clamp(dot(branch,forkDir),0,.325))-.028);
    branch = q - float2(.315,0);
    stroke = min(stroke,length(branch-forkDir*clamp(dot(branch,forkDir),0,.19))-.022);
    float width = aa / span;
    float ink = 1-smoothstep(-width*.5,width*.7,stroke);
    float weight = j == 0 ? 1 : smoothstep(.44,.59,radius)*(.46+.49*rnd.x);
    snow = max(snow,ink * weight * saturate(.18/width));
}
float frost = saturate(.32 + .56*first + .11*ripple.y + .29*cracks);
float3 ice = RingColor.rgb * lerp(float3(.12,.69,.81),float3(.74,1.15,1.2),frost);
float3 color = lerp(ice, float3(1.38,1.81,1.88), snow);
float opacity = saturate(.19 + .23*frost + .29*cracks + .68*snow);
return float4(color,cover*opacity);
"""


def build():
    mel = ue.MaterialEditingLibrary
    assets = ue.EditorAssetLibrary
    folder, name = PATH.rsplit("/", 1)
    if assets.does_asset_exist(PATH):
        mat = assets.load_asset(PATH)
        if not isinstance(mat, ue.Material):
            raise RuntimeError(f"Expected a material at {PATH}")
        mat.modify()
        mel.delete_all_material_expressions(mat)
    else:
        mat = ue.AssetToolsHelpers.get_asset_tools().create_asset(
            name, folder, ue.Material, ue.MaterialFactoryNew())
    mat.set_editor_property("blend_mode", ue.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property("shading_model", ue.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("two_sided", True)

    def node(kind, x, y, **props):
        expr = mel.create_material_expression(mat, getattr(ue, "MaterialExpression" + kind), x, y)
        for key, value in props.items():
            expr.set_editor_property(key, value)
        return expr

    sources = {
        "UV": node("TextureCoordinate", -1150, -240),
        "RingColor": node("VectorParameter", -1150, -45, parameter_name="RingColor",
                          default_value=ue.LinearColor(.45, .92, 1, 1)),
        "FrostAge": node("ScalarParameter", -1150, 210, parameter_name="FrostAge",
                         default_value=0.0),
    }
    pins = []
    for key in sources:
        pin = ue.CustomInput()
        pin.set_editor_property("input_name", key)
        pins.append(pin)
    shader = node("Custom", -750, 0, inputs=pins, description="Friendly frost field", code=CODE,
                  output_type=ue.CustomMaterialOutputType.CMOT_FLOAT4)
    for key, src in sources.items():
        if not mel.connect_material_expressions(src, "", shader, key):
            raise RuntimeError(f"Cannot connect {key}")
    for rgb, prop in ((True, ue.MaterialProperty.MP_EMISSIVE_COLOR),
                      (False, ue.MaterialProperty.MP_OPACITY)):
        mask = node("ComponentMask", -350, -85 if rgb else 150, r=rgb, g=rgb, b=rgb, a=not rgb)
        if not (mel.connect_material_expressions(shader, "", mask, "") and
                mel.connect_material_property(mask, "", prop)):
            raise RuntimeError(f"Cannot connect {prop}")
    mel.recompile_material(mat)
    if not assets.save_loaded_asset(mat, False):
        raise RuntimeError(f"Could not save {PATH}")
    return mat


if __name__ == "__main__":
    build()
