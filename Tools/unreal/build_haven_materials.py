"""Materials of Duck Haven: bright grass that turns into rock and sand, animated water, and flat colors.

import_haven.py runs this. Materials need a renderer, so use -AllowCommandletRendering in a commandlet.
"""
import json
from pathlib import Path
import unreal as ue

mel = ue.MaterialEditingLibrary
assets = ue.EditorAssetLibrary
tools = ue.AssetToolsHelpers.get_asset_tools()
FOLDER = '/Game/Duck/Materials/Haven'
ROOT = Path(ue.Paths.convert_relative_path_to_full(ue.Paths.project_dir()))

NOISE = '''
struct FNoise
{
    float Hash(float2 P) { return frac(sin(dot(P, float2(12.9898, 78.233))) * 43758.5453); }
    float2 Hash2(float2 P) { return float2(Hash(P), Hash(P + 17.3)); }
    float Value(float2 P)
    {
        float2 I = floor(P), F = frac(P);
        F = F * F * (3 - 2 * F);
        return lerp(lerp(Hash(I), Hash(I + float2(1, 0)), F.x), lerp(Hash(I + float2(0, 1)), Hash(I + 1), F.x), F.y);
    }
    // Distance between the two nearest moving points: 0 on the lines between cells
    float Cells(float2 P, float T)
    {
        float2 I = floor(P), F = frac(P);
        float A = 8, B = 8;
        for (int Y = -1; Y <= 1; ++Y) for (int X = -1; X <= 1; ++X)
        {
            float2 G = float2(X, Y);
            float2 O = Hash2(I + G);
            float2 R = G + 0.5 + 0.38 * sin(T + 6.2831 * O) - F;
            float D = length(R);
            if (D < A) { B = A; A = D; } else if (D < B) { B = D; }
        }
        return B - A;
    }
} N;
'''

GROUND = NOISE + '''
float2 P = Offset.xy;
float Big = N.Value(P / 340), Mid = N.Value(P / 70), Fine = N.Value(P / 7);
float3 Grass = lerp(float3(0.028, 0.230, 0.014), float3(0.110, 0.440, 0.026), saturate(Big * 0.65 + Mid * 0.45));
Grass *= 0.80 + 0.36 * Fine;

// A few daisies far smaller than the modelled flowers
float2 Cell = floor(P / 46);
float2 Spot = (Cell + 0.2 + 0.6 * N.Hash2(Cell)) * 46;
float Bloom = step(0.80, N.Hash(Cell + 5.1)) * (1 - smoothstep(2.6, 3.4, length(P - Spot)));
Grass = lerp(Grass, float3(0.95, 0.95, 0.88), Bloom);

float Along = Offset.z / 34 + Big * 5;
float3 Rock = lerp(float3(0.200, 0.150, 0.100), float3(0.470, 0.380, 0.260), N.Value(float2(Along, Mid * 1.5)));
Rock *= 0.84 + 0.30 * N.Value(float2(P.x + P.y, Offset.z) / 26);
Rock = lerp(Rock, Grass * 0.8, 0.55 * smoothstep(0.45, 0.75, N.Value(P / 150 + Offset.z / 210)));

float3 Sand = lerp(float3(0.50, 0.36, 0.16), float3(0.70, 0.54, 0.28), Mid * 0.6 + Fine * 0.4);
float Steep = 1 - smoothstep(RockSlope - 0.09, RockSlope + 0.05, Normal.z + (Mid - 0.5) * 0.10);
float Low = 1 - smoothstep(-32, -14, Offset.z + (Mid - 0.5) * 16);
// The bed gets darker and greener with the depth.
Sand = lerp(Sand, float3(0.10, 0.30, 0.24), 0.85 * (1 - smoothstep(-80, -30, Offset.z)));
float3 Color = lerp(Grass, Sand, Low);
Color = lerp(Color, Rock, Steep);
return float4(Color, 0.92);
'''

ROAD = NOISE + '''
float2 P = Offset.xy;
float Mid = N.Value(P / 90), Fine = N.Value(P / 9);
float3 Color = lerp(float3(0.52, 0.29, 0.09), float3(0.70, 0.45, 0.18), Mid * 0.7 + Fine * 0.3);
return float4(Color, 0.9);
'''

# The models store the index of their color in the UVs.
PAINT = '''
static const float3 Palette[32] = { %s };
return float4(Palette[clamp((int)(UV.x * 32), 0, 31)], 0.62);
'''

# Emissive color and opacity. Shore is 1 where the water touches something, Deep is 1 over deep water.
WATER = NOISE + '''
float2 P = Offset.xy;
float T = TimeSec;
if (Fall > 0.5)
{
    float2 Q = float2(P.y / 15, (Offset.z + 30 * N.Value(P / 40)) / 150 + T * 3.4);
    float Streak = N.Value(Q) * 0.6 + N.Value(Q * float2(2.7, 1.9) + 4) * 0.4;
    float3 Water = lerp(Shallow.rgb, float3(1, 1, 1), smoothstep(0.42, 0.72, Streak));
    return float4(Water * Glow, 0.72 + 0.28 * Streak);
}
float2 Drift = float2(T * 9, T * 5);
float Lines = 1 - smoothstep(0.0, 0.10, N.Cells((P + Drift) / Scale, T * 0.9));
float Ripple = N.Value((P - Drift * 1.4) / (Scale * 0.6));
float3 Color = lerp(Shallow.rgb, DeepColor.rgb, saturate(Deep * 0.85 + (Ripple - 0.5) * 0.30));
Color += float3(0.45, 0.60, 0.55) * Lines * (0.25 + 0.55 * Ripple);
float Foam = smoothstep(0.42, 0.60, Shore + (Ripple - 0.5) * 0.35 + 0.08 * sin(T * 1.7 + Ripple * 6));
Color = lerp(Color, float3(0.95, 1.0, 1.0), Foam * 0.9);
return float4(Color * Glow, saturate(lerp(0.62, 0.92, Deep) + Foam * 0.5 + Lines * 0.15));
'''


def asset(name, kind, factory):
    path = f'{FOLDER}/{name}'
    return assets.load_asset(path) if assets.does_asset_exist(path) else tools.create_asset(name, FOLDER, kind, factory)


def save(item):
    if not item or not assets.save_loaded_asset(item, False):
        raise RuntimeError(f'Could not save {item}')


class Graph:
    def __init__(self, name):
        self.mat = asset(name, ue.Material, ue.MaterialFactoryNew())
        mel.delete_all_material_expressions(self.mat)
        self.row = -600

    def node(self, kind, x=-1100, **props):
        expr = mel.create_material_expression(self.mat, getattr(ue, 'MaterialExpression' + kind), x, self.row)
        self.row += 130
        for key, value in props.items():
            expr.set_editor_property(key, value)
        return expr

    def link(self, src, dst, pin=''):
        if not mel.connect_material_expressions(src, '', dst, pin):
            raise RuntimeError(f'Cannot connect {pin or "input"} in {self.mat.get_name()}')

    def offset(self):
        """Position from the island's center"""
        out = self.node('Subtract', -850)
        self.link(self.node('WorldPosition'), out, 'A')
        self.link(self.node('ActorPositionWS'), out, 'B')
        return out

    def custom(self, code, **sources):
        pins = []
        for key in sources:
            pin = ue.CustomInput()
            pin.set_editor_property('input_name', key)
            pins.append(pin)
        shader = self.node('Custom', -600, inputs=pins, code=code, description=self.mat.get_name(), output_type=ue.CustomMaterialOutputType.CMOT_FLOAT4)
        for key, src in sources.items():
            self.link(src, shader, key)
        return shader

    def output(self, src, rgb, prop):
        mask = self.node('ComponentMask', -300, r=rgb, g=rgb, b=rgb, a=not rgb)
        self.link(src, mask)
        if not mel.connect_material_property(mask, '', getattr(ue.MaterialProperty, 'MP_' + prop)):
            raise RuntimeError(f'Cannot connect {prop}')

    def finish(self):
        mel.recompile_material(self.mat)
        save(self.mat)


def instance(name, parent, scalars=None):
    mi = asset(name, ue.MaterialInstanceConstant, ue.MaterialInstanceConstantFactoryNew())
    mel.set_material_instance_parent(mi, parent)
    for key, value in (scalars or {}).items():
        mel.set_material_instance_scalar_parameter_value(mi, key, value)
    mel.update_material_instance(mi)
    save(mi)


def palette():
    """HLSL colors, in the order of PAINT in Tools/blender/build_haven.py"""
    colors = [code for name in ('haven_palette', 'loot_palette') for code in json.loads((ROOT / f'Tools/blender/{name}.json').read_text()).values()]
    colors += ['FFFFFF'] * (32 - len(colors))
    linear = lambda v: v / 12.92 if v <= .04045 else ((v + .055) / 1.055) ** 2.4
    return ', '.join('float3(%s)' % ', '.join(f'{linear(v / 255):.4f}' for v in bytes.fromhex(code)) for code in colors)


def build():
    ground = Graph('M_HavenGround')
    shader = ground.custom(GROUND, Offset=ground.offset(), Normal=ground.node('VertexNormalWS'),
                           RockSlope=ground.node('ScalarParameter', parameter_name='RockSlope', default_value=.72))
    ground.output(shader, True, 'BASE_COLOR')
    ground.output(shader, False, 'ROUGHNESS')
    ground.finish()
    road = Graph('M_HavenRoad')
    shader = road.custom(ROAD, Offset=road.offset())
    road.output(shader, True, 'BASE_COLOR')
    road.output(shader, False, 'ROUGHNESS')
    road.finish()

    paint = Graph('M_HavenPaint')
    shader = paint.custom(PAINT % palette(), UV=paint.node('TextureCoordinate'))
    paint.output(shader, True, 'BASE_COLOR')
    paint.output(shader, False, 'ROUGHNESS')
    paint.finish()
    instance('MI_HavenPaint', paint.mat)

    water = Graph('M_HavenWater')
    water.mat.set_editor_property('blend_mode', ue.BlendMode.BLEND_TRANSLUCENT)
    water.mat.set_editor_property('shading_model', ue.MaterialShadingModel.MSM_UNLIT)
    water.mat.set_editor_property('two_sided', True)
    contact = water.node('OneMinus', -850)
    water.link(water.node('DepthFade', fade_distance_default=34.), contact)
    vector = lambda name, *rgb: water.node('VectorParameter', parameter_name=name, default_value=ue.LinearColor(*rgb, 1))
    scalar = lambda name, value: water.node('ScalarParameter', parameter_name=name, default_value=value)
    shader = water.custom(WATER, Offset=water.offset(), TimeSec=water.node('Time'), Shore=contact, Deep=water.node('DepthFade', fade_distance_default=130.),
                          Shallow=vector('Shallow', .10, .74, .70), DeepColor=vector('Deep', .015, .30, .46),
                          Glow=scalar('Glow', .85), Scale=scalar('Scale', 85.), Fall=scalar('Fall', 0.))
    water.output(shader, True, 'EMISSIVE_COLOR')
    water.output(shader, False, 'OPACITY')
    water.finish()

    instance('MI_HavenGround', ground.mat)
    instance('MI_HavenRock', ground.mat, {'RockSlope': .62})
    instance('MI_HavenHill', ground.mat, {'RockSlope': .24})
    instance('MI_HavenRoad', road.mat)
    instance('MI_HavenWater', water.mat)
    instance('MI_HavenFall', water.mat, {'Fall': 1.})


if __name__ == '__main__':
    build()
